// SPDX-License-Identifier: BSD-3-Clause
#include "zrtc_media.h"
#include "zrtc_media_internal.h"

#include "js.h"
#include "log.h"
#include "wire/zrtp_packet.h"

#include <QJsonArray>
#include <QTimer>

#include <cmath>

namespace zcall {

using namespace media_internal;

void ZrtcMedia::prepareGroup(int i, std::function<void(std::optional<InitReply>)> done) {
    const QString forced = qEnvironmentVariable("ZCALL_GROUP_INIT_LAYOUT");
    const QStringList layouts = forced.isEmpty() ? kGroupInitLayouts : QStringList{forced};
    if (i >= layouts.size() || !m_active) {
        done(std::nullopt);
        return;
    }
    m_replies.clear();
    const QString layout = layouts[i];
    const QByteArray packet = buildGroupInitZrtpPacket(m_params.host, u32mod(m_params.localUid), m_params.sessId.toUtf8(), true,
                                                       u32mod(m_params.callId), u32mod(m_params.hostCall), layout);
    initZrtp(packet, [this, i, done, layout, layouts](std::optional<InitReply> best) {
        if (best) {
            zlog(QStringLiteral("media: group InitZRTP accepted with layout \"%1\"").arg(layout));
            done(best);
            return;
        }
        if (m_refused.isEmpty()) {
            done(std::nullopt);
            return;
        }
        zlog(QStringLiteral("media: group InitZRTP layout \"%1\" refused").arg(layout));
        prepareGroup(i + 1, done);
    });
}


void ZrtcMedia::noteVideoMember(uint32_t ssrc) {
    if (!ssrc || ssrc == u32mod(m_params.localUid)) return;
    if (m_vidWanted.contains(ssrc)) return;
    m_vidWanted.insert(ssrc);
    sendVidQual();
}

int ZrtcMedia::qualityIdFor(uint32_t uid) const {
    if (envIs("ZCALL_GROUP_QUALITY", "0") || !m_plan || m_plan->layers.isEmpty()) return 0xff;
    return selectVideoQuality(m_plan->layers, m_renderWidth.value(uid, 0));
}

void ZrtcMedia::sendVidQual() {
    if (!m_group || !m_activeServer || m_vidWanted.isEmpty()) return;
    QVector<VidQualEntry> entries;
    for (uint32_t uid : m_vidWanted) entries.push_back(VidQualEntry{uid, qualityIdFor(uid)});
    sendTo(buildGroupVidQualReq(u32mod(m_params.localUid), m_serverToken, m_ctlSeq++, entries), *m_activeServer);
    for (const VidQualEntry& e : entries) {
        const auto it = m_vidAsked.find(e.uid);
        if (it != m_vidAsked.end() && *it == e.qualityId) continue;
        m_vidAsked[e.uid] = e.qualityId;
        zlog(QStringLiteral("media: VidQualReq member %1: quality id 0x%2").arg(e.uid).arg(QString::number(e.qualityId, 16)));
    }
}

void ZrtcMedia::sendVidQualConfig() {
    if (!m_group || !m_activeServer || !m_plan || m_plan->layers.isEmpty()) return;
    QVector<VidLayer> layers = m_plan->send;
    if (layers.isEmpty()) {
        for (const VidLayer& L : m_plan->layers)
            if (L.id == 0) layers.push_back(L);
    }
    const QByteArray pkt = buildGroupVidQualConfig(u32mod(m_params.localUid), m_serverToken, m_ctlSeq++, layers);
    sendTo(pkt, *m_activeServer);
    if (!m_vidCfgLogged) {
        m_vidCfgLogged = true;
        const EncodeProfile& e = m_plan->encode;
        zlog(QStringLiteral("media: VidQualConfig %1 layer(s), encode %2x%3 %4 bps %5 fps")
                 .arg(layers.size())
                 .arg(e.width)
                 .arg(e.height)
                 .arg(e.bitrate)
                 .arg(e.fps));
    }
}

std::optional<int> ZrtcMedia::vidAsked(uint32_t uid) const {
    const auto it = m_vidAsked.find(uid);
    if (it == m_vidAsked.end()) return std::nullopt;
    return *it;
}

void ZrtcMedia::setMemberRenderWidth(uint32_t uid, double width) {
    const uint32_t w = u32mod(std::round(width));
    if (!uid) return;
    if (m_renderWidth.value(uid, UINT32_MAX) == w) return;
    m_renderWidth[uid] = w;
    if (m_group && m_vidWanted.contains(uid) && qualityIdFor(uid) != m_vidAsked.value(uid, -1)) sendVidQual();
}

void ZrtcMedia::sendPing() {
    if (m_group) {
        const bool videoOn = groupCameraSend() && m_groupCameraOn;
        if (m_activeServer) {
            sendTo(buildZaviPingPacket(u32mod(m_params.localUid), m_serverToken, m_params.sessId.toUtf8(), videoOn), *m_activeServer);
            sendVidQual();
            sendVidQualConfig();
        }
        return;
    }
    if (m_activeServer)
        sendTo(buildPingPacket(u32mod(m_params.localUid), m_serverToken, m_params.sessId.toUtf8()), *m_activeServer);
}

void ZrtcMedia::sendStatus() {
    checkNetworkAndAudio();
    const uint32_t rx = uint32_t(m_counters.rxSecond);
    m_counters.rxSecond = 0;
    if (m_activeServer)
        sendTo(buildReqForwardPacket(u32mod(m_params.localUid), m_serverToken, m_fwdSeq++, 10, reqForwardStatus(rx)), *m_activeServer);
}

void ZrtcMedia::onGroupControl(const Unwrapped& p) {
    const uint32_t ours = u32mod(m_params.localUid);
    if (p.cmd == Cmd::RoomUpdated) {
        if (p.uid != ours) return;
        const auto uids = parseRoomUpdated(p.data);
        if (!uids) return;
        QVector<uint32_t> filtered;
        for (uint32_t u : *uids)
            if (u && u != ours) filtered.push_back(u);
        zlog(QStringLiteral("media: room %1").arg(uids->size()));
        if (m_listener) m_listener->mediaRoster(filtered);
        return;
    }
    if (p.uid == ours) {
        if (p.subCmd != 1 && p.subCmd != 2) {
            zlog(QStringLiteral("media: CMD_CLOSE about us, reason %1 (ignored, as ZaloCall)").arg(p.subCmd));
            return;
        }
        zlog(QStringLiteral("media: removed from the room, reason %1").arg(p.subCmd));
        if (m_listener) m_listener->mediaPeerEnd(p.subCmd == 2 ? QStringLiteral("kicked") : QStringLiteral("host-ended"), double(m_params.callId));
    } else {
        zlog(QStringLiteral("media: member left %1 reason %2").arg(p.uid).arg(p.subCmd));
        if (m_listener) m_listener->mediaMemberLeft(p.uid);
    }
}

}
