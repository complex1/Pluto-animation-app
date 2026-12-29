#include "layers.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while(false)

struct Workspace {
    QWidget host;
    Session s;
    Document &doc=s.project.doc;
    Layers layers{s};
    QWidget *panel=layers.maskPanel();
    QTreeWidget *tree=layers.findChild<QTreeWidget *>("layerTree");
    QImage selection;

    Workspace() {
        doc=Document::create(false,{160,90},24,"Masks",16);
        doc.background=QColor();
        s.select({});
        QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
        ink.fill(Qt::red);
        s.pixels().importImage(ink);
        layers.changed=[this]{layers.sync();};
        layers.selectionMask=[this]{return selection;};
        layers.sync();
        auto *layout=new QHBoxLayout(&host);
        layout->addWidget(panel);
        layout->addWidget(&layers);
        host.resize(600,500);
        host.show();
        bool requested=false;
        layers.openMasks=[&]{requested=true;panel->show();};
        click("layerMask");
        layers.openMasks={};
        QApplication::processEvents();
        CHECK(requested && panel==layers.maskPanel() && panel->isVisible() && layers.isVisible());
        CHECK(!QApplication::activeModalWidget() && !QApplication::activePopupWidget());
        CHECK(panel->minimumSizeHint().width()<=280);
    }

    QAbstractButton *button(const char *name) {
        auto *b=host.findChild<QAbstractButton *>(name);
        CHECK(b);
        return b;
    }
    void click(const char *name) {
        auto *b=button(name);
        CHECK(b->isEnabled());
        b->click();
        CHECK(doc.valid());
    }
    void select(int row) {
        s.select({row,0});
        layers.clearSelection();
        layers.sync();
    }
    void undo() {
        CHECK(s.history(true));
        layers.sync();
    }
    void region() {
        selection=QImage(doc.size,QImage::Format_Alpha8);
        selection.fill(0);
        for (int y=0;y<selection.height();++y) {
            auto *line=selection.scanLine(y);
            std::fill_n(line,60,255);
            std::fill_n(line+60,40,96);
        }
        layers.sync();
    }
};

void fromSelection() {
    Workspace w;
    auto art=[&]() -> const QVector<Artwork> & {return w.s.drawing()->artwork;};
    CHECK(!w.button("maskSelection")->isEnabled() && !w.button("maskShow")->isEnabled());
    w.region();
    auto preview=[&]{return w.panel->findChild<QLabel *>("maskPreview")->pixmap();};
    const auto selected=preview();
    CHECK(selected.toImage().pixelColor(20,20)==Qt::white);
    w.layers.sync();
    CHECK(selected.cacheKey()==preview().cacheKey());
    CHECK(w.button("layerTimeline")->isChecked());
    w.click("maskSelection");
    CHECK(w.button("layerArtwork")->isChecked() && art().size()==2);
    CHECK(w.s.target.art==0 && art()[0].stack.clipped && art()[1].stack.mask==Mask::Hide);
    CHECK(w.button("maskHide")->isChecked() && w.button("maskClip")->isChecked());
    CHECK(w.doc.image(0).pixelColor(80,40).alpha()==96 && w.s.before.size()==1);
    auto before=preview().toImage();
    CHECK(!before.isNull() && before.pixelColor(20,20)==Qt::white);
    w.click("maskInvert");
    CHECK(art()[1].stack.mask==Mask::Invert && w.s.target.art==0);
    CHECK(w.doc.image(0).pixelColor(80,40).alpha()==159 && preview().toImage().pixelColor(20,20)==Qt::black);
    w.click("maskInvert");
    CHECK(art()[1].stack.mask==Mask::Hide);
    w.click("maskShow");
    CHECK(art()[1].stack.mask==Mask::Show && !w.button("maskHide")->isChecked());
    w.click("maskHide");
    w.click("maskClear");
    CHECK(art().size()==2 && !art()[0].stack.clipped && !art()[1].visible && art()[1].stack.mask==Mask::Show);
    CHECK(w.doc.image(0).pixelColor(140,40)==Qt::red);
    w.undo();
    CHECK(art()[0].stack.clipped && art()[1].visible && w.button("maskHide")->isChecked());
    CHECK(w.s.history(false));
    w.layers.sync();
    CHECK(!w.button("maskClear")->isEnabled());
}

