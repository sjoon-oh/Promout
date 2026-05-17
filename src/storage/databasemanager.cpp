#include "storage/databasemanager.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QUuid>

DatabaseManager::DatabaseManager()
    : connection_name_(QStringLiteral("promout-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
}

DatabaseManager::~DatabaseManager()
{
    const QString connection_name = connection_name_;
    database_ = QSqlDatabase();
    if (!connection_name.isEmpty() && QSqlDatabase::contains(connection_name)) {
        QSqlDatabase::removeDatabase(connection_name);
    }
}

bool DatabaseManager::open(const QString &database_path, QString *error_message)
{
    if (database_.isOpen() && database_path_ == database_path) {
        return true;
    }

    if (database_.isOpen()) {
        database_.close();
    }

    const QFileInfo database_file(database_path);
    const QDir parent_dir = database_file.absoluteDir();
    if (!parent_dir.exists() && !QDir().mkpath(parent_dir.absolutePath())) {
        if (error_message != nullptr) {
            *error_message = QStringLiteral("Could not create database directory: %1").arg(parent_dir.absolutePath());
        }
        return false;
    }

    if (!QSqlDatabase::contains(connection_name_)) {
        database_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection_name_);
    } else {
        database_ = QSqlDatabase::database(connection_name_);
    }

    database_.setDatabaseName(database_path);
    if (!database_.open()) {
        if (error_message != nullptr) {
            *error_message = database_.lastError().text();
        }
        return false;
    }

    database_path_ = database_path;
    return true;
}


void DatabaseManager::close()
{
    if (database_.isOpen()) {
        database_.close();
    }
}

bool DatabaseManager::isOpen() const
{
    return database_.isOpen();
}

QSqlDatabase DatabaseManager::database() const
{
    return database_;
}

QString DatabaseManager::connectionName() const
{
    return connection_name_;
}

QString DatabaseManager::databasePath() const
{
    return database_path_;
}
