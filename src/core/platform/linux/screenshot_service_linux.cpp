#include "platform/screenshot_service.h"

#include "fs/file_utils.h"
#include "platform/portal_request.h"
#include "platform/storage_manager.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QUrl>

#include <memory>

namespace Zalos::Core::Platform {

void ScreenshotService::executeRegionCapture() {
    const quint64 token = m_captureToken;
    const QString tempPath = StorageManager::privateTempDir()
        + QStringLiteral("/zalos_shot_%1.png").arg(QDateTime::currentMSecsSinceEpoch());
    m_pendingTempFile = tempPath;

    auto runFileCapture = [this, token, tempPath](const QString& program, const QStringList& args, bool readStdout) {
        auto* proc = new QProcess(this);
        m_activeProcess = proc;
        proc->setProcessEnvironment(Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment()));
        auto settled = std::make_shared<bool>(false);
        connect(proc, &QProcess::errorOccurred, this, [this, proc, token, tempPath, settled](QProcess::ProcessError) {
            if (*settled) return;
            *settled = true;
            if (m_activeProcess == proc) m_activeProcess.clear();
            proc->deleteLater();
            QFile::remove(tempPath);
            if (m_pendingTempFile == tempPath) m_pendingTempFile.clear();
            if (!m_busy || token != m_captureToken) return;
            finishCaptureFailed(L(QStringLiteral("Không thể khởi chạy công cụ chụp màn hình"), QStringLiteral("Couldn't start screenshot tool")));
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, proc, token, tempPath, readStdout, settled](int exitCode, QProcess::ExitStatus status) {
            if (*settled) return;
            *settled = true;
            const QByteArray stdoutData = readStdout ? proc->readAllStandardOutput() : QByteArray();
            if (m_activeProcess == proc) m_activeProcess.clear();
            proc->deleteLater();

            QImage img;
            if (status == QProcess::NormalExit && exitCode == 0) {
                if (readStdout) {
                    img = QImage::fromData(stdoutData, "PNG");
                } else if (QFile::exists(tempPath) && QFileInfo(tempPath).size() > 0) {
                    img = QImage(tempPath);
                }
            }
            QFile::remove(tempPath);
            if (m_pendingTempFile == tempPath) m_pendingTempFile.clear();

            if (!m_busy || token != m_captureToken) return;
            if (status != QProcess::NormalExit || exitCode != 0) {
                finishCaptureFailed();
                return;
            }
            if (img.isNull() || img.width() <= 4 || img.height() <= 4) {
                finishCaptureFailed(L(QStringLiteral("Ảnh chụp màn hình không hợp lệ"), QStringLiteral("Captured screenshot is invalid")));
                return;
            }
            finishCaptureWithImage(img, QStringLiteral("region"));
        });
        proc->start(program, args);
    };

    const QString spectacle = QStandardPaths::findExecutable(QStringLiteral("spectacle"));
    if (!spectacle.isEmpty()) {
        runFileCapture(spectacle, {QStringLiteral("-r"), QStringLiteral("-b"), QStringLiteral("-n"), QStringLiteral("-o"), tempPath}, false);
        return;
    }

    const QString gnomeShot = QStandardPaths::findExecutable(QStringLiteral("gnome-screenshot"));
    if (!gnomeShot.isEmpty()) {
        runFileCapture(gnomeShot, {QStringLiteral("-a"), QStringLiteral("-f"), tempPath}, false);
        return;
    }

    const QString flameshot = QStandardPaths::findExecutable(QStringLiteral("flameshot"));
    if (!flameshot.isEmpty()) {
        m_pendingTempFile.clear();
        runFileCapture(flameshot, {QStringLiteral("gui"), QStringLiteral("--raw")}, true);
        return;
    }

    const QString grim = QStandardPaths::findExecutable(QStringLiteral("grim"));
    const QString slurp = QStandardPaths::findExecutable(QStringLiteral("slurp"));
    if (!grim.isEmpty() && !slurp.isEmpty()) {
        runFileCapture(QStringLiteral("sh"),
                       {QStringLiteral("-c"), QStringLiteral("geom=$(\"$1\") || exit 1; exec \"$2\" -g \"$geom\" \"$3\""),
                        QStringLiteral("sh"), slurp, grim, tempPath},
                       false);
        return;
    }

