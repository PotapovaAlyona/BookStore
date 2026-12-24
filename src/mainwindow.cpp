#include "mainwindow.h"
#include <QAction>
#include <QAbstractItemView>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QToolBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <cmath>
#include <exception>
#include <stdexcept>

namespace bookstore {
namespace {

QString accountDataDirectory(const QString& dataDirectory, const QString& login){
    // Хеш позволяет не использовать введённый логин напрямую как имя папки.
    const QByteArray accountId = QCryptographicHash::hash(login.toUtf8(), QCryptographicHash::Sha256).toHex();

    const QString path = QDir(dataDirectory).filePath(
        QStringLiteral("accounts/%1").arg(QString::fromLatin1(accountId)));

    if (!QDir().mkpath(path)) {
        throw std::runtime_error("Не удалось создать папку данных аккаунта.");
    }

    return path;
}

bool readInventoryNumber(QWidget* parent, int* inventoryNumber){
    QString previous = *inventoryNumber > 0 ? QString::number(*inventoryNumber) : QString();
    while (true) {
        bool ok = false;
        const QString text = QInputDialog::getText(parent, QStringLiteral("Инвентарный номер"), QStringLiteral("Введите инвентарный номер:"), QLineEdit::Normal, previous, &ok);
        if (!ok) {
            return false;
        }
        previous = text;
        bool converted = false;
        const int value = text.trimmed().toInt(&converted);
        if (!converted || value < 1 || value > 1000000000) {
            QMessageBox::warning(parent, QStringLiteral("Некорректный номер"), QStringLiteral("Введите целое число от 1 до 1 000 000 000."));
            continue;
        }
        *inventoryNumber = value;
        return true;
    }
}

bool readTitle(QWidget* parent, QString* title, const QString& prompt, const QString& dialogTitle){
    QString previous = *title;
    while (true) {
        bool ok = false;
        const QString text = QInputDialog::getText(parent, dialogTitle, prompt, QLineEdit::Normal, previous, &ok);
        if (!ok) {
            return false;
        }
        previous = text;
        // Используем существующую проверку названия из модели Book.
        try {
            Book check;
            check.inventoryNumber = 1;
            check.title = text;
            check.validate();
        } catch (const std::exception& error) {
            QMessageBox::warning(parent, QStringLiteral("Некорректное название"), QString::fromUtf8(error.what()));
            continue;
        }
        *title = text;
        return true;
    }
}

bool readPrice(QWidget* parent, const QString& prompt, double* price){
    QString previous;
    while (true) {
        bool ok = false;
        const QString text = QInputDialog::getText(parent, QStringLiteral("Цена"), prompt, QLineEdit::Normal, previous, &ok);
        if (!ok) {
            return false;
        }
        previous = text;
        QString normalized = text.trimmed();
        normalized.replace(QLatin1Char(','), QLatin1Char('.'));
        bool converted = false;
        const double value = normalized.toDouble(&converted);
        if (!converted || !std::isfinite(value) || value < 0.0) {
            QMessageBox::warning(parent, QStringLiteral("Некорректная цена"), QStringLiteral("Введите конечное число, не меньшее нуля."));
            continue;
        }
        *price = value;
        return true;
    }
}

void showFileActionError(QWidget* parent, const std::exception& error){
    QMessageBox::warning(parent,QStringLiteral("Ошибка работы с файлом"), QString::fromUtf8(error.what()));
}

void showBookActionError(QWidget* parent, const std::exception& error){
    QMessageBox::warning(parent, QStringLiteral("Ошибка работы с книгой"), QString::fromUtf8(error.what()));
}

bool getSelectedInventoryNumber(QWidget* parent, QTableWidget* table, int* inventoryNumber, QString* title = nullptr)
{
    if (table == nullptr || table->currentRow() < 0) {
        QMessageBox::information(parent, QStringLiteral("Книга не выбрана"), QStringLiteral("Сначала выберите строку книги в таблице."));
        return false;
    }

    const int row = table->currentRow();
    const QTableWidgetItem* numberItem = table->item(row, 0);
    if (numberItem == nullptr) {QMessageBox::warning(parent, QStringLiteral("Ошибка таблицы"), QStringLiteral("Не удалось прочитать инвентарный номер выбранной книги."));
        return false;
    }

    bool converted = false;
    const int value = numberItem->text().toInt(&converted);

    if (!converted) {
        QMessageBox::warning(parent, QStringLiteral("Ошибка таблицы"), QStringLiteral("Инвентарный номер выбранной книги имеет неверный формат."));
        return false;
    }

    *inventoryNumber = value;

    if (title != nullptr) {
        const QTableWidgetItem* titleItem = table->item(row, 1);
        *title = titleItem != nullptr ? titleItem->text() : QString();
    }
    return true;
}
} // namespace

MainWindow::MainWindow(const QString& dataDirectory, AuthManager& authManager, const QString& currentLogin, QWidget* parent) : QMainWindow(parent), authManager_(authManager), currentLogin_(currentLogin),  store_(
          QDir(accountDataDirectory(dataDirectory, currentLogin)).filePath(QStringLiteral("books.dat")), QDir(accountDataDirectory(dataDirectory, currentLogin)).filePath(QStringLiteral("selected_books.dat")))
{
    setWindowTitle(QStringLiteral("Книжный магазин технической литературы"));
    resize(1100, 750);
    // Создаём пустой файл только для аккаунта, у которого его ещё нет.
    // Существующие записи этим не перезаписываются.
    if (!store_.exists()) {
        store_.createEmpty();
    }

    createInterface();
    refreshBooksTable();
    refreshSelectedTable();
}

void MainWindow::createInterface(){
    auto* centralWidget = new QWidget(this);
    auto* mainLayout = new QVBoxLayout(centralWidget);

    titleFilterEdit_ = new QLineEdit(centralWidget);
    titleFilterEdit_->setPlaceholderText(QStringLiteral("Фильтр по названию книги"));

    availabilityFilterBox_ = new QComboBox(centralWidget);
    availabilityFilterBox_->addItems({
        QStringLiteral("Любое наличие"),
        QStringLiteral("есть в магазине"),
        QStringLiteral("на складе")
    });

    auto* filterLayout = new QHBoxLayout();
    filterLayout->addWidget(titleFilterEdit_);
    filterLayout->addWidget(availabilityFilterBox_);

    auto* tabs = new QTabWidget(centralWidget);
    tabs->setObjectName(QStringLiteral("bookTables"));

    booksTable_ = new QTableWidget(tabs);
    booksTable_->setColumnCount(4);
    booksTable_->setHorizontalHeaderLabels({
        QStringLiteral("Инвентарный №"),
        QStringLiteral("Название книги"),
        QStringLiteral("Цена, руб."),
        QStringLiteral("Факт наличия")
    });
    booksTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    booksTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    booksTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    booksTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    booksTable_->horizontalHeader()->setStretchLastSection(true);

    selectedTable_ = new QTableWidget(tabs);
    selectedTable_->setColumnCount(3);
    selectedTable_->setHorizontalHeaderLabels({
        QStringLiteral("Инвентарный №"),
        QStringLiteral("Название книги"),
        QStringLiteral("Факт наличия")
    });
    selectedTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    selectedTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    selectedTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    selectedTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    selectedTable_->horizontalHeader()->setStretchLastSection(true);

    tabs->addTab(booksTable_, QStringLiteral("Книжный магазин"));
    tabs->addTab(selectedTable_, QStringLiteral("Второй файл"));

    mainLayout->addLayout(filterLayout);
    mainLayout->addWidget(tabs);
    setCentralWidget(centralWidget);

    auto* fileMenu = menuBar()->addMenu(QStringLiteral("Файл"));
    auto* operationsMenu = menuBar()->addMenu(QStringLiteral("Операции"));
    auto* createFileAction = new QAction(QStringLiteral("Создать пустой файл"), this);
    auto* importAction = new QAction(QStringLiteral("Импорт из CSV..."), this);
    auto* exportAction = new QAction(QStringLiteral("Экспорт в CSV..."), this);
    auto* logoutAction = new QAction(QStringLiteral("Выйти из аккаунта"), this);
    auto* deleteAccountAction = new QAction(QStringLiteral("Удалить текущий аккаунт"), this);
    auto* addBookAction = new QAction(QStringLiteral("Добавить запись"), this);
    auto* searchBookAction = new QAction(QStringLiteral("Найти книгу по инв. №"), this);
    auto* expensiveBooksAction = new QAction(QStringLiteral("Показать книги от 1000 руб."), this);
    auto* createSelectedFileAction = new QAction(QStringLiteral("Сформировать второй файл"), this);
    auto* showSelectedFileAction = new QAction(QStringLiteral("Просмотреть второй файл"), this);
    auto* removeCheapBooksAction = new QAction(QStringLiteral("Удалить книги дешевле 50 руб."), this);
    auto* changePriceAction = new QAction(QStringLiteral("Изменить цену по инв. №"), this);
    auto* changeTitleAction = new QAction(QStringLiteral("Изменить название выбранной книги"), this);
    auto* removeSelectedBookAction = new QAction(QStringLiteral("Удалить выбранную книгу"), this);

    fileMenu->addAction(createFileAction);
    fileMenu->addSeparator();
    fileMenu->addAction(importAction);
    fileMenu->addAction(exportAction);
    fileMenu->addSeparator();
    fileMenu->addAction(logoutAction);
    fileMenu->addAction(deleteAccountAction);

    operationsMenu->addAction(addBookAction);
    operationsMenu->addAction(searchBookAction);
    operationsMenu->addAction(expensiveBooksAction);
    operationsMenu->addSeparator();
    operationsMenu->addAction(createSelectedFileAction);
    operationsMenu->addAction(showSelectedFileAction);
    operationsMenu->addSeparator();
    operationsMenu->addAction(removeCheapBooksAction);
    operationsMenu->addAction(changePriceAction);
    operationsMenu->addAction(changeTitleAction);
    operationsMenu->addAction(removeSelectedBookAction);

    auto* toolBar = addToolBar(QStringLiteral("Операции"));
    toolBar->setMovable(false);
    toolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    toolBar->addAction(createFileAction);
    toolBar->addAction(addBookAction);
    toolBar->addAction(searchBookAction);
    toolBar->addAction(expensiveBooksAction);
    toolBar->addAction(createSelectedFileAction);
    toolBar->addAction(showSelectedFileAction);
    toolBar->addAction(removeCheapBooksAction);
    toolBar->addAction(changePriceAction);
    toolBar->addAction(changeTitleAction);
    toolBar->addAction(removeSelectedBookAction);
    toolBar->addSeparator();
    toolBar->addAction(logoutAction);
    toolBar->addAction(deleteAccountAction);

    connect(createFileAction, &QAction::triggered, this, &MainWindow::createBooksFile);
    connect(importAction, &QAction::triggered, this, &MainWindow::importBooks);
    connect(exportAction, &QAction::triggered, this, &MainWindow::exportBooks);
    connect(addBookAction, &QAction::triggered, this, &MainWindow::addBook);
    connect(searchBookAction, &QAction::triggered, this, &MainWindow::searchBook);
    connect(expensiveBooksAction, &QAction::triggered, this, &MainWindow::showExpensiveBookNumbers);
    connect(createSelectedFileAction, &QAction::triggered, this, &MainWindow::createSelectedFile);
    connect(showSelectedFileAction, &QAction::triggered, this, &MainWindow::showSelectedFile);
    connect(removeCheapBooksAction, &QAction::triggered, this, &MainWindow::removeCheapBooks);
    connect(changePriceAction, &QAction::triggered, this, &MainWindow::changeBookPrice);
    connect(changeTitleAction, &QAction::triggered, this, &MainWindow::changeSelectedBookTitle);
    connect(removeSelectedBookAction, &QAction::triggered, this, &MainWindow::removeSelectedBook);
    connect(logoutAction, &QAction::triggered, this, [this]() {
        emit logoutRequested();
    });

    connect(deleteAccountAction, &QAction::triggered,this, &MainWindow::deleteCurrentAccount);
    connect(titleFilterEdit_, &QLineEdit::textChanged, this, &MainWindow::applyFilters);
    connect(availabilityFilterBox_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
         applyFilters();
        });
}

