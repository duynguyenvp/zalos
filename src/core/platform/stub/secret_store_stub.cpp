#include "core/platform/secret_store.h"

namespace Zalos::Core::Platform::SecretStore {

State lookup(const QMap<QString, QString>&, int, QByteArray*) {
    return State::Unavailable;
}

bool store(const QString&, const QMap<QString, QString>&, const QByteArray&) {
    return false;
}

}
