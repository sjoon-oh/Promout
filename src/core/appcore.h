#pragma once

#include <QObject>
#include <QString>

class AppCore final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString appName READ appName CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString statusMessage READ statusMessage WRITE setStatusMessage NOTIFY statusMessageChanged)

public:
    explicit AppCore(QObject *parent = nullptr);

    [[nodiscard]] QString appName() const;
    [[nodiscard]] QString appVersion() const;
    [[nodiscard]] QString statusMessage() const;
    void setStatusMessage(const QString &status_message);

    Q_INVOKABLE void resetStatus();
    Q_INVOKABLE QString platformName() const;

Q_SIGNALS:
    void statusMessageChanged();

private:
    QString status_message_;
};
