#include "layers.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while (false)

struct Inspector {
    Session s;
    Layers pane{s};
    std::optional<Document> draft;
    QLineEdit *filter,*name;
    QTreeWidget *tree;
    QSlider *opacity;
    Document &doc=s.project.doc;
    Inspector() {
        doc=Document::create(false,{320,180},24,"Workspace",48);
        auto &rows=doc.layers;
        rows[0].name="Sea";
        rows[0].drawings[0].artwork[0].name="Ripples";
        rows[0].drawings[0].artwork.append(Artwork{});
        rows[0].drawings[0].artwork[1].pixels.size=doc.size;
        rows[0].drawings[0].artwork[1].name="Foam";
        rows.append(Layer{doc.nextId++,"Sky",true,false,{}});
        rows[1].stack.group=true;
        rows[1].stack.collapsed=true;
        rows.append(Layer{doc.nextId++,"Cloud",true,false,{doc.blankDrawing(0,48)}});
        rows.last().stack.depth=1;
        rows.append(Layer{doc.nextId++,"Stars",true,true,{doc.blankDrawing(0,48)}});
        rows.last().stack.depth=1;
        rows.append(Layer{doc.nextId++,"Sand",true,false,{doc.blankDrawing(0,48)}});
        CHECK(doc.valid());
        s.select({0,12,0});
        pane.preview=[this](const Document *d){ if (d) draft=*d; else draft.reset(); };
        pane.prepare=[this]{pane.cancel();};
        pane.changed=[this]{pane.sync();};
        filter=get<QLineEdit>("layerSearch");
        name=get<QLineEdit>("layerRename");
        tree=get<QTreeWidget>("layerTree");
        opacity=get<QSlider>("layerOpacity");
        pane.sync();
        pane.resize(255,385);
        pane.show();
        QApplication::processEvents();
        CHECK(!QApplication::activeModalWidget() && pane.width()<=255);
    }
    template<class T> T *get(QString id) {
        auto *w=pane.findChild<T *>(id);
        CHECK(w);
        return w;
    }
    void click(QString id) {
        auto *w=get<QPushButton>(id);
        CHECK(w->isEnabled());
        w->click();
    }
    void key(QWidget *w,int code) {
        QKeyEvent event(QEvent::KeyPress,code,Qt::NoModifier);
        QApplication::sendEvent(w,&event);
        QApplication::processEvents();
    }
    void drag(QTreeWidgetItem *from,QTreeWidgetItem *to,int edge) {
        const auto a=tree->visualItemRect(from).center();
        const auto box=tree->visualItemRect(to);
        QPoint b=box.center();
        if (edge<0) b.setY(box.top()+2);
        else if (edge>0) b.setY(box.bottom()-2);
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
            const auto at=type==QEvent::MouseButtonPress?a:b;
            QMouseEvent event(type,at,at,at,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                              type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(),&event);
        }
        QApplication::processEvents();
    }
    void undo() {
        CHECK(s.history(true));
        pane.sync();
    }
};

