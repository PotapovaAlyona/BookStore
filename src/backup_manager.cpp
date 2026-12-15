#include "backup_manager.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <stdexcept>
using namespace std;

namespace bookstore{
QString BackupManager::createBackup(const QString& sourceFilePath, const QString& backupDirectory){
    const QFileInfo sourceInfo(sourceFilePath);

    if (!sourceInfo.exists()){
        return QString();
    }

    if (!sourceInfo.isFile()){
        throw runtime_error("Невозможно создать копию: исходный путь не является файлом.");
    }

    if (backupDirectory.trimmed().isEmpty()){
        throw runtime_error("Не задан каталог для резервных копий.");
    }

    QDir directory;

    if (!directory.mkpath(backupDirectory)){
        throw runtime_error("Не удалось создать каталог резервных копий.");
    }

    const QString timestamp = QDateTime::currentDateTime().toString(
            QStringLiteral("yyyyMMdd-HHmmss-zzz"));

    const QString baseName = sourceInfo.completeBaseName() + QStringLiteral("-") + timestamp;

    QString destinationPath = QDir(backupDirectory).filePath(baseName + QStringLiteral(".bak"));
    int suffix = 1;

    while (QFileInfo::exists(destinationPath)){
        destinationPath = QDir(backupDirectory).filePath(baseName + QStringLiteral("-") + QString::number(suffix) + QStringLiteral(".bak"));
        ++suffix;
    }

    QFile source(sourceFilePath);

    if (!source.open(QIODevice::ReadOnly)){
        throw runtime_error("Не удалось открыть исходный файл для резервного копирования.");
    }

    QSaveFile destination(destinationPath);
    destination.setDirectWriteFallback(false);

    if (!destination.open(QIODevice::WriteOnly)){
        throw runtime_error("Не удалось создать файл резервной копии.");
    }

    while (!source.atEnd()){
        const QByteArray buffer = source.read(65536);

        if (buffer.isEmpty() && source.error() != QFile::NoError){
            destination.cancelWriting();
            throw runtime_error("Ошибка чтения исходного файла при создании копии.");
        }

        if (!buffer.isEmpty() && destination.write(buffer) != buffer.size()){
            destination.cancelWriting();
            throw runtime_error("Ошибка записи резервной копии.");
        }
    }

    if (!destination.commit()){
        throw runtime_error("Не удалось завершить сохранение резервной копии.");
    }
    return destinationPath;
}
} 