#include "book.h"
#include <QChar>
#include <cmath>
#include <stdexcept>
using namespace std;
namespace bookstore{
static void validateInventoryNumber(int inventoryNumber){
    if (inventoryNumber < 1 || inventoryNumber > 1000000000){
        throw runtime_error("Инвентарный номер должен быть от 1 до 1000000000.");
    }
}

static void validateTitle(const QString& title){
    if (title.trimmed().isEmpty()){
        throw runtime_error("Наименование книги не должно быть пустым.");
    }

    if (title.toUtf8().size() > 256){
        throw runtime_error("Наименование книги не должно превышать 256 байт UTF-8.");
    }

    for (const QChar character : title){
        if (character.category() == QChar::Other_Control)
        {
            throw runtime_error("Наименование не должно содержать управляющие символы.");
        }
    }
}

void Book::validate() const{
    validateInventoryNumber(inventoryNumber);
    validateTitle(title);

    if (!isfinite(price) || price < 0.0){
        throw runtime_error("Цена должна быть конечным неотрицательным числом.");
    }
}

QString Book::availabilityText() const{
    if (isInStore){
        return QStringLiteral("есть в магазине");
    }
    return QStringLiteral("на складе");
}

void SelectedBook::validate() const{
    validateInventoryNumber(inventoryNumber);
    validateTitle(title);
}

QString SelectedBook::availabilityText() const{
    if (isInStore){
        return QStringLiteral("есть в магазине");
    }
    return QStringLiteral("на складе");
}
}