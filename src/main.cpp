#include "qt_runtime.h"
#include "ui_theme.h"
#include <QPalette>
#include <QApplication>
#include <QIcon>
#include <QStyleFactory>
#ifdef Q_OS_MACOS
#include <CoreGraphics/CoreGraphics.h>
#include <cstdio>
#include <cstring>
#endif

int runEditor(QApplication &app);
int main(int argc,char **argv) {
    useBundledQt(argv[0]);
#ifdef Q_OS_MACOS
    // An online tablet monitor may be asleep. It still belongs to the desktop.
    // Only fall back to headless tests when no display is attached.
    uint32_t screens=0;
    auto platform=qgetenv("QT_QPA_PLATFORM");
    if((platform.isEmpty() || platform=="cocoa") &&
       CGGetOnlineDisplayList(0,nullptr,&screens)==kCGErrorSuccess && !screens) {
        if(argc==3 && !std::strcmp(argv[1],"--self-test") && platform.isEmpty())
            qputenv("QT_QPA_PLATFORM","offscreen");
        else {
            std::fputs("No active Mac display. Open Pluto in a desktop session.\n",stderr);
            return 2;
        }
    }
#endif
    QApplication app(argc,argv);
    app.setApplicationName("Pluto");
    app.setApplicationDisplayName("Pluto");
    app.setApplicationVersion(PLUTO_VERSION_STRING);
    app.setWindowIcon(QIcon(":/assets/brand/pluto-icon.png"));
    app.setStyle(QStyleFactory::create("Fusion"));
    // Native popups and unstyled controls should match the editor even on a light desktop.
    using namespace cel;
    auto palette=app.palette();
    palette.setColor(QPalette::Window,QColor(ui::panel));
    palette.setColor(QPalette::Base,QColor(ui::well));
    palette.setColor(QPalette::AlternateBase,QColor(ui::bar));
    palette.setColor(QPalette::Button,QColor(ui::control));
    palette.setColor(QPalette::Highlight,QColor(ui::selected));
    palette.setColor(QPalette::HighlightedText,QColor(ui::onSelected));
    palette.setColor(QPalette::PlaceholderText,QColor(ui::dim));
    palette.setColor(QPalette::Link,QColor(ui::accent));
    for (auto role : {QPalette::WindowText,QPalette::ButtonText,QPalette::Text}) {
        palette.setColor(role,QColor(ui::text));
        palette.setColor(QPalette::Disabled,role,QColor(ui::dim));
    }
    app.setPalette(palette);
    return runEditor(app);
}
