// SPDX-License-Identifier: MIT
#include "screen_grabber.h"

#include "core/fs/file_utils.h"
#include "platform/storage_manager.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>

#include <cmath>

namespace Zalos::Core::Call {

ScreenGrabber::ScreenGrabber(QObject* parent) : QObject(parent) {}

ScreenGrabber::~ScreenGrabber() {
    stop();
}

QSize ScreenGrabber::screenEncodeSize(const QSize& source, int maxSide, int maxShort) {
    double scale = 1.0;
    const int maxDim = qMax(source.width(), source.height());
    const int minDim = qMin(source.width(), source.height());
    if (maxSide > 0 && maxDim > maxSide) scale = qMin(scale, double(maxSide) / maxDim);
    if (maxShort > 0 && minDim > maxShort) scale = qMin(scale, double(maxShort) / minDim);
    return QSize(qMax(16, int(std::lround(source.width() * scale)) & ~1),
                 qMax(16, int(std::lround(source.height() * scale)) & ~1));
}

QImage ScreenGrabber::stitchScreenCaptures(const ScreenParts& parts, int maxSide, int maxShort) {
    QRect bounds;
    for (const auto& part : parts) {
        if (!part.first.isEmpty() && !part.second.isNull()) bounds = bounds.united(part.first);
    }
    if (bounds.isEmpty()) return {};

    const QSize target = screenEncodeSize(bounds.size(), maxSide, maxShort);
    QImage canvas(target, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    const qreal sx = qreal(target.width()) / bounds.width();
    const qreal sy = qreal(target.height()) / bounds.height();
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    for (const auto& part : parts) {
        if (part.first.isEmpty() || part.second.isNull()) continue;
        const QRectF dst((part.first.left() - bounds.left()) * sx, (part.first.top() - bounds.top()) * sy,
                         part.first.width() * sx, part.first.height() * sy);
        painter.drawImage(dst, part.second);
    }
    return canvas;
}

QString ScreenGrabber::encodePreviewDataUrl(const QImage& image) {
    if (image.isNull()) return {};
    const QImage thumb = image.scaled(320, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buf(&bytes);
    if (!buf.open(QIODevice::WriteOnly)) return {};
    if (!thumb.save(&buf, "JPEG", 75)) return {};
    return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
}

QString ScreenGrabber::previewOf(const ScreenParts& parts) {
    return encodePreviewDataUrl(stitchScreenCaptures(parts, 640, 360));
}

size_t ScreenGrabber::sampledImageSignature(const QImage& img) {
    size_t seed = qHash(img.width()) ^ (qHash(img.height()) << 1) ^ (qHash(int(img.format())) << 2);
    const qsizetype rowBytes = img.bytesPerLine();
    for (int y = 0; y < img.height(); y += 8) seed = qHashBits(img.constScanLine(y), size_t(rowBytes), seed);
    return seed;
}

QImage ScreenGrabber::decodeGrabOutput(bool ppm, const QByteArray& bytes, const QString& file) {
    if (ppm) {
        QImage captured;
        captured.loadFromData(bytes, "PPM");
        return captured;
    }
    if (file.isEmpty() || !QFile::exists(file)) return {};
    QImage captured(file);
    QFile::remove(file);
    return captured;
}

ScreenGrabber::ScreenParts ScreenGrabber::grabScreens() const {
    const auto shotOf = [](QScreen* screen) {
        const QPixmap pix = screen ? screen->grabWindow(0) : QPixmap();
        return pix.isNull() ? ScreenParts() : ScreenParts{qMakePair(screen->geometry(), pix.toImage())};
    };
    const QList<QScreen*> screens = QGuiApplication::screens();
    ScreenParts parts;
    if (m_screenTarget == QLatin1String("all")) {
        for (QScreen* screen : screens) parts += shotOf(screen);
    } else if (m_screenTarget.startsWith(QLatin1String("screen:"))) {
        bool known = false;
        const int index = m_screenTarget.mid(7).toInt(&known);
        if (known && index >= 0 && index < screens.size()) parts = shotOf(screens.at(index));
    }
    return parts.isEmpty() ? shotOf(QGuiApplication::primaryScreen()) : parts;
}

void ScreenGrabber::resetTools() {
    m_grabToolsInitialized = false;
    m_grabToolIndex = 0;
    m_grabFailures = 0;
    m_lastCapturedDesktop = QImage();
}

bool ScreenGrabber::exhausted() const {
    return m_grabToolsInitialized && m_grabToolIndex >= m_grabTools.size() && !m_grabProcess && !m_grabDecoding;
}

void ScreenGrabber::stop() {
    if (m_grabProcess) {
        QProcess* proc = m_grabProcess;
        m_grabProcess = nullptr;
        disconnect(proc, nullptr, this, nullptr);
        if (proc->state() == QProcess::NotRunning) {
            proc->deleteLater();
        } else {
            connect(proc, &QProcess::stateChanged, proc, [proc](QProcess::ProcessState state) {
                if (state == QProcess::NotRunning) proc->deleteLater();
            });
            proc->kill();
        }
    }
    if (!m_grabTempFile.isEmpty()) {
        QFile::remove(m_grabTempFile);
        m_grabTempFile.clear();
    }
    m_grabDecoding = false;
    m_lastCapturedDesktop = QImage();
}

void ScreenGrabber::startWaylandGrab(std::function<void(std::function<void()>)> runOffThread,
                                     std::function<bool()> isCurrentRun) {
    if (m_grabProcess || m_grabDecoding) return;
    if (!m_grabToolsInitialized) {
        m_grabToolsInitialized = true;
        m_grabToolIndex = 0;
        m_grabTools.clear();
#ifdef __linux__
        for (const QString& candidate : {QStringLiteral("grim"), QStringLiteral("spectacle"), QStringLiteral("gnome-screenshot")}) {
            if (!QStandardPaths::findExecutable(candidate).isEmpty()) m_grabTools << candidate;
        }
#endif
    }
    if (m_grabToolIndex >= m_grabTools.size()) return;

    const QString tool = m_grabTools.at(m_grabToolIndex);
    QStringList args;
    QString outFile;
    if (tool == QLatin1String("grim")) {
        if (m_screenTarget.startsWith(QLatin1String("screen:"))) {
            bool okIdx = false;
            const int idx = m_screenTarget.mid(7).toInt(&okIdx);
            const QList<QScreen*> screens = QGuiApplication::screens();
            if (okIdx && idx >= 0 && idx < screens.size() && !screens.at(idx)->name().isEmpty()) {
                args << QStringLiteral("-o") << screens.at(idx)->name();
            }
        }
        args << QStringLiteral("-t") << QStringLiteral("ppm") << QStringLiteral("-");
    } else {
        if (m_grabTempFile.isEmpty()) {
            m_grabTempFile = Platform::StorageManager::privateTempDir() + QStringLiteral("/zalos_screen_%1.png").arg(qint64(QCoreApplication::applicationPid()));
        }
        outFile = m_grabTempFile;
        QFile::remove(outFile);
        if (tool == QLatin1String("spectacle")) {
            args << QStringLiteral("-b") << QStringLiteral("-n") << QStringLiteral("-f") << QStringLiteral("-o") << outFile;
        } else {
            args << QStringLiteral("-f") << outFile;
        }
    }

    if (!m_grabEnvReady) {
        m_grabEnv = Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment());
        m_grabEnvReady = true;
    }
    auto* proc = new QProcess(this);
    proc->setProcessEnvironment(m_grabEnv);
    m_grabProcess = proc;
    const QPointer<ScreenGrabber> self(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, self, proc, tool, outFile, runOffThread = std::move(runOffThread), isCurrentRun = std::move(isCurrentRun)](int exitCode, QProcess::ExitStatus) {
        const bool ppm = tool == QLatin1String("grim");
        const QByteArray stdoutBytes = exitCode == 0 && ppm ? proc->readAllStandardOutput() : QByteArray();
        const QString stderrText = QString::fromLocal8Bit(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        if (!self) return;
        if (m_grabProcess == proc) m_grabProcess = nullptr;
        if (exitCode != 0 || !runOffThread) {
            qWarning().noquote() << "screen capture" << tool << "exit" << exitCode << stderrText.left(300);
            if (++m_grabFailures >= 3) {
                m_grabFailures = 0;
                ++m_grabToolIndex;
            }
            return;
        }
        m_grabDecoding = true;
        runOffThread([this, self, ppm, stdoutBytes, outFile, tool, isCurrentRun]() {
            const QImage captured = decodeGrabOutput(ppm, stdoutBytes, outFile);
            if (!self) return;
            QMetaObject::invokeMethod(this, [this, self, captured, tool, isCurrentRun]() {
                if (!self || (isCurrentRun && !isCurrentRun())) return;
                m_grabDecoding = false;
                if (captured.isNull()) {
                    qWarning().noquote() << "screen capture" << tool << "produced no image";
                    if (++m_grabFailures >= 3) {
                        m_grabFailures = 0;
                        ++m_grabToolIndex;
                    }
                } else {
                    m_grabFailures = 0;
                    m_lastCapturedDesktop = captured;
                }
            }, Qt::QueuedConnection);
        });
    });
    connect(proc, &QProcess::errorOccurred, this, [this, self, proc, outFile](QProcess::ProcessError) {
        if (!outFile.isEmpty()) QFile::remove(outFile);
        proc->deleteLater();
        if (!self) return;
        if (m_grabProcess == proc) m_grabProcess = nullptr;
        ++m_grabToolIndex;
    });
    proc->start(tool, args);
}

}
