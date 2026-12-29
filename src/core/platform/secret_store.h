#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

namespace Zalos::Core::Platform::SecretStore {

enum class State { Found, Absent, Unavailable };

State lookup(const QMap<QString, QString>& attributes, int expectedSize, QByteArray* outKey);
bool store(const QString& label, const QMap<QString, QString>& attributes, const QByteArray& key);

}
