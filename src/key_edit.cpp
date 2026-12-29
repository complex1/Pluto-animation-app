#include "timeline.h"
#include "effect_fields.h"
#include "ui_theme.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QScrollBar>
#include <algorithm>
#include <utility>
#include <tuple>

namespace cel {
namespace {
constexpr int summary = -1;
const QColor &muted=ui::mutedRole.color;
const QColor &ink=ui::textRole.color;
const QColor &accent=ui::accentRole.color;
const QColor &grid=ui::lineRole.color;
const QColor &base=ui::bgRole.color;
const QColor &bar=ui::barRole.color;
const QColor &selectedFill=ui::selectedRole.color;
const QColor &onSelection=ui::onSelectedRole.color;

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

// Use the interval sampled by MotionPanel, including a looping playhead
// or the final key, which has only an incoming interval.
std::pair<int,int> outgoingSpan(const Track &track,int frame) {
    const auto &keys=track.keys;
    if (keys.size()<2) return {-1,-1};
    auto end=keys.upperBound(track.sampleFrame(frame));
    if (end!=keys.cbegin() && std::prev(end)->loop) --end;
    if (end==keys.cbegin()) ++end;
    if (end==keys.cend()) --end;
    return {std::prev(end).key(),end.key()};
}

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
            timed|=it->loop>0 || it->ease==Ease::Custom || it->curve.tuned();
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
                    out.curve.x1=1.-c.x2; out.curve.y1=1.-c.y2;
                    out.curve.x2=1.-c.x1; out.curve.y2=1.-c.y1;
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
            item.key.curve=value.curve;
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
            if (ref.isColor()) layer.effects[ref.effect].colorKeys.insert(ref.frame,{part.color,part.key.ease,part.key.curve});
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
    auto *paste = keyContext->addAction("Paste keys at playhead",this,[this]{pasteKeys(true);});
    auto *section=keyContext->addSection("Outgoing interval");
    auto *ease=keyContext->addMenu("Easing");
    for (int i=0;i<int(Ease::Custom);++i)
        ease->addAction(easeName(Ease(i)),this,[this,i]{
            if (editingEffects() || editingPuppet()) setEffectEase(Ease(i));
            else editSpan([this,i](Motion &m,int frame){m.tracks[property].keys[frame].ease=Ease(i);});
        });
    auto *step=keyContext->addMenu("Frame step");
    for (int count : {1,2,3,4,6,8,12})
        step->addAction(QString("%1f").arg(count),this,[this,count]{
            editSpan([this,count](Motion &m,int frame){m.tracks[property].keys[frame].step=count;});
        });
    auto *custom=keyContext->addAction("Custom easing…",this,[this]{if (editKeyCurve) editKeyCurve();});
    auto *path=keyContext->addAction("Curve",this,[this]{
        if (!motion || editingPuppet() || editingEffects() || timeFocus || property>PositionY) return;
        if (prepare) prepare();
        auto next=pinKeySource();
        auto &m=next.layers[currentRow].motion;
        const auto interval=m.pathAt(currentFrame);
        if (!interval.valid() || stackLocked(next.layers,currentRow) || !canEditFrame(currentRow,currentFrame) ||
            !canEditFrame(currentRow,interval.first) || !canEditFrame(currentRow,interval.last) ||
            (keyArtwork() && (!canKeyArt(interval.first) || !canKeyArt(interval.last)))) return;
        if (m.setPath(currentFrame,!interval.curved) && m.valid())
            applyKeys({std::move(next),selectedKeys,{}},currentRow,currentFrame);
    });
    auto *loop=keyContext->addAction("Loop selected keys…",this,[this]{
        if (auto span=loopSpan();span && editKeyLoop) editKeyLoop(span->last,span->previous,span->channels);
    });
    auto *deselect=keyContext->addAction("Deselect all keys",this,[this]{resetSelection(true);});
    deselect->setVisible(false);
    connect(keyContext,&QMenu::aboutToShow,this,[this,deselect]{
        deselect->setVisible(penSelecting && !selectedKeys.isEmpty());
    });
    keyContext->addSeparator();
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
            if (keyFiltersChanged) keyFiltersChanged(allLayers->isChecked(),keyedOnly->isChecked());
        });
    }
    connect(keyContext,&QMenu::aboutToShow,this,[=,this] {
        const bool pin=editingPuppet();
        const bool writable = pin ? canKeyPin(currentFrame) : !stackLocked(doc.layers,currentRow);
        const bool hasKeys = !selectedKeys.isEmpty();
        const bool fx=editingEffects();
        allLayers->setVisible(!pin);
        all->setText(pin ? "Key selected pin" : fx ? "Key selected effect" : "Key all properties");
        for (auto *a : {add,all}) a->setEnabled(motion && writable && (!fx || focusEffect>=0));
        copy->setEnabled(motion && hasKeys);
        paste->setEnabled(motion && writable && (pin ? !puppetClipboard.items.isEmpty() :
                          !keyClipboard.items.isEmpty() && (keyClipboard.items.first().effect>=0)==fx));
        const auto source=pinKeySource();
        const bool unlocked = std::none_of(selectedKeys.cbegin(), selectedKeys.cend(), [&](const KeyRef &k){
            return !exists(source,k) || stackLocked(doc.layers,k.row) || (pin && !canKeyPin(k.frame));
        });
        for (auto *a : {move, remove}) a->setEnabled(motion && hasKeys && unlocked);
        for (auto *a : {reverse, stretch}) a->setEnabled(motion && unlocked && Span(selectedKeys).length()>1);
        for (auto *a : {move,stretch}) a->setVisible(!fx && !pin);
        for (auto *a : {earlier,later}) {
            a->setVisible(fx || pin);
            a->setEnabled((fx || pin) && hasKeys && unlocked);
        }
        const auto &pose=source.layers.at(currentRow).motion;
        const auto &track=pose.tracks[property];
        const auto [first,last]=outgoingSpan(track,currentFrame);
        const bool interval=motion && !fx && !pin && !timeFocus && first>=0;
        const bool allowed=interval && !stackLocked(source.layers,currentRow) &&
            canEditFrame(currentRow,currentFrame,false) && canEditFrame(currentRow,first,false) &&
            canEditFrame(currentRow,last,false) && (!keyArtwork() || (canKeyArt(first) && canKeyArt(last)));
        section->setText(QString("%1  ·  F%2 → F%3").arg(channelName(property)).arg(first+1).arg(last+1));
        section->setVisible(interval);
        ease->menuAction()->setVisible(interval || fx || pin);
        ease->menuAction()->setEnabled(interval ? allowed : hasKeys && unlocked);
        step->menuAction()->setVisible(interval);
        step->menuAction()->setEnabled(allowed);
        custom->setVisible(interval && bool(editKeyCurve));
        custom->setEnabled(allowed);
        const auto segment=pose.pathAt(currentFrame);
        const bool spatial=motion && !fx && !pin && !timeFocus && property<=PositionY && segment.valid();
        path->setText(QString("%1  ·  X + Y   F%2 → F%3").arg(segment.curved?"Straight":"Curve")
            .arg(segment.first+1).arg(segment.last+1));
        path->setVisible(spatial);
        path->setEnabled(spatial && !stackLocked(source.layers,currentRow) && canEditFrame(currentRow,currentFrame,false) &&
            canEditFrame(currentRow,segment.first,false) && canEditFrame(currentRow,segment.last,false) &&
            (!keyArtwork() || (canKeyArt(segment.first) && canKeyArt(segment.last))));
        loop->setVisible(motion && !fx && !pin && bool(editKeyLoop));
        loop->setEnabled(unlocked && loopSpan().has_value());
    });
}

