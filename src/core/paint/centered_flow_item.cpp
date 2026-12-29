#include "centered_flow_item.h"

#include <QtMath>

namespace Zalos::Core::Paint {

CenteredFlowItem::CenteredFlowItem(QQuickItem* parent) : QQuickItem(parent) {}

void CenteredFlowItem::setSpacing(qreal spacing) {
    if (m_spacing == spacing) return;
    m_spacing = spacing;
    polish();
    emit spacingChanged();
}

void CenteredFlowItem::componentComplete() {
    QQuickItem::componentComplete();
    polish();
}

void CenteredFlowItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.width() != oldGeometry.width()) polish();
}

void CenteredFlowItem::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemChildAddedChange) {
        connect(value.item, &QQuickItem::widthChanged, this, &QQuickItem::polish);
        connect(value.item, &QQuickItem::heightChanged, this, &QQuickItem::polish);
        connect(value.item, &QQuickItem::visibleChanged, this, &QQuickItem::polish);
        polish();
    } else if (change == ItemChildRemovedChange) {
        disconnect(value.item, nullptr, this, nullptr);
        polish();
    }
}

void CenteredFlowItem::updatePolish() {
    if (!isVisible()) return;
    QList<QQuickItem*> shown;
    qreal natural = 0.0;
    for (QQuickItem* child : childItems()) {
        if (!child->isVisible() || child->width() <= 0.0) continue;
        natural += (shown.isEmpty() ? 0.0 : m_spacing) + qCeil(child->width());
        shown.append(child);
    }
    const qreal available = width() > 0.0 ? width() : natural;
    qreal y = 0.0;
    for (qsizetype first = 0; first < shown.size();) {
        qreal rowWidth = qCeil(shown.at(first)->width());
        qreal rowHeight = shown.at(first)->height();
        qsizetype end = first + 1;
        for (; end < shown.size(); ++end) {
            const qreal wider = rowWidth + m_spacing + qCeil(shown.at(end)->width());
            if (wider > available) break;
            rowWidth = wider;
            rowHeight = qMax(rowHeight, shown.at(end)->height());
        }
        if (first > 0) y += m_spacing;
        qreal x = qMax(0, qRound((available - rowWidth) / 2.0));
        for (; first < end; ++first) {
            shown.at(first)->setPosition(QPointF(x, y));
            x += qCeil(shown.at(first)->width()) + m_spacing;
        }
        y += rowHeight;
    }
    setImplicitSize(natural, y);
}

}
