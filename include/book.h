#pragma once
#include <QString>
namespace bookstore{
struct Book{
    int inventoryNumber = 0;
    QString title;
    double price = 0.0;
    bool isInStore = true;

    void validate() const;
    QString availabilityText() const;
};

struct SelectedBook
{
    int inventoryNumber = 0;
    QString title;
    bool isInStore = true;

    void validate() const;
    QString availabilityText() const;
};
}