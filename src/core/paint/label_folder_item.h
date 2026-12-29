#pragma once

#include "pressable_item.h"

#include <QColor>
#include <QString>

namespace Zalos::Core::Paint {

class LabelFolderItem : public PressableItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(LabelFolderItem)
    Q_PROPERTY(QString style READ style WRITE setStyle NOTIFY styleChanged FINAL)
    Q_PROPERTY(QString badge READ badge WRITE setBadge NOTIFY badgeChanged FINAL)
    Q_PROPERTY(QString initials READ initials WRITE setInitials NOTIFY initialsChanged FINAL)
    Q_PROPERTY(QColor dotColor READ dotColor WRITE setDotColor NOTIFY dotColorChanged FINAL)
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged FINAL)
    Q_PROPERTY(int size READ discSize WRITE setDiscSize NOTIFY discSizeChanged FINAL)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged FINAL)

public:
    explicit LabelFolderItem(QQuickItem* parent = nullptr);
    ~LabelFolderItem() override = default;

    QColor discColor() const;
    QColor ringColor() const;
    QColor inkColor() const;

    QString style() const { return m_style; }
    void setStyle(const QString& style) { assign(m_style, style, &LabelFolderItem::styleChanged); }
    QString badge() const { return m_badge; }
    void setBadge(const QString& badge) { assign(m_badge, badge, &LabelFolderItem::badgeChanged); }
    QString initials() const { return m_initials; }
    void setInitials(const QString& initials) { assign(m_initials, initials, &LabelFolderItem::initialsChanged); }
    QColor dotColor() const { return m_dotColor; }
    void setDotColor(const QColor& color) { assign(m_dotColor, color, &LabelFolderItem::dotColorChanged); }
    int count() const { return m_count; }
    void setCount(int count) { assign(m_count, count, &LabelFolderItem::countChanged); }
    int discSize() const { return m_discSize; }
    void setDiscSize(int size) { assign(m_discSize, size, &LabelFolderItem::discSizeChanged); }
    bool active() const { return m_active; }
    void setActive(bool active);

signals:
    void styleChanged();
    void badgeChanged();
    void initialsChanged();
    void dotColorChanged();
    void countChanged();
    void discSizeChanged();
    void activeChanged();
    void menuRequested();

protected:
    void measure() override;
    void stateChanged() override;
    void frame() override;
    bool animating() const override { return m_tint.running() || m_marker.running(); }
    void paintBack(QSGNode* parent, qreal dpr) const override;
    void patchBack(QSGNode* back) const override;
    void paintFront(QSGNode* parent, qreal dpr) const override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    bool isStyle(const char* name) const { return m_style == QLatin1String(name); }
    QColor accentDot() const;
    qreal ringWidth() const;
    qreal fadeOutOpacity() const;
    void retint(int duration);

    QString m_style{QStringLiteral("classic")};
    QString m_badge{QStringLiteral("initials")};
    QString m_initials;
    QColor m_dotColor;
    QColor m_fillFrom;
    QColor m_fillTo;
    Tween m_tint{Tween::Curve::Linear, 1.0};
    Tween m_marker{Tween::Curve::OutQuad};
    int m_count{0};
    int m_discSize{44};
    bool m_active{false};
};

}
