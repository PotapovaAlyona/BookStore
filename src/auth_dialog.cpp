#include "auth_dialog.h"
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <exception>
namespace bookstore{
AuthDialog::AuthDialog(AuthManager& authManager, QWidget* parent) : QDialog(parent), authManager_(authManager){
    setWindowTitle(QStringLiteral("BookStore — вход"));
    setMinimumWidth(380);

    auto* mainLayout = new QVBoxLayout(this);
    auto* formLayout = new QFormLayout();

    messageLabel_ = new QLabel(this);
    messageLabel_->setWordWrap(true);
    messageLabel_->setText(QStringLiteral("Введите логин и пароль или зарегистрируйте новый аккаунт."));

    loginEdit_ = new QLineEdit(this);
    loginEdit_->setPlaceholderText(QStringLiteral("Логин"));
    loginEdit_->setMaxLength(128);

    passwordEdit_ = new QLineEdit(this);
    passwordEdit_->setPlaceholderText(QStringLiteral("Пароль"));
    passwordEdit_->setEchoMode(QLineEdit::Password);

    confirmPasswordLabel_ = new QLabel(QStringLiteral("Повторите пароль:"), this);

    confirmPasswordEdit_ = new QLineEdit(this);
    confirmPasswordEdit_->setPlaceholderText(QStringLiteral("Повторите пароль"));
    confirmPasswordEdit_->setEchoMode(QLineEdit::Password);

    formLayout->addRow(QStringLiteral("Логин:"), loginEdit_);
    formLayout->addRow(QStringLiteral("Пароль:"), passwordEdit_);
    formLayout->addRow(confirmPasswordLabel_, confirmPasswordEdit_);

    confirmPasswordLabel_->setVisible(false);
    confirmPasswordEdit_->setVisible(false);

    submitButton_ = new QPushButton(QStringLiteral("Войти"), this);
    submitButton_->setDefault(true);

    registerButton_ = new QPushButton(QStringLiteral("Зарегистрироваться"), this);

    mainLayout->addWidget(messageLabel_);
    mainLayout->addLayout(formLayout);
    mainLayout->addWidget(submitButton_);
    mainLayout->addWidget(registerButton_);

    connect(submitButton_, &QPushButton::clicked, this, &AuthDialog::submit);

    connect(registerButton_, &QPushButton::clicked, this, &AuthDialog::registerAccount);

    connect(passwordEdit_, &QLineEdit::returnPressed, this, &AuthDialog::submit);
    loginEdit_->setFocus();
}

QString AuthDialog::authenticatedLogin() const {
    return authenticatedLogin_;
}

void AuthDialog::setRegistrationMode(bool enabled){
    registrationMode_ = enabled;

    confirmPasswordLabel_->setVisible(enabled);
    confirmPasswordEdit_->setVisible(enabled);

    if (enabled){
        messageLabel_->setText(QStringLiteral("Введите логин и пароль для нового аккаунта. Пароль должен содержать не менее 8 символов."));
        registerButton_->setText(QStringLiteral("Создать аккаунт"));
        confirmPasswordEdit_->setFocus();
    }
    else{
        messageLabel_->setText(QStringLiteral("Введите логин и пароль или зарегистрируйте новый аккаунт."));
        registerButton_->setText(QStringLiteral("Зарегистрироваться"));
    }
}

void AuthDialog::submit(){
    const QString login = loginEdit_->text();
    const QString password = passwordEdit_->text();

    try{
        if (!authManager_.verifyCredentials(login, password)){
            QMessageBox::warning(this, QStringLiteral("Ошибка входа"), QStringLiteral("Неверный логин или пароль."));
            passwordEdit_->clear();
            passwordEdit_->setFocus();
            return;
        }

        authenticatedLogin_ = login;
        accept();}
    catch (const std::exception& error)
    {
        QMessageBox::warning(this, QStringLiteral("Не удалось войти"), QString::fromUtf8(error.what()));
        passwordEdit_->clear();
        passwordEdit_->setFocus();
    }
}

void AuthDialog::registerAccount(){
    if (!registrationMode_)
    {
        setRegistrationMode(true);
        return;
    }

    const QString login = loginEdit_->text();
    const QString password = passwordEdit_->text();

    if (password != confirmPasswordEdit_->text()){
        QMessageBox::warning(this, QStringLiteral("Проверка пароля"), QStringLiteral("Пароли не совпадают."));
        confirmPasswordEdit_->clear();
        confirmPasswordEdit_->setFocus();
        return;
    }
    try{authManager_.createAccount(login, password);
        QMessageBox::information(this, QStringLiteral("Аккаунт создан"), QStringLiteral("Аккаунт зарегистрирован. Теперь войдите, используя новый логин и пароль."));
        passwordEdit_->clear();
        confirmPasswordEdit_->clear();
        setRegistrationMode(false);
        passwordEdit_->setFocus();
    }
    catch (const std::exception& error){QMessageBox::warning(this, QStringLiteral("Не удалось зарегистрироваться"), QString::fromUtf8(error.what()));
        passwordEdit_->clear();
        confirmPasswordEdit_->clear();
        passwordEdit_->setFocus();
    }
}
} 