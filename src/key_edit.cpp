#include "timeline.h"
#include "effect_fields.h"
#include "ui_theme.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QScrollBar>
#include <algorithm>
#include <utility>
#include <tuple>

namespace cel {
namespace {
constexpr int summary = -1;
const QColor muted(ui::muted), ink(ui::text), accent(ui::accent), grid(ui::line);
const QColor base(ui::bg), bar(ui::bar), selectedFill(ui::selected), onSelection(ui::onSelected);

QColor laneShade(bool summaryRow, bool active, bool focused) {
    if (summaryRow) return ui::alpha(active ? selectedFill : bar,175);
    return ui::alpha(focused ? selectedFill : bar,132);
}

struct Span {
    int first = MaxFrames, last = -1;
    explicit Span(const KeySet &keys) {
        for (const auto &ref : keys) {
            first = std::min(first, ref.frame);
            last = std::max(last, ref.frame);
        }
    }
    int length() const { return last + 1 - first; }
};

bool hasProperty(const Layer &layer,const KeyRef &ref) {
    if (ref.effect==-1) return ref.channel>=0 && ref.channel<ChannelCount;
    if (ref.effect<0 || ref.effect>=layer.effects.size()) return false;
    const auto &fx=layer.effects[ref.effect];
    return ref.isColor() ? fx.color.isValid() : ref.channel>=0 && ref.channel<fx.params.size();
}

template<class L>
auto &numberTrack(L &layer,const KeyRef &ref) {
    return ref.effect<0 ? layer.motion.tracks[ref.channel] : layer.effects[ref.effect].params[ref.channel];
}

bool exists(const Scene &scene, const KeyRef &ref) {
    if (ref.row<0 || ref.row>=scene.layers.size() || stackHidden(scene.layers,ref.row)) return false;
    const auto &layer=scene.layers[ref.row];
    if (!hasProperty(layer,ref)) return false;
    return ref.isColor() ? layer.effects[ref.effect].colorKeys.contains(ref.frame)
                         : numberTrack(layer,ref).keys.contains(ref.frame);
}

template<class Fn>
void eachEffectProperty(const Effects &effects,int effect,int param,Fn &&fn) {
    for (int e=0;e<effects.size();++e) {
        if (effect>=0 && effect!=e) continue;
        const auto &fx=effects[e];
        const bool all=effect<0 || param<-1;
        if ((all || param==-1) && fx.color.isValid()) fn(e,-1,fx.colorKeys);
        for (int i=0;i<fx.params.size();++i)
            if (all || i==param) fn(e,i,fx.params[i].keys);
    }
}

// Either component of a curved position selects the complete spatial knot.
// Ordinary position keys retain independent X and Y timing.
KeySet linked(const Scene &scene, const KeySet &keys) {
    auto result=keys;
    for (auto k : keys) {
        if (k.effect>=0 || (k.channel!=PositionX && k.channel!=PositionY) || !exists(scene,k) ||
            !scene.layers[k.row].motion.linkedPosition(k.frame)) continue;
        k.channel=k.channel==PositionX ? PositionY : PositionX;
        result.insert(k);
    }
    return result;
}

QVector<int> visibleRows(const Scene &scene) {
    QVector<int> rows;
    for (int r = 0; r < scene.layers.size(); ++r)
        if (!stackHidden(scene.layers,r)) rows.append(r);
    return rows;
}

void diamond(QPainter &p, double x, double y, double r, QColor fill, QColor border) {
    p.setBrush(fill);
    p.setPen(QPen(border,1.25));
    p.drawPolygon(QPolygonF{{x,y-r},{x+r,y},{x,y+r},{x-r,y}});
}

// A custom curve describes an interval, and a loop belongs on its end.
// When all its keys reverse, mirror that interval as a unit. Disjoint
// selections never borrow timing from an unselected key.
bool reverseIntervals(const Track &source, Track &dest, const KeySet &selection,
                      KeyRef ref, const Span &span) {
    const auto &keys=source.keys;
    auto mirrored=[&](int frame) -> Key & { return dest.keys[span.first+span.last-frame]; };
    QVector<int> run;
    auto it=keys.lowerBound(span.first);
    while (it!=keys.cend() && it.key()<=span.last) {
        if (!selection.contains({ref.row,ref.channel,it.key(),ref.effect})) { ++it; continue; }
        run.clear();
        bool timed=false;
        while (it!=keys.cend() && selection.contains({ref.row,ref.channel,it.key(),ref.effect})) {
            timed|=it->loop>0 || it->ease==Ease::Custom;
            run.append(it.key());
            ++it;
        }
        if (!timed || run.size()<2) continue;
        for (int i=0; i<run.size(); ++i) {
            auto &out=mirrored(run[i]);
            const auto &in=*keys.constFind(i==0 ? run.last() : run[i-1]);
            out.step=in.step;
            out.ease=in.ease;
            out.curve=in.curve;
            if (i>0) {
                if (in.ease==Ease::Custom) {
                    const auto &c=in.curve;
                    out.curve={1.-c.x2,1.-c.y2,1.-c.x1,1.-c.y1,c.overshoot};
                } else if (in.ease==Ease::EaseIn) out.ease=Ease::EaseOut;
                else if (in.ease==Ease::EaseOut) out.ease=Ease::EaseIn;
            }
            if (out.loop<=i) out.loop=0;
        }
        for (int i=1; i<run.size(); ++i) {
            const int count=keys.constFind(run[i])->loop;
            if (!count || count>i) continue;
            auto &end=mirrored(run[i-count]);
            if (end.loop) return false;
            end.loop=count;
        }
    }
    return true;
}
}

KeyClip KeyClip::capture(const Scene &scene, const KeySet &keysToCopy) {
    const auto selection=linked(scene,keysToCopy);
    const auto rows = visibleRows(scene);
    const auto first = Span(selection).first;
    int top = int(rows.size());
    for (const auto &ref : selection) {
        if (!exists(scene,ref)) return {};
        top = std::min(top,int(rows.indexOf(ref.row)));
    }
    KeyClip result;
    for (const auto &ref : selection) {
        const auto &layer=scene.layers[ref.row];
        Item item{int(rows.indexOf(ref.row))-top,ref.channel,ref.frame-first,{},ref.effect};
        if (ref.effect>=0) item.type=layer.effects[ref.effect].type;
        if (ref.isColor()) {
            const auto value=layer.effects[ref.effect].colorKeys.value(ref.frame);
            item.key.ease=value.ease;
            item.color=value.color;
        } else item.key=numberTrack(layer,ref).keys.value(ref.frame);
        result.items.append(item);
    }
    return result;
}

KeyResult editKeys(const Document &doc, const KeySet &keysToEdit, KeyEdit edit, const KeyClip &clipboard) {
    const auto selection=linked(doc,keysToEdit);
    const int extent = doc.extent();
    auto fail = [](QString reason) { return KeyResult{{},{},std::move(reason)}; };
    const auto locked = QStringLiteral("Unlock the layer or its parent group first.");
    const auto bounds = QString("Keep all keys within frames 1–%1 or extend the scene end.").arg(extent);
    const auto conflict = QStringLiteral("Two keys would occupy the same property and frame.");
    Document next = doc;
    KeySet result;
    if (edit.kind == KeyEdit::Paste) {
        const auto rows = visibleRows(doc);
        const int start = int(rows.indexOf(edit.row));
        if (clipboard.items.isEmpty()) return fail("Copy keyframes first.");
        if (start < 0 || edit.frames < 0 || edit.frames >= extent) return fail(bounds);
        // Capture comes from a QSet. Create the insertion points in time
        // order and split only pre-existing curves. Applying incoming handles
        // early would let a later insertion subdivide the pasted curve too.
        auto items = clipboard.items;
        std::sort(items.begin(),items.end(),[](const auto &a,const auto &b){
            return std::tie(a.frameOffset,a.rowOffset,a.channel)<std::tie(b.frameOffset,b.rowOffset,b.channel);
        });
        for (const auto &part : std::as_const(items)) {
            if (part.rowOffset < 0 || part.rowOffset >= rows.size()-start)
                return fail("Choose enough visible layers for this paste.");
            const int row = rows[start+part.rowOffset];
            if (stackLocked(doc.layers,row)) return fail(locked);
            if (part.frameOffset < 0 || part.frameOffset >= extent-edit.frames) return fail(bounds);
            const int frame = edit.frames + part.frameOffset;
            const KeyRef ref{row,part.channel,frame,part.effect};
            const auto &layer=doc.layers[row];
            if (!hasProperty(layer,ref) || part.color.isValid()!=ref.isColor() ||
                (part.effect>=0 && layer.effects[part.effect].type!=part.type))
                return fail("Choose a layer with the same effect and parameter.");
            if (auto warning=frameEditWarning(doc,row,frame); !warning.isEmpty()) return fail(warning);
            if (result.contains(ref)) return fail(conflict);
            result.insert(ref);
            if (part.effect>=0) continue;
            if (part.key.loop<0 || part.key.loop>=MaxFrames)
                return fail("Check the loop key count.");
            if (doc.layers[row].transformOnly && part.channel==Opacity)
                return fail("Transform layers have no opacity property.");
            if (doc.layers[row].camera && (part.channel==Opacity ||
                ((part.channel==ScaleX || part.channel==ScaleY) && part.key.value<1)))
                return fail("Cameras require positive scale of at least 1% and do not use opacity.");
            next.layers[row].motion.setKey(part.channel,frame);
        }
        for (const auto &part : std::as_const(items)) {
            const auto row=rows[start+part.rowOffset];
            const KeyRef ref{row,part.channel,edit.frames+part.frameOffset,part.effect};
            auto &layer=next.layers[row];
            if (ref.isColor()) layer.effects[ref.effect].colorKeys.insert(ref.frame,{part.color,part.key.ease});
            else numberTrack(layer,ref).keys.insert(ref.frame,part.key);
        }
        result=linked(next,result);
    } else {
        if (selection.isEmpty()) return fail("Select one or more diamonds first.");
        const Span span(selection);
        if (edit.kind == KeyEdit::Stretch && span.length() < 2) return fail("Select two or more key times.");
        if (edit.kind == KeyEdit::Stretch && (edit.frames < 2 || edit.frames > extent-span.first))
            return fail(bounds);
        if (edit.kind == KeyEdit::Move && (edit.frames < -span.first || edit.frames >= extent-span.last))
            return fail(bounds);
        // Lift the entire selection first. Keys can trade places; a collision
        // with any unselected key rejects the transaction across every row.
        for (const auto &ref : selection) {
            if (!exists(doc,ref)) return fail("The selected keys have changed.");
            if (stackLocked(doc.layers,ref.row)) return fail(locked);
            if (auto warning=frameEditWarning(doc,ref.row,ref.frame); !warning.isEmpty()) return fail(warning);
            const auto &source=doc.layers[ref.row];
            const int sample=std::max(0,layerFrame(doc,ref.row,edit.frames));
            if (ref.isColor()) {
                auto &fx=next.layers[ref.row].effects[ref.effect];
                fx.colorKeys.remove(ref.frame);
                if (edit.kind==KeyEdit::Delete && fx.colorKeys.isEmpty())
                    fx.color=source.effects[ref.effect].colorAt(sample);
                continue;
            }
            auto &track=numberTrack(next.layers[ref.row],ref);
            track.keys.remove(ref.frame);
            if (edit.kind == KeyEdit::Delete && track.keys.isEmpty())
                track.base = ref.effect<0 ? source.motion.value(ref.channel,edit.frames)
                                          : source.effects[ref.effect].value(ref.channel,sample);
        }
        for (auto ref : selection) {
            if (edit.kind == KeyEdit::Delete) break;
            const int old=ref.frame;
            if (edit.kind == KeyEdit::Reverse) ref.frame = span.first + span.last - ref.frame;
            else if (edit.kind == KeyEdit::Stretch)
                ref.frame = span.first + qRound(double(ref.frame-span.first)*(edit.frames-1)/(span.length()-1));
            else ref.frame += edit.frames;
            if (auto warning=frameEditWarning(doc,ref.row,ref.frame); !warning.isEmpty()) return fail(warning);
            if (exists(next,ref)) return fail(conflict);
            const auto &source=doc.layers[ref.row];
            auto &dest=next.layers[ref.row];
            if (ref.isColor()) {
                dest.effects[ref.effect].colorKeys.insert(ref.frame,source.effects[ref.effect].colorKeys.value(old));
            } else {
                Key key=numberTrack(source,ref).keys.value(old);
                if (edit.kind==KeyEdit::Reverse) std::swap(key.incoming,key.outgoing);
                numberTrack(dest,ref).keys.insert(ref.frame,key);
            }
            result.insert(ref);
        }
    }
    if (edit.kind==KeyEdit::Delete || edit.kind==KeyEdit::Reverse) {
        for (const auto &ref : selection) {
            if (ref.effect>=0 || (ref.channel!=PositionX && ref.channel!=PositionY)) continue;
            auto &keys=next.layers[ref.row].motion.tracks[ref.channel].keys;
            if (keys.isEmpty()) continue;
            keys.first().incoming.reset();
            keys.last().outgoing.reset();
        }
    }
    // Reconcile only after the complete batch lands, including paste and
    // swap operations that can change how many earlier keys are available.
    KeySet touched;
    const Span original(selection);
    for (const auto &ref : edit.kind==KeyEdit::Paste ? result : selection) {
        if (ref.isColor()) continue;
        const KeyRef lane{ref.row,ref.channel,0,ref.effect};
        if (touched.contains(lane)) continue;
        touched.insert(lane);
        auto &track=numberTrack(next.layers[ref.row],ref);
        if (edit.kind==KeyEdit::Reverse &&
            !reverseIntervals(numberTrack(doc.layers[ref.row],ref),track,selection,ref,original))
            return fail("Reversing these loops would put two cycles on the same end key.");
        track.reconcileLoops();
    }
    if (!next.valid()) return fail("Check the key values and timing.");
    for (int i=0; i<doc.layers.size(); ++i)
        if (next.layers.at(i).motion != doc.layers[i].motion || next.layers.at(i).effects!=doc.layers[i].effects)
            return {std::move(next),std::move(result),{}};
    return fail("The keys already match.");
}

void Timeline::createKeyMenu() {
    keyContext = new QMenu(this);
    auto *add = keyContext->addAction("Add property key",this,[this]{ addKeys(focusedLane(),currentFrame); });
    auto *all = keyContext->addAction("Key all properties",this,[this]{ addKeys({currentRow,summary},currentFrame); });
    keyContext->addSeparator();
    auto *copy = keyContext->addAction("Copy keys",this,&Timeline::copySelectedKeys);
    auto *paste = keyContext->addAction("Paste keys at playhead",this,&Timeline::pasteKeys);
    auto *ease=keyContext->addMenu("Easing");
    for (int i=0;i<int(Ease::Custom);++i)
        ease->addAction(easeName(Ease(i)),this,[this,i]{setEffectEase(Ease(i));});
    auto *earlier=keyContext->addAction("One frame earlier",this,[this]{runKeys({KeyEdit::Move,-1});});
    auto *later=keyContext->addAction("One frame later",this,[this]{runKeys({KeyEdit::Move,1});});
    auto *move = keyContext->addAction("Move keys…",this,[this] {
        if (prepare) prepare();
        const Span span(selectedKeys);
        if (span.length()<1) return;
        if (requestNumber) requestNumber("Move keys by",0,-span.first,extent-1-span.last,
            [this,keys=selectedKeys](int delta){
                if (delta && keys==selectedKeys) runKeys({KeyEdit::Move,delta});
            });
    });
    auto *reverse = keyContext->addAction("Reverse keys",this,[this]{ runKeys({KeyEdit::Reverse}); });
    auto *stretch = keyContext->addAction("Stretch keys…",this,[this] {
        if (prepare) prepare();
        const Span span(selectedKeys);
        if (span.length()<2) return;
        if (requestNumber) requestNumber(QString("Last key  ·  first at %1").arg(span.first+1),
            span.last+1,span.first+2,extent,[this,span,keys=selectedKeys](int end){
                if (end!=span.last+1 && keys==selectedKeys) runKeys({KeyEdit::Stretch,end-span.first});
            });
    });
    auto *remove = keyContext->addAction("Delete keys",this,&Timeline::deleteSelectedKeys);
    keyContext->addSeparator();
    allLayers = keyContext->addAction("Show all layers");
    keyedOnly = keyContext->addAction("Only keyed properties");
    for (auto *filter : {allLayers,keyedOnly}) {
        filter->setCheckable(true);
        connect(filter,&QAction::toggled,this,[this]{
            resetSelection();
            updateSize();
            revealProperty();
        });
    }
    connect(keyContext,&QMenu::aboutToShow,this,[=,this] {
        const bool writable = !stackLocked(doc.layers,currentRow);
        const bool hasKeys = !selectedKeys.isEmpty();
        const bool fx=editingEffects();
        all->setText(fx ? "Key selected effect" : "Key all properties");
        for (auto *a : {add,all}) a->setEnabled(motion && writable && (!fx || focusEffect>=0));
        copy->setEnabled(motion && hasKeys);
        paste->setEnabled(motion && writable && !keyClipboard.items.isEmpty() &&
                          (keyClipboard.items.first().effect>=0)==fx);
        const bool unlocked = std::none_of(selectedKeys.cbegin(), selectedKeys.cend(), [this](const KeyRef &k){
            return !exists(doc,k) || stackLocked(doc.layers,k.row);
        });
        for (auto *a : {move, remove}) a->setEnabled(motion && hasKeys && unlocked);
        for (auto *a : {reverse, stretch}) a->setEnabled(motion && unlocked && Span(selectedKeys).length()>1);
        for (auto *a : {move,stretch}) a->setVisible(!fx);
        for (auto *a : {earlier,later,ease->menuAction()}) {
            a->setVisible(fx);
            a->setEnabled(fx && hasKeys && unlocked);
        }
    });
}

QMenu *Timeline::keyMenu() {
    auto *menu = new QMenu("Edit keyframes",this);
    menu->addActions(keyContext->actions());
    connect(menu,&QMenu::aboutToShow,keyContext,&QMenu::aboutToShow);
    return menu;
}

void Timeline::setMotionMode(bool on) {
    if (motion == on) return;
    resetSelection();
    if (!on) {
        focusEffect=-1;
        laneStacks.clear();
        effectDraft.reset();
    }
    motion = on;
    setToolTip(on ? "Double-click to add a key. Drag diamonds to retime. Shift-drag to select a block."
                  : "Shift-drag to select a block. Drag its center to move or an outer edge to retime. Right-click for more edits.");
    updateSize();
    if (area) {
        area->verticalScrollBar()->setValue(0);
        if (motion) revealProperty();
        else if (viewRows.contains(currentRow))
            area->ensureVisible(int(labelWidth+(currentFrame+.5)*unit()),
                                int(exposure(currentRow,currentFrame,currentFrame+1).center().y()),0,trackTop()+rowHeight);
    }
}

void Timeline::setProperty(int channel) {
    if (channel < 0 || channel >= ChannelCount || (property == channel && !timeFocus)) return;
    property = channel;
    if (editingEffects()) return;
    timeFocus = false;
    if (motion && !routingKeys) {
        selectedKeys.clear();
        revealProperty();
    }
    update();
}

void Timeline::setEffectFocus(int effectIndex,int paramIndex) {
    if (effectIndex<0) {
        effectIndex=effectIndex==-2 ? -2 : -1;
        paramIndex=0;
    }
    if (effectIndex==focusEffect && paramIndex==focusParam) return;
    if (!routingKeys) {
        selectedKeys.clear();
        if (drag.action==Action::KeyMove || drag.action==Action::KeyBox) cancelDrag();
    }
    focusEffect=effectIndex;
    focusParam=paramIndex;
    if (effectIndex<0) effectDraft.reset();
    timeFocus=false;
    if (motion) {
        if (editingEffects() && currentRow>=0 && currentRow<doc.layers.size())
            folded.remove(doc.layers.at(currentRow).id);
        updateSize();
        revealProperty();
    }
    update();
}

const Effects &Timeline::displayEffects(const Scene &scene,int row) const {
    if (effectDraft && row==currentRow && &scene==&doc) return *effectDraft;
    return scene.layers[row].effects;
}

void Timeline::setEffectPreview(const Document *draft) {
    if (!editingEffects() || !motion) return;
    if (draft && currentRow>=0 && currentRow<draft->layers.size() &&
        currentRow<doc.layers.size() && doc.layers.at(currentRow).id==draft->layers[currentRow].id) {
        effectDraft=draft->layers[currentRow].effects;
    } else {
        if (!effectDraft) return;
        effectDraft.reset();
    }
    updateSize();
    update();
}

void Timeline::buildLanes() {
    lanes.clear();
    QHash<int,Effects> stacks;
    for (int row : std::as_const(viewRows)) {
        const bool collapsed=!allLayers->isChecked() && row!=currentRow;
        if (!editingEffects() && collapsed) continue;
        lanes.append({row,summary});
        const auto &layer = std::as_const(doc.layers)[row];
        if (editingEffects()) stacks.insert(row,layer.effects);
        if (collapsed || folded.contains(layer.id)) continue;
        if (editingEffects()) {
            const int local=std::max(0,layerFrame(doc,row,currentFrame));
            int header=-1;
            const auto &effects=displayEffects(doc,row);
            eachEffectProperty(effects,-1,summary,[&](int e,int c,const auto &keys){
                const bool focus=row==currentRow && e==focusEffect;
                if (keys.isEmpty() && (!focus || keyedOnly->isChecked() ||
                    !visibleEffectParam(effects[e],c,local))) return;
                if (header!=e) {
                    header=e;
                    lanes.append({row,effectHeading,e});
                }
                lanes.append({row,c,e});
            });
            continue;
        }
        if (!layer.instance.source.isEmpty() && (!keyedOnly->isChecked() || !layer.instance.time.isEmpty()))
            lanes.append({row,timeLane});
        for (int c = 0; c < (layer.camera || layer.transformOnly ? Opacity : ChannelCount); ++c)
            if (!keyedOnly->isChecked() || !layer.motion.tracks[c].keys.isEmpty())
                lanes.append({row,c});
    }
    // Indexed FX selections are invalid after an external stack change,
    // even when two swapped effects have matching types and key times.
    if (!routingKeys && !selectedKeys.isEmpty() && stacks!=laneStacks) {
        selectedKeys.clear();
        cancelDrag();
    }
    laneStacks=std::move(stacks);
    selectedKeys.removeIf([this](KeyRef k) {
        return (k.effect>=0)!=editingEffects() || !exists(doc,k) ||
               (!allLayers->isChecked() && k.row != currentRow);
    });
}

int Timeline::laneAt(double y) const {
    const int index = qFloor((y-trackTop())/laneHeight);
    return index >= 0 && index < lanes.size() ? index : -1;
}

void Timeline::revealProperty() {
    if (!area || !motion || routingKeys) return;
    auto index = lanes.indexOf(focusedLane());
    if (index<0 && focusEffect>=0) index=lanes.indexOf({currentRow,effectHeading,focusEffect});
    if (index<0) index = lanes.indexOf({currentRow,summary});
    if (index<0) return;
    const int y = trackTop() + int(index)*laneHeight;
    auto *bar = area->verticalScrollBar();
    // Keep a short effect together. For long stacks, reveal the focused
    // control with nearby properties while leaving visible rows in place.
    if (focusEffect>=0 && lanes.at(index).effect==focusEffect) {
        auto begin=index,end=index;
        const auto same=[&](const Lane &lane){return lane.row==currentRow && lane.effect==focusEffect;};
        while (begin>0 && same(lanes.at(begin-1))) --begin;
        while (end+1<lanes.size() && same(lanes.at(end+1))) ++end;
        const int room=std::max(1,(bar->pageStep()-trackTop())/laneHeight);
        if (trackTop()+(end-begin+1)*laneHeight<=bar->pageStep()) {
            const int low=trackTop()+int(end+1)*laneHeight-bar->pageStep();
            bar->setValue(std::clamp(bar->value(),low,int(begin)*laneHeight));
            return;
        }
        if (y<bar->value()+trackTop() || y+laneHeight>bar->value()+bar->pageStep()) {
            const int first=std::clamp(int(index)-room/2,int(begin),int(end)-room+1);
            bar->setValue(first*laneHeight);
        }
        return;
    }
    if (y < bar->value()+trackTop()) bar->setValue(y-trackTop());
    else if (y+laneHeight > bar->value()+bar->pageStep()) bar->setValue(y+laneHeight-bar->pageStep());
}

KeySet Timeline::keysAt(Lane lane, int frame) const {
    KeySet keys;
    if (editingEffects()) {
        if (lane.effect==-2 || layerFrame(doc,lane.row,frame)!=frame) return {};
        eachEffectProperty(doc.layers.at(lane.row).effects,lane.effect,lane.channel,[&](int e,int c,const auto &track){
            if (track.contains(frame)) keys.insert({lane.row,c,frame,e});
        });
        return keys;
    }
    const auto &tracks = std::as_const(doc.layers)[lane.row].motion.tracks;
    for (int c=0; c<ChannelCount; ++c)
        if ((lane.channel == summary || lane.channel == c) && tracks[c].keys.contains(frame))
            keys.insert({lane.row,c,frame});
    return linked(doc,keys);
}

void Timeline::chooseLane(Lane lane, int frame) {
    const QScopedValueRollback guard(routingKeys,true);
    if (select) select(lane.row,frame);
    if (editingEffects()) {
        if (lane.effect>=0 && lane.effect<doc.layers.at(lane.row).effects.size()) {
            const int channel=lane.channel==effectHeading ?
                (lane.effect==focusEffect ? focusParam : 0) : lane.channel;
            setEffectFocus(lane.effect,channel);
            if (effectPropertySelected) effectPropertySelected(lane.effect,channel);
        }
    } else if (lane.channel >= 0) {
        setProperty(lane.channel);
        if (propertySelected) propertySelected(lane.channel);
    }
    update();
}

void Timeline::addKeys(Lane lane, int frame) {
    timeFocus = false;
    if (!motion) return;
    cancelDrag();
    if (prepare) prepare();
    if (!canEditFrame(lane.row,frame)) return;
    if (stackLocked(doc.layers,lane.row)) {
        if (notice) notice("Unlock the layer or its parent group first.");
        return;
    }
    Document next = doc;
    if (editingEffects()) {
        const int index=lane.effect==-1 ? focusEffect : lane.effect;
        if (index<0 || index>=doc.layers.at(lane.row).effects.size()) return;
        const int param=lane.effect==-1 ? effectHeading : lane.channel;
        auto &fx=next.layers[lane.row].effects[index];
        int first=effectAnchorFirst ? 0 : frame;
        while (first<frame && layerFrame(doc,lane.row,first)<0) ++first;
        KeySet keys;
        eachEffectProperty(doc.layers.at(lane.row).effects,index,param,[&](int e,int c,const auto &track){
            if (!visibleEffectParam(fx,c,frame)) return;
            keys.insert({lane.row,c,frame,e});
            if (track.contains(frame)) return;
            if (c==-1) {
                const auto color=fx.colorAt(frame);
                if (track.isEmpty() && first<frame) fx.colorKeys.insert(first,{fx.color});
                fx.colorKeys.insert(frame,{color});
            } else {
                const auto value=fx.value(c,frame);
                const auto ease=fxParams(fx.type).at(c).choices.isEmpty() ? Ease::Linear : Ease::Hold;
                auto &t=fx.params[c];
                if (track.isEmpty() && first<frame) t.keys.insert(first,{t.base,ease});
                t.keys.insert(frame,{value,ease});
            }
        });
        if (!validEffects(next.layers.at(lane.row).effects)) {
            if (notice) notice("The effect key limit has been reached.");
            return;
        }
        if (fx!=doc.layers.at(lane.row).effects[index])
            applyKeys({std::move(next),std::move(keys),{}},lane.row,frame);
        else {
            selectedKeys=std::move(keys);
            chooseLane(lane,frame);
        }
        return;
    }
    auto &target = next.layers[lane.row].motion;
    const auto &layer=next.layers.at(lane.row);
    const int limit = layer.camera || layer.transformOnly ? Opacity : ChannelCount;
    KeySet keys;
    for (int c=0; c<limit; ++c) {
        if (lane.channel != summary && lane.channel != c) continue;
        target.setKey(c,frame);
        keys.insert({lane.row,c,frame});
    }
    keys=linked(next,keys);
    if (target != doc.layers.at(lane.row).motion)
        applyKeys({std::move(next),std::move(keys),{}},lane.row,frame);
    else {
        selectedKeys = std::move(keys);
        chooseLane(lane,frame);
    }
}

void Timeline::applyKeys(KeyResult result, int row, int frame) {
    if (result.next && commit) {
        timeFocus = false;
        const QScopedValueRollback guard(routingKeys,true);
        selectedKeys = std::move(result.selected);
        commit(std::move(*result.next),row,frame);
    } else if (!result.error.isEmpty() && notice) notice(result.error);
    update();
}

void Timeline::runKeys(KeyEdit edit) {
    if (!motion) return;
    cancelDrag();
    if (prepare) prepare();
    auto result = editKeys(doc,selectedKeys,edit,keyClipboard);
    int frame = currentFrame;
    if (edit.kind == KeyEdit::Move) frame = std::clamp(frame+edit.frames,0,extent-1);
    if (edit.kind == KeyEdit::Reverse || edit.kind == KeyEdit::Stretch) frame = Span(selectedKeys).first;
    applyKeys(std::move(result),currentRow,frame);
}

void Timeline::setEffectEase(Ease ease) {
    if (!motion || !editingEffects() || selectedKeys.isEmpty()) return;
    if (prepare) prepare();
    auto next=doc;
    bool changed=false;
    for (const auto &k:std::as_const(selectedKeys)) {
        if (k.effect<0 || !exists(doc,k) || !canEditFrame(k.row,k.frame)) return;
        if (stackLocked(doc.layers,k.row)) {
            if (notice) notice("Unlock the layer or its parent group first.");
            return;
        }
        auto &fx=next.layers[k.row].effects[k.effect];
        if (!k.isColor() && !fxParams(fx.type).at(k.channel).choices.isEmpty()) continue;
        auto &current=k.isColor() ? fx.colorKeys[k.frame].ease : fx.params[k.channel].keys[k.frame].ease;
        changed|=current!=ease;
        current=ease;
    }
    if (changed) applyKeys({std::move(next),selectedKeys,{}},currentRow,currentFrame);
    else if (notice) notice("No change. Discrete properties hold between keys.");
}

void Timeline::copySelectedKeys() {
    if (!motion) return;
    if (prepare) prepare();
    const auto clip = KeyClip::capture(doc,selectedKeys);
    if (clip.items.isEmpty()) {
        if (notice) notice("Select the diamonds to copy.");
        return;
    }
    keyClipboard = clip;
    if (notice) notice(QString("%1 keys copied   ·   Paste replaces matching key times").arg(clip.items.size()));
}

void Timeline::pasteKeys() {
    if (!keyClipboard.items.isEmpty() && (keyClipboard.items.first().effect>=0)!=editingEffects()) {
        if (notice) notice(editingEffects() ? "Switch to Motion to paste transform keys." :
                                            "Open Effects to paste effect keys.");
        return;
    }
    if (editingEffects() && !keyClipboard.items.isEmpty()) {
        // A single-effect clip targets the chosen stack entry, including
        // duplicate effects. A multi-effect clip preserves its stack layout.
        const auto &first=keyClipboard.items.constFirst();
        if (std::all_of(keyClipboard.items.cbegin(),keyClipboard.items.cend(),[&](const auto &item){
                return item.rowOffset==0 && first.effect==item.effect;
            })) {
            if (focusEffect<0) {
                if (notice) notice("Select a matching effect first.");
                return;
            }
            if (prepare) prepare();
            cancelDrag();
            auto clip=keyClipboard;
            for (auto &item:clip.items) item.effect=focusEffect;
            applyKeys(editKeys(doc,{},{KeyEdit::Paste,currentFrame,currentRow},clip),currentRow,currentFrame);
            return;
        }
    }
    runKeys({KeyEdit::Paste,currentFrame,currentRow});
}

void Timeline::deleteSelectedKeys() {
    if (!motion) return;
    if (timeFocus) return deleteTime();
    if (selectedKeys.isEmpty()) selectedKeys = keysAt(focusedLane(),currentFrame);
    runKeys({KeyEdit::Delete,currentFrame});
}

void Timeline::keyPressAt(QPointF pos, Qt::KeyboardModifiers mods) {
    const int index = laneAt(pos.y());
    if (index < 0) return;
    const Lane lane = lanes[index];
    const double localX = pos.x()-origin().x();
    if (localX < labelWidth) {
        if (lane.effect<0 && lane.channel == summary && localX < 25) {
            if (editingEffects() && lane.row!=currentRow && !allLayers->isChecked()) {
                folded.remove(doc.layers.at(lane.row).id);
                chooseLane(lane,currentFrame);
                revealProperty();
                return;
            }
            const auto id = doc.layers.at(lane.row).id;
            if (!folded.remove(id)) folded.insert(id);
            updateSize();
            update();
            return;
        }
        selectedKeys.clear();
        if (lane.effect<0 && lane.channel == summary && localX >= labelWidth-25 && toggleLock) {
            toggleLock(lane.row);
            return;
        }
        chooseLane(lane,currentFrame);
        if (editingEffects() && lane.effect<0) revealProperty();
        const bool diamond=lane.effect>=0 ? lane.channel!=effectHeading : lane.channel>=0 && !editingEffects();
        if (diamond && localX<24) {
            selectedKeys=keysAt(lane,currentFrame);
            if (selectedKeys.isEmpty()) addKeys(lane,currentFrame);
            else deleteSelectedKeys();
        }
        return;
    }
    if (pos.x() >= width()-margin) return;
    const int frame = frameAt(pos.x());
    const auto hit = keysAt(lane,frame);
    const bool toggle = mods.testFlag(Qt::ControlModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool contains = !hit.isEmpty() && selectedKeys.contains(hit);
    if (toggle && !hit.isEmpty() && !shift) {
        if (contains) selectedKeys.subtract(hit);
        else selectedKeys.unite(hit);
    } else {
        drag.anchor = drag.cursor = pos;
        drag.row = index;
        drag.frame = frame;
        if (shift || hit.isEmpty()) {
            drag.action = Action::KeyBox;
            originalKeys = toggle || shift ? selectedKeys : KeySet{};
            selectedKeys = originalKeys;
            selectedKeys.unite(hit);
        } else {
            drag.action = Action::KeyMove;
            if (!contains) selectedKeys = hit;
        }
    }
    chooseLane(lane,frame);
    if (editingEffects() && drag.action!=Action::None) {
        const auto moved=lanes.indexOf(lane);
        if (moved<0) cancelDrag();
        else drag.row=int(moved);
    }
}

void Timeline::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button()!=Qt::LeftButton) return;
    const auto pos = event->position();
    const auto local=pos-origin();
    // Qt delivers the second press as a double-click. Alt-clicking twice
    // must toggle the same pin twice, without resetting the playback loop.
    if (onionPress(pos,event->modifiers())) return;
    if (onDivider(local)) {cancelDrag();setTrackLabelWidth(156);return;}
    if (onSpacing(local.y())) return activateSpacing(pos);
    if (local.y()<ruler && local.x()>=labelWidth && rangeChanged) {
        cancelDrag();
        rangeChanged(0,doc.length-1);
        return;
    }
    const int label=labelRow(pos);
    if (label>=0 && local.x()>=32 && local.x()<labelWidth-28 &&
        (motion || !doc.layers[label].stack.group ||
            local.x()>=50+std::min(doc.layers[label].stack.depth*9,45))) {
        cancelDrag();
        renameLayer(label);
        return;
    }
    const int row = timeRowAt(pos);
    const double y = local.y();
    if (row>=0 || (y>=markerTop() && y<trackTop())) {
        resetSelection();
        const int frame = pos.x()<origin().x()+labelWidth ? currentFrame : frameAt(pos.x());
        if (select) select(row>=0 ? row : currentRow,frame);
        timeFocus = row>=0;
        if (row>=0 && !canEditFrame(row,frame)) return;
        if (showPoses) showPoses();
        return;
    }
    if (!motion) {
        const int group=rowAt(pos.y());
        const auto x=pos.x()-origin().x();
        if (editGraphic && y>=trackTop() && group>=0 && doc.layers.at(group).graphic() &&
            x>=labelWidth && pos.x()<width()-margin) {
            resetSelection();
            if (select) select(group,frameAt(pos.x()));
            editGraphic();
            return;
        }
        if (editGroupPlayback && y>=trackTop() && group>=0 && doc.layers.at(group).stack.group &&
            pos.x()<width()-margin && (x>=labelWidth ||
             (x>=50+std::min(doc.layers.at(group).stack.depth*9,45) && x<labelWidth-28))) {
            resetSelection();
            const int frame=x<labelWidth ? currentFrame : frameAt(pos.x());
            if (select) select(group,frame);
            if (!canEditFrame(group,frame)) return;
            editGroupPlayback();
            return;
        }
        return QWidget::mouseDoubleClickEvent(event);
    }
    const int index = laneAt(pos.y());
    if (index<0 || pos.y()<origin().y()+trackTop() || pos.x()>=width()-margin) return;
    const auto lane = lanes[index];
    if (pos.x() < origin().x()+labelWidth) return;
    const int frame = frameAt(pos.x());
    chooseLane(lane,frame);
    addKeys(lane,frame);
}

