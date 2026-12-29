#include "../print_portal.h"

#include "fs/file_utils.h"
#include "../portal_request.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QtGlobal>

namespace Zalos::Core::Platform {

namespace {

const QString kPrintPortalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kObjectPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kPrintInterface = QStringLiteral("org.freedesktop.portal.Print");

QVariantMap toMap(const QVariant& value) {
    if (value.canConvert<QDBusArgument>()) return qdbus_cast<QVariantMap>(value.value<QDBusArgument>());
    return value.toMap();
}

}

void PrintPortal::print(const QImage& image, const QString& title) {
    if (busy() || image.isNull()) return;
    m_image = image;
    m_title = title;
    ++m_seq;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        printWithLp();
        return;
    }
    const QString token = beginRequest(SLOT(onPrepareResponse(uint,QVariantMap)));
    QDBusMessage msg = QDBusMessage::createMethodCall(kPrintPortalService, kObjectPath, kPrintInterface,
                                                      QStringLiteral("PreparePrint"));
    msg << QString() << m_title << QVariantMap() << QVariantMap()
        << QVariantMap{{QStringLiteral("handle_token"), token}, {QStringLiteral("modal"), true}};
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (QDBusPendingReply<QDBusObjectPath>(*w).isError()) {
            clearRequest();
            printWithLp();
        }
    });
}

void PrintPortal::onPrepareResponse(uint response, const QVariantMap& results) {
    clearRequest();
    if (response == 1) {
        finish(Result::Cancelled);
        return;
    }
    if (response != 0) {
        finish(Result::Failed);
        return;
    }
    const uint printToken = results.value(QStringLiteral("token")).toUInt();
    m_pdfPath = newPdfPath();
    if (!writePdf(m_image, m_pdfPath, m_title, toMap(results.value(QStringLiteral("page-setup"))))) {
        finish(Result::Failed);
        return;
    }
    QFile pdf(m_pdfPath);
    if (!pdf.open(QIODevice::ReadOnly)) {
        finish(Result::Failed);
        return;
    }
    const QDBusUnixFileDescriptor fd(pdf.handle());
    pdf.close();
    if (!fd.isValid()) {
        finish(Result::Failed);
        return;
    }

    const QString token = beginRequest(SLOT(onPrintResponse(uint,QVariantMap)));
    QDBusMessage msg = QDBusMessage::createMethodCall(kPrintPortalService, kObjectPath, kPrintInterface, QStringLiteral("Print"));
    msg << QString() << m_title << QVariant::fromValue(fd)
        << QVariantMap{{QStringLiteral("handle_token"), token},
                       {QStringLiteral("token"), printToken},
                       {QStringLiteral("modal"), true}};
    auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        if (QDBusPendingReply<QDBusObjectPath>(*w).isError()) {
            clearRequest();
            finish(Result::Failed);
        }
    });
}

void PrintPortal::onPrintResponse(uint response, const QVariantMap&) {
    clearRequest();
    finish(response == 0 ? Result::Sent : response == 1 ? Result::Cancelled : Result::Failed);
}

void PrintPortal::printWithLp() {
    const QString lp = QStandardPaths::findExecutable(QStringLiteral("lp"));
    if (lp.isEmpty()) {
        finish(Result::NoPrinter);
        return;
    }
    m_pdfPath = newPdfPath();
    if (!writePdf(m_image, m_pdfPath, m_title, {})) {
        finish(Result::Failed);
        return;
    }
    m_lp = new QProcess(this);
    m_lp->setProgram(lp);
    m_lp->setArguments({QStringLiteral("-t"), m_title, QStringLiteral("--"), m_pdfPath});
    m_lp->setProcessEnvironment(Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment()));
    m_lp->setStandardInputFile(QProcess::nullDevice());
    connect(m_lp, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        const QString err = QString::fromLocal8Bit(m_lp->readAllStandardError()).trimmed();
        m_lp->deleteLater();
        m_lp = nullptr;
        if (status == QProcess::NormalExit && exitCode == 0) {
            finish(Result::Sent);
            return;
        }
        qWarning().noquote() << "[zalos] lp failed:" << err.left(300);
        finish(classifyLpFailure(err));
    });
    connect(m_lp, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_lp) return;
        m_lp->deleteLater();
        m_lp = nullptr;
        finish(Result::NoPrinter);
    });
    m_lp->start();
}

}
