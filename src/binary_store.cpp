#include "binary_store.h"
#include "backup_manager.h"
#include "binary_codec.h"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <limits>
#include <cmath>
#include <stdexcept>
using namespace std;

namespace bookstore{
static void ensureParentDirectoryExists(const QString& filePath){
    const QFileInfo fileInfo(filePath);
    QDir parentDirectory(fileInfo.absolutePath());
    if (!parentDirectory.exists() && !parentDirectory.mkpath(QStringLiteral("."))){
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

// Разделитель «;» удобен для CSV в русскоязычных табличных редакторах.
static const QString CsvHeader = QStringLiteral("Инвентарный номер;Название;Цена;Наличие");
static constexpr qint64 MaxCsvBytes = 20 * 1024 * 1024;

// Читает одну строку CSV, включая кавычки и экранированные двойные кавычки.
static QStringList parseCsvLine(const QString& line){
    QStringList fields;
    QString field;
    bool inQuotes = false;
    bool closedQuote = false;

    for (qsizetype i = 0; i < line.size(); ++i){
        const QChar ch = line.at(i);
        if (inQuotes){
            if (ch == QLatin1Char('"')){
                if (i + 1 < line.size() && line.at(i + 1) == QLatin1Char('"')){
                    field += ch;
                    ++i;
                } else {
                    inQuotes = false;
                    closedQuote = true;
                }
            } else {
                field += ch;
            }
        } else if (ch == QLatin1Char(';')){
            fields.append(field);
            field.clear();
            closedQuote = false;
        } else if (closedQuote){
            throw runtime_error("После закрывающей кавычки ожидается разделитель.");
        } else if (ch == QLatin1Char('"')){
            if (!field.isEmpty()){
                throw runtime_error("Кавычки допускаются только в начале поля.");
            }
            inQuotes = true;
        } else {
            field += ch;
        }
    }
    if (inQuotes){
        throw runtime_error("Не закрыта кавычка в строке CSV.");
    }
    fields.append(field);
    return fields;
}

static QString quoteCsv(QString value){
    value.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return QStringLiteral("\"") + value + QStringLiteral("\"");
}

static void writeCsvLine(QSaveFile& file, const QString& line){
    const QByteArray bytes = (line + QStringLiteral("\n")).toUtf8();
    if (file.write(bytes) != bytes.size()){
        throw runtime_error("Не удалось записать данные CSV.");
    }
}

BinaryStore::BinaryStore(const QString& booksFilePath, const QString& selectedFilePath) : booksFilePath_(booksFilePath), selectedFilePath_(selectedFilePath){
    if (booksFilePath_.trimmed().isEmpty() || selectedFilePath_.trimmed().isEmpty()){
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

bool BinaryStore::findByInventoryNumber(int inventoryNumber, Book* result) const{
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

QVector<int> BinaryStore::inventoryNumbersWithPriceAtLeast(double minimumPrice) const{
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
int BinaryStore::importCsv(const QString& filePath){
    QFile input(filePath);
    if (!input.open(QIODevice::ReadOnly)){
        throw runtime_error("Не удалось открыть CSV-файл для импорта.");
    }
    QByteArray bytes = input.read(MaxCsvBytes + 1);
    if (input.error() != QFileDevice::NoError){
        throw runtime_error("Не удалось полностью прочитать CSV-файл.");
    }
    if (bytes.size() > MaxCsvBytes || !input.atEnd()){
        throw runtime_error("Размер CSV-файла превышает допустимые 20 МБ.");
    }
    input.close();
    // Поддерживается UTF-8 с BOM и без BOM; повреждённый текст отклоняется.
    if (bytes.startsWith("\xEF\xBB\xBF")){
        bytes.remove(0, 3);
    }
    const QString text = QString::fromUtf8(bytes);
    if (text.toUtf8() != bytes){
        throw runtime_error("CSV-файл должен быть сохранён в кодировке UTF-8.");
    }
    const QStringList lines = text.split(QLatin1Char('\n'));
    QString header = lines.value(0);
    if (header.endsWith(QLatin1Char('\r'))){
        header.chop(1);
    }
    if (parseCsvLine(header) != CsvHeader.split(QLatin1Char(';'))){
        throw runtime_error("Неверный заголовок CSV. Используйте: Инвентарный номер;Название;Цена;Наличие.");
    }

    QSet<int> usedNumbers;
    const bool hasExistingFile = exists();
    if (hasExistingFile){
        visitBooks([&usedNumbers](const Book& book){
            usedNumbers.insert(book.inventoryNumber);
        });
    }

    // Сначала проверяем ВСЕ строки. При ошибке исходный файл не изменяется.
    QVector<Book> imported;
    for (qsizetype i = 1; i < lines.size(); ++i){
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))){
            line.chop(1);
        }
        if (line.trimmed().isEmpty()){
            continue;
        }
        try {
            const QStringList fields = parseCsvLine(line);
            if (fields.size() != 4){
                throw runtime_error("Ожидаются четыре поля, разделённые точкой с запятой.");
            }
            bool numberOk = false;
            bool priceOk = false;
            Book book;
            book.inventoryNumber = fields.at(0).trimmed().toInt(&numberOk);
            book.title = fields.at(1);
            QString priceText = fields.at(2).trimmed();
            priceText.replace(QLatin1Char(','), QLatin1Char('.'));
            book.price = priceText.toDouble(&priceOk);
            if (!numberOk || !priceOk){
                throw runtime_error("Некорректный инвентарный номер или цена.");
            }
            const QString availability = fields.at(3).trimmed().toLower();
            if (availability == QStringLiteral("есть в магазине") || availability == QStringLiteral("1")){
                book.isInStore = true;
            } else if (availability == QStringLiteral("на складе") || availability == QStringLiteral("0")){
                book.isInStore = false;
            } else {
                throw runtime_error("Наличие должно быть «есть в магазине» или «на складе».");
            }
            book.validate();
            if (usedNumbers.contains(book.inventoryNumber)){
                throw runtime_error("Книга с таким инвентарным номером уже существует.");
            }
            usedNumbers.insert(book.inventoryNumber);
            imported.append(book);
        } catch (const std::exception& error){
            const QString message = QStringLiteral("Строка %1: %2").arg(i + 1).arg(QString::fromUtf8(error.what()));
            throw runtime_error(message.toUtf8().constData());
        }
    }
    if (imported.isEmpty()){
        return 0;
    }

    // Резервная копия и одна атомарная запись всего пакета книг.
    createBackupIfFileExists(booksFilePath_);
    ensureParentDirectoryExists(booksFilePath_);
    QSaveFile outputFile(booksFilePath_);
    openOutputFile(outputFile);
    BinaryCodec::writeBooksHeader(outputFile);
    QDataStream outputStream(&outputFile);
    BinaryCodec::configureStream(outputStream);
    if (hasExistingFile){
        visitBooks([&outputStream](const Book& book){
            BinaryCodec::writeBook(outputStream, book);
        });
    }
    for (const Book& book : imported){
        BinaryCodec::writeBook(outputStream, book);
    }
    commitOutputFile(outputFile);
    return static_cast<int>(imported.size());
}

int BinaryStore::exportCsv(const QString& filePath) const{
    const QFileInfo target(filePath);
    if (target.suffix().compare(QStringLiteral("csv"), Qt::CaseInsensitive) != 0 || target.isSymLink()){
        throw runtime_error("Выберите обычный файл с расширением .csv.");
    }
    if (target.absoluteFilePath() == QFileInfo(booksFilePath_).absoluteFilePath() ||
        target.absoluteFilePath() == QFileInfo(selectedFilePath_).absoluteFilePath()){
        throw runtime_error("Нельзя экспортировать поверх файлов базы.");
    }
    // QSaveFile оставляет старый CSV нетронутым, если запись не удалась.
    QSaveFile outputFile(filePath);
    openOutputFile(outputFile);
    const QByteArray bom("\xEF\xBB\xBF", 3);
    if (outputFile.write(bom) != bom.size()){
        throw runtime_error("Не удалось записать заголовок CSV.");
    }
    writeCsvLine(outputFile, CsvHeader);
    int count = 0;
    visitBooks([&outputFile, &count](const Book& book){
        const QString line = QString::number(book.inventoryNumber) + QLatin1Char(';') +
            quoteCsv(book.title) + QLatin1Char(';') +
            QString::number(book.price, 'g', numeric_limits<double>::max_digits10) + QLatin1Char(';') +
            book.availabilityText();
        writeCsvLine(outputFile, line);
        ++count;
    });
    commitOutputFile(outputFile);
    return count;
}

bool BinaryStore::changeTitle(int inventoryNumber, const QString& newTitle){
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

bool BinaryStore::changePrice(int inventoryNumber, double newPrice){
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