void Timeline::openKeyMenu(QContextMenuEvent *event) {
    if (event->reason() == QContextMenuEvent::Mouse) {
        const auto pos = event->pos();
        const int index = laneAt(pos.y());
        if (index>=0 && pos.y()>=origin().y()+trackTop()) {
            const auto lane = lanes[index];
            const int frame = pos.x() < origin().x()+labelWidth ? currentFrame : frameAt(pos.x());
            const auto hit = keysAt(lane,frame);
            if (hit.isEmpty() || !selectedKeys.intersects(hit)) selectedKeys = hit;
            chooseLane(lane,frame);
        }
    }
    keyContext->popup(event->globalPos());
    event->accept();
}

void Timeline::keyDragAt(QPointF pos) {
    drag.cursor = pos;
    if (drag.action == Action::KeyMove) {
        const int delta = qRound((pos.x()-drag.anchor.x())/unit());
        if (keyDelta == delta) return;
        keyDelta = delta;
        keyPreview.reset();
        if (delta) keyPreview = editKeys(doc,selectedKeys,{KeyEdit::Move,delta});
        setCursor(keyPreview && !keyPreview->next ? Qt::ForbiddenCursor : Qt::ClosedHandCursor);
        update();
    } else if (drag.action == Action::KeyBox) {
        if (lanes.isEmpty() || (pos-drag.anchor).manhattanLength()<4) return;
        const int last = std::clamp(qFloor((pos.y()-trackTop())/laneHeight),0,int(lanes.size()-1));
        selectedKeys = originalKeys;
        const int frame = frameAt(pos.x());
        for (int i=std::min(last,drag.row); i<=std::max(last,drag.row) && i<lanes.size(); ++i) {
            const auto [row,lane,effect]=lanes[i];
            if (editingEffects()) {
                eachEffectProperty(doc.layers.at(row).effects,effect,lane,[&](int e,int c,const auto &keys){
                    for (auto it=keys.lowerBound(std::min(frame,drag.frame));
                         it!=keys.cend() && it.key()<=std::max(frame,drag.frame); ++it)
                        if (layerFrame(doc,row,it.key())==it.key()) selectedKeys.insert({row,c,it.key(),e});
                });
                continue;
            }
            const auto &tracks=std::as_const(doc.layers)[row].motion.tracks;
            for (int c=0; c<ChannelCount; ++c) {
                if (lane!=summary && lane!=c) continue;
                const auto &keys=tracks[c].keys;
                for (auto it=keys.lowerBound(std::min(frame,drag.frame));
                     it!=keys.cend() && it.key()<=std::max(frame,drag.frame); ++it)
                    selectedKeys.insert({row,c,it.key()});
            }
        }
        selectedKeys = linked(doc,selectedKeys);
        update();
    } else {
        const int index = laneAt(pos.y());
        if (index<0 || pos.x()<origin().x()+labelWidth || pos.y()<origin().y()+trackTop())
            setCursor(Qt::PointingHandCursor);
        else setCursor(keysAt(lanes[index],frameAt(pos.x())).isEmpty() ? Qt::CrossCursor : Qt::OpenHandCursor);
    }
}

