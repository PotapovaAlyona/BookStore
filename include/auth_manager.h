#pragma once
#include <QString>

namespace bookstore{

class AuthManager final{
public:
    explicit AuthManager(const QString& accountFilePath);

    bool isConfigured() const;

    void createAccount(const QString& login, const QString& password);

    bool verifyCredentials(const QString& login, const QString& password) const;

    bool deleteAccount(const QString& login, const QString& password);

private:
    QString accountFilePath_;
};

} 