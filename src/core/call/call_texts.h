#pragma once

#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>

Q_MOC_INCLUDE("call_bridge.h")

namespace Zalos::Core::Call {

class CallBridge;

struct CallNotice {
    QString code;
    QString inviter;
    double count{0};
    double duration{0};
    QStringList names;
};

struct CallVideoTrouble {
    QString error;
    bool codecMissing{false};
    bool videoCall{false};
    bool noCamera{false};
    bool sharing{false};
};

QString callStatusText(const CallNotice& notice, bool english);
QString callPhaseText(const QString& phase, bool video, bool group, const CallNotice& status, bool english);
QString callNoticeText(const QString& phase, const CallNotice& notice, bool english);
QString callVideoNoteText(const CallVideoTrouble& trouble, bool english);

class CallTexts : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(CallTexts)
    Q_PROPERTY(Zalos::Core::Call::CallBridge* calls READ calls WRITE setCalls NOTIFY callsChanged FINAL)
    Q_PROPERTY(bool english READ english WRITE setEnglish NOTIFY englishChanged FINAL)
    Q_PROPERTY(bool ticking READ ticking WRITE setTicking NOTIFY tickingChanged FINAL)
    Q_PROPERTY(QString phaseText READ phaseText NOTIFY phaseTextChanged FINAL)
    Q_PROPERTY(QString noticeText READ noticeText NOTIFY noticeTextChanged FINAL)
    Q_PROPERTY(QString videoNoteText READ videoNoteText NOTIFY videoNoteTextChanged FINAL)
    Q_PROPERTY(QString durationText READ durationText NOTIFY durationTextChanged FINAL)

public:
    explicit CallTexts(QObject* parent = nullptr);
    ~CallTexts() override;

    CallBridge* calls() const;
    void setCalls(CallBridge* calls);
    bool english() const { return m_english; }
    void setEnglish(bool english);
    bool ticking() const { return m_ticking; }
    void setTicking(bool ticking);
    QString phaseText() const { return m_phaseText; }
    QString noticeText() const { return m_noticeText; }
    QString videoNoteText() const { return m_videoNoteText; }
    QString durationText() const { return m_durationText; }

signals:
    void callsChanged();
    void englishChanged();
    void tickingChanged();
    void phaseTextChanged();
    void noticeTextChanged();
    void videoNoteTextChanged();
    void durationTextChanged();

private:
    void refresh();
    void refreshDuration();

    QPointer<CallBridge> m_calls;
    bool m_english{true};
    QString m_phaseText;
    QString m_noticeText;
    QString m_videoNoteText;
    QString m_durationText;
    QTimer m_clock;
    bool m_ticking{true};
};

}
