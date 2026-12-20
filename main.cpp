//
// Author  : Sylvain Deguire (VA2OPS)
// Date    : August 2026
// Purpose : QtAprsBeacon entry point.
//

#include <QApplication>
#include <QCommandLineParser>
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("QtAprsBeacon");
    app.setOrganizationName("LiaisonOS");

    // --touch true|false — QtDashboard passes this from its touch-mode
    // system flag via the mode chain. When true: full-screen layout,
    // larger fonts / paddings, inline message panel (no modal dialog).
    QCommandLineParser p;
    QCommandLineOption touchOpt("touch",
        "Touch-screen mode (full screen + big UI + inline messages)",
        "touch", "false");
    p.addOption(touchOpt);
    // --kiss host:port (or kiss://host:port). Default 127.0.0.1:8001; the rig
    // pool passes a per-rig Direwolf port so Beacon can run beside Mesh25.
    QCommandLineOption kissOpt("kiss", "Direwolf KISS endpoint",
        "endpoint", "127.0.0.1:8001");
    p.addOption(kissOpt);
    p.process(app);
    // mode_engine resolves {touch-mode} to "on" or "off". Standalone
    // launches with --touch true also expected to work. Accept both.
    QString tv = p.value(touchOpt).toLower();
    bool touch = (tv == "true" || tv == "on" || tv == "1" || tv == "yes");

    // Parse --kiss into host + port (optional kiss:// prefix).
    QString ep = p.value(kissOpt);
    if (ep.startsWith("kiss://")) ep = ep.mid(7);
    QString kissHost = "127.0.0.1";
    quint16 kissPort = 8001;
    int colon = ep.lastIndexOf(':');
    if (colon > 0) {
        kissHost = ep.left(colon);
        kissPort = static_cast<quint16>(ep.mid(colon + 1).toUShort());
    } else if (!ep.isEmpty()) {
        kissHost = ep;
    }

    MainWindow w(touch, kissHost, kissPort);
    w.show();
    return app.exec();
}
