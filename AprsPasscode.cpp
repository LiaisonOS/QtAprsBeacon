//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : AprsPasscode — implementation of the standard APRS-IS hash.
//

#include "AprsPasscode.h"

namespace AprsPasscode {

int passcodeFor(const QString &call)
{
    // Base call only: uppercase, strip "-SSID".
    QString base = call.trimmed().toUpper();
    int dash = base.indexOf('-');
    if (dash >= 0) base = base.left(dash);
    if (base.isEmpty()) return -1;

    // The canonical algorithm: seed 0x73e2, XOR successive char pairs
    // (high byte then low byte), mask to 15 bits.
    const QByteArray b = base.toLatin1();
    int hash = 0x73e2;
    for (int i = 0; i < b.size(); i += 2) {
        hash ^= (static_cast<unsigned char>(b.at(i)) << 8);
        if (i + 1 < b.size())
            hash ^= static_cast<unsigned char>(b.at(i + 1));
    }
    return hash & 0x7fff;
}

} // namespace AprsPasscode