void Timeline::keyReleaseAt(QPointF pos) {
    if (drag.action != Action::KeyMove && drag.action != Action::KeyBox) return;
    keyDragAt(pos);
    auto drop = std::move(keyPreview);
    const int target = drag.frame+keyDelta;
    if (drag.action == Action::KeyMove && !drop && drag.row < lanes.size())
        selectedKeys = keysAt(lanes[drag.row],drag.frame);
    cancelDrag();
    if (drop) {
        if (prepare) prepare();
        applyKeys(std::move(*drop),currentRow,target);
    }
}

void Timeline::paintEffectLabel(QPainter &p,Lane lane,int y) const {
    const auto &list=displayEffects(doc,lane.row);
    if (lane.effect<0 || lane.effect>=list.size()) return;
    const auto &fx=list[lane.effect];
    const bool active=lane.row==currentRow && lane.effect==focusEffect;
    const bool focused=active && lane.channel==focusParam;
    auto elide=[&](const QString &text,int width){return p.fontMetrics().elidedText(text,Qt::ElideRight,width);};
    if (lane.channel==effectHeading) {
        p.fillRect(0,y,labelWidth,laneHeight-1,active ? bar : QColor(ui::panel));
        p.setPen(active ? accent : muted);
        p.drawText(QRect(5,y,20,laneHeight),Qt::AlignCenter,QString::number(lane.effect+1));
        p.setPen(fx.enabled ? ink : muted);
        p.drawText(28,y+16,elide(fx.name,labelWidth-35));
        return;
    }
    const int f=layerFrame(doc,lane.row,currentFrame);
    const int c=lane.channel;
    const bool color=c==-1;
    if (c>=fx.params.size()) return;
    if (focused) p.fillRect(0,y,labelWidth,laneHeight-1,selectedFill);
    const auto tone=fx.enabled && f>=0 ? (focused ? onSelection : ink) : muted;
    const bool keyed=f>=0 && (color ? fx.colorKeys.contains(f) : fx.params[c].keys.contains(f));
    diamond(p,14,y+laneHeight/2.,4,keyed ? tone : base,tone);
    const auto &specs=fxParams(fx.type);
    const auto name=color ? QString("Color") : specs[c].label;
    QString value="—";
    if (f>=0 && color) {
        const auto sample=fx.colorAt(f);
        p.setBrush(sample);
        p.setPen(muted);
        p.drawRoundedRect(labelWidth-63,y+6,13,12,2,2);
        value=QString::number(qRound(sample.alphaF()*100))+"%";
    } else if (f>=0) {
        const auto &spec=specs[c];
        const auto n=fx.value(c,f);
        value=spec.choices.isEmpty() ? QString::number(n,'f',spec.decimals)+effectParamUnit(fx,c,f) :
                                       spec.choices.value(qRound(n));
    }
    const int space=color ? 40 : std::min(73,p.fontMetrics().horizontalAdvance(value)+2);
    p.setPen(focused ? ink : muted);
    p.drawText(27,y+16,elide(name,labelWidth-(color ? 100 : 40+space)));
    p.setPen(tone);
    p.drawText(QRect(labelWidth-7-space,y,space,laneHeight),Qt::AlignRight|Qt::AlignVCenter,elide(value,space));
}