std::optional<Timeline::LoopSpan> Timeline::loopSpan() const {
    if (!motion || editingEffects() || editingPuppet() || selectedKeys.size()<2) return {};
    const auto source=pinKeySource();
    const Span span(selectedKeys);
    if (span.first>=span.last || stackLocked(source.layers,currentRow)) return {};
    LoopSpan result{span.last,0,{}};
    for (const auto &k:selectedKeys) {
        if (k.row!=currentRow || k.effect>=0 || !exists(source,k) ||
            !canEditFrame(k.row,k.frame,false) || (keyArtwork() && !canKeyArt(k.frame))) return {};
        if (!result.channels.contains(k.channel)) result.channels.append(k.channel);
    }
    std::sort(result.channels.begin(),result.channels.end());
    const int active=result.channels.indexOf(property);
    if (active>0) result.channels.move(active,0);
    for (const int c:result.channels) {
        const auto &keys=source.layers.at(currentRow).motion.tracks[c].keys;
        if (!keys.contains(span.first) || !keys.contains(span.last)) return {};
        int n=0;
        for (auto it=keys.lowerBound(span.first);it!=keys.cend() && it.key()<=span.last;++it) {
            if (!selectedKeys.contains({currentRow,c,it.key()})) return {};
            ++n;
        }
        if (c==result.channels.first()) result.previous=n-1;
    }
    return result;
}

void Timeline::editSpan(std::function<void(Motion &,int)> change) {
    if (!motion || editingEffects() || editingPuppet() || timeFocus) return;
    if (prepare) prepare();
    auto next=pinKeySource();
    auto &pose=next.layers[currentRow].motion;
    const auto [first,last]=outgoingSpan(pose.tracks[property],currentFrame);
    auto allowed=[&](int f){return canEditFrame(currentRow,f) && (!keyArtwork() || canKeyArt(f));};
    if (first<0 || stackLocked(next.layers,currentRow) || !allowed(first) || !allowed(last) ||
        !allowed(currentFrame)) return;
    const auto original=pose;
    const auto path=pose.pathAt(first);
    change(pose,first);
    if (property<=PositionY && path.first==first && path.curved && pose.pathAt(first).curved) {
        const auto &key=pose.tracks[property].keys.value(first);
        auto &paired=pose.tracks[property==PositionX?PositionY:PositionX].keys[first];
        paired.step=key.step;
        paired.ease=key.ease;
    }
    if (pose!=original && pose.valid())
        applyKeys({std::move(next),selectedKeys,{}},currentRow,currentFrame);
}

void Timeline::setKeyFilters(bool all,bool keyed,bool alwaysSummary,bool focusEffectOnly) {
    if (all==allLayers->isChecked() && keyed==keyedOnly->isChecked() &&
        summaryAlways==alwaysSummary && selectedEffectOnly==focusEffectOnly) return;
    const QSignalBlocker blockAll(allLayers),blockKeyed(keyedOnly);
    allLayers->setChecked(all);
    keyedOnly->setChecked(keyed);
    summaryAlways=alwaysSummary;
    selectedEffectOnly=focusEffectOnly;
    if (!motion) return;
    resetSelection();
    updateSize();
    revealProperty();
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
        puppetDrawing=puppetArt=puppetPin=-1;
        lanePin.reset();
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
    if (editingEffects() || editingPuppet()) return;
    timeFocus = false;
    if (motion && !routingKeys) {
        selectedKeys.clear();
        notifyPenSelect();
        revealProperty();
    }
    update();
}

