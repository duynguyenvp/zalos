#pragma once

#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

namespace Zalos::Core::Paint {

class CenteredFlowItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(CenteredFlowItem)
    Q_PROPERTY(qreal spacing READ spacing WRITE setSpacing NOTIFY spacingChanged FINAL)

public:
    explicit CenteredFlowItem(QQuickItem* parent = nullptr);
    ~CenteredFlowItem() override = default;

    qreal spacing() const { return m_spacing; }
    void setSpacing(qreal spacing);

signals:
    void spacingChanged();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void updatePolish() override;

private:
    qreal m_spacing{0.0};
};

}
