#include "auth_dialog.h"
#include "auth_manager.h"
#include "mainwindow.h"
#include <QApplication>
#include <QDir>
#include <QDialog>
#include <QEventLoop>
#include <QFont>
#include <QMessageBox>
#include <QStandardPaths>
#include <QWidget>
#include <exception>

int main(int argc, char* argv[]){
    QApplication app(argc, argv);
    // После выхода из аккаунта снова показать окно авторизации.
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationName(QStringLiteral("BookStore"));
    app.setOrganizationName(QStringLiteral("НГТУ"));
    app.setFont(QFont(QStringLiteral("DejaVu Sans"), 10));

    try{
        const QString dataDirectory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (dataDirectory.isEmpty() || !QDir().mkpath(dataDirectory)){
            QMessageBox::critical(nullptr, QStringLiteral("Ошибка запуска"), QStringLiteral("Не удалось создать папку для файлов программы."));
            return 1;
        }

        const QString accountFilePath = QDir(dataDirectory).filePath(QStringLiteral("account.dat"));
        bookstore::AuthManager authManager(accountFilePath);
        while (true){
            // Если аккаунта ещё нет, диалог предложит его создать.
            const bool setupMode = !authManager.isConfigured();
            bookstore::AuthDialog authDialog(authManager);
            if (authDialog.exec() != QDialog::Accepted){
                return 0;
            }
            // После регистрации начинаем цикл заново и показываем вход.
            if (setupMode){
                continue;
            }

            const QString currentLogin = authDialog.authenticatedLogin();
            auto* window = new bookstore::MainWindow(dataDirectory, authManager, currentLogin);
            window->setAttribute(Qt::WA_DeleteOnClose);
            QEventLoop sessionLoop;
            QObject::connect(window, &QObject::destroyed, &sessionLoop, &QEventLoop::quit);

            QObject::connect(window, &bookstore::MainWindow::logoutRequested, window, &QWidget::close);

            window->show();
            sessionLoop.exec();
        }
    }
    catch (const std::exception& error){
        QMessageBox::critical(nullptr, QStringLiteral("Ошибка запуска"), QString::fromUtf8(error.what()));
        return 1;
    }
}