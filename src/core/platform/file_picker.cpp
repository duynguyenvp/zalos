#include "file_picker.h"

#include "fs/file_utils.h"

#include <QDir>
#include <QRegularExpression>

namespace Zalos::Core::Platform {

namespace {

std::function<void()>& unavailableHandler() {
    static std::function<void()> handler;
    return handler;
}

}

FilePicker::FilePicker(QObject* parent)
    : QObject(parent) {}

void FilePicker::setTitle(const QString& title) {
    if (title == m_title) return;
    m_title = title;
    emit titleChanged();
}

void FilePicker::setNameFilters(const QStringList& filters) {
    if (filters == m_nameFilters) return;
    m_nameFilters = filters;
    emit nameFiltersChanged();
}

void FilePicker::setFileMode(FileMode mode) {
    if (mode == m_fileMode) return;
    m_fileMode = mode;
    emit fileModeChanged();
}

void FilePicker::setCurrentFile(const QUrl& file) {
    if (file == m_currentFile) return;
    m_currentFile = file;
    emit currentFileChanged();
}

void FilePicker::setUnavailableHandler(std::function<void()> handler) {
    unavailableHandler() = std::move(handler);
}

void FilePicker::notifyUnavailable() {
    if (const auto& handler = unavailableHandler()) handler();
}

void FilePicker::setBusy(bool busy) {
    if (busy == m_busy) return;
    m_busy = busy;
    emit busyChanged();
}

QList<FilePicker::Filter> FilePicker::parseNameFilters(const QStringList& nameFilters) {
    static const QRegularExpression re(QStringLiteral(R"(^\s*(.*?)\s*\(([^()]*)\)\s*$)"));
    QList<Filter> out;
    for (const QString& entry : nameFilters) {
        Filter filter;
        const QRegularExpressionMatch m = re.match(entry);
        const QString patterns = m.hasMatch() ? m.captured(2) : entry;
        filter.name = entry.trimmed();
        for (QString p : patterns.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            if (p == QLatin1String("*.*")) p = QStringLiteral("*");
            if (!filter.patterns.contains(p)) filter.patterns << p;
        }
        if (filter.patterns.isEmpty()) filter.patterns << QStringLiteral("*");
        out << filter;
    }
    return out;
}

QList<QUrl> FilePicker::urlsFromLines(const QByteArray& output) {
    QList<QUrl> urls;
    for (const QString& line : QString::fromLocal8Bit(output).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString path = line.trimmed();
        if (!path.isEmpty()) urls << QUrl::fromLocalFile(path);
    }
    return urls;
}

QStringList FilePicker::zenityArguments(FileMode mode, const QString& title, const QList<Filter>& filters,
                                        const QString& currentPath) {
    QStringList args{QStringLiteral("--file-selection")};
    if (!title.isEmpty()) args << QStringLiteral("--title=") + title;
    if (mode == OpenFiles) args << QStringLiteral("--multiple") << QStringLiteral("--separator=\n");
    if (mode == SaveFile) args << QStringLiteral("--save") << QStringLiteral("--confirm-overwrite");
    if (mode == SelectFolder) args << QStringLiteral("--directory");
    if (!currentPath.isEmpty()) args << QStringLiteral("--filename=") + currentPath;
    for (const Filter& f : filters) args << QStringLiteral("--file-filter=%1 | %2").arg(f.name, f.patterns.join(QLatin1Char(' ')));
    return args;
}

QStringList FilePicker::kdialogArguments(FileMode mode, const QString& title, const QList<Filter>& filters,
                                         const QString& currentPath) {
    QStringList filterLines;
    for (const Filter& f : filters) filterLines << f.patterns.join(QLatin1Char(' ')) + QLatin1Char('|') + f.name;
    QStringList args;
    if (!title.isEmpty()) args << QStringLiteral("--title") << title;
    if (mode == SaveFile) {
        args << QStringLiteral("--getsavefilename");
    } else if (mode == SelectFolder) {
        args << QStringLiteral("--getexistingdirectory") << (currentPath.isEmpty() ? QDir::homePath() : currentPath);
        return args;
    } else {
        args << QStringLiteral("--getopenfilename");
        if (mode == OpenFiles) args << QStringLiteral("--multiple") << QStringLiteral("--separate-output");
    }
    args << (currentPath.isEmpty() ? QDir::homePath() : currentPath);
    if (!filterLines.isEmpty()) args << filterLines.join(QLatin1Char('\n'));
    return args;
}

void FilePicker::open() {
    if (m_busy) return;
    ++m_generation;
    setBusy(true);
    if (openWithPortal()) return;
    if (!Fs::FileUtils::sandboxed() && openWithHelper()) return;
    setBusy(false);
    notifyUnavailable();
    emit rejected();
}

void FilePicker::finish(const QList<QUrl>& urls) {
    setBusy(false);
    if (urls.isEmpty()) {
        emit rejected();
        return;
    }
    m_selectedFiles = urls;
    emit selectionChanged();
    emit accepted();
}

}
