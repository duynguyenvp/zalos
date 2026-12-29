// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QString>
#include <QtGlobal>

#include <atomic>
#include <functional>

namespace zcall {

struct EngineOptions {
    QString token;
    QString uiToken;
    QString keyFile;
    QString mediaMode{QStringLiteral("zrtc")};
    QString logDir;
    quint16 recvPort{29631};
    quint16 sendPort{29632};
    quint16 uiPort{0};
    bool sendUdp{false};
    bool verbose{false};
    bool group{false};
    bool noWindow{false};
};

int runEngineInProcess(const EngineOptions& options,
                       const std::atomic<bool>* stopRequested = nullptr,
                       const std::function<void()>& onReady = {},
                       bool installSignalHandlers = false);

}
