#include "app/app_bootstrap.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QPixmapCache>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>

#include <cstdio>
#include <iostream>

#include "core/base/memory_tuning.h"
#include "core/fs/file_utils.h"
#include "core/network/deep_link.h"
#include "core/network/protocol_health_check.h"
#include "core/platform/dependency_report.h"
#include "core/platform/leftover_mounts.h"
#include "core/platform/os_runtime.h"
#include "core/platform/vulkan_probe.h"

namespace Zalos::App::Bootstrap {

namespace OsRuntime = Zalos::Core::Platform::OsRuntime;

namespace {

bool hasInputContextPlugin(const QString& key) {
    QStringList dirs;
    dirs << QLibraryInfo::path(QLibraryInfo::PluginsPath);
    const QString extra = qEnvironmentVariable("QT_PLUGIN_PATH");
    if (!extra.isEmpty()) {
        dirs << extra.split(QDir::listSeparator(), Qt::SkipEmptyParts);
    }
    for (const QString& dir : dirs) {
        const QDir icDir(dir + "/platforminputcontexts");
        if (!icDir.entryList({"*" + key + "*platforminputcontext*"}, QDir::Files).isEmpty()) {
            return true;
        }
    }
    return false;
}

bool sessionBusHasName(const QString& name) {
    return OsRuntime::hasInputMethodService(name);
}

void ensureSymlink(const QString& target, const QString& linkPath) {
    const QFileInfo info(linkPath);
    if (info.isSymLink()) {
        if (QFileInfo::exists(info.symLinkTarget())) return;
        QFile::remove(linkPath);
    } else if (info.exists()) {
        return;
    }
    QFile::link(target, linkPath);
}

}

void configureInputMethod() {
    const QString forced = qEnvironmentVariable("ZALOS_IM_MODULE");
    if (!forced.isEmpty()) {
        if (forced == "native" || forced == "none") {
            qunsetenv("QT_IM_MODULE");
        } else {
            qputenv("QT_IM_MODULE", forced.toUtf8());
        }
        return;
    }

    const QString current = qEnvironmentVariable("QT_IM_MODULE").toLower();
    if (!current.isEmpty() && current != "ibus" && current != "fcitx" && current != "fcitx5" && current != "wayland") return;
    const bool hasFcitxPlugin = hasInputContextPlugin("fcitx");
    const bool hasIbusPlugin = hasInputContextPlugin("ibus");
    bool procFcitx = false;
    bool procIbus = false;
    OsRuntime::scanRunningInputMethods(procFcitx, procIbus);
    std::optional<bool> fcitxKnown;
    std::optional<bool> ibusKnown;
    const auto fcitxRunning = [&]() {
        if (!fcitxKnown)
            fcitxKnown = procFcitx || sessionBusHasName("org.fcitx.Fcitx5") || sessionBusHasName("org.freedesktop.portal.Fcitx");
        return *fcitxKnown;
    };
    const auto ibusRunning = [&]() {
        if (!ibusKnown)
            ibusKnown = procIbus || sessionBusHasName("org.freedesktop.IBus") || sessionBusHasName("org.freedesktop.portal.IBus");
        return *ibusKnown;
    };

    if ((current == "ibus" && hasIbusPlugin && ibusRunning())
        || ((current == "fcitx" || current == "fcitx5") && hasFcitxPlugin && fcitxRunning())) {
        return;
    }

    QString chosen;
    if (hasFcitxPlugin && fcitxRunning()) {
        chosen = "fcitx";
    } else if (hasIbusPlugin && (ibusRunning() || fcitxRunning())) {
        chosen = "ibus";
    }

    if (chosen.isEmpty()) {
        if (!current.isEmpty() && current != "wayland") qunsetenv("QT_IM_MODULE");
        return;
    }

    qputenv("QT_IM_MODULE", chosen.toUtf8());
    qputenv("XMODIFIERS", QByteArray("@im=") + (fcitxRunning() ? "fcitx" : "ibus"));
    if (chosen == "ibus" && fcitxRunning() && (!ibusRunning() || sessionBusHasName("org.freedesktop.portal.IBus"))) {
        qputenv("IBUS_USE_PORTAL", "1");
    }
    if (QFile::exists("/.flatpak-info") || QFile::exists("/run/.containerenv") || QFile::exists("/.dockerenv")) {
        qputenv("IBUS_USE_PORTAL", "1");
    }
}

void setupMinimalPluginPath() {
    if (qEnvironmentVariableIsSet("ZALOS_BUNDLED_QT")) {
        const QString bundledPlugins = qEnvironmentVariable("QT_PLUGIN_PATH");
        if (!bundledPlugins.isEmpty()) {
            QCoreApplication::setLibraryPaths(bundledPlugins.split(QDir::listSeparator(), Qt::SkipEmptyParts));
        }
        return;
    }

    QStringList srcDirs;
    const QString systemPlugins = QLibraryInfo::path(QLibraryInfo::PluginsPath);
    if (!systemPlugins.isEmpty() && QFileInfo::exists(systemPlugins)) {
        srcDirs << systemPlugins;
    }
    const QString extraPlugins = qEnvironmentVariable("QT_PLUGIN_PATH");
    if (!extraPlugins.isEmpty()) {
        for (const QString& dir : extraPlugins.split(QDir::listSeparator(), Qt::SkipEmptyParts)) {
            if (QFileInfo::exists(dir) && !srcDirs.contains(dir)) srcDirs << dir;
        }
    }
    if (srcDirs.isEmpty()) return;

    QString runtimeBase = qEnvironmentVariable("XDG_RUNTIME_DIR");
    bool usingTempFallback = false;
    if (runtimeBase.isEmpty() || !QFileInfo::exists(runtimeBase)) {
        runtimeBase = QDir::tempPath();
        usingTempFallback = true;
    }
    const quint64 selfUid = OsRuntime::currentUserId();
    const QString uidStr = QString::number(selfUid);
    const QString runtimeDir = runtimeBase + QStringLiteral("/zalos-qt-plugins-%1-%2")
                                                 .arg(uidStr, QString::fromLatin1(qVersion()));
    QDir root(runtimeDir);
    if (!root.exists() && !root.mkpath(QStringLiteral("."))) return;
    if (usingTempFallback) {
        if (!OsRuntime::verifyDirOwner(runtimeDir, selfUid)) return;
        QFile::setPermissions(runtimeDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    const QSet<QString> allowedImagePlugins{
        QStringLiteral("libqjpeg.so"),
        QStringLiteral("libqgif.so"),
        QStringLiteral("libqwebp.so"),
        QStringLiteral("libqsvg.so"),
        QStringLiteral("libqico.so"),
        QStringLiteral("kimg_jxl.so"),
        QStringLiteral("libqjxl.so")
    };

    auto syncFilteredDir = [&](const QString& subName, const QSet<QString>& allowed) {
        QDir subDir(runtimeDir + QLatin1Char('/') + subName);
        if (!subDir.exists() && !subDir.mkpath(QStringLiteral("."))) return;
        for (const QFileInfo& entry : subDir.entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
            if (!allowed.contains(entry.fileName()) || (entry.isSymLink() && !QFileInfo::exists(entry.symLinkTarget()))) {
                QFile::remove(entry.absoluteFilePath());
            }
        }
        for (const QString& base : srcDirs) {
            const QDir srcSub(base + QLatin1Char('/') + subName);
            if (!srcSub.exists()) continue;
            for (const QFileInfo& f : srcSub.entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) {
                if (allowed.contains(f.fileName())) {
                    ensureSymlink(f.absoluteFilePath(), subDir.filePath(f.fileName()));
                }
            }
        }
    };

    syncFilteredDir(QStringLiteral("imageformats"), allowedImagePlugins);

    for (const QFileInfo& entry : root.entryInfoList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        if (entry.isSymLink() && !QFileInfo::exists(entry.symLinkTarget())) {
            QFile::remove(entry.absoluteFilePath());
        }
    }

    for (const QString& base : srcDirs) {
        const QDir src(base);
        for (const QFileInfo& sub : src.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString name = sub.fileName();
            if (name == QLatin1String("styles") || name == QLatin1String("imageformats")
                || name == QLatin1String("platformthemes")) {
                continue;
            }
            ensureSymlink(sub.absoluteFilePath(), root.filePath(name));
        }
    }

    qputenv("QT_PLUGIN_PATH", runtimeDir.toUtf8());
    QCoreApplication::setLibraryPaths({runtimeDir});
}

void configureBundledQtEnv() {
    const QString exeDir = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalPath();
    if (exeDir.isEmpty()) return;
    const QStringList candidates{
        QDir::cleanPath(exeDir + QStringLiteral("/../lib/zalos/qt6")),
        QDir::cleanPath(exeDir + QStringLiteral("/../lib64/zalos/qt6")),
        QDir::cleanPath(exeDir + QStringLiteral("/../lib/qt6-fallback")),
    };
    for (const QString& cand : candidates) {
        if (!QFileInfo::exists(cand + QStringLiteral("/plugins/platforms"))) continue;
        qputenv("ZALOS_BUNDLED_QT", "1");
        qputenv("QT_PLUGIN_PATH", (cand + QStringLiteral("/plugins")).toUtf8());
        const QString qmlDir = cand + QStringLiteral("/qml");
        qputenv("QML_IMPORT_PATH", qmlDir.toUtf8());
        qputenv("QML2_IMPORT_PATH", qmlDir.toUtf8());
        QCoreApplication::setLibraryPaths({cand + QStringLiteral("/plugins")});
        return;
    }
}

void keepPrecompiledQml() {
#ifdef ZALOS_QML_SOURCES_DISCARDED
    qunsetenv("QML_DISABLE_DISK_CACHE");
    if (!qEnvironmentVariableIsSet("QML_DISK_CACHE")) return;
    QByteArray options = qgetenv("QML_DISK_CACHE");
    if (options.split(',').contains(QByteArrayLiteral("aot"))) return;
    if (!options.isEmpty()) options.append(',');
    qputenv("QML_DISK_CACHE", options.append("aot"));
#endif
}

void migrateLegacySettings() {
    QSettings current;
    if (current.value(QStringLiteral("migration/fromZalosApp")).toBool()) return;
    QSettings legacy(QStringLiteral("Zalos"), QStringLiteral("ZalosApp"));
    for (const QString& key : legacy.allKeys()) {
        if (!current.contains(key)) current.setValue(key, legacy.value(key));
    }
    current.setValue(QStringLiteral("migration/fromZalosApp"), true);
}

void markColdAnonymousMappings() {
    OsRuntime::markColdAnonymousMappings();
}

void sendOutputToLogFile() {
    const QString logDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("logs");
    QDir().mkpath(logDir);
    const QString logFile = QDir(logDir).filePath("zalos.log");
    if (QFileInfo(logFile).size() > 2 * 1024 * 1024) {
        const QString backup = logFile + QStringLiteral(".1");
        QFile::remove(backup);
        QFile::rename(logFile, backup);
    }
    const QByteArray logPath = logFile.toLocal8Bit();
    if (std::freopen(logPath.constData(), "a", stdout)) std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (std::freopen(logPath.constData(), "a", stderr)) std::setvbuf(stderr, nullptr, _IOLBF, 0);
    QFile::setPermissions(logFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

Zalos::Core::Platform::RenderProfile chooseRenderer() {
    using Zalos::Core::Platform::RenderProfile;
    const QByteArray userRhiBackend = qgetenv("QSG_RHI_BACKEND");
    const QByteArray userQuickBackend = qgetenv("QT_QUICK_BACKEND");
    RenderProfile::Inputs renderInputs = RenderProfile::probeSystem();
    RenderProfile renderProfile = RenderProfile::decide(renderInputs);
    if (renderProfile.guarded() && renderProfile.backend == RenderProfile::Backend::Vulkan && userRhiBackend.isEmpty()
        && userQuickBackend.isEmpty()
        && !Zalos::Core::Platform::VulkanProbe::checkCached(renderInputs.wayland ? QStringLiteral("wayland")
                                                                                   : QStringLiteral("xcb"), 5000)) {
        renderInputs.vulkanProbeFailed = true;
        if (renderInputs.backendChoice == QLatin1String("vulkan")) Zalos::Core::Platform::RenderGuard::recordVulkanUnavailable();
        renderProfile = RenderProfile::decide(renderInputs);
    }
    renderProfile.apply();
    std::cerr << "[zalos] renderer: " << RenderProfile::backendName(renderProfile.backend).toStdString()
              << " (" << renderProfile.reason.toStdString() << ")";
    if (!userQuickBackend.isEmpty()) std::cerr << " [overridden by QT_QUICK_BACKEND=" << userQuickBackend.constData() << "]";
    else if (!userRhiBackend.isEmpty()) std::cerr << " [overridden by QSG_RHI_BACKEND=" << userRhiBackend.constData() << "]";
    std::cerr << std::endl;
    if (const QString allocator = Zalos::Core::allocatorReport(); !allocator.isEmpty()) {
        std::cerr << "[zalos] allocator: " << allocator.toStdString() << std::endl;
    }
    if (renderProfile.guarded() && userRhiBackend.isEmpty() && userQuickBackend.isEmpty()) {
        Zalos::Core::Platform::RenderGuard::armRenderCrashMarker(Zalos::Core::Platform::RenderGuard::crashMarkerPath(),
                                                                 renderProfile.backend);
    }
    return renderProfile;
}

void installGracefulQuitOnTerm(QCoreApplication& app, const std::function<void()>& quitApp) {
    OsRuntime::installGracefulQuitOnTerm(&app, quitApp);
}

std::optional<int> runCommandLineTool(int& argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) != "--check-deps") continue;
        if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication probe(argc, argv);
        return Zalos::Core::Platform::DependencyReport::run();
    }
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) != "--api-check") continue;
        QCoreApplication check(argc, argv);
        return Zalos::Core::Network::ProtocolHealth::run();
    }
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) != "--probe-vulkan") continue;
        return Zalos::Core::Platform::VulkanProbe::runCli(i + 1 < argc ? argv[i + 1] : "");
    }
    return std::nullopt;
}

