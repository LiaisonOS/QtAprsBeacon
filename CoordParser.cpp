//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : CoordParser — implementation.
//

#include "CoordParser.h"
#include <QRegularExpression>
#include <QStringList>
#include <cmath>

// ── WGS84 constants ─────────────────────────────────────────────────────
static constexpr double WGS_A  = 6378137.0;
static constexpr double WGS_F  = 1.0 / 298.257223563;
static constexpr double WGS_K0 = 0.9996;
static constexpr double FALSE_EASTING  = 500000.0;
static constexpr double FALSE_NORTHING_S = 10000000.0;

// ── UTM math (Karney formulation, sufficient accuracy) ─────────────────
bool CoordParser::utmToLatLon(int zone, QChar band,
                              double easting, double northing,
                              double &lat, double &lon)
{
    if (zone < 1 || zone > 60) return false;

    QChar b = band.toUpper();
    // Bands N..X are northern hemisphere. C..M southern. Skip I and O.
    bool north = (b.unicode() >= 'N');

    double x = easting - FALSE_EASTING;
    double y = north ? northing : northing - FALSE_NORTHING_S;

    const double e2 = WGS_F * (2.0 - WGS_F);          // e^2
    const double ep2 = e2 / (1.0 - e2);                // e'^2

    double M = y / WGS_K0;
    double mu = M / (WGS_A * (1 - e2/4 - 3*e2*e2/64 - 5*e2*e2*e2/256));

    double e1 = (1 - std::sqrt(1 - e2)) / (1 + std::sqrt(1 - e2));

    double phi1 = mu
                + (3*e1/2 - 27*std::pow(e1,3)/32) * std::sin(2*mu)
                + (21*e1*e1/16 - 55*std::pow(e1,4)/32) * std::sin(4*mu)
                + (151*std::pow(e1,3)/96) * std::sin(6*mu);

    double N1 = WGS_A / std::sqrt(1 - e2 * std::sin(phi1) * std::sin(phi1));
    double T1 = std::tan(phi1) * std::tan(phi1);
    double C1 = ep2 * std::cos(phi1) * std::cos(phi1);
    double R1 = WGS_A * (1 - e2) /
                std::pow(1 - e2 * std::sin(phi1) * std::sin(phi1), 1.5);
    double D  = x / (N1 * WGS_K0);

    double phi = phi1 - (N1 * std::tan(phi1) / R1) *
                 (D*D/2
                  - (5 + 3*T1 + 10*C1 - 4*C1*C1 - 9*ep2) * std::pow(D,4)/24
                  + (61 + 90*T1 + 298*C1 + 45*T1*T1 - 252*ep2 - 3*C1*C1) * std::pow(D,6)/720);

    double lam = (D
                  - (1 + 2*T1 + C1) * std::pow(D,3)/6
                  + (5 - 2*C1 + 28*T1 - 3*C1*C1 + 8*ep2 + 24*T1*T1) * std::pow(D,5)/120)
                 / std::cos(phi1);

    double lonOrigin = (zone - 1) * 6.0 - 180.0 + 3.0;   // central meridian in deg

    lat = phi * 180.0 / M_PI;
    lon = lonOrigin + lam * 180.0 / M_PI;
    return true;
}

// ── String parsing helpers ─────────────────────────────────────────────

// Strip common "label" words the operator might have pasted: "UTM",
// "MGRS", commas, degree/minute/second unicode chars. Collapses runs of
// whitespace so downstream regex is simpler.
static QString normalise(const QString &in)
{
    QString s = in.toUpper();
    // Replace degree/minute/second symbols with space
    s.replace(QChar(0x00B0), ' ');   // °
    s.replace(QChar(0x2032), ' ');   // ′
    s.replace(QChar(0x2033), ' ');   // ″
    s.replace('\'',          ' ');
    s.replace('"',           ' ');
    s.replace(',',           ' ');
    // Drop the "UTM" / "MGRS" label words (they're not data)
    s.replace(QRegularExpression("\\bUTM\\b"),  " ");
    s.replace(QRegularExpression("\\bMGRS\\b"), " ");
    // Collapse whitespace
    s.replace(QRegularExpression("\\s+"), " ");
    return s.trimmed();
}

