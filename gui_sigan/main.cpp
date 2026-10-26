#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>
#include <QSurfaceFormat>
#include "SigMainWindow.h"

static void darkTheme(QApplication& app) {
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, QColor(22, 27, 34));
    p.setColor(QPalette::WindowText, QColor(215, 221, 229));
    p.setColor(QPalette::Base, QColor(13, 17, 23));
    p.setColor(QPalette::AlternateBase, QColor(22, 27, 34));
    p.setColor(QPalette::Text, QColor(215, 221, 229));
    p.setColor(QPalette::Button, QColor(33, 40, 50));
    p.setColor(QPalette::ButtonText, QColor(215, 221, 229));
    p.setColor(QPalette::ToolTipBase, QColor(33, 40, 50));
    p.setColor(QPalette::ToolTipText, QColor(215, 221, 229));
    p.setColor(QPalette::Highlight, QColor(31, 111, 235));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(110, 118, 129));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(110, 118, 129));
    app.setPalette(p);
}

int main(int argc, char** argv) {
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(fmt);

    QApplication app(argc, argv);
    app.setApplicationName("SigAn");
    app.setOrganizationName("GVB Tech");
    darkTheme(app);

    SigMainWindow w;
    w.resize(1500, 950);
    w.show();
    if (argc > 1) w.openPath(QString::fromLocal8Bit(argv[1]));
    else if (qEnvironmentVariable("SIGAN_LIVE").isEmpty()) QTimer::singleShot(300, &w, [&w] { w.offerConnect(); });   // start screen: connect hardware, or Cancel to open files
    return app.exec();
}