bool staysOnTerminal(int argc, char* argv[]) {
    bool foregroundRun = qEnvironmentVariableIsSet("ZALOS_DEBUG");
    for (int i = 1; i < argc && !foregroundRun; ++i) {
        const QByteArray a(argv[i]);
        foregroundRun = a == "--debug" || a == "--test-gui" || a.startsWith("--screenshot")
                        || a == "-h" || a == "--help" || a == "--version" || a == "-v";
    }
    return foregroundRun;
}

void describeApplication(QGuiApplication& app) {
    app.setApplicationName("Zalos");
    app.setOrganizationName("Zalos");
    app.setApplicationVersion(QStringLiteral(ZALOS_APP_VERSION));
    app.setDesktopFileName(QFile::exists(QStringLiteral("/.flatpak-info"))
                               ? QStringLiteral("io.github.cpfriend1721994.zalos")
                               : QStringLiteral("zalos"));
    app.setWindowIcon(QIcon(":/Zalos/assets/icons/zalos.svg"));
    QPixmapCache::setCacheLimit(4096);
}

LaunchOptions readLaunchOptions(const QCoreApplication& app) {
    QCommandLineParser parser;
    parser.setApplicationDescription("Zalos - Native Qt6 (C++/QML) messaging client for Zalo on Linux");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption testGuiOption("test-gui", "Run headless GUI sanity check and exit automatically.");
    parser.addOption(testGuiOption);
    QCommandLineOption tabOption("tab", "Select default navigation tab (messages, contacts, cloud).", "name");
    parser.addOption(tabOption);
    QCommandLineOption screenshotOption("screenshot", "Render the main window to an image file and exit (headless verification).", "path");
    parser.addOption(screenshotOption);
    QCommandLineOption screenshotDelayOption("screenshot-delay", "Delay in milliseconds before capturing the screenshot (default 2500).", "ms", "2500");
    parser.addOption(screenshotDelayOption);
    QCommandLineOption hiddenOption("hidden", "Start hidden in the system tray.");
    parser.addOption(hiddenOption);
    QCommandLineOption autostartOption("autostart", "Launched by the desktop's autostart entry (honours \"start minimized\").");
    parser.addOption(autostartOption);
    QCommandLineOption debugOption("debug", "Keep logs on the terminal and let Ctrl+C quit (default: detach, log to file).");
    parser.addOption(debugOption);
    QCommandLineOption forceSyncV2Option("force-sync-v2", "Debug: use phone history Sync v2 directly (same as ZALOS_FORCE_SYNC_V2=1).");
    parser.addOption(forceSyncV2Option);
    parser.addPositionalArgument("url", "zalo:// or zalo.me link to open.", "[url...]");
    parser.process(app);

    LaunchOptions options;
    for (const QString& arg : parser.positionalArguments()) {
        if (Zalos::Core::Network::DeepLink::isLaunchUrl(arg)) options.urls << arg;
    }
    options.testGui = parser.isSet(testGuiOption);
    options.startHidden = parser.isSet(hiddenOption);
    options.autostarted = parser.isSet(autostartOption);
    if (parser.isSet(tabOption)) options.tab = parser.value(tabOption);
    if (parser.isSet(screenshotOption)) options.screenshotPath = parser.value(screenshotOption);
    options.screenshotDelayMs = parser.value(screenshotDelayOption).toInt();
    return options;
}

void scheduleLeftoverMountSweep(QCoreApplication& app) {
    using Zalos::Core::Platform::LeftoverMounts;
    if (Zalos::Core::Fs::FileUtils::trustedAppImagePath().isEmpty()) return;
    QTimer::singleShot(LeftoverMounts::kCheckDelayMs, &app, []() {
        QThreadPool::globalInstance()->start([ownAppDir = QDir::cleanPath(qEnvironmentVariable("APPDIR"))]() {
            const int released = LeftoverMounts::release(ownAppDir);
            if (released > 0) std::cerr << "[zalos] released leftover AppImage mounts: " << released << std::endl;
        });
    });
}

}
