#pragma once
#include "auth_manager.h"
#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QPushButton;

namespace bookstore{
    class AuthDialog final : public QDialog{
        Q_OBJECT

public:
    explicit AuthDialog(AuthManager& authManager, QWidget* parent = nullptr);
    QString authenticatedLogin() const;

private slots:
    void submit();
    void registerAccount();

private:
    void setRegistrationMode(bool enabled);
    AuthManager& authManager_;
    bool registrationMode_ = false;
    QString authenticatedLogin_;

    QLabel* messageLabel_ = nullptr;
    QLabel* confirmPasswordLabel_ = nullptr;

    QLineEdit* loginEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLineEdit* confirmPasswordEdit_ = nullptr;

    QPushButton* submitButton_ = nullptr;
    QPushButton* registerButton_ = nullptr;
};
} 
