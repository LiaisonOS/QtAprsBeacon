#pragma once
//
// QtAprsBeacon — Theme.h
// Author : Sylvain Deguire (VA2OPS)
// Accent that follows the LiaisonOS theme (user.json "theme" ->
// dashboard-<theme>.qss "accent=/bg=/mid=" marker, shared with QtDashboard /
// Mesh25 / QtPatWinlink). Replaces the legacy orange accent (#ffa500 and its
// variants) AND the green "checked / GPS-OK" accent (#40cc60) — both fold onto
// the theme accent. Semantic RED (#ff6060, error/GPS-lost) and grays stay.
// Read ONCE and cached (launched per mode; theme change lands on next start).
//
#include <QString>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace aprsTheme {
namespace detail {

struct Shades { QString accent = "#ffa500", bg = "#1a3a1a", mid = "#cc7a00"; };

inline const Shades &shades()
{
    static Shades s;
    static bool done = false;
    if (done) return s;
    done = true;
    QString theme = QStringLiteral("olive");
    QFile uj(QDir::homePath() + "/.config/liaisonos/user.json");
    if (uj.open(QIODevice::ReadOnly)) {
        const QString t = QJsonDocument::fromJson(uj.readAll())
                              .object().value(QStringLiteral("theme")).toString();
        if (!t.isEmpty()) theme = t.toLower();
        uj.close();
    }
    QFile q("/opt/liaisonos/conf/themes/dashboard-" + theme + ".qss");
    if (q.open(QIODevice::ReadOnly)) {
        const QString c = QString::fromUtf8(q.readAll());
        q.close();
        const QRegularExpressionMatch m = QRegularExpression(
            QStringLiteral("accent=(#[0-9a-fA-F]{6})\\s+bg=(#[0-9a-fA-F]{6})"
                           "\\s+mid=(#[0-9a-fA-F]{6})")).match(c);
        if (m.hasMatch()) { s.accent = m.captured(1); s.bg = m.captured(2); s.mid = m.captured(3); }
    }
    return s;
}

}  // namespace detail

inline QString accent() { return detail::shades().accent; }
inline QString mid()    { return detail::shades().mid; }
inline QString bg()     { return detail::shades().bg; }

inline QString themed(QString css)
{
    const QString a = detail::shades().accent;
    css.replace(QLatin1String("#ffa500"), a);   // orange accent
    css.replace(QLatin1String("#ffb733"), a);   // orange hover
    css.replace(QLatin1String("#ffb050"), a);   // orange variant
    css.replace(QLatin1String("#40cc60"), a);   // green checked / GPS-OK accent
    css.replace(QLatin1String("#cfe8cf"), a);   // light-green variant
    return css;
}

}  // namespace aprsTheme
