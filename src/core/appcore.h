#pragma once

#include <QObject>
#include <QString>

class AppCore final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString statusMessage READ statusMessage WRITE setStatusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(int themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)

public:
    explicit AppCore(QObject *parent = nullptr);

    [[nodiscard]] QString appName() const;
    [[nodiscard]] QString appVersion() const;
    [[nodiscard]] QString statusMessage() const;
    void setStatusMessage(const QString &status_message);
    [[nodiscard]] int themeMode() const;
    void setThemeMode(int mode);

    Q_INVOKABLE void resetStatus();
    Q_INVOKABLE QString platformName() const;
    Q_INVOKABLE void cycleThemeMode();

Q_SIGNALS:
    void statusMessageChanged();
    void themeModeChanged();

private:
    QString status_message_;
    int theme_mode_ = 0; // 0: system, 1: light, 2: dark
};
