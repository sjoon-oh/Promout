#include "core/appcore.h"

#include <QCoreApplication>
#include <QSysInfo>

AppCore::AppCore(QObject *parent)
    : QObject(parent)
    , status_message_(QStringLiteral("Ready"))
{
}

QString AppCore::appName() const
{
    return QStringLiteral("Promout");
}

QString AppCore::appVersion() const
{
    return QCoreApplication::applicationVersion();
}

QString AppCore::statusMessage() const
{
    return status_message_;
}

void AppCore::setStatusMessage(const QString &status_message)
{
    if (status_message_ == status_message) {
        return;
    }

    status_message_ = status_message;
    Q_EMIT statusMessageChanged();
}

void AppCore::resetStatus()
{
    setStatusMessage(QStringLiteral("Ready"));
}

QString AppCore::platformName() const
{
    return QSysInfo::prettyProductName();
}