void Timeline::paintEffectLane(QPainter &p,Lane lane,int y,const Scene &scene,const KeySet &selected,bool moving) const {
    const auto &layer=scene.layers[lane.row];
    const auto &effects=displayEffects(scene,lane.row);
    const auto view=viewportRect();
    const int left=view.left()+labelWidth;
    const int first=firstVisible(),last=lastVisible();
    const bool summaryRow=lane.effect<0,heading=lane.channel==effectHeading;
    const bool focused=lane==focusedLane();
    const double mid=y+.5*laneHeight;
    auto x=[&](int f){return labelWidth+(f+.5)*unit();};
    p.save();
    if (summaryRow || heading || focused)
        p.fillRect(left,y,view.width()-labelWidth,laneHeight-1,laneShade(summaryRow,lane.row==currentRow,focused));
    p.setPen(grid);
    p.drawLine(left,y+laneHeight-1,view.right(),y+laneHeight-1);
    if (effects.isEmpty() || lane.effect>=effects.size()) {p.restore();return;}
    const auto color=summaryRow ? ink : focused ? onSelection : muted;
    if (stackLocked(scene.layers,lane.row) || !stackVisible(scene.layers,lane.row) ||
        (lane.effect>=0 && !effects[lane.effect].enabled)) p.setOpacity(.55);
    QMap<int,bool> diamonds;
    QSet<int> repeats;
    // Nested playback can visit the same source key several times. Ghost
    // marks indicate repeated samples. Only source keys can be moved.
    QVector<int> source;
    if (layer.stack.depth) {
        for (int f=first;f<=last;++f) source.append(layerFrame(scene,lane.row,f));
    }
    eachEffectProperty(effects,lane.effect,lane.channel,[&](int e,int c,const auto &keys){
        if (keys.isEmpty()) return;
        for (int i=0;i<source.size();++i)
            if (source[i]!=first+i && keys.contains(source[i])) repeats.insert(first+i);
        for (auto it=keys.lowerBound(first);it!=keys.cend();++it) {
            const int f=it.key();
            if (f<=last && (source.isEmpty() || source[f-first]==f))
                diamonds[f]|=selected.contains({lane.row,c,f,e});
            if (!summaryRow && !heading && it!=keys.cbegin()) {
                const auto prev=std::prev(it);
                const double from=std::max(x(prev.key()),double(left));
                const double to=std::min(x(f),double(view.right()));
                if (to>from) {
                    const auto shade=ui::alpha(color,125);
                    p.setPen(QPen(shade,1.25,prev->ease==Ease::Hold ? Qt::DashLine : Qt::SolidLine));
                    p.drawLine(QPointF(from,mid),QPointF(to,mid));
                    if (prev->ease!=Ease::Linear && to-from>90) {
                        const auto name=easeName(prev->ease);
                        const auto w=p.fontMetrics().horizontalAdvance(name)+10;
                        if (to-from>w+16) {
                            QRectF box((from+to-w)/2,mid-8,w,16);
                            p.fillRect(box,base);
                            p.setPen(muted);
                            p.drawText(box,Qt::AlignCenter,name);
                        }
                    }
                }
            }
            if (f>last) break;
        }
    });
    for (auto f:repeats) diamond(p,x(f),mid,3.5,base,muted);
    for (auto i=diamonds.cbegin();i!=diamonds.cend();++i) {
        const bool draft=effectDraft && focused && i.key()==currentFrame;
        const auto fill=*i ? (moving ? onSelection : accent) : draft ? ink : color;
        diamond(p,x(i.key()),mid,*i || draft ? 6 : summaryRow ? 5 : 4.5,fill,
                *i ? onSelection : base);
    }
    p.restore();
}

