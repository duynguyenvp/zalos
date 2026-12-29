#pragma once

#include "z_video_frame.h"

#include <QImage>
#include <QMutex>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSize>
#include <QtQml/qqmlregistration.h>

namespace Zalos::Core::Media {

class SoftwareVideoItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(ZSoftwareVideoItem)
    Q_PROPERTY(int fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged FINAL)
    Q_PROPERTY(Zalos::Core::Media::ZVideoSink* videoSink READ videoSink CONSTANT FINAL)

public:
    explicit SoftwareVideoItem(QQuickItem* parent = nullptr);
    ~SoftwareVideoItem() override;

    int fillMode() const;
    void setFillMode(int mode);
    Q_INVOKABLE Zalos::Core::Media::ZVideoSink* videoSink() const { return m_sink; }
    bool hasFrame() const;
    QSize frameSize() const;
    quint64 conversionCount() const { return m_conversionCount; }
    bool eventFilter(QObject* watched, QEvent* event) override;

    static void computeRects(const QSizeF& itemSize, const QSize& imageSize, int fillMode,
                             QRectF* targetRect, QRectF* sourceRect);

signals:
    void fillModeChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private slots:
    void onVideoFrameChanged(const Zalos::Core::Media::ZVideoFrame& frame);

private:
    void watchWindow(QQuickWindow* next);
    bool canBeSeen() const;
    void convertPendingFrame();
    void showImage(const QImage& image);

    ZVideoSink* m_sink{nullptr};
    mutable QMutex m_mutex;
    QImage m_image;
    QImage m_spareImage;
    ZVideoFrame m_pendingFrame;
    bool m_hasPendingFrame{false};
    bool m_converting{false};
    quint64 m_generation{0};
    int m_fillMode{Qt::KeepAspectRatio};
    bool m_dirty{false};
    bool m_hasFrame{false};
    QSize m_frameSize;
    quint64 m_conversionCount{0};
    QPointer<QQuickWindow> m_window;
    QMetaObject::Connection m_windowConnection;
    QMetaObject::Connection m_visibleConnection;
};

}