void clipChain() {
    Workspace w;
    auto &rows=w.doc.layers;
    rows.append(Layer{w.doc.nextId++,"Guide",true,false,{}});
    rows.last().transformOnly=true;
    rows.append(Layer{w.doc.nextId++,"Highlights",true,false,{w.doc.blankDrawing(0,16)}});
    rows.append(Layer{w.doc.nextId++,"Silhouette",true,false,{w.doc.blankDrawing(0,16)}});
    w.select(1);
    CHECK(!w.button("maskClip")->isEnabled());
    w.select(0);
    w.click("maskClip");
    w.select(2);
    w.click("maskClip");
    CHECK(rows[0].stack.clipped && rows[2].stack.clipped && !rows[1].stack.clipped);
    CHECK(w.button("maskClear")->text()=="Release all (2)");
    CHECK(w.button("maskClip")->text()=="Detach this layer");
    CHECK(w.tree->topLevelItem(0)->data(0,Qt::UserRole+3).toInt()==-4);
    CHECK(w.tree->topLevelItem(2)->data(0,Qt::UserRole+3).toInt()==-4);
    CHECK(w.tree->topLevelItem(3)->data(0,Qt::UserRole+3).toInt()==4);
    const auto detachedId=rows[2].id,dependentId=rows[0].id,baseId=rows[3].id;
    w.click("maskClip");
    CHECK(rows[0].id==detachedId && !rows[0].stack.clipped && w.s.target.row==0);
    CHECK(rows[1].id==dependentId && rows[1].stack.clipped && rows[nextPaint(rows,1)].id==baseId);
    w.undo();
    CHECK(rows[0].id==dependentId && rows[2].id==detachedId && rows[2].stack.clipped);
    w.select(0);
    w.click("maskInvert");
    CHECK(rows[3].stack.mask==Mask::Invert && w.s.target.row==0);
    rows[2].locked=true;
    w.layers.sync();
    CHECK(!w.button("maskClear")->isEnabled());
    rows[2].locked=false;
    rows[3].locked=true;
    w.layers.sync();
    CHECK(!w.button("maskHide")->isEnabled() && !w.button("maskInvert")->isEnabled());
    rows[3].locked=false;
    w.select(3);
    w.click("maskClear");
    CHECK(!rows[0].stack.clipped && !rows[2].stack.clipped && !rows[3].visible);
    w.undo();
    CHECK(rows[0].stack.clipped && rows[2].stack.clipped && rows[3].visible);
    w.select(0);
    w.tree->topLevelItem(2)->setSelected(true);
    CHECK(!w.button("maskShow")->isEnabled() && !w.button("maskSelection")->isEnabled());
}

void guards() {
    Workspace w;
    w.region();
    w.layers.prepare=[&]{w.s.select({0,5});};
    w.click("maskSelection");
    CHECK(!w.s.dirty() && w.s.drawing()->artwork.size()==1);
    w.layers.prepare={};
    w.click("layerArtwork");
    w.selection={};
    w.click("maskSelection");
    CHECK(!w.s.dirty() && !w.button("maskSelection")->isEnabled());
    w.region();
    w.click("maskSelection");
    w.doc.layers[0].locked=true;
    w.layers.sync();
    CHECK(!w.button("maskClip")->isEnabled() && !w.button("maskShow")->isEnabled());
    w.panel->hide();
    w.undo();
    w.panel->show();
    CHECK(w.s.drawing()->artwork.size()==1 && w.button("maskSelection")->isEnabled());
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        fromSelection();
        clipChain();
        guards();
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