    const QString maim = QStandardPaths::findExecutable(QStringLiteral("maim"));
    if (!maim.isEmpty()) {
        runFileCapture(maim, {QStringLiteral("-s"), tempPath}, false);
        return;
    }

    m_pendingTempFile.clear();
    captureViaPortal();
}

void ScreenshotService::captureViaPortal() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (!tryScreenGrabFallback(L(QStringLiteral("Đã chụp toàn màn hình"), QStringLiteral("Captured full screen")))) {
            finishCaptureFailed(L(QStringLiteral("Không tìm thấy công cụ chụp màn hình (cài đặt spectacle, gnome-screenshot hoặc flameshot)"),
                                  QStringLiteral("No screenshot utility found (please install spectacle, gnome-screenshot, or flameshot)")));
        }
        return;
    }

    disconnectPortal();
    const QString token = QStringLiteral("zalos_shot_%1").arg(QDateTime::currentMSecsSinceEpoch());
    m_portalRequestPath = PortalRequest::objectPath(token);
    PortalRequest::listen(m_portalRequestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));

    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                      QStringLiteral("/org/freedesktop/portal/desktop"),
                                                      QStringLiteral("org.freedesktop.portal.Screenshot"),
                                                      QStringLiteral("Screenshot"));
    QVariantMap options{{QStringLiteral("interactive"), true}, {QStringLiteral("modal"), true}, {QStringLiteral("handle_token"), token}};
    msg << QString() << options;

    const quint64 captureToken = m_captureToken;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, captureToken](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (!m_busy || captureToken != m_captureToken) return;
        if (!w->isError()) {
            QDBusPendingReply<QDBusObjectPath> reply = *w;
            if (reply.isValid() && !reply.value().path().isEmpty()) {
                const QString actualPath = reply.value().path();
                if (actualPath != m_portalRequestPath) {
                    PortalRequest::unlisten(m_portalRequestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));
                    m_portalRequestPath = actualPath;
                    PortalRequest::listen(m_portalRequestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));
                }
            }
            return;
        }

        disconnectPortal();
        if (!tryScreenGrabFallback(L(QStringLiteral("Đã chụp toàn màn hình"), QStringLiteral("Captured full screen")))) {
            finishCaptureFailed(L(QStringLiteral("Không mở được công cụ chụp màn hình (hãy cài đặt spectacle, gnome-screenshot hoặc xdg-desktop-portal)"),
                                  QStringLiteral("Couldn't open screenshot tool (needs spectacle, gnome-screenshot, or xdg-desktop-portal)")));
        }
    });
}

void ScreenshotService::onPortalResponse(uint response, const QVariantMap& results) {
    disconnectPortal();
    if (!m_busy) return;
    if (response == 1) {
        finishCaptureFailed();
        return;
    }
    if (response != 0) {
        if (!tryScreenGrabFallback(L(QStringLiteral("Đã chụp toàn màn hình"), QStringLiteral("Captured full screen")))) {
            finishCaptureFailed(L(QStringLiteral("Không thể chụp màn hình"), QStringLiteral("Unable to capture screenshot")));
        }
        return;
    }
    const QString uri = results.value(QStringLiteral("uri")).toString();
    if (uri.isEmpty()) {
        finishCaptureFailed(L(QStringLiteral("Không nhận được ảnh chụp màn hình"), QStringLiteral("No screenshot image returned")));
        return;
    }
    const QUrl url(uri);
    const QString localPath = url.isLocalFile() ? url.toLocalFile() : uri;
    const QImage img(localPath);
    if (img.isNull() || img.width() <= 4 || img.height() <= 4) {
        finishCaptureFailed(L(QStringLiteral("Ảnh chụp màn hình không hợp lệ"), QStringLiteral("Captured screenshot is invalid")));
        return;
    }
    finishCaptureWithImage(img, QStringLiteral("region"));
}

void ScreenshotService::disconnectPortal() {
    if (m_portalRequestPath.isEmpty()) return;
    PortalRequest::unlisten(m_portalRequestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));
    m_portalRequestPath.clear();
}

}
