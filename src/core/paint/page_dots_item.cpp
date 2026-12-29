#include "page_dots_item.h"

#include "scene_paint.h"
#include "platform/theme_manager.h"

#include <QMouseEvent>

namespace Zalos::Core::Paint {

using Platform::ThemeManager;

namespace {

constexpr int kPageDot = 7;
constexpr int kPageDotGap = 8;

}

PageDotsItem::PageDotsItem(QQuickItem* parent) : PressableItem(parent) {}

void PageDotsItem::measure() {
    const int dot = ScenePaint::dp(kPageDot);
    const int gap = ScenePaint::dp(kPageDotGap);
    setImplicitSize(m_count > 0 ? m_count * (dot + gap) - gap : 0, dot);
}

qreal PageDotsItem::touchMargin() const {
    return ScenePaint::dp(kPageDotGap) / 2.0;
}

int PageDotsItem::dotAt(const QPointF& point) const {
    if (m_count <= 0 || !contains(point)) return -1;
    const int step = ScenePaint::dp(kPageDot) + ScenePaint::dp(kPageDotGap);
    return qBound(0, int((point.x() + touchMargin()) / step), m_count - 1);
}

void PageDotsItem::mousePressEvent(QMouseEvent* event) {
    m_pressedDot = dotAt(event->position());
    PressableItem::mousePressEvent(event);
}

void PageDotsItem::mouseDoubleClickEvent(QMouseEvent* event) {
    m_pressedDot = dotAt(event->position());
    PressableItem::mouseDoubleClickEvent(event);
}

void PageDotsItem::mouseReleaseEvent(QMouseEvent* event) {
    const int dot = pressed() ? dotAt(event->position()) : -1;
    PressableItem::mouseReleaseEvent(event);
    if (dot >= 0 && dot == m_pressedDot) emit chosen(dot);
}

void PageDotsItem::paintBack(QSGNode* parent, qreal dpr) const {
    const auto* theme = ThemeManager::s_instance;
    const int dot = ScenePaint::dp(kPageDot);
    const int step = dot + ScenePaint::dp(kPageDotGap);
    for (int i = 0; i < m_count; ++i) {
        ScenePaint::addBox(parent, window(), QRectF(i * step, 0.0, dot, dot),
                           {.fill = i == m_current ? theme->accentColor() : theme->dividerColor(), .radius = dot / 2.0}, dpr);
    }
}

}