static bool tryUtm(const QString &n, double &lat, double &lon, QString &err)
{
    // Match "<zone><band> <easting> <northing>"
    // zone: 1-60, band: single letter C..X (excluding I and O)
    // easting: 5-7 digits, northing: 6-7 digits
    QRegularExpression re(
        "^(\\d{1,2})\\s*([C-HJ-NP-X])\\s+(\\d{5,7})\\s+(\\d{6,7})$");
    auto m = re.match(n);
    if (!m.hasMatch()) return false;
    int    zone     = m.captured(1).toInt();
    QChar  band     = m.captured(2).at(0);
    double easting  = m.captured(3).toDouble();
    double northing = m.captured(4).toDouble();
    if (!CoordParser::utmToLatLon(zone, band, easting, northing, lat, lon)) {
        err = "UTM zone/band invalid";
        return false;
    }
    if (!(lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0)) {
        err = "this UTM coordinate does not give a position on Earth";
        return false;
    }
    return true;
}

static bool tryMgrs(const QString &n, double &lat, double &lon, QString &err)
{
    // MGRS: "<zone><band> <100km-square 2 letters> <numerics>"
    // e.g. "18T VR 12859 38899"  (10 m precision, 5+5)
    // Numerics can be joined "1285938899" too. Precisions 1/10/100/1000/10000m.
    QRegularExpression re(
        "^(\\d{1,2})\\s*([C-HJ-NP-X])\\s+([A-HJ-NP-Z][A-V])\\s+(\\d+)(?:\\s+(\\d+))?$");
    auto m = re.match(n);
    if (!m.hasMatch()) return false;

    int    zone = m.captured(1).toInt();
    QChar  band = m.captured(2).at(0);
    QString sq  = m.captured(3);
    QString num1 = m.captured(4);
    QString num2 = m.captured(5);

    QString digits = num1 + num2;
    if (digits.size() % 2 != 0 || digits.size() < 2 || digits.size() > 10) {
        err = "MGRS numerics must be even count (2..10 total)";
        return false;
    }
    int half = digits.size() / 2;
    // Right-pad each half to 5 digits so 1m precision (10^0). "12" → "12000".
    QString eStr = digits.left(half).leftJustified(5, '0');
    QString nStr = digits.mid(half).leftJustified(5, '0');
    double eOff = eStr.toDouble();
    double nOff = nStr.toDouble();

    // 100km square letters → offset within the zone.
    //   Column letter: A..Z (skip I, O). Cycles per zone-set (1,4,7..).
    //   Row letter:    A..V (skip I, O). Alternates by zone (odd/even).
    static const QString colChars = "ABCDEFGHJKLMNPQRSTUVWXYZ";
    static const QString rowChars = "ABCDEFGHJKLMNPQRSTUV";
    QChar colLetter = sq.at(0);
    QChar rowLetter = sq.at(1);
    int colIdx = colChars.indexOf(colLetter);
    int rowIdx = rowChars.indexOf(rowLetter);
    if (colIdx < 0 || rowIdx < 0) { err = "MGRS 100km square invalid"; return false; }

    // Column offset: base is (zone%3)*8 letters. A..H = 100..800km in zone set 1,
    // J..R in zone set 2, S..Z in zone set 3.
    int zoneSet = ((zone - 1) % 3);        // 0, 1, or 2
    // column index within the zone: colChars is a 24-letter cycle; adjust by set
    int colInSet = colIdx - (zoneSet * 8);
    while (colInSet < 0)  colInSet += 24;
    while (colInSet >= 8) colInSet -= 8;
    double easting = FALSE_EASTING + (colInSet * 100000.0) + (100000.0 - 100000.0) + eOff;
    // Actually easting = (colInSet+1) * 100000 + eOff  when A=100000, B=200000, ... H=800000
    easting = (colInSet + 1) * 100000.0 + eOff;

    // Row offset: rows in odd-numbered zones start at A=0km, even zones offset by 500km.
    int rowInSet = rowIdx;
    if (zone % 2 == 0) rowInSet -= 5;   // even zones start at 'F' → offset -5
    while (rowInSet < 0) rowInSet += 20;
    double northingBase = rowInSet * 100000.0;
    // Determine which 2,000,000 m band we're in based on latitude band letter.
    // Approximate — pick the northing >= approx band lower bound.
    // For simplicity: figure out approximate northing then adjust.
    static const QString bandOrder = "CDEFGHJKLMNPQRSTUVWX";  // C..X
    int bandIdx = bandOrder.indexOf(band.toUpper());
    if (bandIdx < 0) { err = "MGRS band letter invalid"; return false; }
    // Latitude band lower edge in degrees: -80 + bandIdx*8
    double bandLatLow = -80.0 + bandIdx * 8.0;
    // Approximate: convert bandLatLow to northing using a fixed formula
    // (M(lat) ≈ 111132.92*lat_deg — good enough to pick 2Mm cycle).
    double approxNorthing = bandLatLow * 111132.92;
    if (approxNorthing < 0) approxNorthing += 10000000.0;   // S hemisphere false N
    double cycle = 2000000.0;
    double base  = std::floor(approxNorthing / cycle) * cycle;
    double northing = base + northingBase + nOff;
    // If the resulting northing is more than 1 Mm below the expected band base,
    // add a cycle (wrap correction).
    if (northing + 1000000.0 < approxNorthing) northing += cycle;

    if (!CoordParser::utmToLatLon(zone, band, easting, northing, lat, lon)) {
        err = "MGRS zone/band invalid";
        return false;
    }
    // The 2,000 km row cycle is picked from an approximate band edge: at the
    // very edge of a band it can land one cycle off. The result must be INSIDE
    // its own latitude band (with a small margin) - if not, the neighbouring
    // cycle is tried, and a position outside the band is refused.
    auto inBand = [&](double la) { return la >= bandLatLow - 0.5 && la <= bandLatLow + (band.toUpper() == QChar('X') ? 12.5 : 8.5); };
    if (!inBand(lat)) {
        double lat2 = 0, lon2 = 0;
        for (double alt : { northing - cycle, northing + cycle }) {
            if (alt < 0) continue;
            if (CoordParser::utmToLatLon(zone, band, easting, alt, lat2, lon2) && inBand(lat2)) { lat = lat2; lon = lon2; break; }
        }
    }
    if (!(lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0) || !inBand(lat)) {
        err = "this MGRS coordinate does not give a position inside its latitude band";
        return false;
    }
    return true;
}

