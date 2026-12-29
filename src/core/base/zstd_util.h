#pragma once

#include <QByteArray>
#include <QByteArrayView>

namespace Zalos::Core::ZstdUtil {

enum class DecompressStatus { Ok, Error, TooLarge };

QByteArray compressLevel3(QByteArrayView input);

DecompressStatus decompress(QByteArrayView compressed, qsizetype maxBytes, QByteArray* out,
                            QByteArray* errorDetail = nullptr, int windowLogMax = 24);

void releaseThreadZstdContexts();

}