void Timeline::paintKeyLabels(QPainter &p,int top) const {
    const auto &rows = std::as_const(doc.layers);
    for (int i=0; i<lanes.size(); ++i) {
        const int y = trackTop()+laneHeight*i;
        if (y + laneHeight < top+trackTop() || (area && y>top+area->viewport()->height())) continue;
        const auto [row,c,effect] = lanes[i];
        const auto &layer = rows[row];
        const bool active = row==currentRow;
        if (effect>=0) {
            paintEffectLabel(p,lanes[i],y);
        } else if (c == summary) {
            p.fillRect(0,y,labelWidth,laneHeight,active ? selectedFill : bar);
            if (active) p.fillRect(0,y,3,laneHeight-1,accent);
            p.setPen(active ? onSelection : ink);
            const bool closed=folded.contains(layer.id) || (editingEffects() && !active && !allLayers->isChecked());
            p.drawText(QRect(3,y,18,laneHeight),Qt::AlignCenter,closed ? "▶" : "▼");
            const int x = 23+std::min(layer.stack.depth*6,24);
            const auto text=layer.transformOnly ? "✥  "+layer.name : layer.name;
            p.drawText(x,y+16,p.fontMetrics().elidedText(text,Qt::ElideRight,labelWidth-26-x));
            const bool locked = stackLocked(rows,row);
            p.setPen(QPen(locked ? ink : muted,1.2));
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(labelWidth-(locked ? 17 : 12),y+6,6,8),0,180*16);
            p.drawRoundedRect(QRectF(labelWidth-18.5,y+10,9,7),1,1);
        } else if (c==timeLane) {
            const auto &instance = layer.instance;
            const auto *source = doc.symbol(instance.source);
            const int f = source ? symbolFrame(*source,instance,currentFrame,doc.fps) : -1;
            if (active && timeFocus) p.fillRect(0,y,labelWidth,laneHeight,selectedFill);
            const auto tone=active && timeFocus ? onSelection : muted;
            p.setPen(tone);
            p.drawText(26,y+16,"Time");
            p.drawText(QRect(72,y,labelWidth-79,laneHeight),Qt::AlignRight|Qt::AlignVCenter,
                       f<0 ? "—" : QString("Pose %1").arg(f+1));
            diamond(p,14,y+laneHeight/2.,4,f>=0 && instance.time.contains(currentFrame) ? tone : base,tone);
        } else {
            const bool focused = active && c==property && !timeFocus;
            if (focused) p.fillRect(0,y,labelWidth,laneHeight,selectedFill);
            p.setPen(focused ? ink : muted);
            p.drawText(26,y+16,channelName(c));
            const auto tone=focused ? onSelection : ink;
            p.setPen(tone);
            const double v=layer.motion.value(c,currentFrame);
            const auto text=QString::number(v,'f',std::abs(v)<100 && v!=qRound(v) ? 1 : 0)
                            + (c==Rotation ? "°" : c==ScaleX || c==ScaleY || c==Opacity ? "%" : "");
            p.drawText(QRect(labelWidth-67,y,60,laneHeight),Qt::AlignRight|Qt::AlignVCenter,text);
            const bool keyed = layer.motion.tracks[c].keys.contains(currentFrame);
            diamond(p,14,y+laneHeight/2.,4,keyed ? tone : base,tone);
        }
        p.setPen(grid);
        p.drawLine(0,y+laneHeight-1,labelWidth,y+laneHeight-1);
    }
    p.fillRect(0,top,labelWidth,trackTop(),base);
    auto filter = [&](int x, const QString &caption, bool on) {
        const QRectF box(x+4,top+4,labelWidth/2-7,20);
        p.setBrush(on ? selectedFill : bar);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(box,4,4);
        p.setPen(on ? onSelection : ink);
        p.drawText(box,Qt::AlignCenter,caption);
    };
    filter(0,allLayers->isChecked() ? "All layers" : editingEffects() ? "Expand all" : "Selected",allLayers->isChecked());
    filter(labelWidth/2,keyedOnly->isChecked() ? "Keyed only" : "All props",keyedOnly->isChecked());
}

