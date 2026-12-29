#include "pen_text.h"
#include "hierarchy.h"
#include "composite.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
QString describe(const Layer &layer) {
    if (layer.transformOnly) return "Transform";
    if (layer.stack.group) return "Group";
    if (!layer.instance.source.isEmpty()) return "Symbol";
    return "Drawing";
}
QString label(const Scene &scene,int row) {
    const auto &layer=scene.layers[row];
    return QString("%1    %2    ·    %3").arg(row+1,2,10,QChar('0')).arg(layer.name,describe(layer));
}
}

ParentResult planParent(const Document &doc, int frame, const ParentEdit &edit) {
    auto fail=[](const QString &reason){return ParentResult{{},-1,reason};};
    if (frame<0 || frame>=doc.extent()) return fail("Choose a frame on this timeline.");
    if (!edit.create && edit.rows.isEmpty()) return fail("Select one or more layers to attach.");
    if (edit.create && edit.name.trimmed().isEmpty()) return fail("Name the new transform layer.");
    if (edit.create && doc.layers.size()>=MaxLayers) return fail("Make room for a new layer on the timeline.");
    QSet<int> selected;
    for (int row : edit.rows) {
        if (row<0 || row>=doc.layers.size() || doc.layers[row].camera)
            return fail("Select a drawing, group, symbol or transform layer.");
        if (stackLocked(doc.layers,row)) return fail("Unlock the selected layers and their groups first.");
        if (selected.contains(row)) return fail("Select each layer once.");
        selected.insert(row);
    }
    auto next=doc;
    int id=edit.parentId;
    const int shift=edit.create ? 1 : 0;
    if (edit.create) {
        id=next.nextId++;
        Layer control{id,edit.name.trimmed(),true,false,{}};
        control.transformOnly=true;
        // Insert an identity transform beneath a shared existing parent.
        // That preserves the full animation for siblings when a control is added.
        if (!edit.rows.isEmpty() && edit.keepPose) {
            const int first=transformParent(doc,edit.rows.first());
            if (first>=0 && std::all_of(edit.rows.cbegin(),edit.rows.cend(),
                    [&](int i){return transformParent(doc,i)==first;}))
                control.parentId=doc.layers[first].id;
        }
        next.layers.prepend(control);
    }
    for (int row : edit.rows) next.layers[row+shift].parentId=id;
    if (!validHierarchy(next)) return fail("Choose a different parent. A layer cannot follow itself or its descendants.");

    // Solve ancestors first when a batch returns several layers to their
    // enclosing groups. The bind matrix retains rotation, shear and reflection.
    auto order=edit.rows;
    auto depth=[&](int i) {
        int count=0;
        for (i+=shift; i>=0; i=transformParent(next,i)) ++count;
        return count;
    };
    std::sort(order.begin(),order.end(),[&](int a,int b){return depth(a)<depth(b);});
    bool changed=edit.create;
    for (int i : order) {
        auto &layer=next.layers[i+shift];
        const auto &old=doc.layers[i];
        if (!edit.keepPose) layer.parentOffset.reset();
        else if (old.parentId!=id) {
            const int p=transformParent(next,i+shift);
            // With a shared parent the controller simply inserts an
            // identity node, even when its parent scales to zero.
            if (edit.create && transformParent(doc,i)==transformParent(next,0)-shift &&
                transformParent(doc,i)>=0) continue;
            const auto world=p<0 ? QTransform{} : worldTransform(next,doc.size,p,frame);
            const auto previous=parentSpace(doc,doc.size,i,frame);
            bool ok=false;
            const auto inverse=world.inverted(&ok);
            if (!ok || !previous.isInvertible())
                return fail("The parent has zero scale here. Move to a different frame or turn off Keep current pose.");
            layer.parentOffset=previous==world ? QTransform{} : previous*inverse;
        }
        changed|=old.parentId!=id || old.parentOffset!=layer.parentOffset;
    }
    if (!changed) return fail("Choose a parent above and check the layers that should follow it.");
    if (!next.valid()) return fail("This change exceeds the transform range. Try a different frame.");
    return {std::move(next),edit.create ? 0 : edit.rows.first(),{}};
}

