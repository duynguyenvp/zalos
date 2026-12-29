// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "engine_core.h"
#include "js.h"
#include "json_cpp.h"

#include <QJsonValue>
#include <QString>
#include <QtGlobal>

#include <cmath>

namespace zcall::internal {

constexpr double kGroupMediaIdleMs = 10000;

inline QString str(const QJsonValue& v) { return js::string(v); }
inline QString strOr(const QJsonValue& v, const QString& f = QString()) { return js::stringOr(v, f); }
inline double num(const QJsonValue& v) { return js::number(v); }
inline double jsOr0(double d) { return (std::isnan(d) || d == 0) ? 0 : d; }
inline QString fmtNum(double d) { return js::numberString(d); }
inline bool isNum(const QJsonValue& v, double n) { return v.isDouble() && v.toDouble() == n; }

inline int envMs(const char* name, int fallback) {
    const double d = js::number(QJsonValue(qEnvironmentVariable(name)));
    if (!qEnvironmentVariableIsSet(name)) return fallback;
    return std::isfinite(d) && d != 0 ? int(d) : fallback;
}

inline bool plainGroupMedia(const NegotiatedParams& p) {
    return p.group && js::string(p.config.value("srtpKey")).isEmpty();
}

inline int ringTimeoutMs() {
    static const int v = envMs("ZCALL_RING_TIMEOUT_MS", 45000);
    return v;
}

}
