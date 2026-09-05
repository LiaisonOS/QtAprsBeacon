//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : Coordinate parser — accepts several human-friendly formats
//           the operator might paste in (Garmin UTM, bare UTM, MGRS,
//           decimal degrees, DMS) and returns a canonical (lat, lon).
//           No units of measure exposed; caller gets clean WGS84.
//

#pragma once

#include <QString>

class CoordParser
{
public:
    // Parse `input` in any recognised format. On success returns true and
    // fills lat/lon (signed, WGS84 decimal degrees). On failure returns
    // false and fills `err` with a short human-readable message.
    //
    // Recognised formats (tried in this order):
    //   UTM (Garmin):  "18T 0612859 UTM 5038899"
    //   UTM (bare):    "18T 612859 5038899"     ("18 T ...", "18N ..." also)
    //   MGRS:          "18T VR 12859 38899"     (5+5 numeric = 10m precision)
    //   Decimal deg:   "45.5017, -73.5673"       (comma or whitespace)
    //   DMS:           "45 30 06 N 73 34 02 W"   or with °'" chars
    static bool parse(const QString &input,
                      double &lat, double &lon,
                      QString &err);

    // Low-level UTM → lat/lon on WGS84. `band` is the latitude band letter
    // (C..X, skipping I and O). Bands N..X are northern hemisphere.
    static bool utmToLatLon(int zone, QChar band,
                            double easting, double northing,
                            double &lat, double &lon);
};
