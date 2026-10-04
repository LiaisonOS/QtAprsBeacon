//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : September 2026
// Purpose : AprsFormat — implementation.
//

#include "AprsFormat.h"
#include <cmath>

namespace AprsFormat {

QString positionInfo(double lat, double lon,
                     QChar symTable, QChar symCode,
                     const QString &comment)
{
    // APRS uncompressed position, no timestamp, no messaging:
    //   !DDMM.mmN/DDDMM.mmW>Comment
    bool north = lat >= 0.0;
    bool east  = lon >= 0.0;
    double aLat = std::fabs(lat);
    double aLon = std::fabs(lon);
    int  latDeg = static_cast<int>(aLat);
    int  lonDeg = static_cast<int>(aLon);
    double latMin = (aLat - latDeg) * 60.0;
    double lonMin = (aLon - lonDeg) * 60.0;

    return QString("!%1%2%3%4%5%6%7%8%9")
        .arg(latDeg,   2, 10, QLatin1Char('0'))
        .arg(latMin, 5, 'f', 2, QLatin1Char('0'))
        .arg(north ? QChar('N') : QChar('S'))
        .arg(symTable)
        .arg(lonDeg,   3, 10, QLatin1Char('0'))
        .arg(lonMin, 5, 'f', 2, QLatin1Char('0'))
        .arg(east  ? QChar('E') : QChar('W'))
        .arg(symCode)
        .arg(comment.left(43));   // APRS spec: comment max 43 chars
}

QString messageInfo(const QString &toCall,
                    const QString &text,
                    const QString &msgNo)
{
    // ADDRESSEE = exactly 9 chars, left-justified, space-padded.
    QString addr = toCall.trimmed().toUpper();
    if (addr.size() > 9) addr = addr.left(9);
    while (addr.size() < 9) addr.append(' ');

    QString textClean = text;
    // APRS spec forbids | and ~ in message text (used as delimiters).
    // Strip newlines too so a paste with a newline doesn't split the frame.
    textClean.remove('\n');
    textClean.remove('\r');
    textClean.replace('|', '/');
    textClean.replace('~', '-');
    if (textClean.size() > 67) textClean = textClean.left(67);

    QString info = ":" + addr + ":" + textClean;
    if (!msgNo.isEmpty()) info += "{" + msgNo.left(5);
    return info;
}

bool parseTnc2(const QString &line, QString *src, QString *dest,
               QString *path, QString *info)
{
    int gt = line.indexOf('>');
    if (gt <= 0) return false;
    int colon = line.indexOf(':', gt);
    if (colon < 0) return false;

    const QString s   = line.left(gt);
    const QString hdr = line.mid(gt + 1, colon - gt - 1);  // DEST[,path]
    const QString i   = line.mid(colon + 1);

    QString d = hdr;
    QString p;
    int comma = hdr.indexOf(',');
    if (comma >= 0) {
        d = hdr.left(comma);
        p = hdr.mid(comma + 1);
    }
    if (src)  *src  = s;
    if (dest) *dest = d;
    if (path) *path = p;
    if (info) *info = i;
    return true;
}

QString buildTnc2(const QString &src, const QString &dest,
                  const QString &path, const QString &info)
{
    QString out = src + ">" + dest;
    if (!path.isEmpty()) out += "," + path;
    out += ":" + info;
    return out;
}

bool pathContainsAny(const QString &path, const QStringList &tokens)
{
    if (path.isEmpty()) return false;
    const QStringList elems = path.split(',', Qt::SkipEmptyParts);
    for (const QString &e : elems) {
        QString hop = e.trimmed();
        if (hop.endsWith('*')) hop.chop(1);   // drop the used/H-bit marker
        for (const QString &t : tokens) {
            if (hop.compare(t, Qt::CaseInsensitive) == 0) return true;
        }
    }
    return false;
}

bool isThirdParty(const QString &info)
{
    return info.startsWith('}');
}

QString messageAddressee(const QString &info)
{
    // Message format: ":ADDRESSEE:text{id" where ADDRESSEE is 9 chars, so the
    // second ':' sits at index 10. (Bulletins/announcements share this shape.)
    if (info.size() < 11) return QString();
    if (info.at(0) != ':' || info.at(10) != ':') return QString();
    return info.mid(1, 9).trimmed();
}

} // namespace AprsFormat
