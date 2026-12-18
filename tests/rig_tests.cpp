#include "rig_editor.h"
#include "rig.h"
#include <QtWidgets>
#include <iostream>
using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
#include "rig_render.h"

namespace {
struct Controls {
    QDialog *dialog;
    template<class T> T *get(const QString &name) {
        auto *w=dialog->findChild<T *>(name);
        CHECK(w);
        return w;
    }
    void click(const QString &name) {
        auto *button=get<QPushButton>(name);
        CHECK(button->isEnabled());
        button->click();
    }
    QDoubleSpinBox *num(const QString &name) { return get<QDoubleSpinBox>(name); }
    void drag(QPointF from,QPointF to) {
        auto *board=get<QWidget>("rigBoard");
        auto send=[&](QPointF p,QEvent::Type type) {
            const double scale=std::min((board->width()-24.)/320,(board->height()-24.)/200);
            p=QPointF(board->width()/2.,board->height()/2.)+(p-QPointF(160,100))*scale;
            const auto down=type==QEvent::MouseButtonPress;
            QMouseEvent event(type,p,p,p,Qt::LeftButton,down ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            QApplication::sendEvent(board,&event);
        };
        send(from,QEvent::MouseButtonPress);
        send(to,QEvent::MouseButtonRelease);
    }
};
bool visit(Session &s,RigPage page,std::function<void(Controls)> action,bool accept=true) {
    QString error;
    std::exception_ptr failure;
    bool called=false;
    QTimer::singleShot(0,[&]{
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        called=true;
        try {
            CHECK(dialog);
            Controls ui{dialog};
            action(ui);
            if (accept) ui.click("accent");
            else dialog->reject();
        } catch (...) {
            failure=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    bool edited=editRig(nullptr,s,page,error);
    if (failure) std::rethrow_exception(failure);
    CHECK(called && error.isEmpty());
    return edited;
}

void rigEditor() {
    Session s{Project{Document::create(false,{320,200},24,"Arm",48),{},0},{0,10,0},{},{},{},{}};
    auto draw=[](Controls ui) {
        ui.drag({50,90},{90,90});
        ui.drag({90,90},{125,110});
        ui.num("rigRadius")->setValue(26);
        ui.click("rigUndo");
        ui.click("rigRedo");
    };
    CHECK(!visit(s,RigPage::Setup,draw,false) && !s.dirty());
    CHECK(visit(s,RigPage::Setup,draw));
    const auto rest=*s.row().skeleton;
    CHECK(rest.bones.size()==2 && rest.bones[1].parent==rest.bones[0].id);
    CHECK(rest.bones[1].head==rest.bones[0].tail && rest.bones[1].radius==26);
    CHECK(skeletonFrames(rest).isEmpty() && s.before.size()==1);
    CHECK(visit(s,RigPage::Animate,[](Controls ui){ui.num("rigAngle")->setValue(35);}));
    CHECK(s.row().skeleton->bones[0].rotation.keys.keys()==QList<int>({0,10}));
    CHECK(s.row().skeleton->bones[1].rotation.keys.isEmpty());
    CHECK(s.history(true) && s.row().skeleton==rest);
    CHECK(visit(s,RigPage::Setup,[](Controls ui) {
        auto *bones=ui.get<QComboBox>("rigBone");
        bones->setCurrentIndex(1);
        bones->activated(1);
        ui.click("rigIK");
        ui.get<QCheckBox>("rigPin")->click();
    }));
    CHECK(s.row().skeleton->chains.size()==1 && s.row().skeleton->chains.first().count==2);
    CHECK(visit(s,RigPage::IK,[](Controls ui) {
        ui.num("targetX")->setValue(100);
        ui.num("targetY")->setValue(135);
    }));
    const auto posed=*s.row().skeleton;
    CHECK(posed.chains.first().keys.keys()==QList<int>({0,10}));
    CHECK(posed.bones==rest.bones);
    CHECK(QLineF(solve(posed,10).last().tail,{100,135}).length()<.05);
    CHECK(visit(s,RigPage::Bind,[](Controls ui){ui.click("bindOnly");}));
    CHECK(s.row().binding.bones==QVector<int>{rest.bones.first().id});
    CHECK(visit(s,RigPage::Setup,[](Controls ui){ui.click("rigClear");}));
    CHECK(!s.row().skeleton && s.row().binding==Binding{});
    CHECK(s.history(true) && s.row().skeleton==posed && !s.row().binding.bones.isEmpty());
    QString error;
    s.project.doc.layers[0].locked=true;
    CHECK(!editRig(nullptr,s,RigPage::Setup,error) && !error.isEmpty());
}
void groupEdits() {
    auto doc=Document::create(false,{320,200},24,"Loops",48);
    Layer group{doc.nextId++,"Arm",true,false,{}};
    group.stack.group=true;
    Bone bone{1,0,"Wrist",{90,90},{125,110}};
    bone.rotation.keys={{3,Key{0}},{6,Key{40}}};
    group.skeleton=Skeleton{{bone},{}};
    group.playback=GroupPlayback{3,8,19,Playback::Loop};
    doc.layers[0].stack.depth=1;
    doc.layers.prepend(group);
    CHECK(doc.valid());
    Session s{Project{doc,{},0},{0,1,0},{},{},{},{}};
    CHECK(visit(s,RigPage::Animate,[](Controls ui) {
        CHECK(!ui.num("rigAngle")->isEnabled());
        ui.num("rigAngle")->setValue(90);
        auto *frame=ui.get<QSpinBox>("rigFrame");
        for (int f : {4,7,9,12}) {
            ui.click("rigNext");
            CHECK(frame->value()==f);
        }
        ui.num("rigAngle")->setValue(45);
    }));
    const auto &track=s.row().skeleton->bones.first().rotation;
    CHECK(!track.keys.contains(0) && track.keys.size()==2 && track.value(6)==45 && s.target.frame==11);
    auto &rows=s.project.doc.layers;
    rows[0].playback.reset();
    rows[1].stack.depth=0;
    rows.swapItemsAt(0,1);
    s.select({1,0,0});
    CHECK(s.project.doc.valid());
    CHECK(!visit(s,RigPage::Bind,[](Controls ui) {
        CHECK(!ui.get<QPushButton>("rigBind")->isEnabled());
        CHECK(ui.get<QPushButton>("rigJoint")->isChecked());
        ui.get<QPushButton>("bindOnly")->click();
    }));
    CHECK(rows[0].binding==Binding{});
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        rigRendering();
        rigEditor();
        groupEdits();
        std::cout<<"Rig rendering, controls, IK, binding, nested playback and undo passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
