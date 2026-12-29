#include "../file_picker.h"

#include "fs/file_utils.h"
#include "../portal_request.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>

namespace Zalos::Core::Platform::Detail {

struct PortalFilterRule {
    uint type = 0;
    QString pattern;
};

struct PortalFilter {
    QString name;
    QList<PortalFilterRule> rules;
};

using PortalFilterList = QList<PortalFilter>;

QDBusArgument& operator<<(QDBusArgument& arg, const PortalFilterRule& rule) {
    arg.beginStructure();
    arg << rule.type << rule.pattern;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, PortalFilterRule& rule) {
    arg.beginStructure();
    arg >> rule.type >> rule.pattern;
    arg.endStructure();
    return arg;
}

QDBusArgument& operator<<(QDBusArgument& arg, const PortalFilter& filter) {
    arg.beginStructure();
    arg << filter.name << filter.rules;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, PortalFilter& filter) {
    arg.beginStructure();
    arg >> filter.name >> filter.rules;
    arg.endStructure();
    return arg;
}

}

Q_DECLARE_METATYPE(Zalos::Core::Platform::Detail::PortalFilterRule)
Q_DECLARE_METATYPE(Zalos::Core::Platform::Detail::PortalFilter)

namespace Zalos::Core::Platform {

namespace {

const QString kPortalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/desktop");

void registerPortalTypes() {
    static const bool done = [] {
        qDBusRegisterMetaType<Detail::PortalFilterRule>();
        qDBusRegisterMetaType<QList<Detail::PortalFilterRule>>();
        qDBusRegisterMetaType<Detail::PortalFilter>();
        qDBusRegisterMetaType<Detail::PortalFilterList>();
        return true;
    }();
    Q_UNUSED(done);
}

QString localPathOf(const QUrl& url) {
    if (url.isEmpty()) return {};
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

}

FilePicker::~FilePicker() {
    disconnectPortal();
    if (m_helper) {
        m_helper->disconnect(this);
        m_helper->kill();
        m_helper->deleteLater();
    }
}

bool FilePicker::openWithPortal() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    registerPortalTypes();

    const QString token = QStringLiteral("zalos%1_%2")
                              .arg(m_generation)
                              .arg(QRandomGenerator::global()->generate() & 0xffffff);
    m_requestPath = PortalRequest::objectPath(token);
    PortalRequest::listen(m_requestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));

    QVariantMap options{{QStringLiteral("handle_token"), token}, {QStringLiteral("modal"), true}};
    Detail::PortalFilterList filters;
    for (const Filter& f : parseNameFilters(m_nameFilters)) {
        Detail::PortalFilter pf;
        pf.name = f.name;
        for (const QString& p : f.patterns) pf.rules << Detail::PortalFilterRule{0u, p};
        filters << pf;
    }
    if (!filters.isEmpty()) options.insert(QStringLiteral("filters"), QVariant::fromValue(filters));

    QString method = QStringLiteral("OpenFile");
    if (m_fileMode == SaveFile) {
        method = QStringLiteral("SaveFile");
        const QString path = localPathOf(m_currentFile);
        if (!path.isEmpty()) {
            const QFileInfo fi(path);
            options.insert(QStringLiteral("current_name"), fi.fileName());
            if (QFileInfo(fi.absolutePath()).isDir()) {
                QByteArray folder = QFile::encodeName(fi.absolutePath());
                folder.append('\0');
                options.insert(QStringLiteral("current_folder"), folder);
            }
        }
    } else if (m_fileMode == OpenFiles) {
        options.insert(QStringLiteral("multiple"), true);
    } else if (m_fileMode == SelectFolder) {
        options.insert(QStringLiteral("directory"), true);
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(kPortalService, kPortalPath,
                                                      QStringLiteral("org.freedesktop.portal.FileChooser"), method);
    msg << QString() << m_title << options;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 5000), this);
    const quint64 gen = m_generation;
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, gen]() {
        watcher->deleteLater();
        if (gen != m_generation || !m_busy) return;
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            disconnectPortal();
            if (!Fs::FileUtils::sandboxed() && openWithHelper()) return;
            setBusy(false);
            notifyUnavailable();
            emit rejected();
            return;
        }
        const QString handle = reply.value().path();
        if (!handle.isEmpty() && handle != m_requestPath) {
            disconnectPortal();
            m_requestPath = handle;
            PortalRequest::listen(m_requestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));
        }
    });
    return true;
}

void FilePicker::onPortalResponse(uint response, const QVariantMap& results) {
    if (!m_busy) return;
    disconnectPortal();
    if (response != 0) {
        setBusy(false);
        emit rejected();
        return;
    }
    QList<QUrl> urls;
    for (const QString& uri : results.value(QStringLiteral("uris")).toStringList()) urls << QUrl(uri);
    finish(urls);
}

bool FilePicker::openWithHelper() {
    const QString zenity = QStandardPaths::findExecutable(QStringLiteral("zenity"));
    const QString kdialog = QStandardPaths::findExecutable(QStringLiteral("kdialog"));
    if (zenity.isEmpty() && kdialog.isEmpty()) return false;
    const QList<Filter> filters = parseNameFilters(m_nameFilters);
    const QString current = localPathOf(m_currentFile);
    auto* proc = new QProcess(this);
    m_helper = proc;
    proc->setProcessEnvironment(Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment()));
    if (!zenity.isEmpty()) {
        proc->setProgram(zenity);
        proc->setArguments(zenityArguments(m_fileMode, m_title, filters, current));
    } else {
        proc->setProgram(kdialog);
        proc->setArguments(kdialogArguments(m_fileMode, m_title, filters, current));
    }
    const quint64 gen = m_generation;
    connect(proc, &QProcess::finished, this, [this, proc, gen](int code, QProcess::ExitStatus status) {
        proc->deleteLater();
        if (gen != m_generation) return;
        if (status == QProcess::NormalExit && code == 0) {
            finish(urlsFromLines(proc->readAllStandardOutput()));
            return;
        }
        setBusy(false);
        emit rejected();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, gen](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || gen != m_generation) return;
        proc->deleteLater();
        setBusy(false);
        notifyUnavailable();
        emit rejected();
    });
    proc->start();
    return true;
}

void FilePicker::disconnectPortal() {
    if (m_requestPath.isEmpty()) return;
    PortalRequest::unlisten(m_requestPath, this, SLOT(onPortalResponse(uint,QVariantMap)));
    m_requestPath.clear();
}

}
