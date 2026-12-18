#include "liquify_editor.h"
#include <QtWidgets>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)
namespace {
struct Panel {
    QDialog *dialog;
    template<class T> T *get(const QString &id) const {
        auto *control=dialog->findChild<T *>(id);
        CHECK(control);
        return control;
    }
    void click(const QString &id) const {
        auto *button=get<QPushButton>(id);
        CHECK(button->isEnabled());
        button->click();
    }
    void drag() const {
        auto *canvas=get<QWidget>("liquifyCanvas");
        for (auto type : {QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
            const QPointF point(canvas->width()*(type==QEvent::MouseButtonPress ? .44 : .56),canvas->height()*.5);
            QMouseEvent event(type,point,point,point,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(canvas,&event);
        }
    }
    void penDrag() const {
        auto *canvas=get<QWidget>("liquifyCanvas");
        using Caps=QInputDevice::Capability;
        QPointingDevice pen("Test pen",623,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
                            Caps::Position|Caps::Pressure,1,1);
        for (auto type : {QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
            const QPointF point(canvas->width()*(type==QEvent::TabletPress ? .44 : .56),canvas->height()*.5);
            const bool lift=type==QEvent::TabletRelease;
            QTabletEvent event(type,&pen,point,point,lift ? 0. : .25,0,0,0,0,0,Qt::NoModifier,
                               type==QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton,
                               lift ? Qt::NoButton : Qt::LeftButton);
            QApplication::sendEvent(canvas,&event);
        }
    }
};

void exercise(Session &session,const PixelSelection &selection,bool apply) {
    const auto before=session.pixels().tiles;
    LiquifyWarp warp(session.pixels(),selection.mask);
    CHECK(warp.valid());
    bool called=false;
    std::exception_ptr failure;
    QObject interaction;
    QTimer::singleShot(0,&interaction,[&] {
        called=true;
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog && dialog->objectName()=="liquifyEditor");
            Panel ui{dialog};
            auto *canvas=ui.get<QWidget>("liquifyCanvas");
            auto *save=ui.get<QPushButton>("liquifyApply");
            auto *mode=ui.get<QPushButton>("liquifyReconstruct");
            CHECK(mode->height()>=58);
            CHECK(mode->fontMetrics().horizontalAdvance(mode->text())<=mode->width()-4);
            CHECK(!save->isEnabled());
            ui.click("liquifyPush");
            ui.get<QSpinBox>("liquifySize")->setValue(140);
            ui.get<QSpinBox>("liquifyIntensity")->setValue(88);
            ui.get<QSpinBox>("liquifyHardness")->setValue(30);
            auto *filter=ui.get<QComboBox>("liquifyFilter");
            filter->setCurrentIndex(int(LiquifyFilter::Nearest));
            CHECK(warp.filter()==LiquifyFilter::Nearest);
            ui.drag();
            CHECK(save->isEnabled() && warp.changed() && !session.dirty());
            const auto first=warp.image();
            ui.click("liquifyUndo");
            CHECK(!save->isEnabled() && warp.image()==warp.original());
            ui.click("liquifyRedo");
            CHECK(save->isEnabled() && warp.image()==first);
            filter->setCurrentIndex(int(LiquifyFilter::Bicubic));
            CHECK(warp.filter()==LiquifyFilter::Bicubic && warp.image()!=first);
            const auto warped=canvas->grab().toImage();
            ui.click("liquifyGrid");
            CHECK(warped!=canvas->grab().toImage());
            ui.click("liquifyGrid");
            ui.click("liquifyReset");
            CHECK(!warp.changed() && !save->isEnabled());
            auto *pressure=ui.get<QCheckBox>("liquifyPressure");
            if (!pressure->isChecked()) pressure->click();
            ui.penDrag();
            const auto light=warp.image();
            CHECK(warp.changed());
            ui.click("liquifyUndo");
            pressure->click();
            ui.penDrag();
            CHECK(warp.changed() && warp.image()!=light);
            ui.click("liquifyUndo");
            ui.click("liquifyClockwise");
            ui.drag();
            CHECK(warp.changed() && save->isEnabled());
            ui.click("liquifyReconstruct");
            ui.get<QSpinBox>("liquifyIntensity")->setValue(20);
            const auto twisted=warp.image();
            ui.drag();
            CHECK(warp.changed() && warp.image()!=twisted);
            CHECK(session.pixels().tiles==before && session.before.isEmpty());
            ui.click(apply ? "liquifyApply" : "liquifyCancel");
            CHECK(!dialog->isVisible());
        } catch (...) {
            failure=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    const bool accepted=editLiquify(nullptr,warp,selection,"Ink · Frame 1");
    if (failure) std::rethrow_exception(failure);
    CHECK(called && apply==accepted && session.before.isEmpty() && session.pixels().tiles==before);
    if (!accepted) return;
    QString error;
    CHECK(warp.commit(session,error) && error.isEmpty());
    CHECK(session.before.size()==1 && session.pixels().tiles==warp.result().tiles);
    CHECK(session.history(true) && session.pixels().tiles==before && !session.dirty());
}

void test() {
    Session session;
    const QSize size(480,300);
    session.project.doc=Document::create(false,size);
    session.select({});
    QImage grid(size,QImage::Format_ARGB32_Premultiplied);
    grid.fill(Qt::white);
    QPainter painter(&grid);
    painter.setPen(QPen(QColor("#384a70"),4));
    for (int x=0;x<grid.width();x+=20) painter.drawLine(x,0,x,grid.height());
    for (int y=0;y<grid.height();y+=20) painter.drawLine(0,y,grid.width(),y);
    painter.end();
    session.pixels().importImage(grid);
    exercise(session,{},false);
    PixelSelection selection;
    QPainterPath ellipse;
    ellipse.addEllipse(QRectF(90,40,300,220));
    selection.apply(size,ellipse,SelectionOptions::Operation::Replace,4);
    const auto mask=selection.mask;
    exercise(session,selection,true);
    CHECK(selection.mask==mask);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    QStandardPaths::setTestModeEnabled(true);
    try {
        test();
        qInfo("Liquify dialog drag, pen pressure, filter, grid, undo, redo, reset, cancel and apply passed");
        return 0;
    } catch (const std::exception &e) {qCritical("%s",e.what());return 1;}
}
