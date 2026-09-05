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
    p.process(app);
    // mode_engine resolves {touch-mode} to "on" or "off". Standalone
    // launches with --touch true also expected to work. Accept both.
    QString tv = p.value(touchOpt).toLower();
    bool touch = (tv == "true" || tv == "on" || tv == "1" || tv == "yes");

    MainWindow w(touch);
    w.show();
    return app.exec();
}
