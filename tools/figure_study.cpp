// Draw an editable landscape via the editor's real controls and pointer input.
#include "figure_study.h"
#include "canvas.h"
#include <QtWidgets>

namespace cel {
bool figureStudy(QWidget &window,Canvas &canvas,Session &s,const QString &screenshot,const QString &project) {
    using K=FigureKind;
    auto *tool=window.findChild<QPushButton *>("figureTool");
    auto *style=window.findChild<QComboBox *>("figureStyle");
    auto *sides=window.findChild<QSpinBox *>("figureSides");
    auto *width=window.findChild<QSpinBox *>("canvasBrushSize");
    if (!tool || !style || !sides || !width) return false;
    tool->click();
    QApplication::processEvents();
    if (!tool->isChecked() || !style->isVisible() || canvas.tool!=Tool::Figure) return false;
    const auto send=[&](QEvent::Type type,QPointF scene,bool hover=false) {
        auto pt=canvas.sceneTransform().map(scene);
        QMouseEvent e(type,pt,pt,pt,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type==QEvent::MouseButtonRelease || hover ? Qt::NoButton : Qt::LeftButton,
                      Qt::NoModifier,Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&canvas,&e);
    };
    int count=0;
    const auto draw=[&](K k,QPointF a,QPointF b,const char *color,int size=0) {
        auto *button=window.findChild<QPushButton *>("figure"+figureName(k));
        if (!button || !button->isVisible()) return false;
        button->click();
        if (!button->isChecked() || canvas.figureKind!=k || style->isVisible()!=closedFigure(k) ||
            sides->isVisible()!=(k==K::Polygon)) return false;
        if (k==K::Polygon) sides->setValue(8);
        if (closedFigure(k)) style->activated(int(size ? FigureStyle::Outline : FigureStyle::Fill));
        canvas.picked(QColor(color));
        if (size) width->setValue(size);
        send(QEvent::MouseButtonPress,a);
        send(QEvent::MouseMove,(a+b)/2.);
        send(QEvent::MouseButtonRelease,b);
        if (k!=K::Arc) ++count;
        return s.row().vectorArt && s.row().vectorArt->shapes.size()==count && canvas.bendingArc()==(k==K::Arc);
    };
    // Sun, snowcaps, foothills and an evening lake.
    if (!draw(K::Circle,{391,67},{665,341},"#ff8858") ||
        !draw(K::Ellipse,{71,126},{252,137},"#fff6d5") ||
        !draw(K::Ellipse,{158,141},{297,147},"#fff6d5") ||
        !draw(K::Triangle,{1,158},{666,423},"#bb6572") ||
        !draw(K::Triangle,{251,158},{416,224},"#ffe5bb") ||
        !draw(K::Triangle,{292,181},{369,225},"#bb6572") ||
        !draw(K::Triangle,{356,117},{1042,418},"#705676") ||
        !draw(K::Triangle,{619,117},{779,187},"#fff1c8") ||
        !draw(K::Triangle,{648,151},{732,188},"#705676") ||
        !draw(K::Triangle,{435,239},{948,397},"#484876") ||
        !draw(K::Triangle,{0,234},{520,424},"#474572") ||
        !draw(K::Triangle,{652,227},{1198,422},"#253757") ||
        !draw(K::Triangle,{0,288},{326,394},"#253757") ||
        !draw(K::Rectangle,{0,348},{1000,600},"#417f96") ||
        !draw(K::Rectangle,{0,349},{1000,363},"#75a6a5")) return false;
    for (int i=0;i<8;++i) {
        const int y=371+i*19,x=518+(i%3-1)*27,r=92-i*8;
        if (!draw(K::Line,{double(x-r),double(y)},{double(x+r),double(y)},"#ffbd78",7)) return false;
    }
    if (!draw(K::Line,{80,413},{239,413},"#87b6b3",5) ||
        !draw(K::Line,{62,442},{176,442},"#87b6b3",4) ||
        !draw(K::Line,{638,541},{821,541},"#87b6b3",4) ||
        !draw(K::Ellipse,{156,505},{416,525},"#295572") ||
        !draw(K::Polygon,{175,429},{397,519},"#1c294a") ||
        !draw(K::Rectangle,{156,425},{419,473},"#417f96") ||
        !draw(K::Square,{262,436},{307,481},"#203252") ||
        !draw(K::Rectangle,{173,467},{399,478},"#f9ca79") ||
        !draw(K::Line,{284,299},{284,466},"#1c294a",6) ||
        !draw(K::Triangle,{172,326},{278,458},"#ff805c") ||
        !draw(K::Triangle,{291,308},{397,458},"#fff3c8") ||
        !draw(K::Line,{119,517},{421,517},"#87b6b3",4)) return false;

    const auto before=s.project.doc.image(0);
    if (!draw(K::Arc,{327,108},{750,315},"#fff8d6",5)) return false;
    const QPointF bend{576,135};
    send(QEvent::MouseMove,bend,true);
    QApplication::processEvents();
    if (s.project.doc.image(0)!=before || !window.grab().save(screenshot)) return false;
    send(QEvent::MouseButtonPress,bend);
    send(QEvent::MouseButtonRelease,bend);
    auto *apply=canvas.findChild<QPushButton *>("arcApply");
    if (!apply || !apply->isVisible() || !apply->isEnabled() || s.project.doc.image(0)!=before) return false;
    apply->click();
    const auto image=s.project.doc.image(0);
    if (canvas.figureActive() || image==before || s.row().vectorArt->shapes.size()!=count+1 ||
        !canvas.history(true) || s.project.doc.image(0)!=before ||
        !canvas.history(false) || s.project.doc.image(0)!=image) return false;
    QTemporaryDir tmp;
    if (!tmp.isValid() || (!project.isEmpty() && QFileInfo::exists(project))) return false;
    const auto out=project.isEmpty() ? tmp.filePath("Sunset.celproj") : project;
    QString error;
    auto copy=s.project;
    if (!save(out,copy,error)) return false;
    const auto opened=load(out,error);
    return opened && opened->doc.image(0)==image;
}
}
