#include "print_portal.h"

#include "portal_request.h"
#include "storage_manager.h"

#include <QDateTime>
#include <QFile>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QtGlobal>

namespace Zalos::Core::Platform {

namespace {

double marginMm(const QVariantMap& setup, const char* key) {
    bool ok = false;
    const double v = setup.value(QString::fromLatin1(key)).toDouble(&ok);
    return ok && v >= 0.0 && v < 100.0 ? v : 10.0;
}

}

PrintPortal::PrintPortal(QObject* parent) : QObject(parent) {}

PrintPortal::~PrintPortal() {
    clearRequest();
    if (!m_pdfPath.isEmpty()) QFile::remove(m_pdfPath);
}

QString PrintPortal::newPdfPath() const {
    return StorageManager::privateTempDir()
           + QStringLiteral("/zalos_print_%1_%2.pdf").arg(QDateTime::currentMSecsSinceEpoch()).arg(m_seq);
}

bool PrintPortal::writePdf(const QImage& image, const QString& path, const QString& title, const QVariantMap& pageSetup) {
    if (image.isNull() || path.isEmpty()) return false;
    const double width = pageSetup.value(QStringLiteral("Width")).toDouble();
    const double height = pageSetup.value(QStringLiteral("Height")).toDouble();
    const QPageSize size = width > 0.0 && height > 0.0 ? QPageSize(QSizeF(width, height), QPageSize::Millimeter)
                                                       : QPageSize(QPageSize::A4);
    const QString orientation = pageSetup.value(QStringLiteral("Orientation")).toString();
    QPageLayout::Orientation layoutOrientation = image.width() > image.height() ? QPageLayout::Landscape
                                                                                : QPageLayout::Portrait;
    if (!orientation.isEmpty())
        layoutOrientation = orientation.contains(QLatin1String("landscape")) ? QPageLayout::Landscape
                                                                             : QPageLayout::Portrait;
    const QMarginsF margins(marginMm(pageSetup, "MarginLeft"), marginMm(pageSetup, "MarginTop"),
                            marginMm(pageSetup, "MarginRight"), marginMm(pageSetup, "MarginBottom"));

    QPdfWriter writer(path);
    writer.setCreator(QStringLiteral("Zalos"));
    writer.setTitle(title);
    writer.setResolution(300);
    if (!writer.setPageLayout(QPageLayout(size, layoutOrientation, margins, QPageLayout::Millimeter))) return false;

    QPainter painter;
    if (!painter.begin(&writer)) return false;
    const QSize area = writer.pageLayout().paintRectPixels(writer.resolution()).size();
    const QSize target = image.size().scaled(area, Qt::KeepAspectRatio);
    const QRect rect(QPoint((area.width() - target.width()) / 2, (area.height() - target.height()) / 2), target);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.fillRect(rect, Qt::white);
    painter.drawImage(rect, image);
    return painter.end();
}

PrintPortal::Result PrintPortal::classifyLpFailure(const QString& stderrText) {
    const QString text = stderrText.toLower();
    if (text.contains(QLatin1String("destination")) || text.contains(QLatin1String("no such printer"))
        || text.contains(QLatin1String("scheduler")) || text.contains(QLatin1String("not running")))
        return Result::NoPrinter;
    return Result::Failed;
}

QString PrintPortal::beginRequest(const char* slot) {
    clearRequest();
    const QString token = QStringLiteral("zalos_print_%1_%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(++m_seq);
    m_requestPath = PortalRequest::objectPath(token);
    m_requestSlot = slot;
    PortalRequest::listen(m_requestPath, this, slot);
    return token;
}

void PrintPortal::clearRequest() {
    if (m_requestPath.isEmpty() || !m_requestSlot) return;
    PortalRequest::unlisten(m_requestPath, this, m_requestSlot);
    m_requestPath.clear();
    m_requestSlot = nullptr;
}

void PrintPortal::finish(Result result) {
    m_image = QImage();
    if (!m_pdfPath.isEmpty()) {
        QFile::remove(m_pdfPath);
        m_pdfPath.clear();
    }
    emit finished(result);
}

}