void MainWindow::refreshBooksTable(){
    booksTable_->setSortingEnabled(false);
    booksTable_->setRowCount(0);

    if (!store_.exists()) {
        booksTable_->setSortingEnabled(true);
        statusBar()->showMessage(
            QStringLiteral("Файл книг не найден. Создайте его через меню «Файл»."));
        return;
    }

    try {
        const QVector<Book> books = store_.readAll();
        for (const Book& book : books) {
            const int row = booksTable_->rowCount();
            booksTable_->insertRow(row);
            booksTable_->setItem(row, 0, new QTableWidgetItem(QString::number(book.inventoryNumber)));
            booksTable_->setItem(row, 1, new QTableWidgetItem(book.title));
            booksTable_->setItem(row, 2, new QTableWidgetItem(QString::number(book.price, 'f', 2)));
            booksTable_->setItem(row, 3, new QTableWidgetItem(book.availabilityText()));
        }

        booksTable_->resizeColumnsToContents();
        booksTable_->setSortingEnabled(true);
        applyFilters();

        statusBar()->showMessage(QStringLiteral("Записей загружено: %1").arg(books.size()));
    } catch (const std::exception& error) {
        booksTable_->setSortingEnabled(true);
        QMessageBox::warning(this, QStringLiteral("Ошибка чтения"), QString::fromUtf8(error.what()));
    }
}

