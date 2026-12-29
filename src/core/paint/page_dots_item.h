#pragma once

#include "pressable_item.h"

namespace Zalos::Core::Paint {

class PageDotsItem : public PressableItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(PageDotsItem)
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged FINAL)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged FINAL)

public:
    explicit PageDotsItem(QQuickItem* parent = nullptr);
    ~PageDotsItem() override = default;

    int count() const { return m_count; }
    void setCount(int count) { assign(m_count, count, &PageDotsItem::countChanged); }
    int current() const { return m_current; }
    void setCurrent(int current) { assign(m_current, current, &PageDotsItem::currentChanged); }

signals:
    void countChanged();
    void currentChanged();
    void chosen(int index);

protected:
    void measure() override;
    void stateChanged() override {}
    qreal touchMargin() const override;
    void paintBack(QSGNode* parent, qreal dpr) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    int dotAt(const QPointF& point) const;

    int m_count{0};
    int m_current{0};
    int m_pressedDot{-1};
};

}
