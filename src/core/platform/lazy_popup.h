#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlComponent>

namespace Zalos::Core::Platform {

class LazyPopup : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQmlComponent* popup READ popup WRITE setPopup FINAL)
    Q_PROPERTY(QObject* item READ item NOTIFY itemChanged FINAL)
    Q_PROPERTY(bool opened READ opened NOTIFY openedChanged FINAL)
    Q_PROPERTY(bool destroyOnClose READ destroyOnClose WRITE setDestroyOnClose FINAL)
    Q_CLASSINFO("DefaultProperty", "popup")

public:
    explicit LazyPopup(QObject* parent = nullptr) : QObject(parent) {}

    QQmlComponent* popup() const { return m_popup.data(); }
    void setPopup(QQmlComponent* popup) { m_popup = popup; }
    QObject* item() const { return m_item.data(); }
    bool opened() const;
    bool destroyOnClose() const { return m_destroyOnClose; }
    void setDestroyOnClose(bool on) { m_destroyOnClose = on; }

    Q_INVOKABLE QObject* ensure();
    Q_INVOKABLE void open();
    Q_INVOKABLE void close();

signals:
    void itemChanged();
    void openedChanged();

private slots:
    void releaseItem();

private:
    QPointer<QQmlComponent> m_popup;
    QPointer<QObject> m_item;
    bool m_destroyOnClose{false};
};

}