void Timeline::paintKeys(QPainter &p) const {
    const bool moving = keyPreview && keyPreview->next;
    const auto &rows = moving ? keyPreview->next->layers : std::as_const(doc.layers);
    const auto &marked = moving ? keyPreview->selected : selectedKeys;
    const double w = unit();
    const int top = origin().y();
    const auto view = viewportRect();
    const int first = firstVisible(), last = lastVisible();
    auto x = [&](int f){ return labelWidth+(f+.5)*w; };
    for (int i=0; i<lanes.size(); ++i) {
        const int y = trackTop()+i*laneHeight;
        if (y+laneHeight < top+trackTop() || (area && y>top+area->viewport()->height())) continue;
        const auto [r,c,effect] = lanes[i];
        const auto &layer = rows[r];
        const double mid = y+laneHeight*.5;
        const bool group = c==summary;
        if (editingEffects()) {
            paintEffectLane(p,lanes[i],y,moving ? *keyPreview->next : doc,marked,moving);
            continue;
        }
        if (c==timeLane) {
            paintTime(p,r,y,laneHeight);
            p.setPen(grid);
            p.drawLine(view.left()+labelWidth,y+laneHeight-1,view.right(),y+laneHeight-1);
            continue;
        }
        const bool focused=r==currentRow && c==property && !timeFocus;
        if (group || focused)
            p.fillRect(view.left()+labelWidth,y,view.width()-labelWidth,laneHeight-1,
                       laneShade(group,r==currentRow,focused));
        p.setPen(grid);
        p.drawLine(view.left()+labelWidth,y+laneHeight-1,view.right(),y+laneHeight-1);
        p.setOpacity(stackLocked(rows,r) ? .5 : stackVisible(rows,r) ? 1 : .7);
        const auto color = group ? ink : focused ? onSelection : muted;
        QMap<int,bool> diamonds;
        QSet<int> repeats;
        auto drawLoop=[&](const Track &track,int key,double edge) {
            const double left=std::max(x(key),double(view.left()+labelWidth));
            const double right=std::min(edge,double(view.right()));
            if (right<=left) return;
            p.fillRect(QRectF(left,y+3,right-left,laneHeight-6),ui::alpha(color,26));
            p.setPen(QPen(ui::alpha(color,175),1.4,Qt::DashLine));
            p.drawLine(QPointF(left,mid),QPointF(right,mid));
            if (right-left<33) return;
            const auto from=track.loopStart(key);
            QString caption=QString("↻  %1–%2").arg(from+1).arg(key+1);
            const auto width=[&]{ return p.fontMetrics().horizontalAdvance(caption)+10; };
            if (width()+14>right-left) caption="↻";
            const QRectF pill((left+right-width())*.5,mid-8,width(),16);
            p.setPen(Qt::NoPen);
            p.setBrush(base);
            p.drawRoundedRect(pill,4,4);
            p.setPen(color);
            p.drawText(pill,Qt::AlignCenter,caption);
        };
        for (int channel = 0; channel<ChannelCount; ++channel) {
            if (!group && c != channel) continue;
            const auto &track=layer.motion.tracks[channel];
            const auto &keys=track.keys;
            // Include the first key beyond the viewport for interpolation
            // segments with one or both endpoints outside the visible range.
            auto stop = keys.upperBound(last);
            if (!group && stop != keys.cend()) ++stop;
            for (auto it=keys.lowerBound(first); it!=stop; ++it) {
                const auto f = it.key();
                if (f<=last) {
                    diamonds[f]|=marked.contains({r,channel,f});
                    if (it->loop) repeats.insert(f);
                }
                if (group || it==keys.cbegin()) continue;
                const auto prev = std::prev(it);
                if (prev->loop) {
                    drawLoop(track,prev.key(),x(f));
                    continue;
                }
                const auto line=ui::alpha(color,125);
                p.setPen(QPen(line,1.25,prev->ease==Ease::Hold ? Qt::DashLine : Qt::SolidLine));
                const auto left = std::max(x(prev.key()),double(view.left()+labelWidth));
                const auto right = std::min(x(f),double(view.right()));
                if (right <= left) continue;
                p.drawLine(QPointF(left,mid),QPointF(right,mid));
                const auto length = right-left;
                const bool curved=prev->outgoing || it->incoming;
                if (length>65 && (curved || prev->step>1 || prev->ease!=Ease::Linear)) {
                    QString name=curved ? "Bézier" : easeName(prev->ease);
                    if (curved && prev->ease!=Ease::Linear) name += " · "+easeName(prev->ease);
                    if (prev->step>1) name += QString(" · %1f").arg(prev->step);
                    if (p.fontMetrics().horizontalAdvance(name)+25 < length) {
                        const double center = (left+right)*.5;
                        p.setPen(QPen(base,5));
                        p.setBrush(base);
                        const QRectF box(center-p.fontMetrics().horizontalAdvance(name)*.5,mid-7,
                                         p.fontMetrics().horizontalAdvance(name),14);
                        p.drawRoundedRect(box,2,2);
                        p.setPen(muted);
                        p.drawText(box,Qt::AlignCenter,name);
                    }
                }
            }
            if (!group && !keys.isEmpty() && keys.last().loop && keys.lastKey()<=last)
                drawLoop(track,keys.lastKey(),x(extent-1)+w*.5);
        }
        for (auto it=diamonds.cbegin(); it!=diamonds.cend(); ++it) {
            const auto fill = *it ? (moving ? onSelection : accent) : color;
            diamond(p,x(it.key()),mid,*it ? 6 : group ? 5.5 : 4.5,fill,
                    *it ? onSelection : base);
            if (repeats.contains(it.key())) {
                p.setBrush(base);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(x(it.key()),mid),1.8,1.8);
            }
        }
        p.setOpacity(1);
    }
    if (keyPreview && !moving) {
        p.setPen(QPen(QColor(ui::danger),2));
        p.setBrush(ui::alpha(QColor(ui::danger),70));
        for (const auto &ref : selectedKeys) {
            if (ref.frame + keyDelta < first || ref.frame + keyDelta > last) continue;
            const auto index = lanes.indexOf({ref.row,ref.channel,ref.effect});
            const auto row = index<0 ? lanes.indexOf({ref.row,summary}) : index;
            if (row>=0) p.drawEllipse(QPointF(x(ref.frame+keyDelta),trackTop()+(row+.5)*laneHeight),7,7);
        }
    }
    if (drag.action==Action::KeyBox && (drag.cursor-drag.anchor).manhattanLength()>=4) {
        p.setPen(QPen(accent,1,Qt::DashLine));
        p.setBrush(ui::alpha(accent,45));
        p.drawRect(QRectF(drag.anchor,drag.cursor).normalized());
    }
}
} // namespace cel
