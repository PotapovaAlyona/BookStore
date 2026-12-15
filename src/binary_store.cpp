#include "binary_store.h"
#include "backup_manager.h"
#include "binary_codec.h"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <cmath>
#include <stdexcept>
using namespace std;

namespace bookstore{
static void ensureParentDirectoryExists(const QString& filePath){
    const QFileInfo fileInfo(filePath);
    QDir parentDirectory(fileInfo.absolutePath());

    if (!parentDirectory.exists() && !parentDirectory.mkpath(QStringLiteral(".")))
    {
        throw runtime_error("Не удалось создать папку для файла данных.");
    }
}

static QString backupDirectoryFor(const QString& filePath){
    const QFileInfo fileInfo(filePath);
    return QDir(fileInfo.absolutePath()).filePath(QStringLiteral("backups"));
}

static void createBackupIfFileExists(const QString& filePath){
    if (QFileInfo::exists(filePath)){
        BackupManager::createBackup(filePath, backupDirectoryFor(filePath));
    }
}

static void validateInventoryNumberForSearch(int inventoryNumber){
    if (inventoryNumber < 1 || inventoryNumber > 1000000000){
        throw runtime_error("Инвентарный номер должен быть от 1 до 1000000000.");
    }
}

static void validateNonNegativeNumber(double value, const char* errorMessage){
    if (!isfinite(value) || value < 0.0){
        throw runtime_error(errorMessage);
    }
}

static void openInputFile(QFile& file){
    if (!file.open(QIODevice::ReadOnly)){
        throw runtime_error("Не удалось открыть бинарный файл для чтения.");
    }
}

static void openOutputFile(QSaveFile& file){
    file.setDirectWriteFallback(false);

    if (!file.open(QIODevice::WriteOnly)){
        throw runtime_error("Не удалось открыть временный файл для записи.");
    }
}

static void commitOutputFile(QSaveFile& file){
    if (!file.commit()){
        throw runtime_error("Не удалось завершить сохранение файла.");
    }
}

BinaryStore::BinaryStore(const QString& booksFilePath, const QString& selectedFilePath) : booksFilePath_(booksFilePath), selectedFilePath_(selectedFilePath){
    if (booksFilePath_.trimmed().isEmpty() || selectedFilePath_.trimmed().isEmpty())
    {
        throw invalid_argument("Пути к файлам данных не должны быть пустыми.");
    }

    const QString absoluteBooksPath = QFileInfo(booksFilePath_).absoluteFilePath();
    const QString absoluteSelectedPath = QFileInfo(selectedFilePath_).absoluteFilePath();

    if (absoluteBooksPath == absoluteSelectedPath){
        throw invalid_argument("Основной и второй файлы должны иметь разные пути.");
    }
}

const QString& BinaryStore::booksFilePath() const{
    return booksFilePath_;
}

const QString& BinaryStore::selectedFilePath() const{
    return selectedFilePath_;
}

bool BinaryStore::exists() const{
    return QFileInfo::exists(booksFilePath_);
}

void BinaryStore::createEmpty(){
    if (QFileInfo::exists(booksFilePath_)){
        throw runtime_error("Файл уже существует. Создание нового файла отменено.");
    }

    ensureParentDirectoryExists(booksFilePath_);

    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeBooksHeader(outputFile);
    commitOutputFile(outputFile);
}

void BinaryStore::visitBooks(const function<void(const Book&)>& visitor) const
{
    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    while (!inputFile.atEnd()){
        const Book book = BinaryCodec::readBook(inputStream);
        visitor(book);
    }
}

QVector<Book> BinaryStore::readAll() const{
    QVector<Book> books;

    visitBooks([&books](const Book& book){
            books.append(book);
        });

    return books;
}

bool BinaryStore::findByInventoryNumber(int inventoryNumber, Book* result) const
{
    validateInventoryNumberForSearch(inventoryNumber);
    bool found = false;

    visitBooks([inventoryNumber, result, &found](const Book& book){
            if (book.inventoryNumber == inventoryNumber){
                found = true;

                if (result != nullptr){
                    *result = book;
                }
            }
        });
    return found;
}

QVector<int> BinaryStore::inventoryNumbersWithPriceAtLeast(double minimumPrice) const
{
    validateNonNegativeNumber(minimumPrice, "Порог цены должен быть конечным неотрицательным числом.");

    QVector<int> inventoryNumbers;

    visitBooks([minimumPrice, &inventoryNumbers](const Book& book){
            if (book.price >= minimumPrice){
                inventoryNumbers.append(book.inventoryNumber);
            }
        });

    return inventoryNumbers;
}

void BinaryStore::add(const Book& book){
    book.validate();

    if (findByInventoryNumber(book.inventoryNumber)){
        throw runtime_error("Книга с таким инвентарным номером уже существует.");
    }

    createBackupIfFileExists(booksFilePath_);
    ensureParentDirectoryExists(booksFilePath_);

    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeBooksHeader(outputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);

    while (!inputFile.atEnd()){
        const Book currentBook = BinaryCodec::readBook(inputStream);
        BinaryCodec::writeBook(outputStream, currentBook);
    }

    BinaryCodec::writeBook(outputStream, book);
    commitOutputFile(outputFile);
}
bool BinaryStore::changeTitle(int inventoryNumber, const QString& newTitle)
{
    validateInventoryNumberForSearch(inventoryNumber);

    Book existingBook;

    if (!findByInventoryNumber(inventoryNumber, &existingBook)){
        return false;
    }

    existingBook.title = newTitle;
    existingBook.validate();

    createBackupIfFileExists(booksFilePath_);

    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeBooksHeader(outputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);

    while (!inputFile.atEnd()){
        Book book = BinaryCodec::readBook(inputStream);
        if (book.inventoryNumber == inventoryNumber){
            book.title = newTitle;
        }
        BinaryCodec::writeBook(outputStream, book);
    }
    commitOutputFile(outputFile);
    return true;
}

bool BinaryStore::removeBookByInventoryNumber(int inventoryNumber){
    validateInventoryNumberForSearch(inventoryNumber);
    if (!findByInventoryNumber(inventoryNumber)){
        return false;
    }

    createBackupIfFileExists(booksFilePath_);
    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeBooksHeader(outputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);

    while (!inputFile.atEnd()){
        const Book book = BinaryCodec::readBook(inputStream);
        if (book.inventoryNumber != inventoryNumber){
            BinaryCodec::writeBook(outputStream, book);
        }
    }

    commitOutputFile(outputFile);
    return true;
}

bool BinaryStore::changePrice(int inventoryNumber, double newPrice)
{
    validateInventoryNumberForSearch(inventoryNumber);
    validateNonNegativeNumber(newPrice, "Новая цена должна быть конечным неотрицательным числом.");
    if (!findByInventoryNumber(inventoryNumber)){
        return false;
    }

    createBackupIfFileExists(booksFilePath_);

    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeBooksHeader(outputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);

    while (!inputFile.atEnd()){
        Book book = BinaryCodec::readBook(inputStream);
        if (book.inventoryNumber == inventoryNumber){
            book.price = newPrice;
        }
        BinaryCodec::writeBook(outputStream, book);
    }
    commitOutputFile(outputFile);
    return true;
}

int BinaryStore::removeBooksCheaperThan(double limit){
    validateNonNegativeNumber(limit, "Порог цены должен быть конечным неотрицательным числом.");
    int removedCount = 0;
    visitBooks([limit, &removedCount](const Book& book){
            if (book.price < limit)
            {
                ++removedCount;
            }
        });
    if (removedCount == 0){
        return 0;
    }

    createBackupIfFileExists(booksFilePath_);

    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeBooksHeader(outputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);

    while (!inputFile.atEnd()){
        const Book book = BinaryCodec::readBook(inputStream);
        if (book.price >= limit){
            BinaryCodec::writeBook(outputStream, book);
        }
    }
    commitOutputFile(outputFile);
    return removedCount;
}

int BinaryStore::createSelectedFile(){
    if (!QFileInfo::exists(booksFilePath_)){
        throw runtime_error("Основной файл не найден. Сначала создайте файл книг.");
    }

    createBackupIfFileExists(selectedFilePath_);
    ensureParentDirectoryExists(selectedFilePath_);

    QFile inputFile(booksFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifyBooksHeader(inputFile);

    QSaveFile outputFile(selectedFilePath_);
    openOutputFile(outputFile);

    BinaryCodec::writeSelectedHeader(outputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);

    int createdCount = 0;
    while (!inputFile.atEnd()){
        const Book book = BinaryCodec::readBook(inputStream);
        SelectedBook selectedBook;
        selectedBook.inventoryNumber = book.inventoryNumber;
        selectedBook.title = book.title;
        selectedBook.isInStore = book.isInStore;
        BinaryCodec::writeSelectedBook(outputStream, selectedBook);
        ++createdCount;
    }

    commitOutputFile(outputFile);
    return createdCount;
}

QVector<SelectedBook> BinaryStore::readSelectedFile() const{
    QFile inputFile(selectedFilePath_);
    openInputFile(inputFile);

    BinaryCodec::verifySelectedHeader(inputFile);

    QDataStream inputStream(&inputFile);
    BinaryCodec::configureStream(inputStream);

    QVector<SelectedBook> books;

    while (!inputFile.atEnd()){
        books.append(BinaryCodec::readSelectedBook(inputStream));
    }
    return books;
}
}