#include "core/platform/secret_store.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QList>
#include <QVariant>
#include <QVariantMap>

namespace Zalos::Core::Platform::SecretStore::Detail {

struct SecretValue {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

QDBusArgument& operator<<(QDBusArgument& arg, const SecretValue& secret) {
    arg.beginStructure();
    arg << secret.session << secret.parameters << secret.value << secret.contentType;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, SecretValue& secret) {
    arg.beginStructure();
    arg >> secret.session >> secret.parameters >> secret.value >> secret.contentType;
    arg.endStructure();
    return arg;
}

}

Q_DECLARE_METATYPE(Zalos::Core::Platform::SecretStore::Detail::SecretValue)

namespace Zalos::Core::Platform::SecretStore {

namespace {

using Detail::SecretValue;

constexpr int kDbusTimeoutMs = 1500;

const QString kServiceName = QStringLiteral("org.freedesktop.secrets");
const QString kServicePath = QStringLiteral("/org/freedesktop/secrets");
const QString kServiceIface = QStringLiteral("org.freedesktop.Secret.Service");
const QString kCollectionIface = QStringLiteral("org.freedesktop.Secret.Collection");
const QString kItemIface = QStringLiteral("org.freedesktop.Secret.Item");
const QString kSessionIface = QStringLiteral("org.freedesktop.Secret.Session");
const QString kLabelProperty = QStringLiteral("org.freedesktop.Secret.Item.Label");
const QString kAttributesProperty = QStringLiteral("org.freedesktop.Secret.Item.Attributes");
const QString kRootPath = QStringLiteral("/");

void ensureMetaTypes() {
    qDBusRegisterMetaType<QMap<QString, QString>>();
    qDBusRegisterMetaType<SecretValue>();
}

bool serviceRegistered(const QDBusConnection& bus) {
    return bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(kServiceName).value();
}

class SecretSession {
public:
    explicit SecretSession(const QDBusConnection& bus)
        : m_bus(bus) {
        QDBusInterface service(kServiceName, kServicePath, kServiceIface, m_bus);
        service.setTimeout(kDbusTimeoutMs);
        const QDBusMessage opened = service.call(QStringLiteral("OpenSession"), QStringLiteral("plain"),
                                                 QVariant::fromValue(QDBusVariant(QString())));
        if (opened.type() != QDBusMessage::ReplyMessage || opened.arguments().size() < 2) return;
        m_path = qdbus_cast<QDBusObjectPath>(opened.arguments().at(1));
        m_valid = !m_path.path().isEmpty() && m_path.path() != kRootPath;
    }

    ~SecretSession() {
        if (!m_valid) return;
        QDBusInterface(kServiceName, m_path.path(), kSessionIface, m_bus).call(QDBus::NoBlock, QStringLiteral("Close"));
    }

    SecretSession(const SecretSession&) = delete;
    SecretSession& operator=(const SecretSession&) = delete;

    bool isValid() const { return m_valid; }
    const QDBusObjectPath& path() const { return m_path; }

private:
    QDBusConnection m_bus;
    QDBusObjectPath m_path;
    bool m_valid{false};
};

QByteArray readSecret(const QDBusConnection& bus, const QDBusObjectPath& item, const QDBusObjectPath& session) {
    QDBusInterface entry(kServiceName, item.path(), kItemIface, bus);
    entry.setTimeout(kDbusTimeoutMs);
    const QDBusMessage reply = entry.call(QStringLiteral("GetSecret"), QVariant::fromValue(session));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) return {};
    return qdbus_cast<SecretValue>(reply.arguments().at(0)).value;
}

}

State lookup(const QMap<QString, QString>& attributes, int expectedSize, QByteArray* outKey) {
    const QDBusConnection bus = QDBusConnection::sessionBus();
    ensureMetaTypes();
    if (!serviceRegistered(bus)) return State::Unavailable;
    const SecretSession session(bus);
    if (!session.isValid()) return State::Unavailable;
    QDBusInterface service(kServiceName, kServicePath, kServiceIface, bus);
    service.setTimeout(kDbusTimeoutMs);
    const QDBusMessage found = service.call(QStringLiteral("SearchItems"), QVariant::fromValue(attributes));
    if (found.type() != QDBusMessage::ReplyMessage || found.arguments().size() < 2) return State::Unavailable;
    const auto unlocked = qdbus_cast<QList<QDBusObjectPath>>(found.arguments().at(0));
    const auto locked = qdbus_cast<QList<QDBusObjectPath>>(found.arguments().at(1));
    if (unlocked.isEmpty()) return locked.isEmpty() ? State::Absent : State::Unavailable;
    for (const QDBusObjectPath& item : unlocked) {
        const QByteArray secret = readSecret(bus, item, session.path());
        if (secret.size() == expectedSize) {
            if (outKey) *outKey = secret;
            return State::Found;
        }
    }
    return State::Unavailable;
}

bool store(const QString& label, const QMap<QString, QString>& attributes, const QByteArray& key) {
    const QDBusConnection bus = QDBusConnection::sessionBus();
    ensureMetaTypes();
    if (!serviceRegistered(bus)) return false;
    const SecretSession session(bus);
    if (!session.isValid()) return false;
    QDBusInterface service(kServiceName, kServicePath, kServiceIface, bus);
    service.setTimeout(kDbusTimeoutMs);
    const QDBusMessage alias = service.call(QStringLiteral("ReadAlias"), QStringLiteral("default"));
    if (alias.type() != QDBusMessage::ReplyMessage || alias.arguments().isEmpty()) return false;
    const QDBusObjectPath collection = qdbus_cast<QDBusObjectPath>(alias.arguments().at(0));
    if (collection.path().isEmpty() || collection.path() == kRootPath) return false;
    QDBusInterface itemStore(kServiceName, collection.path(), kCollectionIface, bus);
    itemStore.setTimeout(kDbusTimeoutMs);
    const QVariantMap properties{{kLabelProperty, label},
                                 {kAttributesProperty, QVariant::fromValue(attributes)}};
    const SecretValue secret{session.path(), QByteArray(), key, QStringLiteral("application/octet-stream")};
    const QDBusMessage created = itemStore.call(QStringLiteral("CreateItem"), QVariant::fromValue(properties),
                                                QVariant::fromValue(secret), false);
    if (created.type() != QDBusMessage::ReplyMessage || created.arguments().size() < 2) return false;
    const QDBusObjectPath item = qdbus_cast<QDBusObjectPath>(created.arguments().at(0));
    const QDBusObjectPath prompt = qdbus_cast<QDBusObjectPath>(created.arguments().at(1));
    return item.path() != kRootPath && prompt.path() == kRootPath;
}

}