void MainWindow::refreshSelectedTable(){
    selectedTable_->setSortingEnabled(false);
    selectedTable_->setRowCount(0);
    if (!QFileInfo::exists(store_.selectedFilePath())) {
        selectedTable_->setSortingEnabled(true);
        return;
    }

    try {
        const QVector<SelectedBook> books = store_.readSelectedFile();
        for (const SelectedBook& book : books) {
            const int row = selectedTable_->rowCount();
            selectedTable_->insertRow(row);
            selectedTable_->setItem(row, 0, new QTableWidgetItem(QString::number(book.inventoryNumber)));
            selectedTable_->setItem(row, 1, new QTableWidgetItem(book.title));
            selectedTable_->setItem(row, 2, new QTableWidgetItem(book.availabilityText()));
        }

        selectedTable_->resizeColumnsToContents();
        selectedTable_->setSortingEnabled(true);
    } catch (const std::exception& error) {
        selectedTable_->setSortingEnabled(true);
        QMessageBox::warning(this, QStringLiteral("Ошибка чтения"), QString::fromUtf8(error.what()));
    }
}

void MainWindow::applyFilters(){
    const QString titleFilter = titleFilterEdit_->text().trimmed();
    const int availabilityIndex = availabilityFilterBox_->currentIndex();
    for (int row = 0; row < booksTable_->rowCount(); ++row) {
        const QTableWidgetItem* titleItem = booksTable_->item(row, 1);
        const QTableWidgetItem* availabilityItem = booksTable_->item(row, 3);
        const QString title = titleItem != nullptr ? titleItem->text() : QString();
        const QString availability = availabilityItem != nullptr ? availabilityItem->text() : QString();
        const bool titleMatches = title.contains(titleFilter, Qt::CaseInsensitive);

        bool availabilityMatches = true;
        if (availabilityIndex == 1) {
            availabilityMatches = availability == QStringLiteral("есть в магазине");
        } else if (availabilityIndex == 2) {
            availabilityMatches = availability == QStringLiteral("на складе");
        }

        booksTable_->setRowHidden(row, !titleMatches || !availabilityMatches);
    }
}

