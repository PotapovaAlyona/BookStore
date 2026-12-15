#pragma once
#include <QString>

namespace bookstore{
class BackupManager final{
public:
    // Возвращает путь к резервной копии.
    // Если исходного файла ещё нет, возвращает пустую строку.
    static QString createBackup(
        const QString& sourceFilePath,
        const QString& backupDirectory);
};
} 