HierarchyPanel::HierarchyPanel(Session &session, QWidget *parent)
    : CanvasInspector(parent), s(session) {
    setObjectName("hierarchyPanel");
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(12,10,12,10);
    body->setSpacing(8);
    heading=new QLabel;
    heading->setStyleSheet(ui::style("color:@text;font-size:14px;font-weight:600;"));
    body->addWidget(heading);
    field=new QLabel;
    field->setStyleSheet(ui::style("color:@muted;"));
    body->addWidget(field);
    name=new QLineEdit;
    penText(name);
    name->setObjectName("hierarchyName");
    name->setAccessibleName("Transform name");
    name->setMaxLength(96);
    name->installEventFilter(this);
    body->addWidget(name);
    parents=new QComboBox;
    parents->setObjectName("hierarchyParent");
    parents->setAccessibleName("Transform parent");
    parents->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    body->addWidget(parents);

    table=new QTreeWidget;
    table->setObjectName("hierarchyLayers");
    table->setAccessibleName("Child layers");
    table->setHeaderLabels({"Attach layers","Current parent"});
    table->setRootIsDecorated(false);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    table->header()->setSectionResizeMode(1,QHeaderView::Fixed);
    table->setColumnWidth(1,104);
    table->setStyleSheet(ui::style(R"(
        QTreeWidget{background:@well;border:1px solid @line;border-radius:4px;}
        QTreeWidget::item{height:38px;padding:0 3px;}
        QTreeWidget::item:hover{background:@bar;}
        QTreeWidget::indicator{width:22px;height:22px;}
        QTreeWidget::indicator:unchecked{background:@control;border:1px solid @dim;border-radius:3px;}
        QHeaderView::section{background:@bar;color:@muted;border:0;padding:6px;}
        QScrollBar:vertical{background:@well;width:7px;margin:0;}
        QScrollBar::handle:vertical{background:#626870;min-height:18px;border-radius:3px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
        QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:none;}
    )"));
    body->addWidget(table,1);
    keep=new QCheckBox;
    keep->setObjectName("hierarchyKeepPose");
    keep->setToolTip("Use a fixed offset to preserve this frame. Clear to use the existing local values directly.");
    body->addWidget(keep);
    compareAt=new QComboBox;
    compareAt->setObjectName("hierarchyCompare");
    compareAt->setAccessibleName("Compare inherited movement without changing the playhead");
    compareAt->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    body->addWidget(compareAt);
    comparison=new QLabel;
    comparison->setObjectName("hierarchyPoses");
    comparison->setAlignment(Qt::AlignCenter);
    comparison->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    comparison->setFixedHeight(82);
    comparison->hide();
    body->addWidget(comparison);
    note=new QLabel;
    note->setObjectName("hierarchyStatus");
    note->setTextFormat(Qt::PlainText);
    note->setWordWrap(true);
    note->setMinimumHeight(42);
    body->addWidget(note);

    auto *buttons=new QHBoxLayout;
    auto *dismissButton=new QPushButton("Cancel");
    dismissButton->setObjectName("hierarchyCancel");
    ok=new QPushButton;
    ok->setObjectName("hierarchyApply");
    ok->setStyleSheet(ui::style(R"(
        QPushButton:enabled{background:@accent;color:@well;font-weight:600;}
        QPushButton:hover:enabled{background:@onSelected;}
    )"));
    buttons->addWidget(dismissButton,1);
    buttons->addWidget(ok,1);
    body->addLayout(buttons);
    connect(dismissButton,&QPushButton::clicked,this,&HierarchyPanel::dismiss);
    connect(ok,&QPushButton::clicked,this,&HierarchyPanel::apply);
    connect(name,&QLineEdit::returnPressed,ok,&QPushButton::click);
    auto update=[this]{if (editing) validate();};
    connect(name,&QLineEdit::textChanged,this,update);
    connect(parents,&QComboBox::currentIndexChanged,this,update);
    connect(table,&QTreeWidget::itemChanged,this,update);
    connect(keep,&QCheckBox::toggled,this,update);
    connect(compareAt,&QComboBox::currentIndexChanged,this,update);
}

void HierarchyPanel::open(QVector<int> selected, bool create) {
    closeTool();
    const auto &doc=s.project.doc;
    creating=create;
    target=s.target;
    scene=doc.activeScene;
    layer=s.row().id;
    version=s.version;
    heading->setText(create ? "New transform layer" : "Layer parenting");
    setAccessibleName(heading->text());
    name->setVisible(create);
    parents->setVisible(!create);
    field->setText(create ? "Name" : "Parent");
    ok->setText(create ? "Create" : "Apply");
    ok->setIcon(workspaceIcon(create ? Glyph::Plus : Glyph::Check,QColor(ui::well)));
    if (create) {
        const int n=int(std::count_if(doc.layers.cbegin(),doc.layers.cend(),[](const Layer &r){return r.transformOnly;}));
        name->setText(QString("Transform %1").arg(n+1));
    } else {
        parents->addItem("Follow enclosing group",0);
        parents->addItem("Stage  ·  No parent",-1);
    }
    for (int i=0;i<doc.layers.size();++i) {
        const auto &row=doc.layers[i];
        if (row.camera) continue;
        const auto title=label(doc,i);
        if (!create) parents->addItem(title,row.id);
        const int p=transformParent(doc,i);
        const bool locked=stackLocked(doc.layers,i);
        const auto from=p>=0 ? doc.layers[p].name : QString("Stage");
        const auto caption=QString("%1   %2").arg(i+1,2,10,QChar('0')).arg(row.name);
        auto *item=new QTreeWidgetItem(table,{caption,from});
        item->setData(0,Qt::UserRole,i);
        item->setToolTip(0,locked ? title+"  ·  Unlock the layer or group first." : title);
        item->setToolTip(1,from);
        item->setCheckState(0,!locked && selected.contains(i) ? Qt::Checked : Qt::Unchecked);
        item->setDisabled(locked);
        if (row.transformOnly) item->setForeground(0,QColor(ui::accent));
        item->setForeground(1,QColor(ui::muted));
        if (i==target.row) table->setCurrentItem(item);
    }
    if (!create) parents->setCurrentIndex(parents->findData(s.row().parentId));
    keep->setText(QString("Keep current pose at frame %1").arg(target.frame+1));
    keep->setChecked(true);
    compareAt->addItem("Preview before and after…",-1);
    compareAt->addItem("First pose · F1",0);
    compareAt->addItem(QString("Current pose · F%1").arg(target.frame+1),target.frame);
    compareAt->addItem(QString("Last pose · F%1").arg(doc.length),doc.length-1);
    editing=true;
    validate();
    if (create) {
        name->setFocus();
        name->selectAll();
    }
}

void HierarchyPanel::closeTool() {
    editing=false;
    table->clear();
    parents->clear();
    compareAt->clear();
    comparison->clear();
    comparison->hide();
    ok->setEnabled(false);
}

void HierarchyPanel::dismiss() {
    closeTool();
    if (closeRequested) closeRequested();
}

bool HierarchyPanel::current() const {
    return editing && version==s.version && scene==s.project.doc.activeScene &&
           target.frame==s.target.frame && target.row==s.target.row && target.art==s.target.art &&
           target.row>=0 && target.row<s.project.doc.layers.size() && layer==s.row().id;
}

void HierarchyPanel::sync() {
    if (editing && !current()) dismiss();
}

ParentResult HierarchyPanel::validate() {
    if (!current()) return {};
    ParentEdit options;
    options.create=creating;
    if (creating) options.name=name->text();
    else options.parentId=parents->currentData().toInt();
    options.keepPose=keep->isChecked();
    for (int i=0;i<table->topLevelItemCount();++i) {
        const auto *item=table->topLevelItem(i);
        if (item->checkState(0)==Qt::Checked) options.rows.append(item->data(0,Qt::UserRole).toInt());
    }
    auto plan=planParent(s.project.doc,target.frame,options);
    compareAt->setEnabled(plan.doc.has_value());
    comparison->setVisible(plan.doc && compareAt->currentIndex()>0);
    if (plan.doc && compareAt->currentIndex()>0) comparePoses(*plan.doc);
    if (plan.doc && !creating && options.rows.contains(target.row)) plan.row=target.row;
    ok->setEnabled(plan.doc.has_value());
    note->setStyleSheet(ui::style(plan.doc ? "color:@muted;" : "color:@playhead;"));
    note->setText(!plan.doc ? plan.error : options.rows.isEmpty() ?
        "Creates an empty control. Attach layers later with Set parent." :
        options.keepPose ? "Other frames follow the parent’s motion. Stacking stays unchanged." :
        "Clears parent offsets. Artwork may move on this frame.");
    return plan;
}

void HierarchyPanel::comparePoses(const Document &after) {
    // Evaluate both temporary views at the same clock. No seeking, commits
    // or full-size image allocations when reviewing a parenting change.
    const int frame=compareAt->currentData().toInt();
    const int width=std::clamp(this->width()-26,180,266)/2;
    QPixmap strip(width*4,164);
    strip.setDevicePixelRatio(2.);
    strip.fill(QColor(ui::well));
    QPainter p(&strip);
    auto sample=[&](const Document &doc,int x,QString title) {
        const auto size=doc.size.scaled(QSize(width*2-8,124),Qt::KeepAspectRatio).expandedTo({1,1});
        QImage image(size,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter paint(&image);
        const auto transform=QTransform::fromScale(double(size.width())/doc.size.width(),
                                                    double(size.height())/doc.size.height());
        compositeTimeline(paint,doc,frame,transform,false,size);
        paint.end();
        image.setDevicePixelRatio(2.);
        p.drawImage(QPointF(x+(width-size.width()/2.)/2.,(64-size.height()/2.)/2.),image);
        p.setPen(QColor(ui::text));
        p.drawText(QRect(x,64,width,18),Qt::AlignCenter,title);
    };
    sample(s.project.doc,0,"Before");
    sample(after,width,"After");
    p.end();
    comparison->setPixmap(strip);
    comparison->setAccessibleName(QString("Before and after parenting at frame %1").arg(frame+1));
}

bool HierarchyPanel::apply() {
    if (!current()) {sync();return false;}
    if (prepare) prepare();
    // Build from the live document again so a pending form can never replace
    // edits made through the canvas or timeline since it was opened.
    auto plan=validate();
    if (!plan.doc) return false;
    QString error;
    if (!fitsStorage(*plan.doc,error) ||
        !s.commit(std::move(*plan.doc),{plan.row,target.frame,creating ? 0 : target.art})) {
        note->setStyleSheet(ui::style("color:@danger;"));
        note->setText(error.isEmpty() ? "Could not apply this layer change." : error);
        return false;
    }
    closeTool();
    if (applied) applied();
    return true;
}

bool HierarchyPanel::eventFilter(QObject *obj, QEvent *event) {
    if (obj==name && event->type()==QEvent::ShortcutOverride) {
        const int key=static_cast<QKeyEvent *>(event)->key();
        if (key==Qt::Key_Return || key==Qt::Key_Enter) {
            event->accept();
            return true;
        }
    }
    return CanvasInspector::eventFilter(obj,event);
}

bool HierarchyPanel::keyPress(int key,Qt::KeyboardModifiers mods) {
    if (!editing || (mods & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))) return false;
    if (key==Qt::Key_Escape) dismiss();
    else if (key==Qt::Key_Return || key==Qt::Key_Enter) apply();
    else return false;
    return true;
}
} // namespace cel