void names() {
    Inspector a;
    auto *sea=a.tree->topLevelItem(0),*sky=a.tree->topLevelItem(1);
    a.tree->topLevelItem(2)->setSelected(true);
    a.pane.focusSearch();
    a.filter->setText("Sand");
    CHECK(a.pane.selectedRows().isEmpty() && !a.get<QPushButton>("layerAdd")->isEnabled());
    a.filter->setText("cLOuD");
    CHECK(sea->isHidden() && !sky->isHidden() && sky->isExpanded() &&
          !sky->child(0)->isHidden() && sky->child(1)->isHidden());
    CHECK(!a.s.dirty() && a.pane.selectedRows().isEmpty());
    CHECK(!a.get<QPushButton>("layerDelete")->isEnabled() && !a.opacity->isEnabled());
    a.key(a.filter,Qt::Key_Escape);
    CHECK(a.filter->text().isEmpty() && !sky->isExpanded() && sea->isSelected());
    a.filter->setText("cloud");
    a.key(a.filter,Qt::Key_Return);
    CHECK(a.s.target.row==2 && a.s.target.frame==12 && !a.doc.layers[1].stack.collapsed);
    sky->setExpanded(false);
    CHECK(sky->isExpanded() && a.pane.selectedRows()==QVector<int>{2});
    a.filter->clear();
    const auto before=a.s.before.size();
    a.pane.renameCurrent();
    CHECK(a.name->isVisible() && a.name->selectedText()=="Cloud");
    a.name->setText("Rain");
    a.key(a.name,Qt::Key_Escape);
    CHECK(!a.name->isVisible() && a.s.row().name=="Cloud" && a.s.before.size()==before);
    a.tree->itemDoubleClicked(sky->child(0),0);
    a.name->setText("  Sunrise  ");
    a.key(a.name,Qt::Key_Return);
    CHECK(a.s.row().name=="Sunrise" && a.s.before.size()==before+1);
    a.undo();
    CHECK(a.s.row().name=="Cloud");
    a.s.select({3,12,0});
    a.pane.sync();
    a.pane.renameCurrent();
    CHECK(!a.name->isVisible() && !a.opacity->isEnabled());
    a.filter->setText("missing");
    CHECK(a.pane.selectedRows().isEmpty() && !a.get<QPushButton>("layerDuplicate")->isEnabled());
}

