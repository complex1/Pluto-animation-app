#include "live_background.h"
#include "ui_theme.h"
#include "inline_color.h"
#include "workspace_icons.h"
#include <QtWidgets>

namespace cel {
LiveBackground::LiveBackground(Session &session,QWidget *parent)
    : CanvasInspector(parent),s(session) {
    setObjectName("liveBackground");
    auto *box=new QVBoxLayout(this);
    box->setContentsMargins(12,8,12,12);
    auto *header=new QHBoxLayout;
    header->addWidget(new QLabel("Background"),1);
    auto *close=new QPushButton;
    close->setObjectName("backgroundClose");
    iconButton(close,Glyph::Close,"Close background",26);
    header->addWidget(close);
    connect(close,&QPushButton::clicked,this,[this]{if(closeRequested)closeRequested();});
    box->addLayout(header);
    auto *matte=new QComboBox;
    matte->setObjectName("canvasBackdrop");
    matte->setAccessibleName("Preview backdrop");
    matte->setToolTip("Only visible behind transparent paint on this canvas. Never exported.");
    matte->addItems({"Checkerboard","White","Black"});
    matte->setCurrentIndex(1);
    auto *line=new QHBoxLayout;
    line->addWidget(new QLabel("View only"));
    line->addWidget(matte,1);
    box->addLayout(line);
    connect(matte,&QComboBox::currentIndexChanged,this,[this](int i){if (backdropChanged) backdropChanged(i);});
    box->addWidget(new QLabel("Project background"));
    clear=new QPushButton("Transparent");
    clear->setObjectName("backgroundClear");
    clear->setIcon(workspaceIcon(Glyph::Background));
    clear->setCheckable(true);
    connect(clear,&QPushButton::clicked,this,[this](bool on){change(on?QColor():editor->color(),true);});
    box->addWidget(clear);
    infinite=new QCheckBox("Infinite background");
    infinite->setObjectName("infiniteBackground");
    infinite->setToolTip("Fill beyond the canvas when the camera moves outside it");
    include=new QCheckBox("Include in symbols");
    include->setObjectName("includeBackgroundInSymbols");
    include->setToolTip("Show the background when this source is placed in a scene");
    for (auto *control:{infinite,include}) {
        box->addWidget(control);
        connect(control,&QCheckBox::clicked,this,[this,control](bool on){
            if (prepare) prepare();
            auto next=s.project.doc;
            if (control==infinite) next.infiniteBackground=on;
            else next.includeBackgroundInSymbols=on;
            commit(std::move(next));
            sync();
        });
    }
    editor=new InlineColor;
    editor->setObjectName("backgroundColor");
    editor->changed=[this](QColor c,bool final){change(c,final);};
    editor->pickRequested=[this]{
        if (pick) pick([this](QColor c){if (c.isValid()) change(c,true);});
    };
    box->addWidget(editor);
    auto *row=new QHBoxLayout;
    box->addLayout(row);
    for (auto c:{"#ffffff","#fff7e2","#ffc5aa","#88c7ef","#6460ac","#222237","#0e0e17"}) {
        auto *ink=new QPushButton;
        ink->setToolTip(c);
        ink->setAccessibleName(QString("Set background to ")+c);
        ink->setFixedSize(24,24);
        ink->setStyleSheet(ui::style(QString("background:%1;padding:0;border-radius:12px;border:1px solid @dim;").arg(c)));
        connect(ink,&QPushButton::clicked,this,[this,c]{change(QColor(c),true);});
        row->addWidget(ink);
    }
    box->addStretch();
}
void LiveBackground::sync() {
    if (previewing) return;
    const auto c=s.project.doc.background;
    infinite->setChecked(s.project.doc.infiniteBackground);
    include->setChecked(s.project.doc.includeBackgroundInSymbols);
    include->setVisible(!s.project.doc.excludedSources.isEmpty());
    clear->setChecked(!c.isValid());
    if (c.isValid()) editor->setColor(c);
}
void LiveBackground::change(QColor c,bool final) {
    if (!previewing && prepare) prepare();
    auto next=s.project.doc;
    next.background=c;
    previewing=!final;
    clear->setChecked(!c.isValid());
    preview(final ? nullptr : &next);
    if (final) {
        if (c!=s.project.doc.background) commit(std::move(next));
        sync();
    }
}
bool LiveBackground::cancel() {
    if (!previewing && !editor->dragging()) return false;
    editor->cancel();
    previewing=false;
    preview(nullptr);
    sync();
    return true;
}
}