void Timeline::setPuppetFocus(int drawingId,int art,int pin,int channel) {
    if (drawingId<0) {drawingId=art=pin=-1;channel=PositionX;}
    if (channel<PositionX || channel>Rotation) channel=PositionX;
    const bool switched=drawingId!=puppetDrawing || art!=puppetArt || pin!=puppetPin;
    if (!switched && channel==puppetChannel) return;
    if (switched || !routingKeys) {
        if (drag.action==Action::KeyMove || drag.action==Action::KeyBox) cancelDrag();
        selectedKeys.clear();
        notifyPenSelect();
    }
    puppetDrawing=drawingId;
    puppetArt=art;
    puppetPin=pin;
    puppetChannel=channel;
    if (switched) lanePin.reset();
    timeFocus=false;
    if (editingPuppet()) {
        focusEffect=-1;
        effectDraft.reset();
        if (currentRow>=0 && currentRow<doc.layers.size() && switched)
            folded.remove(doc.layers.at(currentRow).id);
    }
    if (motion) {
        updateSize();
        revealProperty();
    }
    update();
}

const Drawing *Timeline::pinDrawing() const {
    if (!editingPuppet() || currentRow<0 || currentRow>=doc.layers.size()) return nullptr;
    const auto *d=doc.layers.at(currentRow).at(currentFrame);
    if (!d || d->id!=puppetDrawing || puppetArt<0 || puppetArt>=d->artwork.size()) return nullptr;
    return d;
}

const PuppetPinTrack *Timeline::focusedPin() const {
    auto *d=pinDrawing();
    if (!d || puppetPin<0) return nullptr;
    const auto &rig=d->artwork[puppetArt].puppet;
    return rig && puppetPin<rig->pins.size() ? &rig->pins[puppetPin] : nullptr;
}

bool Timeline::canKeyPin(int frame) const {
    const auto *d=pinDrawing();
    return d && focusedPin() && frame>=d->begin && frame<d->end &&
           layerFrame(doc,currentRow,frame)==frame &&
           !stackLocked(doc.layers,currentRow) && stackVisible(doc.layers,currentRow) &&
           !stackLocked(d->artwork,puppetArt) && stackVisible(d->artwork,puppetArt);
}

// Reuse the existing timeline's batch operations on the pin's three tracks.
// This copy is private to the key editor. applyKeys writes back only the pin.
void Timeline::setArtworkFocus(int art) {
    if (focusedArt==art) return;
    focusedArt=art;
    cancelDrag();
    selectedKeys.clear();
    notifyPenSelect();
    effectDraft.reset();
}
const Artwork *Timeline::keyArtwork() const {
    if (!motion || editingPuppet() || focusedArt<0 || currentRow<0 || currentRow>=doc.layers.size()) return nullptr;
    const auto *d=doc.layers.at(currentRow).at(currentFrame);
    if (!d || focusedArt>=d->artwork.size()) return nullptr;
    return &d->artwork.at(focusedArt);
}
bool Timeline::canKeyArt(int frame) const {
    const auto *d=doc.layers.at(currentRow).at(currentFrame);
    return d && frame>=d->begin && frame<d->end && layerFrame(doc,currentRow,frame)==frame &&
        !stackLocked(doc.layers,currentRow) && !stackLocked(d->artwork,focusedArt);
}

Document Timeline::pinKeySource() const {
    auto result=doc;
    if (const auto *art=keyArtwork()) {
        auto &row=result.layers[currentRow];
        row.motion=art->motion;
        row.effects=art->effects;
        row.name="Artwork · "+art->name;
        row.locked|=!canKeyArt(currentFrame);
    } else if (auto *pin=focusedPin()) result.layers[currentRow].motion=pin->motion();
    return result;
}

KeyResult Timeline::editTimelineKeys(KeyEdit edit) const {
    if (!editingPuppet()) return editKeys(pinKeySource(),selectedKeys,edit,keyClipboard);
    auto reject=[] {return KeyResult{{},{},"Keep puppet keys inside the unlocked drawing's hold."};};
    if (!canKeyPin(currentFrame)) return reject();
    const auto allowed=[this](const KeyRef &key){
        return key.row==currentRow && key.effect==-1 && key.channel>=PositionX &&
               key.channel<=Rotation && canKeyPin(key.frame);
    };
    if (!std::all_of(selectedKeys.cbegin(),selectedKeys.cend(),allowed)) return reject();
    auto result=editKeys(pinKeySource(),selectedKeys,edit,puppetClipboard);
    if (result.next && !std::all_of(result.selected.cbegin(),result.selected.cend(),allowed)) return reject();
    return result;
}