void penBatch() {
    Inspector a;
    auto *tree=a.tree;
    auto *count=a.get<QLabel>("layerSelectionCount");
    using Caps=QInputDevice::Capability;
    QPointingDevice stylus("Layer pen",873,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,Caps::Position|Caps::Pressure,1,1);
    auto tap=[&](int row,int column=0){
        auto *item=tree->topLevelItem(row);
        tree->scrollToItem(item);
        QApplication::processEvents();
        const QPoint p(tree->columnViewportPosition(column)+tree->columnWidth(column)/2,
            tree->visualItemRect(item).center().y());
        CHECK(tree->viewport()->rect().contains(p));
        for (auto type:{QEvent::TabletPress,QEvent::TabletRelease}) {
            const bool up=type==QEvent::TabletRelease;
            QTabletEvent e(type,&stylus,p,tree->viewport()->mapToGlobal(p),up?0.:.6,0,0,0,0,0,Qt::NoModifier,
                Qt::LeftButton,up?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(tree->viewport(),&e);
            CHECK(e.isAccepted());
        }
    };
    a.click("layerSelect");
    CHECK(a.pane.selectedRows().isEmpty() && count->text()=="0 selected");
    tap(0);
    tap(2);
    CHECK(a.pane.selectedRows()==QVector<int>({0,4}) && count->text()=="2 selected");
    CHECK(tree->topLevelItem(2)->checkState(0)==Qt::Checked);
    CHECK(!a.get<QPushButton>("layerDown")->isEnabled());
    a.drag(tree->topLevelItem(2),tree->topLevelItem(0),-1);
    CHECK(!a.s.dirty() && a.pane.selectedRows()==QVector<int>({0,4}));
    tap(1,1);
    CHECK(!a.doc.layers[1].visible && a.doc.layers[0].visible && a.doc.layers[4].visible);
    tap(2,2);
    CHECK(a.doc.layers[4].locked && !a.doc.layers[0].locked && a.pane.selectedRows()==QVector<int>({0,4}));
    a.undo();
    a.undo();
    a.click("layerSelectClear");
    a.pane.sync();
    CHECK(a.pane.selectedRows().isEmpty() && !a.s.dirty());
    tap(0);
    tap(1);
    tap(2);
    CHECK(count->text()=="3 selected" && a.get<QPushButton>("groupPreview")->isVisible());
    a.click("layerSelectDone");
    CHECK(count->isHidden() && !tree->topLevelItem(0)->data(0,Qt::CheckStateRole).isValid());
    CHECK(a.pane.selectedRows()==QVector<int>({0,1,4}));
    a.click("groupPreview");
    auto *menu=a.get<QMenu>("layerStackPlan");
    CHECK(menu->isVisible());
    const int actions=int(menu->actions().size());
    menu->actions().at(actions-2)->trigger();
    menu->close();
    CHECK(a.doc.layers.size()==6 && a.doc.layers.first().stack.group && a.s.before.size()==1);
    a.undo();
    CHECK(!a.s.dirty() && a.doc.layers.size()==5);
    a.click("layerArtwork");
    a.click("layerSelect");
    tap(1);
    tap(0,2);
    CHECK(a.s.drawing()->artwork[0].locked && !a.s.drawing()->artwork[1].locked);
    CHECK(count->text()=="1 selected" && tree->topLevelItem(1)->isSelected());
    a.click("layerSelectDone");
}

void levels() {
    Inspector a;
    a.tree->topLevelItem(2)->setSelected(true);
    a.opacity->setSliderDown(true);
    a.opacity->setValue(25);
    a.opacity->setValue(45);
    CHECK(a.draft && a.draft->layers[0].opacity==.45 && a.draft->layers[4].opacity==.45);
    CHECK(!a.s.dirty() && a.s.row().opacity==1.);
    CHECK(a.pane.cancel() && !a.draft && a.opacity->value()==100);
    a.opacity->setSliderDown(false);
    CHECK(!a.s.dirty());
    a.opacity->setSliderDown(true);
    a.opacity->setValue(37);
    a.opacity->setValue(72);
    a.opacity->setSliderDown(false);
    CHECK(a.s.before.size()==1 && !a.draft && a.s.row().opacity==.72 && a.doc.layers[4].opacity==.72);
    a.undo();
    CHECK(a.s.row().opacity==1. && a.doc.layers[4].opacity==1.);
    a.opacity->setSliderDown(true);
    a.opacity->setValue(50);
    a.s.select({0,14,0});
    a.pane.sync();
    CHECK(!a.draft && !a.s.dirty() && a.opacity->value()==100);
}

void compositing() {
    Inspector a;
    auto *button=a.get<QPushButton>("layerBlend");
    auto *menu=a.get<QMenu>("layerBlendMenu");
    auto *field=a.get<QSpinBox>("layerOpacityValue");
    CHECK(button->text()=="Normal" && button->y()<a.tree->y() && field->y()<a.tree->y());
    CHECK(!a.filter->isVisible());
    a.click("layerFind");
    CHECK(a.filter->isVisible());
    a.key(a.filter,Qt::Key_Escape);
    CHECK(!a.filter->isVisible());
    QHash<QString,QAction *> modes;
    for (auto *item:menu->actions()) if (!item->isSeparator()) {
        modes.insert(item->text(),item);
        CHECK(button->fontMetrics().horizontalAdvance(item->text())+36<=button->width());
    }
    CHECK(modes.size()==int(Blend::Count) && modes["Normal"]->isChecked());
    CHECK(!modes["Pass through"]->isEnabled());
    button->click();
    CHECK(menu->isVisible());
    menu->setActiveAction(modes["Multiply"]);
    QEventLoop wait;
    QTimer::singleShot(180,&wait,&QEventLoop::quit);
    wait.exec();
    CHECK(a.draft && a.draft->layers[0].stack.blend==Blend::Multiply);
    CHECK(!a.s.dirty() && a.s.row().stack.blend==Blend::Normal);
    a.key(menu,Qt::Key_Escape);
    CHECK(!menu->isVisible() && !a.draft && !a.s.dirty());
    button->click();
    menu->setActiveAction(modes["Lighter Color"]);
    a.key(menu,Qt::Key_Return);
    CHECK(!a.draft && a.s.row().stack.blend==Blend::LighterColor && a.s.before.size()==1);
    CHECK(button->text()=="Lighter Color" && modes["Lighter Color"]->isChecked());
    auto enter=[&](const char *text,int key) {
        field->setFocus();
        field->findChild<QLineEdit *>()->setText(text);
        a.key(field,key);
    };
    enter("37%",Qt::Key_Escape);
    CHECK(field->value()==100 && a.s.row().opacity==1. && a.s.before.size()==1);
    enter("0%",Qt::Key_Return);
    CHECK(field->text()=="0%" && a.s.row().opacity==0. && a.s.before.size()==2);
    enter("64%",Qt::Key_Return);
    CHECK(a.s.before.size()==3 && a.opacity->value()==64 && a.s.row().opacity==.64);
    a.tree->topLevelItem(2)->setSelected(true);
    CHECK(button->text()=="Mixed" && field->text()=="—");
    for (auto *item:modes) CHECK(!item->isChecked());
    enter("64%",Qt::Key_Return);
    CHECK(a.s.before.size()==4 && a.doc.layers[4].opacity==.64);
    a.undo();
    CHECK(a.doc.layers[4].opacity==1. && a.doc.layers[0].opacity==.64);
    a.pane.clearSelection();
    a.tree->topLevelItem(1)->setExpanded(true);
    a.s.select({3,12,0});
    a.pane.sync();
    CHECK(!button->isEnabled() && !field->isEnabled());
    a.s.select({0,12,0});
    a.pane.sync();
    a.click("layerArtwork");
    enter("52%",Qt::Key_Return);
    modes["Multiply"]->trigger();
    CHECK(a.s.artwork()->opacity==.52 && a.s.row().opacity==.64);
    CHECK(a.s.artwork()->stack.blend==Blend::Multiply && a.s.row().stack.blend==Blend::LighterColor);
}

void penOpacity() {
    Inspector a;
    auto *row=a.get<QWidget>("layerOpacityValuePenRow");
    auto *key=a.get<QPushButton>("layerOpacityKey");
    CHECK(row->isVisible() && a.opacity->isHidden());
    const auto event=[row](QEvent::Type type,int x) {
        const QPoint pt(x,15);
        QMouseEvent e(type,pt,pt,row->mapToGlobal(pt),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                      type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(row,&e);
    };
    key->click();
    a.s.select({0,18,0});
    a.pane.sync();
    CHECK(!key->isChecked());
    event(QEvent::MouseButtonPress,130);
    event(QEvent::MouseMove,100);
    event(QEvent::MouseMove,70);
    CHECK(a.draft && a.s.propertyMotion(*a.draft).value(Opacity,18)<100);
    CHECK(a.s.before.size()==1 && a.s.propertyMotion().value(Opacity,18)==100);
    event(QEvent::MouseButtonRelease,70);
    CHECK(!a.draft && key->isChecked() && a.s.before.size()==2);
    a.undo();
    CHECK(!key->isChecked() && a.opacity->value()==100);
    event(QEvent::MouseButtonPress,130);
    event(QEvent::MouseMove,70);
    CHECK(a.draft);
    a.s.select({0,21,0});
    a.pane.sync();
    event(QEvent::MouseButtonRelease,70);
    CHECK(!a.draft && !key->isChecked() && a.s.before.size()==1 && a.opacity->value()==100);
}

void opacityKeys() {
    for (const bool art:{false,true}) {
        Inspector a;
        if (art) a.click("layerArtwork");
        const auto seek=[&](int frame){a.s.select({0,frame,0});a.pane.sync();};
        a.opacity->setValue(60);
        a.click("layerOpacityKey");
        auto *key=a.get<QPushButton>("layerOpacityKey");
        CHECK(key->isChecked() && a.opacity->value()==60);
        CHECK(a.s.propertyMotion().tracks[Opacity].keys[12].value==60);
        seek(24);
        CHECK(!key->isChecked());
        a.opacity->setSliderDown(true);
        a.opacity->setValue(45);
        a.opacity->setValue(0);
        CHECK(a.draft && a.s.propertyMotion(*a.draft).value(Opacity,24)==0);
        CHECK(a.s.propertyMotion().value(Opacity,24)==60);
        a.opacity->setSliderDown(false);
        CHECK(a.s.before.size()==3 && key->isChecked());
        CHECK(a.doc.valid() && a.s.propertyMotion().value(Opacity,18)==30);
        if (art) CHECK(a.s.row().motion.empty());
        seek(18);
        CHECK(a.opacity->value()==30);
        a.click("layerOpacityKey");
        CHECK(a.s.propertyMotion().tracks[Opacity].keys.size()==3);
        a.undo();
        CHECK(a.s.propertyMotion().tracks[Opacity].keys.size()==2);
        seek(24);
        a.click("layerOpacityKey");
        seek(12);
        a.click("layerOpacityKey");
        CHECK(a.s.propertyMotion().empty() && a.opacity->value()==60);
    }
    Inspector old;
    auto &r=old.doc.layers.first();
    r.opacity=.5;
    r.motion.setKey(Opacity,0);
    r.motion.setValue(Opacity,24,20,true,false);
    old.pane.sync();
    CHECK(old.opacity->value()==30);
    old.opacity->setValue(90);
    CHECK(old.s.row().opacity==1 && old.s.row().motion.value(Opacity,0)==50 &&
          old.s.row().motion.value(Opacity,12)==90 && old.s.row().motion.value(Opacity,24)==10);
}

void artwork() {
    Inspector a;
    int requested=-1;
    a.pane.separateArtwork=[&](int id){requested=id;};
    a.click("layerArtwork");
    CHECK(a.get<QPushButton>("artworkHold")->text().contains("Ripples"));
    a.click("artworkHold");
    auto *preview=a.get<QMenu>("layerStackPlan");
    CHECK(preview->actions().at(1)->text().contains("Ripples"));
    CHECK(preview->actions().at(2)->text().contains("Foam"));
    for (auto *action:preview->actions())
        if (action->text()=="Separate artwork into tracks") action->trigger();
    CHECK(requested==a.s.drawing()->id && !a.s.dirty());
    preview->close();
    QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    a.filter->setText("foa");
    a.key(a.filter,Qt::Key_Return);
    CHECK(a.s.target.art==1 && a.s.target.row==0 && a.s.target.frame==12);
    a.pane.renameCurrent();
    a.name->setText("Whitewater");
    a.key(a.name,Qt::Key_Return);
    CHECK(a.s.artwork()->name=="Whitewater" && a.s.row().name=="Sea" && a.filter->text().isEmpty());
    a.opacity->setSliderDown(true);
    a.opacity->setValue(76);
    CHECK(a.draft && a.draft->layers[0].drawings[0].artwork[1].opacity==.76 &&
          a.s.artwork()->opacity==1.);
    a.opacity->setSliderDown(false);
    CHECK(a.s.artwork()->opacity==.76 && a.s.row().opacity==1.);
    a.drag(a.tree->topLevelItem(1),a.tree->topLevelItem(0),-1);
    CHECK(a.s.target.art==0 && a.s.artwork()->name=="Whitewater" && a.doc.valid());
    a.undo();
    CHECK(a.s.target.art==1 && a.s.artwork()->name=="Whitewater");
    int renameRow=-1;
    a.pane.renameTimeline=[&](int row){renameRow=row;};
    a.pane.showTimelineMenu(0,{12,10});
    a.get<QAction>("timelineLayerRename")->trigger();
    a.get<QMenu>("timelineLayerMenu")->close();
    CHECK(renameRow==0 && a.get<QPushButton>("layerArtwork")->isChecked());
    QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    a.pane.showTimelineMenu(0,{12,10});
    a.get<QAction>("timelineLayerDuplicate")->trigger();
    a.get<QMenu>("timelineLayerMenu")->close();
    CHECK(a.doc.layers.size()==6 && a.s.target.frame==12 && a.s.row().name=="Sea copy" &&
          a.s.drawing()->artwork.size()==2);
}

void layerCommands() {
    Inspector a;
    int transformed=-1,edited=-1;
    a.pane.transformGroup=[&]{transformed=a.s.target.row;};
    a.pane.editSymbol=[&]{edited=a.s.target.row;};
    auto close=[] {
        if (auto *m=QApplication::activePopupWidget()) m->close();
        QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    };
    auto timeline=[&](int row) {
        a.pane.showTimelineMenu(row,{12,10});
        QApplication::processEvents();
        return a.get<QMenu>("timelineLayerMenu");
    };
    auto *group=timeline(1);
    CHECK(!group->findChild<QAction *>("timelineLayerRasterize")->isEnabled()); // Locked child.
    auto *command=group->findChild<QAction *>("timelineLayerTransformGroup");
    CHECK(command->isVisible() && command->isEnabled());
    command->trigger();
    CHECK(transformed==1 && !a.s.dirty());
    close();
    a.doc.layers[3].locked=false;
    a.pane.sync();
    a.click("layerMore");
    CHECK(a.get<QAction>("layerTransformGroup")->isVisible());
    auto *raster=a.get<QAction>("layerRasterize");
    CHECK(raster->isEnabled() && raster->text()=="Rasterize group");
    raster->trigger();
    close();
    CHECK(!a.s.row().stack.group && a.doc.layers.size()==3 && a.s.row().name=="Sky");
    a.undo();
    a.click("layerGroup");
    CHECK(a.get<QAction>("groupMenuRasterize")->isEnabled());
    close();
    auto *merge=timeline(0)->findChild<QAction *>("timelineLayerMergeDown");
    CHECK(merge->isEnabled());
    merge->trigger();
    close();
    CHECK(a.s.target.row==0 && a.doc.layers.size()==2 && a.s.row().name=="Sky");
    a.undo();

    a.doc.layers[0].effects={makeEffect(Fx::Blur)};
    a.s.select({4,12,0});
    a.pane.sync();
    auto *fx=timeline(0)->findChild<QAction *>("timelineLayerRasterizeEffects");
    CHECK(fx->isVisible() && fx->isEnabled() && fx->text()=="Rasterize effects");
    fx->trigger();
    close();
    CHECK(a.s.target.row==0 && a.s.drawing()->artwork.size()==1 && a.s.row().effects.isEmpty());
    a.undo();
    CHECK(a.s.drawing()->artwork.size()==2 && a.s.row().effects.size()==1);
    a.doc.layers[0].effects={makeEffect(Fx::LineBoil)};
    a.click("layerMore");
    CHECK(!a.get<QAction>("layerRasterizeEffects")->isEnabled() && a.get<QAction>("layerRasterize")->isEnabled());
    close();
    a.doc.layers[0].effects.clear();

    a.s.select({0,12,0});
    a.pane.sync();
    a.click("layerArtwork");
    a.doc.layers[0].drawings[0].artwork[0].effects={makeEffect(Fx::Blur)};
    a.pane.sync();
    a.click("layerMore");
    auto *childFx=a.get<QAction>("layerRasterizeEffects");
    CHECK(childFx->isEnabled() && childFx->isVisible());
    childFx->trigger();
    close();
    CHECK(a.s.childTarget() && a.s.drawing()->artwork.size()==2 && a.s.artwork()->effects.isEmpty());
    a.undo();
    CHECK(a.s.artwork()->effects.size()==1);
    a.doc.layers[0].drawings[0].artwork[0].effects.clear();
    a.pane.sync();
    a.click("layerMore");
    CHECK(!a.get<QAction>("layerEditSymbol")->isVisible() && !a.get<QAction>("layerTransformGroup")->isVisible());
    a.get<QAction>("layerMergeDown")->trigger();
    close();
    CHECK(a.s.drawing()->artwork.size()==1 && a.s.artwork()->name=="Foam" && a.doc.layers.size()==5);
    a.undo();

    const auto leaf=Document::create(false,a.doc.size,24,"Actor",2);
    a.doc.symbols={{"leaf",leaf,a.doc.size,24}};
    a.doc.layers.last().drawings.clear();
    a.doc.layers.last().instance.source="leaf";
    CHECK(a.doc.valid());
    auto *symbol=timeline(4)->findChild<QAction *>("timelineLayerEditSymbol");
    CHECK(symbol->isEnabled() && symbol->isVisible());
    symbol->trigger();
    close();
    CHECK(edited==4 && a.s.target.row==4 && !a.s.dirty());
}

void reorder() {
    Inspector a;
    a.drag(a.tree->topLevelItem(0),a.tree->topLevelItem(1),0);
    CHECK(a.doc.layers[0].name=="Sky" && !a.doc.layers[0].stack.collapsed &&
          a.s.target.row==1 && a.s.row().stack.depth==1 && a.s.row().name=="Sea");
    CHECK(a.s.before.size()==1 && a.s.target.frame==12 && a.doc.valid());
    a.undo();
    CHECK(a.s.row().name=="Sea" && a.s.row().stack.depth==0);
    a.drag(a.tree->topLevelItem(2),a.tree->topLevelItem(0),-1);
    CHECK(a.s.target.row==0 && a.s.row().name=="Sand" && a.doc.layers[1].name=="Sea");
    a.click("layerDuplicate");
    CHECK(a.doc.layers.size()==6 && a.s.row().name=="Sand copy" && a.doc.valid());
    a.filter->setText("Sand");
    a.click("layerAdd");
    CHECK(a.filter->text().isEmpty() && a.s.row().name=="Layer 7" && a.doc.valid());
}

void thumbnails() {
    Inspector a;
    const QSize size(120,90);
    auto leaf=Document::create(false,size,24,"Leaf",2);
    leaf.background=Qt::red;
    auto parent=Document::create(false,size,24,"Parent",2);
    auto linked=[](Document &doc,QString source) {
        Layer row{doc.nextId++,"Instance",true,false,{}};
        row.instance.source=source;
        row.instance.mode=Playback::Loop;
        doc.layers.append(row);
    };
    linked(parent,"leaf");
    a.doc=Document::create(false,size,24,"Loops",24);
    a.doc.symbols={{"leaf",leaf,size,24},{"parent",parent,size,24}};
    linked(a.doc,"parent");
    linked(a.doc,"parent");
    Layer graphic{a.doc.nextId++,"Triangle",true,false,{}};
    VectorShape shape;
    shape.path.moveTo(5,75);
    shape.path.lineTo(10,10);
    shape.path.lineTo(100,75);
    shape.path.closeSubpath();
    shape.fill=Qt::cyan;
    graphic.vectorArt=VectorArt{{shape}};
    graphic.morph[{0,1}]={{0,{{10,10}}},{1,{{95,10}}}};
    a.doc.layers.append(graphic);
    CHECK(a.doc.valid());
    auto frame=[&](int f){a.s.select({0,f});a.pane.sync();};
    auto icon=[&](int row){return a.tree->topLevelItem(row)->icon(0);};
    auto image=[&](int row){return icon(row).pixmap(72,44).toImage();};
    frame(0);
    const auto first=icon(1),triangle=icon(3);
    const auto red=image(1),left=image(3);
    CHECK(!red.isNull() && !left.isNull() && first.cacheKey()==icon(2).cacheKey());
    frame(1);
    CHECK(image(3)!=left);
    frame(2);
    CHECK(icon(1).cacheKey()==first.cacheKey());
    frame(0);
    CHECK(icon(3).cacheKey()==triangle.cacheKey());
    auto changed=a.doc;
    changed.symbols.first().scene.background=Qt::blue;
    changed.layers.last().vectorArt->shapes.first().fill=Qt::yellow;
    CHECK(a.s.commit(changed,{0,0}));
    frame(0);
    CHECK(image(1)!=red && image(3)!=left);
    a.undo();
    CHECK(image(1)==red && image(3)==left);
    a.pane.hide();
    frame(1);
    a.pane.show();
    CHECK(image(3)!=left && image(1)==red);
    CHECK(!a.s.dirty());
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    try {
        names();
        penBatch();
        levels();
        compositing();
        penOpacity();
        opacityKeys();
        artwork();
        layerCommands();
        reorder();
        thumbnails();
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