static bool tryDecimal(const QString &n, double &lat, double &lon, QString &err)
{
    // "<lat> <lon>" or "<lat>N/S <lon>E/W"
    QRegularExpression re(
        "^(-?\\d+\\.?\\d*)\\s*([NS])?\\s+(-?\\d+\\.?\\d*)\\s*([EW])?$");
    auto m = re.match(n);
    if (!m.hasMatch()) return false;
    double la = m.captured(1).toDouble();
    double lo = m.captured(3).toDouble();
    QChar ns = m.captured(2).isEmpty() ? QChar() : m.captured(2).at(0);
    QChar ew = m.captured(4).isEmpty() ? QChar() : m.captured(4).at(0);
    if (ns == 'S') la = -std::fabs(la);
    if (ew == 'W') lo = -std::fabs(lo);
    if (la < -90.0 || la > 90.0)   { err = "latitude out of range";  return false; }
    if (lo < -180.0 || lo > 180.0) { err = "longitude out of range"; return false; }
    lat = la; lon = lo;
    return true;
}

static bool tryDms(const QString &n, double &lat, double &lon, QString &err)
{
    // "DD MM SS N DDD MM SS W"  (seconds optional)
    QRegularExpression re(
        "^(\\d+)\\s+(\\d+(?:\\.\\d+)?)(?:\\s+(\\d+(?:\\.\\d+)?))?\\s*([NS])"
        "\\s+(\\d+)\\s+(\\d+(?:\\.\\d+)?)(?:\\s+(\\d+(?:\\.\\d+)?))?\\s*([EW])$");
    auto m = re.match(n);
    if (!m.hasMatch()) return false;
    double latD = m.captured(1).toDouble();
    double latM = m.captured(2).toDouble();
    double latS = m.captured(3).isEmpty() ? 0.0 : m.captured(3).toDouble();
    QChar  ns   = m.captured(4).at(0);
    double lonD = m.captured(5).toDouble();
    double lonM = m.captured(6).toDouble();
    double lonS = m.captured(7).isEmpty() ? 0.0 : m.captured(7).toDouble();
    QChar  ew   = m.captured(8).at(0);
    double la = latD + latM/60.0 + latS/3600.0;
    double lo = lonD + lonM/60.0 + lonS/3600.0;
    if (ns == 'S') la = -la;
    if (ew == 'W') lo = -lo;
    if (la < -90.0 || la > 90.0)   { err = "latitude out of range";  return false; }
    if (lo < -180.0 || lo > 180.0) { err = "longitude out of range"; return false; }
    lat = la; lon = lo;
    return true;
}

bool CoordParser::parse(const QString &input, double &lat, double &lon,
                        QString &err)
{
    err.clear();
    QString n = normalise(input);
    if (n.isEmpty()) { err = "empty input"; return false; }

    // Order matters — UTM/MGRS have leading digits+letter so try them first.
    if (tryMgrs(n, lat, lon, err))    return true;
    err.clear();
    if (tryUtm(n, lat, lon, err))     return true;
    err.clear();
    if (tryDms(n, lat, lon, err))     return true;
    err.clear();
    if (tryDecimal(n, lat, lon, err)) return true;

    err = "unrecognised format — try 'UTM 18T 612859 5038899' or '45.5017, -73.5673'";
    return false;
}