void MainWindow::createBooksFile(){
    if (store_.exists()) {QMessageBox::information( this, QStringLiteral("Файл уже существует"), QStringLiteral("Файл книг этого аккаунта уже создан. " "Повторное создание отменено, чтобы не потерять данные."));
        return;
    }

    try {
        store_.createEmpty();
        refreshBooksTable();
        QMessageBox::information(this, QStringLiteral("Файл создан"), QStringLiteral("Пустой файл книг создан для текущего аккаунта."));
    } catch (const std::exception& error) {
        showFileActionError(this, error);
    }
}

void MainWindow::importBooks(){
    const QString filePath = QFileDialog::getOpenFileName(this, QStringLiteral("Импорт книг"), QString(), QStringLiteral("CSV-файлы (*.csv)"));
    if (filePath.isEmpty()) {
        return;
    }
    try {
        const int count = store_.importCsv(filePath);
        refreshBooksTable();
        QMessageBox::information(this, QStringLiteral("Импорт завершён"), QStringLiteral("Добавлено записей: %1.").arg(count));
    } catch (const std::exception& error) {
        showFileActionError(this, error);
    }
}

void MainWindow::exportBooks(){
    QString filePath = QFileDialog::getSaveFileName(this, QStringLiteral("Экспорт книг"), QStringLiteral("books.csv"), QStringLiteral("CSV-файлы (*.csv)"));
    if (filePath.isEmpty()) {
        return;
    }
    if (!filePath.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) {
        filePath += QStringLiteral(".csv");
        if (QFileInfo::exists(filePath)) {
            const auto answer = QMessageBox::question(this, QStringLiteral("Подтверждение замены"), QStringLiteral("Файл уже существует. Заменить его?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes) {
                return;
            }
        }
    }
    try {
        const int count = store_.exportCsv(filePath);
        QMessageBox::information(this, QStringLiteral("Экспорт завершён"), QStringLiteral("Сохранено записей: %1.").arg(count));
    } catch (const std::exception& error) {
        showFileActionError(this, error);
    }
}

void MainWindow::showExpensiveBookNumbers(){
    try {
        const QVector<int> numbers = store_.inventoryNumbersWithPriceAtLeast(1000.0);
        if (numbers.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("Результат"), QStringLiteral("Книг стоимостью от 1000 рублей не найдено."));
            return;
        }

        QStringList numberTexts;
        for (const int number : numbers) {
            numberTexts.append(QString::number(number));
        }

        QMessageBox::information(this, QStringLiteral("Книги от 1000 рублей"), QStringLiteral("Инвентарные номера: %1").arg(numberTexts.join(QStringLiteral(", "))));
    } catch (const std::exception& error) {
        showFileActionError(this, error);
    }
}

