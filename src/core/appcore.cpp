#include "core/appcore.h"

#include <QCoreApplication>
#include <QSettings>
#include <QSysInfo>

AppCore::AppCore(QObject *parent)
    : QObject(parent)
    , status_message_(QStringLiteral("Ready"))
{
    QSettings settings;
    theme_mode_ = settings.value(QStringLiteral("ui/themeMode"), 0).toInt();
    if (theme_mode_ < 0 || theme_mode_ > 2) {
        theme_mode_ = 0;
    }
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

int AppCore::themeMode() const
{
    return theme_mode_;
}

void AppCore::setThemeMode(int mode)
{
    const int normalized = (mode >= 0 && mode <= 2) ? mode : 0;
    if (theme_mode_ == normalized) {
        return;
    }

    theme_mode_ = normalized;
    QSettings settings;
    settings.setValue(QStringLiteral("ui/themeMode"), theme_mode_);
    Q_EMIT themeModeChanged();
}

void AppCore::cycleThemeMode()
{
    setThemeMode((theme_mode_ + 1) % 3);
}
