// SPDX-License-Identifier: BSD-3-Clause
#include "engine_runner.h"

#include <QCoreApplication>
#include <QStringList>

#include <csignal>
#ifdef __linux__
#include <sys/prctl.h>
#include <unistd.h>
#endif

using namespace zcall;

int main(int argc, char** argv) {
#ifdef __linux__
    ::prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    auto has = [&args](const QString& name) { return args.contains(QStringLiteral("--") + name); };
    auto opt = [&args](const QString& name, const QString& fallback) {
        const int i = args.indexOf(QStringLiteral("--") + name);
        return i >= 0 && i + 1 < args.size() ? args.at(i + 1) : fallback;
    };

    auto secret = [](const char* env) {
        QString value = qEnvironmentVariable(env);
        qunsetenv(env);
        return value;
    };

    EngineOptions options;
    options.token = secret("ZCALL_TOKEN");
    options.uiToken = secret("ZCALL_UI_TOKEN");
    options.keyFile = opt(QStringLiteral("key-file"), QString());
    options.recvPort = quint16(opt(QStringLiteral("recv"), QStringLiteral("29631")).toUInt());
    options.sendPort = quint16(opt(QStringLiteral("send"), QStringLiteral("29632")).toUInt());
    options.mediaMode = opt(QStringLiteral("media"), QStringLiteral("zrtc"));
    options.sendUdp = has(QStringLiteral("send-udp"));
    options.verbose = has(QStringLiteral("verbose")) || !qEnvironmentVariable("ZCALL_VERBOSE").isEmpty();
    options.group = has(QStringLiteral("group"));
    options.logDir = opt(QStringLiteral("log-dir"), QString());
    options.noWindow = has(QStringLiteral("no-window"));
    options.uiPort = quint16(opt(QStringLiteral("ui-port"), QStringLiteral("0")).toUInt());

    return runEngineInProcess(options, nullptr, {}, true);
}