void Timeline::setEffectFocus(int effectIndex,int paramIndex) {
    if (effectIndex!=-1 && editingPuppet()) setPuppetFocus(-1,-1,-1,0);
    if (effectIndex<0) {
        effectIndex=effectIndex==-2 ? -2 : -1;
        paramIndex=0;
    }
    if (effectIndex==focusEffect && paramIndex==focusParam) return;
    if (!routingKeys) {
        if (drag.action==Action::KeyMove || drag.action==Action::KeyBox) cancelDrag();
        selectedKeys.clear();
        notifyPenSelect();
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
    if (&scene==&doc && row==currentRow && keyArtwork()) return keyArtwork()->effects;
    return scene.layers[row].effects;
}

void Timeline::setEffectPreview(const Document *draft) {
    if (!editingEffects() || !motion) return;
    if (draft && currentRow>=0 && currentRow<draft->layers.size() &&
        currentRow<doc.layers.size() && doc.layers.at(currentRow).id==draft->layers[currentRow].id) {
        const auto &layer=draft->layers[currentRow];
        effectDraft=keyArtwork()?layer.at(currentFrame)->artwork.at(focusedArt).effects:layer.effects;
    } else {
        if (!effectDraft) return;
        effectDraft.reset();
    }
    updateSize();
    update();
}

void Timeline::buildLanes() {
    lanes.clear();
    if (editingPuppet()) {
        const auto *pin=focusedPin();
        if (!pin || (!routingKeys && (!lanePin || *pin!=*lanePin))) {
            if (drag.action==Action::KeyMove || drag.action==Action::KeyBox) cancelDrag();
            selectedKeys.clear();
        }
        lanePin.reset();
        if (!viewRows.contains(currentRow)) return;
        lanes.append({currentRow,summary});
        if (!pin) return;
        lanePin=*pin;
        if (!folded.contains(doc.layers.at(currentRow).id)) {
            const auto pose=pin->motion();
            for (int c=PositionX;c<=Rotation;++c)
                if (!keyedOnly->isChecked() || !pose.tracks[c].keys.isEmpty())
                    lanes.append({currentRow,c});
        }
        return;
    }
    const auto scoped=pinKeySource();
    QHash<int,Effects> stacks;
    for (int row : std::as_const(viewRows)) {
        if (keyArtwork() && row!=currentRow) continue;
        const bool collapsed=!allLayers->isChecked() && row!=currentRow;
        if (!editingEffects() && collapsed) continue;
        const auto &layer = scoped.layers[row];
        // Auto hides only redundant headings. Keep a target for pasting into
        // empty filtered rows, and keep folded layers possible to reopen.
        if (summaryAlways || editingEffects() || allLayers->isChecked() || keyedOnly->isChecked() ||
            folded.contains(layer.id) || layer.motion.keyed() || !layer.effects.isEmpty() ||
            !layer.instance.time.isEmpty()) lanes.append({row,summary});
        if (editingEffects()) stacks.insert(row,layer.effects);
        if (collapsed || folded.contains(layer.id)) continue;
        if (editingEffects()) {
            const int local=std::max(0,layerFrame(doc,row,currentFrame));
            int header=-1;
            const auto &effects=displayEffects(doc,row);
            eachEffectProperty(effects,-1,summary,[&](int e,int c,const auto &keys){
                if (!visibleEffect(row,e)) return;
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
        cancelDrag();
        selectedKeys.clear();
    }
    laneStacks=std::move(stacks);
    selectedKeys.removeIf([this,&scoped](KeyRef k) {
        return (k.effect>=0)!=editingEffects() || !exists(scoped,k) ||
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
    if (editingPuppet()) {
        const auto *pin=focusedPin();
        const auto *d=pinDrawing();
        if (!pin || lane.row!=currentRow || frame<d->begin || frame>=d->end) return {};
        const auto pose=pin->motion();
        for (int c=PositionX;c<=Rotation;++c)
            if ((lane.channel==summary || lane.channel==c) && pose.tracks[c].keys.contains(frame))
                keys.insert({lane.row,c,frame});
        return keys;
    }
    if (editingEffects()) {
        if (lane.effect==-2 || layerFrame(doc,lane.row,frame)!=frame) return {};
        eachEffectProperty(displayEffects(doc,lane.row),lane.effect,lane.channel,[&](int e,int c,const auto &track){
            if (visibleEffect(lane.row,e) && track.contains(frame)) keys.insert({lane.row,c,frame,e});
        });
        return keys;
    }
    const auto &tracks = (keyArtwork()?keyArtwork()->motion:std::as_const(doc.layers)[lane.row].motion).tracks;
    for (int c=0; c<ChannelCount; ++c)
        if ((lane.channel == summary || lane.channel == c) && tracks[c].keys.contains(frame))
            keys.insert({lane.row,c,frame});
    return linked(pinKeySource(),keys);
}

void Timeline::chooseLane(Lane lane, int frame) {
    const QScopedValueRollback guard(routingKeys,true);
    const bool puppet=editingPuppet();
    if (select) select(lane.row,frame);
    if (puppet) {
        if (!editingPuppet()) return;
        setFocus(Qt::MouseFocusReason);
        if (lane.channel>=PositionX && lane.channel<=Rotation && focusedPin()) {
            puppetChannel=lane.channel;
            if (puppetPropertySelected) puppetPropertySelected(puppetPin,puppetChannel);
        }
    } else if (editingEffects()) {
        if (lane.effect>=0 && lane.effect<displayEffects(doc,lane.row).size()) {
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
    if (keyArtwork() && (lane.row!=currentRow || !canKeyArt(frame))) {
        if (notice) notice("Choose a frame within this artwork hold and unlock the artwork.");
        return;
    }
    if (editingPuppet() && (!canKeyPin(frame) || lane.row!=currentRow)) {
        if (notice) notice("Select a pin within its unlocked drawing.");
        return;
    }
    auto next=pinKeySource();
    if (editingEffects()) {
        const int index=lane.effect==-1 ? focusEffect : lane.effect;
        if (index<0 || index>=displayEffects(doc,lane.row).size()) return;
        const int param=lane.effect==-1 ? effectHeading : lane.channel;
        auto &fx=next.layers[lane.row].effects[index];
        int first=effectAnchorFirst ? (keyArtwork()?doc.layers.at(currentRow).at(currentFrame)->begin:0) : frame;
        while (first<frame && layerFrame(doc,lane.row,first)<0) ++first;
        KeySet keys;
        eachEffectProperty(displayEffects(doc,lane.row),index,param,[&](int e,int c,const auto &track){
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
        if (fx!=displayEffects(doc,lane.row)[index])
            applyKeys({std::move(next),std::move(keys),{}},lane.row,frame);
        else {
            selectedKeys=std::move(keys);
            chooseLane(lane,frame);
        }
        return;
    }
    auto &target = next.layers[lane.row].motion;
    const auto &layer=next.layers.at(lane.row);
    const int limit = editingPuppet() ? Rotation+1 : layer.camera || layer.transformOnly ? Opacity : ChannelCount;
    int anchor=frame;
    if (editingPuppet() && effectAnchorFirst) anchor=pinDrawing()->begin;
    else if (!editingPuppet() && manualFirst) {
        anchor=keyArtwork() ? doc.layers.at(currentRow).at(currentFrame)->begin : 0;
        while (anchor<frame && layerFrame(doc,lane.row,anchor)<0) ++anchor;
    }
    KeySet keys;
    for (int c=0; c<limit; ++c) {
        if (lane.channel != summary && lane.channel != c) continue;
        if (anchor<frame && target.tracks[c].keys.isEmpty()) target.setKey(c,anchor);
        target.setKey(c,frame);
        keys.insert({lane.row,c,frame});
    }
    keys=linked(next,keys);
    if (target != (editingPuppet()?focusedPin()->motion():keyArtwork()?keyArtwork()->motion:doc.layers.at(lane.row).motion))
        applyKeys({std::move(next),std::move(keys),{}},lane.row,frame);
    else {
        selectedKeys = std::move(keys);
        chooseLane(lane,frame);
    }
}

void Timeline::applyKeys(KeyResult result, int row, int frame) {
    if (result.next && commit) {
        if (editingPuppet()) {
            if (row!=currentRow || !canKeyPin(currentFrame)) return;
            const auto pose=result.next->layers.at(row).motion;
            *result.next=doc;
            auto &layer=result.next->layers[row];
            auto &pin=layer.drawings[layer.indexAt(currentFrame)].artwork[puppetArt].puppet->pins[puppetPin];
            pin.x=pose.tracks[PositionX];
            pin.y=pose.tracks[PositionY];
            pin.rotation=pose.tracks[Rotation];
            const auto *d=pinDrawing();
            frame=std::clamp(frame,d->begin,d->end-1);
        }
        if (keyArtwork()) {
            if (row!=currentRow || !canKeyArt(currentFrame) ||
                std::any_of(result.selected.cbegin(),result.selected.cend(),[this](const KeyRef &k){
                    return k.row!=currentRow || !canKeyArt(k.frame);
                })) {
                if (notice) notice("Keep keys inside the unlocked artwork hold.");
                return;
            }
            const auto pose=result.next->layers.at(row).motion;
            const auto effects=result.next->layers.at(row).effects;
            *result.next=doc;
            auto &layer=result.next->layers[row];
            auto &drawing=layer.drawings[layer.indexAt(currentFrame)];
            auto &art=drawing.artwork[focusedArt];
            art.motion=pose;
            art.effects=effects;
            frame=std::clamp(frame,drawing.begin,drawing.end-1);
        }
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
    auto result = editTimelineKeys(edit);
    int frame = currentFrame;
    if (edit.kind == KeyEdit::Move) frame = std::clamp(frame+edit.frames,0,extent-1);
    if (edit.kind == KeyEdit::Reverse || edit.kind == KeyEdit::Stretch) frame = Span(selectedKeys).first;
    applyKeys(std::move(result),currentRow,frame);
}

void Timeline::setEffectEase(Ease ease) {
    if (!motion || (!editingEffects() && !editingPuppet()) || selectedKeys.isEmpty()) return;
    if (prepare) prepare();
    auto next=pinKeySource();
    bool changed=false;
    for (const auto &k:std::as_const(selectedKeys)) {
        if (editingPuppet()) {
            if (!canKeyPin(k.frame) || !exists(next,k) || k.row!=currentRow || k.channel>Rotation) return;
            auto &current=next.layers[k.row].motion.tracks[k.channel].keys[k.frame].ease;
            changed|=current!=ease;
            current=ease;
            continue;
        }
        if (k.effect<0 || !exists(next,k) || !canEditFrame(k.row,k.frame)) return;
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
    if (editingPuppet() && !focusedPin()) return;
    const auto clip = KeyClip::capture(pinKeySource(),selectedKeys);
    if (clip.items.isEmpty()) {
        if (notice) notice("Select the diamonds to copy.");
        return;
    }
    (editingPuppet()?puppetClipboard:keyClipboard) = clip;
    if (notice) notice(QString("%1 keys copied   ·   Paste to preview their timing").arg(clip.items.size()));
}

void Timeline::pasteKeys(bool preview) {
    if (!motion) return;
    if (prepare) prepare();
    cancelDrag();
    if (editingPuppet()) {
        previewKeyPaste(puppetClipboard,preview);
        return;
    }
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
            auto clip=keyClipboard;
            for (auto &item:clip.items) item.effect=focusEffect;
            previewKeyPaste(clip,preview);
            return;
        }
    }
    previewKeyPaste(keyClipboard,preview);
}

void Timeline::previewKeyPaste(const KeyClip &clip,bool preview) {
    const auto source=pinKeySource();
    const auto rows=visibleRows(source);
    const int top=rows.indexOf(currentRow);
    if (clip.items.isEmpty() || top<0) {
        if (notice) notice("Copy keyframes first.");
        return;
    }
    KeySet targets,conflicts;
    int latest=extent-1;
    for (const auto &item:clip.items) {
        const int r=top+item.rowOffset;
        if (r<0 || r>=rows.size()) {
            if (notice) notice("Choose enough visible layers for this paste.");
            return;
        }
        const KeyRef key{rows.at(r),item.channel,currentFrame+item.frameOffset,item.effect};
        if ((keyArtwork() && (key.row!=currentRow || !canKeyArt(key.frame))) ||
            (editingPuppet() && !canKeyPin(key.frame))) {
            if (notice) notice("Keep keys within the unlocked artwork hold.");
            return;
        }
        latest=std::min(latest,extent-1-item.frameOffset);
        targets.insert(key);
        if (exists(source,key)) conflicts.insert(key);
    }
    auto result=editKeys(source,{},{KeyEdit::Paste,currentFrame,currentRow},clip);
    if ((!result.next && (conflicts.isEmpty() || result.error!="The keys already match.")) ||
        (!preview && conflicts.isEmpty())) {
        applyKeys(std::move(result),currentRow,currentFrame);
        return;
    }
    int empty=-1;
    if (!conflicts.isEmpty()) {
        // Shift the entire block, preserving all spacing and lane offsets.
        for (int frame=currentFrame+1;frame<=latest;++frame) {
            bool free=true;
            for (auto k:std::as_const(targets)) {
                k.frame+=frame-currentFrame;
                if (exists(source,k) || (keyArtwork() && !canKeyArt(k.frame)) ||
                    (editingPuppet() && !canKeyPin(k.frame)) || !canEditFrame(k.row,k.frame,false)) {
                    free=false;
                    break;
                }
            }
            if (free) {empty=frame;break;}
        }
    }
    pasteGhosts=targets;
    pasteConflicts=conflicts;
    update();
    auto *menu=new QMenu(this);
    menu->setObjectName("keyPastePreview");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto snapshot=[this]{
        return std::tuple{audioRevision,doc.activeScene,currentFrame,currentRow,focusedArt,focusEffect,
                          puppetDrawing,puppetArt,puppetPin,motion};
    };
    auto add=[&](QString label,int frame) {
        auto *action=menu->addAction(label);
        connect(action,&QAction::hovered,this,[this,targets,frame,from=currentFrame]{
            if (frame<0) return;
            pasteGhosts.clear();
            for (auto key:targets) {
                key.frame+=frame-from;
                pasteGhosts.insert(key);
            }
            update();
        });
        connect(action,&QAction::triggered,this,[this,clip,frame,snapshot,initial=snapshot()] {
            if (snapshot()!=initial || frame<0) return;
            auto result=editKeys(pinKeySource(),{},{KeyEdit::Paste,frame,currentRow},clip);
            if (editingPuppet() && !canKeyPin(frame)) return;
            applyKeys(std::move(result),currentRow,frame);
        });
        return action;
    };
    const Span span(targets);
    menu->addSection(QString("F%1–%2   ·   %3 keys   ·   %4 occupied")
        .arg(span.first+1).arg(span.last+1).arg(targets.size()).arg(conflicts.size()));
    add(conflicts.isEmpty()?"Paste":QString("Replace %1").arg(conflicts.size()),currentFrame)
        ->setEnabled(result.next.has_value());
    if (!conflicts.isEmpty())
        add(empty>=0 ? QString("Move to empty  ·  F%1").arg(empty+1) : "No empty span ahead",empty)->setEnabled(empty>=0);
    menu->addAction("Cancel",menu,&QMenu::close);
    connect(menu,&QMenu::aboutToHide,this,[this]{pasteGhosts.clear();pasteConflicts.clear();update();});
    const int row=std::max(0,int(lanes.indexOf(focusedLane())));
    const auto view=viewportRect();
    const auto point=QPoint(qRound(labelWidth+(currentFrame+.5)*unit()),
                            trackTop()+(row+1)*laneHeight+3);
    menu->popup(mapToGlobal(QPoint{std::clamp(point.x(),view.left(),view.right()),
                             std::clamp(point.y(),view.top(),view.bottom())}));
}

void Timeline::deleteSelectedKeys() {
    if (!motion) return;
    if (penSelecting && selectedKeys.isEmpty()) return;
    if (timeFocus) return deleteTime();
    if (selectedKeys.isEmpty()) selectedKeys = keysAt(focusedLane(),currentFrame);
    runKeys({KeyEdit::Delete,currentFrame});
}

QRectF Timeline::spanButton(int first,int last,int y) const {
    if (first<0 || last<=first) return {};
    const auto view=viewportRect();
    const double left=std::max(labelWidth+(first+.5)*unit(),double(view.left()+labelWidth));
    const double right=std::min(labelWidth+(last+.5)*unit(),double(view.right()));
    if (right-left<54) return {};
    return {right-36.,y+2.,26.,laneHeight-4.};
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
    if (!penSelecting && !editingEffects() && !editingPuppet() && !timeFocus && lane==focusedLane() && !mods) {
        const auto pose=pinKeySource().layers.at(currentRow).motion;
        const auto [first,last]=outgoingSpan(pose.tracks[property],currentFrame);
        const auto box=spanButton(first,last,trackTop()+laneHeight*index);
        if (box.contains(pos)) {
            keyContext->popup(mapToGlobal(box.bottomLeft().toPoint()));
            return;
        }
    }
    const int frame = frameAt(pos.x());
    const auto hit = keysAt(lane,frame);
    const bool toggle = mods.testFlag(Qt::ControlModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool contains = !hit.isEmpty() && selectedKeys.contains(hit);
    if (penSelecting) {
        drag.anchor=drag.cursor=pos;
        drag.row=index;
        drag.frame=frame;
        drag.action=Action::KeyBox;
        drag.penSweep=true;
        originalKeys=selectedKeys;
        if (contains) selectedKeys.subtract(hit);
        else selectedKeys.unite(hit);
        notifyPenSelect();
    } else if (toggle && !hit.isEmpty() && !shift) {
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
    // Rapid taps must only toggle the touched items, never add a key or open an editor.
    if (penSelecting && local.y()>=ruler) return mousePressEvent(event);
    // Qt delivers the second press as a double-click. Alt-clicking twice
    // must toggle the same pin twice, without resetting the playback loop.
    if (onionPress(pos,event->modifiers())) return;
    if (onDivider(local)) {cancelDrag();setTrackLabelWidth(156);return;}
    if (onSpacing(local.y())) return activateSpacing(pos);
    if (const int i=soundAt(local.y());i>=0) {
        cancelDrag();
        if (local.x()>=labelWidth || local.x()<labelWidth-58) soundEdit(i);
        return;
    }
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
    int row = timeRowAt(pos);
    // In exposure view a video uses clip gestures. Double-click still
    // opens the same linked symbol controls as other placements.
    if (!motion && local.y()>=trackTop() && local.x()>=labelWidth && pos.x()<width()-margin) {
        const auto track=rowAt(pos.y());
        if (track>=0 && !doc.layers.at(track).instance.source.isEmpty()) row=track;
    }
    const double y = local.y();
    if (row>=0 || (y>=markerTop() && y<trackTop())) {
        resetSelection();
        const int frame = pos.x()<origin().x()+labelWidth ? currentFrame : frameAt(pos.x());
        if (select) select(row>=0 ? row : currentRow,frame);
        timeFocus = row>=0;
        if (row>=0 && !canEditFrame(row,frame)) return;
        if (row<0 && showMarkers) showMarkers();
        else if (showPoses) showPoses();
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
    if (editingPuppet() && !canKeyPin(frame)) return;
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
        if (delta) keyPreview = editTimelineKeys({KeyEdit::Move,delta});
        setCursor(keyPreview && !keyPreview->next ? Qt::ForbiddenCursor : Qt::ClosedHandCursor);
        update();
    } else if (drag.action == Action::KeyBox) {
        if (lanes.isEmpty() || (pos-drag.anchor).manhattanLength()<4) return;
        const int last = std::clamp(qFloor((pos.y()-trackTop())/laneHeight),0,int(lanes.size()-1));
        selectedKeys = originalKeys;
        const int frame = frameAt(pos.x());
        const auto source=pinKeySource();
        if (drag.penSweep && drag.row==last && drag.frame==frame) {
            const auto hit=keysAt(lanes.at(last),frame);
            if (originalKeys.contains(hit)) selectedKeys.subtract(hit);
            else selectedKeys.unite(hit);
            notifyPenSelect();
            update();
            return;
        }
        for (int i=std::min(last,drag.row); i<=std::max(last,drag.row) && i<lanes.size(); ++i) {
            const auto [row,lane,effect]=lanes[i];
            if (editingEffects()) {
                eachEffectProperty(source.layers.at(row).effects,effect,lane,[&](int e,int c,const auto &keys){
                    if (!visibleEffect(row,e)) return;
                    for (auto it=keys.lowerBound(std::min(frame,drag.frame));
                         it!=keys.cend() && it.key()<=std::max(frame,drag.frame); ++it)
                        if (layerFrame(doc,row,it.key())==it.key()) selectedKeys.insert({row,c,it.key(),e});
                });
                continue;
            }
            const auto &tracks=source.layers[row].motion.tracks;
            for (int c=0; c<ChannelCount; ++c) {
                if (lane!=summary && lane!=c) continue;
                const auto &keys=tracks[c].keys;
                for (auto it=keys.lowerBound(std::min(frame,drag.frame));
                     it!=keys.cend() && it.key()<=std::max(frame,drag.frame); ++it)
                    if (!editingPuppet() || canKeyPin(it.key())) selectedKeys.insert({row,c,it.key()});
            }
        }
        selectedKeys = linked(source,selectedKeys);
        notifyPenSelect();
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
    drag.penSweep=false;
    cancelDrag();
    if (drop) {
        const auto targetPin=std::tuple{puppetDrawing,puppetArt,puppetPin};
        if (prepare) prepare();
        if (targetPin!=std::tuple{puppetDrawing,puppetArt,puppetPin}) return;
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
        if (!visibleEffect(lane.row,e) || keys.isEmpty()) return;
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
    const auto scoped=pinKeySource();
    const auto &rows = scoped.layers;
    const auto *pin=focusedPin();
    const auto pinMotion=pin ? pin->motion() : Motion{};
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
            const auto text=editingPuppet() ? (pin ? QString("Pin %1  ·  ").arg(puppetPin+1)+
                                                        pinDrawing()->artwork.at(puppetArt).name :
                                                        QString("Select a pin")) :
                            layer.transformOnly ? "✥  "+layer.name : layer.name;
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
            const bool focused = active && c==activeChannel() && !timeFocus;
            if (focused) p.fillRect(0,y,labelWidth,laneHeight,selectedFill);
            p.setPen(focused ? ink : muted);
            p.drawText(26,y+16,channelName(c));
            const auto tone=focused ? onSelection : ink;
            p.setPen(tone);
            const auto &pose=editingPuppet() ? pinMotion : layer.motion;
            const double v=pose.value(c,currentFrame);
            const auto text=QString::number(v,'f',std::abs(v)<100 && v!=qRound(v) ? 1 : 0)
                            + (c==Rotation ? "°" : c==ScaleX || c==ScaleY || c==Opacity ? "%" : "");
            p.drawText(QRect(labelWidth-67,y,60,laneHeight),Qt::AlignRight|Qt::AlignVCenter,text);
            const bool keyed = pose.tracks[c].keys.contains(currentFrame);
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
    if (editingPuppet()) {
        p.setPen(ink);
        p.drawText(QRect(5,top+4,labelWidth/2-6,20),Qt::AlignCenter,"Puppet");
    } else filter(0,allLayers->isChecked() ? "All layers" : editingEffects() ? "Expand all" : "Selected",allLayers->isChecked());
    filter(labelWidth/2,keyedOnly->isChecked() ? "Keyed only" : "All props",keyedOnly->isChecked());
}

void Timeline::paintKeys(QPainter &p) const {
    const bool moving = keyPreview && keyPreview->next;
    const auto scoped=pinKeySource();
    const auto &rows = moving ? keyPreview->next->layers : scoped.layers;
    const auto &marked = moving ? keyPreview->selected : selectedKeys;
    const double w = unit();
    const int top = origin().y();
    const auto view = viewportRect();
    const auto *drawing=pinDrawing();
    const auto *pin=focusedPin();
    const auto pinMotion=pin ? pin->motion() : Motion{};
    const int first = std::max(firstVisible(),drawing?drawing->begin:0);
    const int last = std::min(lastVisible(),drawing?drawing->end-1:extent-1);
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
        const bool focused=r==currentRow && c==activeChannel() && !timeFocus;
        if (group || focused)
            p.fillRect(view.left()+labelWidth,y,view.width()-labelWidth,laneHeight-1,
                       laneShade(group,r==currentRow,focused));
        p.setPen(grid);
        p.drawLine(view.left()+labelWidth,y+laneHeight-1,view.right(),y+laneHeight-1);
        if (editingPuppet()) {
            if (!pin || last<first) continue;
            p.save();
            p.setClipRect(QRectF(x(drawing->begin)-w*.5,y,(drawing->end-drawing->begin)*w,laneHeight),Qt::IntersectClip);
            p.fillRect(QRectF(x(first)-w*.5,y,(last-first+1)*w,laneHeight-1),ui::alpha(accent,14));
        }
        p.setOpacity(stackLocked(rows,r) ? .5 : stackVisible(rows,r) ? 1 : .7);
        const auto color = group ? ink : focused ? onSelection : muted;
        const auto active=focused && !editingPuppet() && !moving ?
            outgoingSpan(layer.motion.tracks[c],currentFrame) : std::pair{-1,-1};
        if (active.first>=0) {
            const double left=std::max(x(active.first),double(view.left()+labelWidth));
            const double right=std::min(x(active.second),double(view.right()));
            if (right>left) p.fillRect(QRectF(left,y+2,right-left,laneHeight-4),ui::alpha(accent,62));
        }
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
            const auto &track=(editingPuppet() && !moving ? pinMotion : layer.motion).tracks[channel];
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
                const auto shortcut=prev.key()==active.first ? spanButton(prev.key(),f,y) : QRectF();
                const auto length = right-left-(shortcut.isEmpty()?0.:32.);
                const bool curved=prev->outgoing || it->incoming;
                if (length>65 && (curved || prev->step>1 || prev->ease!=Ease::Linear)) {
                    QString name=curved ? "Bézier" : easeName(prev->ease);
                    if (curved && prev->ease!=Ease::Linear) name += " · "+easeName(prev->ease);
                    if (prev->step>1) name += QString(" · %1f").arg(prev->step);
                    if (p.fontMetrics().horizontalAdvance(name)+25 < length) {
                        const double center = left+length*.5;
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
        const auto button=spanButton(active.first,active.second,y);
        if (!button.isEmpty()) {
            p.setBrush(base);
            p.setPen(QPen(accent,1));
            p.drawRoundedRect(button,5,5);
            p.setPen(accent);
            p.drawText(button,Qt::AlignCenter,"•••");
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
        if (editingPuppet()) p.restore();
    }
    for (const auto &k:pasteGhosts) {
        if (k.frame<first || k.frame>last) continue;
        int i=lanes.indexOf({k.row,k.channel,k.effect});
        if (i<0) i=lanes.indexOf({k.row,summary});
        if (i<0) continue;
        const bool conflict=pasteConflicts.contains(k);
        const QColor tone=conflict ? QColor(ui::danger) : accent;
        const QPointF center(x(k.frame),trackTop()+(i+.5)*laneHeight);
        diamond(p,center.x(),center.y(),8,ui::alpha(tone,70),tone);
        if (conflict) {
            p.setPen(QPen(tone,2));
            p.drawLine(center-QPointF(4,4),center+QPointF(4,4));
            p.drawLine(center-QPointF(-4,4),center+QPointF(-4,4));
        }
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
