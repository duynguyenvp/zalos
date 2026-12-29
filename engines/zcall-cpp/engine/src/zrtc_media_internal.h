// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "js.h"
#include "json_cpp.h"

#include <QLatin1String>
#include <QJsonValue>
#include <QString>
#include <QtGlobal>

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace zcall::media_internal {

constexpr int kInitRetryMs = 1000;
constexpr int kInitTries = 3;
constexpr int kVideoBurst = 8;
constexpr int kShareBurst = 6;
constexpr std::size_t kMaxVOutQueue = 240;
constexpr std::size_t kMaxShareQueue = 240;
constexpr double kVideoTxLogMs = 5000;

inline bool envIs(const char* name, const char* value) { return qEnvironmentVariable(name) == QLatin1String(value); }

inline int groupPingMs() {
    const QString v = qEnvironmentVariable("ZCALL_GROUP_PING_MS");
    const double d = js::number(QJsonValue(v));
    return v.isEmpty() || !std::isfinite(d) || d <= 0 ? 5000 : int(d);
}

inline uint32_t u32mod(double v) { return js::toUint32(v); }

}
