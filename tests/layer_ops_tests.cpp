#include "layers.h"

#include <QApplication>
#include <QMenu>
#include <QPushButton>
#include <QTreeWidget>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool value, const char *reason) {
    if (!value) throw std::runtime_error(reason);
}

struct Inspector {
    Session session;
    Document &doc = session.project.doc;
    Layers panel{session};
    QTreeWidget *tree = panel.findChild<QTreeWidget *>();

    Inspector() {
        doc = Document::create(false, {517, 19});
        session.select({});
        panel.changed = [&]{ panel.sync(); };
        panel.resize(257, 257);
        panel.show();
        panel.sync();
        check(tree && tree->topLevelItemCount() == 1, "Missing initial drawing layer");
    }
    QPushButton *button(const QString &label) {
        for (auto *b : panel.findChildren<QPushButton *>())
            if (b->objectName() == label) return b;
        throw std::runtime_error(("Missing button " + label).toStdString());
    }
    QAction *action(const QString &name) {
        for (auto *menu : panel.findChildren<QMenu *>())
            for (auto *item : menu->actions())
                if (item->text() == name) return item;
        throw std::runtime_error(("Missing action " + name).toStdString());
    }
    void choose(const QString &name) {
        auto *item = action(name);
        if (!item->isEnabled()) throw std::runtime_error(("Unexpected disabled action " + name).toStdString());
        item->trigger();
        check(doc.valid(), "Inspector edit left an invalid document");
    }
    void click(QTreeWidgetItem *item, int column = 0) {
        check(item != nullptr, "Missing row in inspector tree");
        tree->setCurrentItem(item, column, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        tree->itemClicked(item, column);
    }
    void select(int i, int column = 0) { click(tree->topLevelItem(i), column); }
    void undo() {
        check(session.history(true), "Missing undo step");
        panel.sync();
    }
};

void mixedArtwork() {
    Inspector view;
    auto &s=view.session;
    view.button("layerArtwork")->click();
    Layer paths{0,"Paths",true,false,{}};
    paths.vectorArt=VectorArt{};
    check(s.addArtworkContent(paths),"Could not insert typed artwork");
    view.panel.sync();
    view.select(0);
    check(s.graphicChild() && !s.blocked().isEmpty(),"Vector child accepted pixel paint");
    view.panel.resolveTransform=[] { return false; };
    view.select(1);
    check(s.target.art==0 && view.tree->currentItem()==view.tree->topLevelItem(0),
          "Cancelled artwork navigation left a different selection highlighted");
    view.button("layerTimeline")->click();
    check(s.artworkScope && view.button("layerArtwork")->isChecked(),
          "Cancelled scope change left the wrong tab selected");
    view.panel.resolveTransform={};
    view.tree->topLevelItem(1)->setSelected(true);
    view.choose("Group selected siblings");
    check(s.artwork()->stack.group && s.drawing()->artwork.size()==3 &&
          s.drawing()->artwork[1].vectorArt && !s.drawing()->artwork[2].special(),
          "Grouping lost the typed or pixel child");
    auto next=s.project.doc;
    auto &group=s.propertyArt(next);
    group.motion.tracks[PositionX].keys={{0,{0}},{8,{40}}};
    group.effects.append(makeEffect(Fx::Blur));
    check(s.commit(std::move(next),s.target),"Invalid animated artwork group");
    view.panel.sync();
    view.select(0);
    check(!view.action("Ungroup")->isEnabled(),"Ungroup could discard artwork effects");
    view.choose("Duplicate layers");
    const auto &art=s.drawing()->artwork;
    check(art.size()==6 && art[0].motion==art[3].motion && art[0].effects==art[3].effects &&
          art[1].vectorArt && art[4].vectorArt,"Duplicating a mixed group lost content or animation");
    view.undo();
    check(s.drawing()->artwork.size()==3,"Group duplication was not one edit");
}

void parentClipboard() {
    Inspector view;
    auto &rows=view.doc.layers;
    Layer control{view.doc.nextId++,"Hand",true,false,{}};
    control.transformOnly=true;
    control.motion.tracks[PositionX].keys={{0,{0}},{5,{50}}};
    rows.prepend(control);
    rows[1].parentId=control.id;
    view.session.select({1,3,0});
    view.panel.sync();
    view.select(1);
    view.choose("Copy layers");
    view.choose("Paste above");
    check(rows[1].parentId==-1 && rows[1].parentOffset.dx()==30,
          "A lone pasted child must keep the copied pose and lose external IDs");
    view.undo();
    view.select(1);
    view.choose("Duplicate layers");
    check(rows[1].parentId==control.id,"Duplicate in this scene should keep a shared parent");
    view.undo();
    view.select(0);
    check(!view.action("Clip to layer below")->isEnabled(), "A transform cannot be clipped");
    view.tree->topLevelItem(1)->setSelected(true);
    view.choose("Copy layers");
    view.choose("Paste above");
    check(rows.size()==4 && rows[0].id!=control.id && rows[0].transformOnly &&
          rows[1].parentId==rows[0].id && rows[3].parentId==control.id,
          "Pasted children should follow the pasted transform");
}

void grouping() {
    Inspector view;
    auto &rows = view.doc.layers;
    auto &s = view.session;
    view.button("layerAdd")->click();
    view.button("layerAdd")->click();
    view.tree->topLevelItem(1)->setSelected(true);
    view.choose("Group selected siblings");
    check(rows.size() == 4 && rows[0].stack.group && rows[0].stack.blend == Blend::PassThrough &&
          stackEnd(rows, 0) == 3 && view.tree->topLevelItemCount() == 2, "Group lost or absorbed a sibling");
    view.choose("Normal");
    check(rows[0].stack.blend == Blend::Normal, "Failed to isolate group");
    view.choose("Pass through");
    auto *group = view.tree->topLevelItem(0);
    group->setExpanded(false);
    check(rows[0].stack.collapsed && stackHidden(rows, 1), "Disclosure did not collapse the model");
    group->setExpanded(true);
    check(!rows[0].stack.collapsed, "Disclosure did not expand the model");
    view.button("layerAdd")->click();
    check(rows.size() == 5 && stackParent(rows, 1) == 0 && s.target.row == 1, "Add missed expanded group");
    view.button("layerArtwork")->click();
    s.select({0, 0, 0});
    view.panel.sync();
    check(view.button("layerTimeline")->isChecked() && !view.button("layerArtwork")->isEnabled() &&
          view.action("Ungroup")->isEnabled(), "Timeline group left inspector on artwork controls");
    view.select(0, 2);
    view.click(view.tree->topLevelItem(0)->child(0));
    check(!s.startStroke() && !view.button("layerAdd")->isEnabled() && !view.action("Group selected siblings")->isEnabled(),
          "Locked parent allowed child edits");
    view.select(0, 2);
    view.click(view.tree->topLevelItem(0)->child(1));
    const int id = s.row().id;
    view.choose("Move out of group");
    check(s.target.row == 3 && s.row().id == id && s.row().stack.depth == 0, "Move out broke sibling order");
    view.choose("Move into group above");
    check(s.row().stack.depth == 1 && s.row().id == id, "Failed to move back into parent");
    view.select(0);
    view.choose("Collapse group");
    view.button("layerDown")->click();
    check(s.target.row == 1 && rows[1].stack.group && stackEnd(rows, 1) == 5, "Only the group heading moved");
    view.select(0);
    view.choose("Move into group below");
    check(s.target.row == 1 && !rows[0].stack.collapsed && stackParent(rows, 1) == 0,
          "Move into next group did not reveal child");
    view.select(0);
    view.tree->topLevelItem(0)->child(0)->setSelected(true);
    view.choose("Duplicate layers");
    check(rows.size() == 10 && rows[1].id != rows[6].id &&
          rows[1].drawings[0].id != rows[6].drawings[0].id, "Duplicate omitted or repeated children");
    view.button("layerDelete")->click();
    check(rows.size() == 5 && !view.button("layerDelete")->isEnabled(), "Removal allowed deleting all leaf layers");
    view.undo();
    view.choose("Copy layers");
    view.select(1);
    view.choose("Paste into group");
    check(rows.size() == 15 && rows[6].stack.group && rows[7].stack.depth == 2,
          "Nested paste lost relative depths");
    view.choose("Ungroup");
    check(rows.size() == 14 && rows[6].stack.depth == 1, "Ungroup incorrectly flattened descendant depths");
}

void masking() {
    Inspector view;
    auto &s = view.session;
    auto &doc = view.doc;
    QImage image(doc.size, QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(Qt::red);
    s.pixels().importImage(image);
    QImage alpha(doc.size, QImage::Format_Alpha8);
    alpha.fill(0);
    alpha.scanLine(5)[256] = 107;
    alpha.scanLine(6)[516] = 255;
    view.panel.selectionMask = [alpha]{ return alpha; };
    view.button("layerArtwork")->click();
    view.choose("Group selected siblings");
    view.choose("Make artwork mask from selection");
    const auto art = [&]() -> const QVector<Artwork> & { return s.drawing()->artwork; };
    check(art().size() == 3 && art()[0].stack.clipped && art()[2].stack.mask == Mask::Hide &&
          art()[2].pixels.tiles.size() == 2 && doc.image(0).pixelColor(256, 5).alpha() == 107 &&
          doc.image(0).pixelColor(516, 6) == Qt::red, "Selection mask lost alpha, edge tile or group scope");
    view.select(1);
    view.choose("Invert and hide mask");
    check(doc.image(0).pixelColor(256, 5).alpha() == 148 &&
          doc.image(0).pixelColor(0, 0) == Qt::red, "Hidden inversion failed");
    view.select(1, 1);
    check(!doc.image(0).pixelColor(0, 0).alpha(), "Invisible mask retained clipped content");
    view.undo();
    view.undo();
    view.undo();
    check(art().size() == 2 && !art()[0].stack.clipped && doc.image(0) == image, "Mask undo did not restore art");
    view.button("layerAdd")->click();
    check(art().size() == 3 && art()[1].stack.depth == 1, "Artwork group did not receive child");
    view.choose("Multiply");
    check(art()[1].stack.blend == Blend::Multiply, "Wrong artwork blend mode target");
    view.choose("Clip to layer below");
    view.click(view.tree->topLevelItem(0)->child(1));
    view.choose("Hide mask artwork");
    view.button("layerAdd")->click();
    check(!art()[1].stack.clipped && art()[2].stack.clipped && art()[3].stack.mask == Mask::Hide,
          "Blank artwork separated clip from its source");
    view.choose("Copy layers");
    view.select(0);
    view.choose("Paste into group");
    check(art().size() == 5 && art()[1].stack.depth == 1, "Artwork clipboard changed hierarchy");
    view.button("layerTimeline")->click();
    view.button("layerAdd")->click();
    view.button("layerAdd")->click();
    view.tree->topLevelItem(1)->setSelected(true);
    view.choose("Clip to layer below");
    check(doc.layers[0].stack.clipped && doc.layers[1].stack.clipped &&
          !doc.layers[2].stack.clipped, "Consecutive clips should share a source");
    view.select(2);
    view.choose("Hide mask artwork");
    check(doc.layers[2].stack.mask == Mask::Hide, "Timeline mask edited artwork instead");
    view.select(2, 2);
    view.button("layerArtwork")->click();
    check(!view.button("layerAdd")->isEnabled() && !view.action("Ungroup")->isEnabled(),
          "Row lock allowed editing child artwork");
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        parentClipboard();
        mixedArtwork();
        grouping();
        masking();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
