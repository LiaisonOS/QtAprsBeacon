//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : APRS-IS login passcode. The passcode is a well-known, public
//           hash of the base callsign (SSID stripped) — it is NOT a secret,
//           it just proves the login owns the callsign it claims. We derive
//           it automatically so the operator never has to look it up.
//

#pragma once

#include <QString>

namespace AprsPasscode {

// Standard APRS-IS passcode for a callsign (SSID and case ignored).
// Returns -1 for an empty/invalid callsign (a -1 login is receive-only).
int passcodeFor(const QString &call);

} // namespace AprsPasscode