void MainWindow::createSelectedFile(){
    try {
        store_.createSelectedFile();
        refreshSelectedTable();
        const int count = store_.readSelectedFile().size();
        QMessageBox::information(this, QStringLiteral("Второй файл сформирован"), QStringLiteral("Количество записей: %1").arg(count));
    } catch (const std::exception& error) {
        showFileActionError(this, error);
    }
}

void MainWindow::showSelectedFile(){
    refreshSelectedTable();
    auto* tabs = qobject_cast<QTabWidget*>(selectedTable_->parentWidget());
    if (tabs != nullptr) {
        tabs->setCurrentWidget(selectedTable_);
    }
}

void MainWindow::addBook(){
    int inventoryNumber = 0;
    // Повторяем ввод только номера, если он уже занят.
    try {
        while (true) {
            if (!readInventoryNumber(this, &inventoryNumber)) {
                return;
            }
            if (!store_.findByInventoryNumber(inventoryNumber)) {
                break;
            }
            QMessageBox::warning(this, QStringLiteral("Номер уже существует"), QStringLiteral("Введите другой инвентарный номер."));
        }
    } catch (const std::exception& error) {
        showBookActionError(this, error);
        return;
    }

    QString title;
    if (!readTitle(this, &title, QStringLiteral("Введите название книги:"), QStringLiteral("Название книги"))) {
        return;
    }

    double price = 0.0;
    if (!readPrice(this, QStringLiteral("Введите цену книги:"), &price)) {
        return;
    }

    bool availabilityOk = false;
    const QString availability = QInputDialog::getItem(this, QStringLiteral("Наличие книги"), QStringLiteral("Выберите наличие:"), {
            QStringLiteral("есть в магазине"),
            QStringLiteral("на складе")
        },0,false, &availabilityOk);
    if (!availabilityOk) {
        return;
    }

    Book book;
    book.inventoryNumber = inventoryNumber;
    book.title = title;
    book.price = price;
    book.isInStore = availability == QStringLiteral("есть в магазине");

    try {
        store_.add(book);
        refreshBooksTable();
        QMessageBox::information(this, QStringLiteral("Запись добавлена"), QStringLiteral("Книга добавлена в файл текущего аккаунта."));
    } catch (const std::exception& error) {
        showBookActionError(this, error);
    }
}

