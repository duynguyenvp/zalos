#pragma once

#include <functional>
#include <optional>

#include <QString>
#include <QStringList>

#include "core/platform/render_profile.h"

class QCoreApplication;
class QGuiApplication;

namespace Zalos::App::Bootstrap {

struct LaunchOptions {
    bool testGui{false};
    bool startHidden{false};
    bool autostarted{false};
    std::optional<QString> tab;
    std::optional<QString> screenshotPath;
    int screenshotDelayMs{0};
    QStringList urls;

    bool diagnostic() const { return testGui || screenshotPath.has_value(); }
};

void configureInputMethod();
void setupMinimalPluginPath();
void configureBundledQtEnv();
void keepPrecompiledQml();
void migrateLegacySettings();
void markColdAnonymousMappings();
void sendOutputToLogFile();
Zalos::Core::Platform::RenderProfile chooseRenderer();
void installGracefulQuitOnTerm(QCoreApplication& app, const std::function<void()>& quitApp);
std::optional<int> runCommandLineTool(int& argc, char* argv[]);
bool staysOnTerminal(int argc, char* argv[]);
void describeApplication(QGuiApplication& app);
LaunchOptions readLaunchOptions(const QCoreApplication& app);
void scheduleLeftoverMountSweep(QCoreApplication& app);

}
