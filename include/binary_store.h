#pragma once
#include "book.h"
#include <QVector>
#include <QString>
#include <functional>
namespace bookstore{

class BinaryStore final{
public:
    BinaryStore(const QString& booksFilePath, const QString& selectedFilePath);
    const QString& booksFilePath() const;
    const QString& selectedFilePath() const;

    bool exists() const;
    void createEmpty();

    // Используется для отображения записей в таблице интерфейса.
    QVector<Book> readAll() const;

    // Если книга найдена, записывает её данные в result и возвращает true.
    bool findByInventoryNumber(int inventoryNumber, Book* result = nullptr) const;

    QVector<int> inventoryNumbersWithPriceAtLeast(double minimumPrice = 1000.0) const;

    void add(const Book& book);

    // Импорт добавляет проверенные записи, не перезаписывая существующие.
    int importCsv(const QString& filePath);
    int exportCsv(const QString& filePath) const;

    // Возвращает false, если книга с таким номером не найдена.
    bool changeTitle(int inventoryNumber, const QString& newTitle);

// Удаляет книгу с указанным инвентарным номером.
// Возвращает false, если книга не найдена.
    bool removeBookByInventoryNumber(int inventoryNumber);

    // Возвращает false, если книга с таким номером не найдена.
    bool changePrice(int inventoryNumber, double newPrice);

    // Удаляет книги дешевле limit и возвращает число удалённых записей.
    int removeBooksCheaperThan(double limit = 50.0);

    // Формирует файл с инвентарными номерами, названиями и наличием.
    int createSelectedFile();

    QVector<SelectedBook> readSelectedFile() const;

private:
    void visitBooks(
        const std::function<void(const Book&)>& visitor) const;
    QString booksFilePath_;
    QString selectedFilePath_;
};
} 