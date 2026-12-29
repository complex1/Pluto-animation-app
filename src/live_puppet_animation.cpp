#include "live_puppet.h"
#include "puppet_keys.h"
#include "canvas.h"
#include <QComboBox>
#include <QLabel>
#include <QStandardItemModel>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScopedValueRollback>
#include <algorithm>

namespace cel {
namespace {
// Preserve the outgoing timing of existing keys, including edited curves.
// The first move later in the exposure leaves the initial pose intact.
void keyValue(Track &track,int first,int frame,double value,bool automatic=true) {
    if (!automatic && track.keys.isEmpty()) {
        track.base=value;
        return;
    }
    if (track.keys.isEmpty() && first<frame)
        track.keys.insert(first,Key{track.base,Ease::EaseInOut});
    if (!track.keys.contains(frame)) track.keys.insert(frame,Key{value,Ease::EaseInOut});
    else track.keys[frame].value=value;
}
}

bool LivePuppet::bind(bool preserveSelection) {
    const auto *art=s.artwork();
    if (!art || !s.blocked().isEmpty() || !canvas.canEditPixels(canvas.rect().center(),true)) return false;
    ++generation;
    renderTimer.stop();
    queued=false;
    comparing=false;
    source=current();
    const auto *drawing=s.drawing();
    begin=drawing->begin;
    end=drawing->end;
    const auto oldSelection=state.selected;
    if (art->puppet) animation=*art->puppet;
    else {
        animation={};
        animation.grid=state.grid;
        animation.density=state.density;
        animation.expansion=state.expansion;
    }
    State next;
    next.grid=animation.grid;
    next.density=animation.density;
    next.expansion=animation.expansion;
    // A lasso belongs to the artwork that opened this session. Switching
    // targets must never silently bind another layer to the previous mask.
    next.selection=art->puppet ? !animation.mask.isNull() :
        canvas.hasSelection() && drawing->id==selectionDrawing && s.target.art==selectionArtwork;
    next.pins=puppetPose(animation,s.target.frame);
    if (preserveSelection)
        for (int i:oldSelection)
            if (i>=0 && i<next.pins.size()) next.selected.insert(i);
    if (!preserveSelection && !next.pins.isEmpty()) next.selected.insert(0);
    lift.reset();
    if (!rebuild(std::move(next))) return false;
    const QString frames=begin+1==end ? QString::number(end) : QString("%1–%2").arg(begin+1).arg(end);
    {
        const QSignalBlocker guard(target);
        const auto &items=drawing->artwork;
        auto *model=static_cast<QStandardItemModel *>(target->model());
        target->clear();
        for (int i=0;i<items.size();++i) {
            const auto &item=items.at(i);
            QString reason;
            if (item.stack.group) reason="Group";
            else if (stackHidden(items,i)) reason="Expand the group in Artwork";
            else if (stackLocked(items,i)) reason="Locked";
            else if (!stackVisible(items,i)) reason="Hidden";
            else if (item.pixels.tiles.isEmpty()) reason="Empty";
            const auto name=QString(item.stack.depth*2,' ')+item.name;
            target->addItem(item.puppet ? workspaceIcon(Glyph::Pin,QColor(ui::accent)) : QIcon{},
                            reason.isEmpty() ? name : name+"  ·  "+reason);
            model->item(i)->setEnabled(reason.isEmpty());
        }
        target->setCurrentIndex(s.target.art);
        if (items.size()==1) target->setItemText(0,art->name+"  ·  "+frames);
        target->setToolTip("Switch artwork layer  ·  "+s.row().name+" / "+art->name+"   ·   Frames "+frames);
    }
    render();
    return true;
}

void LivePuppet::syncMode() {
    target->setEnabled(animated && !canvas.playing && target->count()>1);
    animateMode->setChecked(animated);
    pixelsMode->setChecked(!animated);
    const bool free=state.pins.isEmpty() && !canvas.playing;
    animateMode->setEnabled(animated || free);
    pixelsMode->setEnabled(!animated || free);
    animateMode->setAccessibleName("Animate · Return keys all pins on the selected artwork");
    pixelsMode->setAccessibleName("Pixels · Return applies the warp to the selected artwork");
    if (!free) {
        auto *other=animated?pixelsMode:animateMode;
        other->setToolTip(canvas.playing ? "Pause to change mode" : "Remove the pins before changing mode");
    } else {
        animateMode->setToolTip("Keep pins editable on this drawing  ·  Return keys the pose");
        pixelsMode->setToolTip("Return applies the pose to pixels  ·  Esc cancels");
    }
    settings->setEnabled(!canvas.playing);
    const bool bound=animated && !state.pins.isEmpty();
    if (animated && !canvas.playing && !drag && bound==target->itemIcon(target->currentIndex()).isNull())
        target->setItemIcon(target->currentIndex(),bound ? workspaceIcon(Glyph::Pin,QColor(ui::accent)) : QIcon{});
    selectedArea->setEnabled(!bound && canvas.hasSelection());
    whole->setEnabled(!bound);
    reset->setToolTip(animated?"Remove all pins and their keys  ·  Undo to restore":"Remove all pins and reset the pose");
    discard->setVisible(!animated);
    applyButton->setVisible(!animated);
    auto *bar=animated?animatedPins:pixelPins;
    if (bar->indexOf(pinActions)<0) {
        bar->addWidget(pinActions);
        pinActions->show();
    }
    pinCount->setVisible(!animated);
    pixelRotation->setVisible(!animated);
    keys->setVisible(animated);
    if (animated) {
        keys->setAutoKey(canvas.autoKey);
        keys->setAnchorFirst(canvas.anchorFirst);
        keys->sync(animation,state.selected,s.target.frame,begin,end,canvas.playing);
    }
    if (focusChanged && !canvas.playing) focusChanged();
}

void LivePuppet::updateAnimation() {
    // Seeking reuses the immutable lift and the weights for this topology.
    state.pins=puppetPose(animation,s.target.frame);
    state.basis={};
    if (!posePuppet(surface,state.pins)) {
        if (!bind(true)) dismiss();
        return;
    }
    render();
}

bool LivePuppet::saveAnimation(PuppetAnimation next) {
    if (!animating() || !matches() || drag || !commit) return false;
    auto doc=s.project.doc;
    auto &row=doc.layers[s.target.row];
    auto &saved=row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].puppet;
    if (next.pins.isEmpty()) {
        if (!saved) {animation={};updateControls();return false;}
        saved.reset();
    } else {
        if (saved && next==*saved) {updateControls();return false;}
        saved=next;
    }
    // Editor::commit refreshes the panel synchronously. Ensure that sync()
    // samples the newly committed tracks, never the preceding drag preview.
    animation=std::move(next);
    ++generation;
    queued=false;
    renderTimer.stop();
    if (preview) preview(nullptr);
    const QScopedValueRollback<bool> guard(committing,true);
    if (commit(std::move(doc))) return true;
    if (!bind(true)) dismiss();
    else message->setText("Could not store this pose. Check the pin position or project size.");
    return false;
}

