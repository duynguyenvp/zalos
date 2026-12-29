#include "vulkan_probe.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

#include <cstdio>

namespace Zalos::Core::Platform::VulkanProbe {

QString cacheKey(const QString& platform) {
    QStringList parts{platform, qEnvironmentVariable("VK_ICD_FILENAMES"), qEnvironmentVariable("VK_DRIVER_FILES")};
    for (const QString& dir : {QStringLiteral("/usr/share/vulkan/icd.d"), QStringLiteral("/etc/vulkan/icd.d"),
                               QStringLiteral("/usr/local/share/vulkan/icd.d")}) {
        for (const QFileInfo& fi : QDir(dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
            parts << fi.fileName() + QLatin1Char('@') + QString::number(fi.lastModified().toSecsSinceEpoch())
                         + QLatin1Char(':') + QString::number(fi.size());
        }
    }
    return parts.join(QLatin1Char('|'));
}

int cachedVerdict(const QString& platform) {
    QSettings s;
    if (s.value(QStringLiteral("render/vulkanProbeKey")).toString() != cacheKey(platform)) return 0;
    return s.value(QStringLiteral("render/vulkanProbeOk")).toBool() ? 1 : -1;
}

void storeVerdict(const QString& platform, bool ok) {
    QSettings s;
    s.setValue(QStringLiteral("render/vulkanProbeKey"), cacheKey(platform));
    s.setValue(QStringLiteral("render/vulkanProbeOk"), ok);
    s.sync();
}

bool checkCached(const QString& platform, int timeoutMs) {
    const int cached = cachedVerdict(platform);
    if (cached != 0) return cached > 0;
    const bool ok = runSubprocess(platform, timeoutMs);
    storeVerdict(platform, ok);
    return ok;
}

int runCli(const char* platform) {
    const Result r = probe(QString::fromLocal8Bit(platform ? platform : ""));
    std::printf("vulkan: %s (%s)\n", r.ok ? "ok" : "unavailable", r.detail.toLocal8Bit().constData());
    std::fflush(stdout);
    return exitCodeFor(r.issue);
}

int exitCodeFor(Issue issue) {
    return issue == Issue::None ? 0 : 1 + static_cast<int>(issue);
}

Issue issueFromExitCode(int code) {
    if (code == 0) return Issue::None;
    for (const Issue issue : {Issue::LoaderMissing, Issue::DriverMissing, Issue::NoCapableGpu}) {
        if (code == exitCodeFor(issue)) return issue;
    }
    return Issue::CheckFailed;
}

}
