#include "auth_manager.h"
#include <QByteArray>
#include <QCryptographicHash>
#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QVector>
#include <stdexcept>
using namespace std;
namespace bookstore{
namespace{

constexpr int SaltSize = 16;
constexpr int HashSize = 32;
constexpr int HmacBlockSize = 64;

constexpr quint32 PasswordIterations = 150000;
constexpr quint32 MinAllowedIterations = 10000;
constexpr quint32 MaxAllowedIterations = 1000000;
constexpr quint32 MaxAccountCount = 10000;
constexpr quint32 MaxStoredAccountCount = 10000;


struct AccountRecord{
    QByteArray loginBytes;
    QByteArray salt;
    QByteArray passwordHash;
    quint32 iterations = 0;
};

QByteArray readExact(QDataStream& stream, int byteCount){QByteArray result(byteCount, '\0');
    if (stream.readRawData(result.data(), byteCount) != byteCount){
        throw runtime_error("Файл учётных записей повреждён или записан не полностью.");
    }
    return result;
}

void writeExact(QDataStream& stream, const QByteArray& data, const char* errorMessage)
{
    if (stream.writeRawData(data.constData(), data.size()) != data.size()){
        throw runtime_error(errorMessage);
    }
}

QByteArray hmacSha256(const QByteArray& key, const QByteArray& message){
    QByteArray normalizedKey = key;
    if (normalizedKey.size() > HmacBlockSize){
        normalizedKey = QCryptographicHash::hash(normalizedKey, QCryptographicHash::Sha256);
    }

    if (normalizedKey.size() < HmacBlockSize)
    {
        normalizedKey.append(QByteArray(HmacBlockSize - normalizedKey.size(), '\0'));
    }

    QByteArray innerKey(HmacBlockSize, '\0');
    QByteArray outerKey(HmacBlockSize, '\0');

    for (int index = 0; index < HmacBlockSize; ++index){
        const unsigned char keyByte = static_cast<unsigned char>(normalizedKey.at(index));

        innerKey[index] = static_cast<char>(keyByte ^ 0x36);
        outerKey[index] = static_cast<char>(keyByte ^ 0x5c);
    }

    QByteArray innerData = innerKey;
    innerData.append(message);

    const QByteArray innerHash = QCryptographicHash::hash(innerData, QCryptographicHash::Sha256);

    QByteArray outerData = outerKey;
    outerData.append(innerHash);

    return QCryptographicHash::hash(outerData, QCryptographicHash::Sha256);
}

QByteArray createSalt(){
    QByteArray salt(SaltSize, '\0');
    QRandomGenerator* randomGenerator = QRandomGenerator::system();

    for (int index = 0; index < SaltSize; ++index){
        const quint32 randomValue = randomGenerator->generate();
        salt[index] = static_cast<char>(randomValue & 0xff);
    }
    return salt;
}

QByteArray derivePasswordHash(const QString& password, const QByteArray& salt, quint32 iterations){
    const QByteArray passwordBytes = password.toUtf8();
    // Один блок результата PBKDF2-HMAC-SHA256 длиной 32 байта.
    QByteArray firstBlockInput = salt;
    firstBlockInput.append(char(0));
    firstBlockInput.append(char(0));
    firstBlockInput.append(char(0));
    firstBlockInput.append(char(1));

    QByteArray current = hmacSha256(passwordBytes, firstBlockInput);

    QByteArray result = current;

    for (quint32 iteration = 1; iteration < iterations; ++iteration){
        current = hmacSha256(passwordBytes, current);
        for (int index = 0; index < result.size(); ++index) {
            const unsigned char resultByte = static_cast<unsigned char>(result.at(index));
            const unsigned char currentByte = static_cast<unsigned char>(current.at(index));
            result[index] = static_cast<char>(resultByte ^ currentByte);
        }
    }
    return result;
}

bool constantTimeEqual(const QByteArray& first, const QByteArray& second){
    if (first.size() != second.size()){
        return false;
    }
    unsigned char difference = 0;

    for (int index = 0; index < first.size(); ++index){
        difference |= static_cast<unsigned char>(first.at(index) != second.at(index));
    }
    return difference == 0;
}
void validateLogin(const QString& login){
    const QByteArray loginBytes = login.toUtf8();
    if (login.trimmed().isEmpty()){
        throw runtime_error("Введите логин.");
    }
    if (loginBytes.size() > 128){
        throw runtime_error("Логин не должен превышать 128 байт UTF-8.");
    }
    for (const QChar character : login){
        if (character.category() == QChar::Other_Control)
        {
            throw runtime_error("Логин не должен содержать управляющие символы.");
        }
    }
}

void validatePassword(const QString& password){
    const QByteArray passwordBytes = password.toUtf8();

    if (password.size() < 8){
        throw runtime_error("Пароль должен содержать не менее 8 символов.");
    }
    if (passwordBytes.size() > 1024){
        throw runtime_error("Пароль слишком длинный.");
    }
}

void configureStream(QDataStream& stream){
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setVersion(QDataStream::Qt_6_0);
}

void readAccountRecord(QDataStream& stream, AccountRecord& account){
    quint32 loginByteCount = 0;
    stream >> loginByteCount;

    if (stream.status() != QDataStream::Ok || loginByteCount == 0 || loginByteCount > 128){
        throw runtime_error("Файл учётных записей повреждён: неверная длина логина.");
    }

    account.loginBytes = readExact(stream, static_cast<int>(loginByteCount));

    const QString decodedLogin = QString::fromUtf8(account.loginBytes);

    if (decodedLogin.toUtf8() != account.loginBytes){
        throw runtime_error("Файл учётных записей повреждён: неверная кодировка логина.");
    }

    account.salt = readExact(stream, SaltSize);
    account.passwordHash = readExact(stream, HashSize);

    stream >> account.iterations;

    if (stream.status() != QDataStream::Ok || account.iterations < MinAllowedIterations || account.iterations > MaxAllowedIterations) {
        throw runtime_error("Файл учётных записей повреждён: неверные параметры хеширования.");
    }
}

QVector<AccountRecord> readAccounts(const QString& filePath){
    if (!QFileInfo::exists(filePath)){
        return {};
    }

    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly)){
        throw runtime_error("Не удалось открыть файл учётных записей.");
    }