int LivePuppet::property() const {return keys->property();}

void LivePuppet::focusProperty(int pin,int channel) {
    if (!animating() || !matches() || drag || pin<0 || pin>=state.pins.size()) return;
    state.selected={pin};
    keys->setProperty(channel);
    updateControls();
    canvas.update();
}

void LivePuppet::recordKeys() {
    PuppetAnimation next;
    next.grid=state.grid;
    next.density=state.density;
    next.expansion=state.expansion;
    if (state.selection) next.mask=lift->clip.selection.mask;
    const auto previous=puppetPose(animation,s.target.frame);
    // A rest point is unique and immutable for the lifetime of its pin.
    // Match it rather than array offsets so deletion keeps every other track.
    for (const auto &pin:std::as_const(state.pins)) {
        PuppetPinTrack track;
        track.rest=pin.rest;
        track.x.base=pin.rest.x();
        track.y.base=pin.rest.y();
        auto last=PuppetPin{pin.rest,pin.rest,0};
        for (int i=0;i<previous.size();++i) if (previous[i].rest==pin.rest) {
            last=previous[i];
            track=animation.pins.at(i);
            break;
        }
        const int first=canvas.anchorFirst?begin:s.target.frame;
        if (std::abs(pin.position.x()-last.position.x())>1.e-8)
            keyValue(track.x,first,s.target.frame,pin.position.x(),canvas.autoKey);
        if (std::abs(pin.position.y()-last.position.y())>1.e-8)
            keyValue(track.y,first,s.target.frame,pin.position.y(),canvas.autoKey);
        if (!qFuzzyCompare(1.+pin.angle,1.+last.angle))
            keyValue(track.rotation,first,s.target.frame,pin.angle,canvas.autoKey);
        next.pins.append(std::move(track));
    }
    saveAnimation(std::move(next));
}

bool LivePuppet::toggleKey() {
    return animating() && matches() && !drag && keys->toggleKey();
}

bool LivePuppet::jumpKey(int direction) {
    return animating() && matches() && !drag && keys->jumpKey(direction);
}

bool LivePuppet::keyPose() {
    if (!animating() || !matches() || drag || state.pins.isEmpty()) return false;
    auto next=animation;
    const int first=canvas.anchorFirst?begin:s.target.frame;
    for (int i=0;i<next.pins.size();++i) {
        auto &track=next.pins[i];
        const auto &pin=state.pins.at(i);
        keyValue(track.x,first,s.target.frame,pin.position.x());
        keyValue(track.y,first,s.target.frame,pin.position.y());
        keyValue(track.rotation,first,s.target.frame,pin.angle);
    }
    return saveAnimation(std::move(next));
}
}
