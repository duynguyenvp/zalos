#include "platform/browser_session_reader.h"

namespace Zalos::Core::Platform {

QByteArray BrowserSessionReader::readSafeStorageKey(const QString&, const QString&) {
    return "peanuts";
}

}
