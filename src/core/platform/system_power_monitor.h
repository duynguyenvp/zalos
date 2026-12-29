#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace Zalos::Core::Platform {

class SystemPowerMonitor : public QObject {
    Q_OBJECT

public:
    explicit SystemPowerMonitor(QObject* parent = nullptr);
    ~SystemPowerMonitor() override = default;

    void start();

signals:
    void prepareForSleep(bool goingToSleep);
    void networkManagerPropertiesChanged(const QString& interface, const QVariantMap& changed,
                                         const QStringList& invalidated);
};

}
