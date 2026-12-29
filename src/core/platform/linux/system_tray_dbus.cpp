// SPDX-License-Identifier: MIT
#include "system_tray_dbus.h"
#include "../system_tray.h"

#include <QDBusMetaType>

namespace Zalos::Core::Platform {

QDBusArgument& operator<<(QDBusArgument& arg, const SniPixmap& p) {
    arg.beginStructure();
    arg << p.width << p.height << p.data;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, SniPixmap& p) {
    arg.beginStructure();
    arg >> p.width >> p.height >> p.data;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const SniToolTip& t) {
    arg.beginStructure();
    arg << t.iconName << t.iconPixmap << t.title << t.subTitle;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, SniToolTip& t) {
    arg.beginStructure();
    arg >> t.iconName >> t.iconPixmap >> t.title >> t.subTitle;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuLayoutItem& item) {
    arg.beginStructure();
    arg << item.id << item.properties << item.children;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuLayoutItem& item) {
    arg.beginStructure();
    arg >> item.id >> item.properties >> item.children;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuItemProps& props) {
    arg.beginStructure();
    arg << props.id << props.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuItemProps& props) {
    arg.beginStructure();
    arg >> props.id >> props.properties;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuRemovedProps& props) {
    arg.beginStructure();
    arg << props.id << props.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuRemovedProps& props) {
    arg.beginStructure();
    arg >> props.id >> props.properties;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const DbusMenuEvent& ev) {
    arg.beginStructure();
    arg << ev.id << ev.eventId << ev.data << ev.timestamp;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, DbusMenuEvent& ev) {
    arg.beginStructure();
    arg >> ev.id >> ev.eventId >> ev.data >> ev.timestamp;
    arg.endStructure();
    return arg;
}

namespace Detail {

QDBusMessage hostRegisteredQuery() {
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("/StatusNotifierWatcher"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    msg << QStringLiteral("org.kde.StatusNotifierWatcher")
        << QStringLiteral("IsStatusNotifierHostRegistered");
    return msg;
}

void registerTrayDbusTypes() {
    static const bool registered = []() {
        qDBusRegisterMetaType<SniPixmap>();
        qDBusRegisterMetaType<SniPixmapList>();
        qDBusRegisterMetaType<SniToolTip>();
        qDBusRegisterMetaType<DbusMenuLayoutItem>();
        qDBusRegisterMetaType<DbusMenuItemProps>();
        qDBusRegisterMetaType<DbusMenuItemPropsList>();
        qDBusRegisterMetaType<DbusMenuRemovedProps>();
        qDBusRegisterMetaType<DbusMenuRemovedPropsList>();
        qDBusRegisterMetaType<DbusMenuEvent>();
        qDBusRegisterMetaType<DbusMenuEventList>();
        return true;
    }();
    Q_UNUSED(registered);
}

StatusNotifierAdaptor::StatusNotifierAdaptor(SystemTrayController* owner)
    : QDBusAbstractAdaptor(owner), m_owner(owner) {}

SniPixmapList StatusNotifierAdaptor::iconPixmap() const { return m_owner ? m_owner->sniPixmaps() : SniPixmapList{}; }
QString StatusNotifierAdaptor::iconName() const { return m_owner ? m_owner->sniIconName() : QString(); }
QString StatusNotifierAdaptor::iconThemePath() const { return m_owner ? m_owner->sniIconThemePath() : QString(); }
SniPixmapList StatusNotifierAdaptor::overlayIconPixmap() const {
    return m_owner ? m_owner->sniOverlayPixmaps() : SniPixmapList{};
}
SniToolTip StatusNotifierAdaptor::toolTip() const { return m_owner ? m_owner->sniToolTip() : SniToolTip{}; }
void StatusNotifierAdaptor::Activate(int, int) {
    if (m_owner) m_owner->activateFromHost();
}
void StatusNotifierAdaptor::SecondaryActivate(int, int) {
    if (m_owner) m_owner->activateFromHost();
}
void StatusNotifierAdaptor::ContextMenu(int, int) {}
void StatusNotifierAdaptor::Scroll(int, const QString&) {}
void StatusNotifierAdaptor::ProvideXdgActivationToken(const QString& token) {
    if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
}

DbusMenuAdaptor::DbusMenuAdaptor(SystemTrayController* owner)
    : QDBusAbstractAdaptor(owner), m_owner(owner) {}

uint DbusMenuAdaptor::GetLayout(int parentId, int recursionDepth, const QStringList& propertyNames,
                                DbusMenuLayoutItem& layout) {
    if (!m_owner) {
        layout = {};
        return 1u;
    }
    layout = m_owner->menuLayout(parentId, recursionDepth, propertyNames);
    return m_owner->menuRevision();
}

DbusMenuItemPropsList DbusMenuAdaptor::GetGroupProperties(const QList<int>& ids, const QStringList& propertyNames) {
    return m_owner ? m_owner->menuGroupProperties(ids, propertyNames) : DbusMenuItemPropsList{};
}

QDBusVariant DbusMenuAdaptor::GetProperty(int id, const QString& name) {
    return QDBusVariant(m_owner ? m_owner->menuProperty(id, name) : QVariant());
}

void DbusMenuAdaptor::Event(int id, const QString& eventId, const QDBusVariant&, uint) {
    if (m_owner && eventId == QLatin1String("clicked")) m_owner->triggerMenuItem(id);
}

QList<int> DbusMenuAdaptor::EventGroup(const DbusMenuEventList& events) {
    if (m_owner) {
        for (const DbusMenuEvent& ev : events) {
            if (ev.eventId == QLatin1String("clicked")) m_owner->triggerMenuItem(ev.id);
        }
    }
    return {};
}

bool DbusMenuAdaptor::AboutToShow(int) { return false; }

void DbusMenuAdaptor::AboutToShowGroup(const QList<int>&, QList<int>& updatesNeeded, QList<int>& idErrors) {
    updatesNeeded.clear();
    idErrors.clear();
}

}

}
