//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : Transport-independent APRS text helpers, shared by the RF
//           transport (KissTx, which wraps these payloads in AX.25/KISS)
//           and the internet transport (AprsIsClient, which wraps them in
//           TNC2 text lines). Keeping the payload/parse logic in one place
//           means an RF frame and an APRS-IS line carry byte-identical
//           APRS information — the only difference is the framing.
//

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QChar>

namespace AprsFormat {

// ── Payload builders (the APRS "information" field) ─────────────────────────

// Uncompressed position, no timestamp, no messaging:
//   !DDMM.mmN/DDDMM.mmW>Comment
// (This is the exact payload the RF path used before the extraction.)
QString positionInfo(double lat, double lon,
                     QChar symTable, QChar symCode,
                     const QString &comment);

// APRS text message payload:
//   :ADDRESSEE:text{msgno
// ADDRESSEE is exactly 9 chars (space-padded), text is sanitised and capped
// at 67 chars, {msgno is appended only when msgNo is non-empty.
QString messageInfo(const QString &toCall,
                    const QString &text,
                    const QString &msgNo);

// ── TNC2 line helpers (used by the APRS-IS transport + the i-gate) ──────────

// Parse "SRC>DEST,digi1,digi2*,qAR,IGATE:info" into its parts. `path` is the
// comma-joined list between DEST and the ':' (may be empty). `info` is the
// remainder after the first ':'. Returns false if the line has no '>' or ':'.
bool parseTnc2(const QString &line, QString *src, QString *dest,
               QString *path, QString *info);

// Compose "SRC>DEST[,path]:info".
QString buildTnc2(const QString &src, const QString &dest,
                  const QString &path, const QString &info);

// True if any comma element of `path` equals one of `tokens` (case-insensitive,
// ignoring a trailing '*' used/has-been-repeated marker). Used to honour
// TCPIP/TCPXX/NOGATE/RFONLY gating exclusions.
bool pathContainsAny(const QString &path, const QStringList &tokens);

// True if info is a third-party payload (starts with '}') — never i-gated.
bool isThirdParty(const QString &info);

// Text as it goes on the air (UTF-8) and as it comes back (UTF-8, else Latin-1).
QByteArray textToWire(const QString &text);
QString    textFromWire(const QByteArray &bytes);
// May this callsign-SSID be used as THIS station's address? `why` says why not.
bool callsignOk(const QString &callSsid, QString *why = nullptr);

// If info is an APRS message (":ADDRESSEE:..."), return the trimmed 9-char
// addressee (e.g. "VE2ABC-1"); otherwise return an empty string.
QString messageAddressee(const QString &info);

} // namespace AprsFormat
