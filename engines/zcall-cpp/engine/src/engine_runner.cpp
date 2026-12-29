// SPDX-License-Identifier: BSD-3-Clause
#include "engine_runner.h"

#include "call_ui.h"
#include "call_window.h"
#include "engine_core.h"
#include "ipc_link.h"
#include "log.h"
#include "stub_media.h"
#include "ui_client.h"
#include "zrtc_media.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QSocketNotifier>
#include <QTimer>

#include <csignal>
#include <cstdio>
#include <memory>
#ifdef __unix__
#include <fcntl.h>
#include <unistd.h>
#endif

namespace zcall {

namespace {

#ifdef __unix__
int g_sigFd[2]{-1, -1};

void handleExitSignal(int) {
    if (g_sigFd[1] < 0) return;
    const char b = 1;
    const ssize_t ignored = ::write(g_sigFd[1], &b, 1);
    (void)ignored;
}
#endif

}

int runEngineInProcess(const EngineOptions& options,
                       const std::atomic<bool>* stopRequested,
                       const std::function<void()>& onReady,
                       bool installSignalHandlers) {
    if (options.token.isEmpty()) {
        std::fputs("need ZCALL_TOKEN\n", stderr);
        return 2;
    }
    if (options.keyFile.isEmpty()) {
        std::fputs("need --key-file <PATH> (base64 transport key written by zalos)\n", stderr);
        return 2;
    }

    QString keyError;
    const auto key = loadKey(options.keyFile, &keyError);
    if (!key) {
        std::fprintf(stderr, "%s\n", qPrintable(keyError));
        return 1;
    }

    if (!options.logDir.isEmpty()) {
        Log::openFile(options.logDir);
    } else {
        Log::setSink(nullptr);
    }
    zlog(QStringLiteral("start: media=%1 sendUdp=%2 group=%3 ports %4/%5")
             .arg(options.mediaMode)
             .arg(options.sendUdp ? QStringLiteral("true") : QStringLiteral("false"))
             .arg(options.group ? QStringLiteral("true") : QStringLiteral("false"))
             .arg(options.recvPort)
             .arg(options.sendPort));

    std::unique_ptr<CallUi> ui;
    if (options.noWindow) {
        ui = std::make_unique<HeadlessUi>();
    } else {
        if (options.uiPort && !options.uiToken.isEmpty()) {
            ui = std::make_unique<ElectronCallUi>(options.uiPort, options.uiToken);
        } else {
            ui = std::make_unique<CallWindow>();
        }
    }

    std::unique_ptr<MediaBackend> media;
    if (options.mediaMode == QLatin1String("stub")) media = std::make_unique<StubMedia>();
    else media = std::make_unique<ZrtcMedia>(options.sendUdp);

    QEventLoop loop;
    bool exiting = false;
    IpcLink* ipcPtr = nullptr;
    EngineCore core([&ipcPtr](const QJsonObject& frame) {
        if (ipcPtr) ipcPtr->emitFrame(frame);
    }, media.get(), ui.get(), options.group);

    auto requestExit = [&core, &loop, &exiting](int delayMs) {
        if (exiting) return;
        exiting = true;
        core.hangup(QStringLiteral("engine-exit"));
        QTimer::singleShot(delayMs, &loop, [&loop]() { loop.exit(0); });
    };

    IpcLink::Ports ports;
    ports.recv = options.recvPort;
    ports.send = options.sendPort;
    ports.token = options.token;
    ports.key = *key;
    ports.verbose = options.verbose;
    IpcLink ipc(ports);
    ipcPtr = &ipc;
    ipc.setOnFrame([&core](const QJsonObject& f) { core.onZaloFrame(f); });
    ipc.setOnReady([&core, &onReady]() {
        core.start();
        if (onReady) onReady();
    });
    ipc.setOnClosed([&requestExit](const QString&) {
        requestExit(300);
    });
    ipc.connectAll();

    QTimer stopTimer;
    if (stopRequested) {
        stopTimer.setInterval(50);
        QObject::connect(&stopTimer, &QTimer::timeout, &loop, [stopRequested, &stopTimer, &requestExit]() {
            if (stopRequested->load(std::memory_order_acquire)) {
                stopTimer.stop();
                requestExit(250);
            }
        });
        stopTimer.start();
    }

#ifdef __unix__
    QSocketNotifier* sigNotifier = nullptr;
    if (installSignalHandlers) {
#ifdef __linux__
        const bool pipeOk = ::pipe2(g_sigFd, O_NONBLOCK | O_CLOEXEC) == 0;
#else
        const bool pipeOk = ::pipe(g_sigFd) == 0;
        if (pipeOk) {
            ::fcntl(g_sigFd[0], F_SETFL, O_NONBLOCK);
            ::fcntl(g_sigFd[1], F_SETFL, O_NONBLOCK);
        }
#endif
        if (pipeOk) {
            std::signal(SIGINT, handleExitSignal);
            std::signal(SIGTERM, handleExitSignal);
            sigNotifier = new QSocketNotifier(g_sigFd[0], QSocketNotifier::Read, &loop);
            QObject::connect(sigNotifier, &QSocketNotifier::activated, &loop, [sigNotifier, &requestExit]() {
                sigNotifier->setEnabled(false);
                char buf[32];
                while (::read(g_sigFd[0], buf, sizeof(buf)) > 0) {}
                requestExit(250);
            });
        }
    }
#else
    Q_UNUSED(installSignalHandlers);
#endif

    const int code = loop.exec();
    ipcPtr = nullptr;
#ifdef __unix__
    if (installSignalHandlers) {
        if (g_sigFd[0] >= 0) ::close(g_sigFd[0]);
        if (g_sigFd[1] >= 0) ::close(g_sigFd[1]);
        g_sigFd[0] = g_sigFd[1] = -1;
    }
#endif
    return code;
}

}
