#pragma once
#include "auth_manager.h"
#include "binary_store.h"
#include <QMainWindow>
#include <QString>

class QComboBox;
class QLineEdit;
class QTableWidget;
namespace bookstore{
class MainWindow final : public QMainWindow{
    Q_OBJECT

public:
    explicit MainWindow(const QString& dataDirectory, AuthManager& authManager, const QString& currentLogin, QWidget* parent = nullptr);

signals:
    void logoutRequested();

private slots:
    void createBooksFile();
    void importBooks();
    void exportBooks();
    void showExpensiveBookNumbers();
    void createSelectedFile();
    void showSelectedFile();
    void addBook();
    void removeCheapBooks();
    void changeBookPrice();
    void searchBook();
    void changeSelectedBookTitle();
    void removeSelectedBook();
    void deleteCurrentAccount();

private:
    void createInterface();
    void refreshBooksTable();
    void refreshSelectedTable();
    void applyFilters();

    AuthManager& authManager_;
    QString currentLogin_;
    BinaryStore store_;

    QTableWidget* booksTable_ = nullptr;
    QTableWidget* selectedTable_ = nullptr;
    QLineEdit* titleFilterEdit_ = nullptr;
    QComboBox* availabilityFilterBox_ = nullptr;
};

} 
