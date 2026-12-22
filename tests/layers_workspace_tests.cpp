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

void artwork() {
    Inspector a;
    a.click("layerArtwork");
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

    a.s.select({0,12,0});
    a.pane.sync();
    a.click("layerArtwork");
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
        levels();
        compositing();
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
