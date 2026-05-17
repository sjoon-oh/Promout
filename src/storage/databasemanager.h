#pragma once

#include <QSqlDatabase>
#include <QString>

class DatabaseManager final
{
public:
    DatabaseManager();
    ~DatabaseManager();

    DatabaseManager(const DatabaseManager &) = delete;
    DatabaseManager &operator=(const DatabaseManager &) = delete;

    [[nodiscard]] bool open(const QString &database_path, QString *error_message = nullptr);
    void close();
    [[nodiscard]] bool isOpen() const;
    [[nodiscard]] QSqlDatabase database() const;
    [[nodiscard]] QString connectionName() const;
    [[nodiscard]] QString databasePath() const;

private:
    QString connection_name_;
    QString database_path_;
    QSqlDatabase database_;
};