void MainWindow::removeCheapBooks(){
    const QMessageBox::StandardButton answer = QMessageBox::question(this, QStringLiteral("Подтверждение удаления"), QStringLiteral("Удалить все книги дешевле 50 рублей?"), QMessageBox::Yes | QMessageBox::No,  QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    try {
        const int removedCount = store_.removeBooksCheaperThan(50.0);
refreshBooksTable();

QMessageBox::information(this, QStringLiteral("Операция выполнена"), QStringLiteral("Удалено записей: %1.").arg(removedCount));
    } catch (const std::exception& error) {
        showBookActionError(this, error);
    }
}

void MainWindow::changeBookPrice(){
    int inventoryNumber = 0;
    if (!readInventoryNumber(this, &inventoryNumber)) {
        return;
    }

    double price = 0.0;
    if (!readPrice(this, QStringLiteral("Введите новую цену:"), &price)) {
        return;
    }

    try {
        if (!store_.changePrice(inventoryNumber, price)) {
            QMessageBox::information(this, QStringLiteral("Книга не найдена"), QStringLiteral("Книги с таким инвентарным номером нет."));
            return;
        }

        refreshBooksTable();
        QMessageBox::information(this, QStringLiteral("Цена изменена"), QStringLiteral("Новая цена сохранена."));
    } catch (const std::exception& error) {
        showBookActionError(this, error);
    }
}

void MainWindow::searchBook(){
    int inventoryNumber = 0;
    if (!readInventoryNumber(this, &inventoryNumber)) {
        return;
    }

    try {
        Book book;
        if (!store_.findByInventoryNumber(inventoryNumber, &book)) {
            QMessageBox::information(this, QStringLiteral("Книга не найдена"), QStringLiteral("Книги с таким инвентарным номером нет."));
            return;
        }

        QMessageBox::information(this, QStringLiteral("Найдена книга"), QStringLiteral("Инвентарный номер: %1\n" "Название: %2\n" "Цена: %3 руб.\n""Наличие: %4")
                .arg(book.inventoryNumber)
                .arg(book.title)
                .arg(QString::number(book.price, 'f', 2))
                .arg(book.availabilityText()));
    } catch (const std::exception& error) {
        showBookActionError(this, error);
    }
}

void MainWindow::changeSelectedBookTitle(){
    int inventoryNumber = 0;
    QString oldTitle;
    if (!getSelectedInventoryNumber(
            this, booksTable_, &inventoryNumber, &oldTitle)) {
        return;
    }
    QString newTitle = oldTitle;
    if (!readTitle(this, &newTitle, QStringLiteral("Введите новое название книги:"), QStringLiteral("Изменить название"))) {
        return;
    }
    try {
        if (!store_.changeTitle(inventoryNumber, newTitle)) {
            QMessageBox::information(this, QStringLiteral("Книга не найдена"), QStringLiteral("Не удалось найти выбранную книгу в файле."));
            refreshBooksTable();
            return;
        }

        refreshBooksTable();
        QMessageBox::information(this, QStringLiteral("Название изменено"), QStringLiteral("Новое название сохранено."));
    } catch (const std::exception& error) {
        showBookActionError(this, error);
    }
}

void MainWindow::removeSelectedBook(){
    int inventoryNumber = 0;
    QString title;
    if (!getSelectedInventoryNumber(this, booksTable_, &inventoryNumber, &title)) {
        return;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(this, QStringLiteral("Подтверждение удаления"), QStringLiteral("Удалить выбранную книгу «%1»?").arg(title), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    try {
        if (!store_.removeBookByInventoryNumber(inventoryNumber)) {
            QMessageBox::information(this, QStringLiteral("Книга не найдена"), QStringLiteral("Не удалось найти выбранную книгу в файле."));
            refreshBooksTable();
            return;
        }

        refreshBooksTable();
        QMessageBox::information(this, QStringLiteral("Книга удалена"), QStringLiteral("Запись удалена из файла текущего аккаунта."));
    } catch (const std::exception& error) {
        showBookActionError(this, error);
    }
}

void MainWindow::deleteCurrentAccount(){
    const QMessageBox::StandardButton confirmation = QMessageBox::question(this, QStringLiteral("Удаление аккаунта"), QStringLiteral("Удалить аккаунт «%1»? Данные книг останутся в папке программы.").arg(currentLogin_),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (confirmation != QMessageBox::Yes) {
        return;
    }
    bool ok = false;
    const QString password = QInputDialog::getText(this, QStringLiteral("Подтверждение пароля"), QStringLiteral("Введите пароль аккаунта:"), QLineEdit::Password, QString(), &ok);
    if (!ok) {
        return;
    }
    try {
        if (!authManager_.deleteAccount(currentLogin_, password)) {
            QMessageBox::warning(this, QStringLiteral("Аккаунт не удалён"), QStringLiteral("Неверный пароль или аккаунт не найден."));
            return;
        }

        QMessageBox::information(this, QStringLiteral("Аккаунт удалён"), QStringLiteral( "Аккаунт удалён. Файлы книг не удалены."));
        emit logoutRequested();
    } catch (const std::exception& error) {
        QMessageBox::warning(this, QStringLiteral("Ошибка удаления аккаунта"), QString::fromUtf8(error.what()));
    }
}

} 