    QDataStream stream(&file);
    configureStream(stream);

    const QByteArray header = readExact(stream, 4);
    QVector<AccountRecord> accounts;

    if (header == QByteArray("AUT1", 4)){
        // Читаем старый формат с одной учётной записью.
        AccountRecord account;
        readAccountRecord(stream, account);
        accounts.push_back(account);
    }
    else if (header == QByteArray("AUT2", 4)){
        quint32 accountCount = 0;
        stream >> accountCount;

        if (stream.status() != QDataStream::Ok|| accountCount > MaxStoredAccountCount)
        {
            throw runtime_error("Файл учётных записей повреждён: неверное число аккаунтов.");
        }

        for (quint32 index = 0; index < accountCount; ++index)
        {
            AccountRecord account;
            readAccountRecord(stream, account);
            accounts.push_back(account);
        }
    }
    else
    {
        throw runtime_error("Файл учётных записей имеет неверный формат.");
    }

    if (!file.atEnd())
    {
        throw runtime_error("Файл учётных записей содержит лишние или повреждённые данные.");
    }

    return accounts;
}

void writeAccounts(const QString& filePath, const QVector<AccountRecord>& accounts)
{
    QSaveFile file(filePath);
    file.setDirectWriteFallback(false);

    if (!file.open(QIODevice::WriteOnly))
    {
        throw runtime_error("Не удалось создать файл учётных записей.");
    }

    QDataStream stream(&file);
    configureStream(stream);

    writeExact(stream, QByteArray("AUT2", 4), "Не удалось записать заголовок файла учётных записей.");

    stream << static_cast<quint32>(accounts.size());

    if (stream.status() != QDataStream::Ok){
        file.cancelWriting();
        throw runtime_error("Не удалось записать число аккаунтов.");
    }

    for (const AccountRecord& account : accounts)
    {
        stream << static_cast<quint32>(account.loginBytes.size());

        if (stream.status() != QDataStream::Ok)
        {
            file.cancelWriting();
            throw runtime_error("Не удалось записать длину логина.");
        }

        writeExact(stream, account.loginBytes, "Не удалось записать логин.");

        writeExact(stream, account.salt, "Не удалось записать соль пароля.");

        writeExact(stream, account.passwordHash, "Не удалось записать хеш пароля.");

        stream << account.iterations;

        if (stream.status() != QDataStream::Ok){
            file.cancelWriting();
            throw runtime_error("Не удалось записать параметры хеширования.");
        }
    }

    if (!file.commit()){
        throw runtime_error("Не удалось сохранить файл учётных записей.");
    }
}
} 

AuthManager::AuthManager(const QString& accountFilePath) : accountFilePath_(accountFilePath){
    if (accountFilePath_.trimmed().isEmpty()){
        throw invalid_argument("Путь к файлу учётной записи не должен быть пустым.");
    }
}

bool AuthManager::isConfigured() const{
    return QFileInfo::exists(accountFilePath_);
}

void AuthManager::createAccount(const QString& login, const QString& password)
{
    validateLogin(login);
    validatePassword(password);

    QVector<AccountRecord> accounts = readAccounts(accountFilePath_);
    const QByteArray loginBytes = login.toUtf8();

    for (const AccountRecord& account : accounts){
        if (account.loginBytes == loginBytes){
            throw runtime_error("Аккаунт с таким логином уже существует.");
        }
    }

    if (accounts.size() >= static_cast<qsizetype>(MaxAccountCount)){
        throw runtime_error("Достигнуто максимальное число аккаунтов.");
    }

    AccountRecord newAccount;
    newAccount.loginBytes = loginBytes;
    newAccount.salt = createSalt();
    newAccount.iterations = PasswordIterations;
    newAccount.passwordHash = derivePasswordHash(password, newAccount.salt, newAccount.iterations);

    accounts.push_back(newAccount);
    writeAccounts(accountFilePath_, accounts);
}

bool AuthManager::verifyCredentials(const QString& login, const QString& password) const
{
    if (!isConfigured()){
        throw runtime_error("Учётная запись ещё не создана.");
    }

    const QByteArray enteredLogin = login.toUtf8();
    const QVector<AccountRecord> accounts = readAccounts(accountFilePath_);

    for (const AccountRecord& account : accounts){
        if (constantTimeEqual(enteredLogin, account.loginBytes)){
            const QByteArray enteredHash = derivePasswordHash(password, account.salt, account.iterations);

            return constantTimeEqual(enteredHash, account.passwordHash);
        }
    }
    return false;
}
bool AuthManager::deleteAccount(const QString& login, const QString& password)
{
    validateLogin(login);

    QVector<AccountRecord> accounts = readAccounts(accountFilePath_);
    const QByteArray loginBytes = login.toUtf8();

    for (int index = 0; index < accounts.size(); ++index){
        const AccountRecord& account = accounts.at(index);

        if (account.loginBytes == loginBytes){
            const QByteArray enteredHash = derivePasswordHash(password, account.salt, account.iterations);

            if (!constantTimeEqual(enteredHash, account.passwordHash)){
                return false;
            }

            accounts.removeAt(index);
            writeAccounts(accountFilePath_, accounts);
            return true;
        }
    }

    return false;
}
} 