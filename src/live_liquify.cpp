#include "live_liquify.h"
#include "ui_theme.h"
#include "liquify_controls.h"
#include "rig.h"
#include <QPainter>
#include <QScopedValueRollback>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace cel {
struct LiveLiquify::Panel {
    LiveLiquify &ui;
    Session &s;
    LiquifyControls *controls;
    QTimer hold;
    std::optional<QPointF> hover;
    QPointF last;
    double pressure=1,force=1;
    bool painting=false,comparing=false,committing=false;
    int frame=-1;

    // A drawing, including all its held frames, has one source image.
    // Changing the active mask or alpha lock needs a fresh inverse field.
    struct Target {
        int scene,layer,drawing,art;
        qint64 mask;
        bool alpha;
        bool operator==(const Target &) const=default;
    };
    std::optional<Target> target;
    std::unique_ptr<LiquifyWarp> warp;
    Surface surface;
    // Project history owns the pixels. These small markers let Reconstruct
    // continue using the original source when the artist undoes a stroke.
    struct State {
        quint64 version;
        LiquifyFilter filter;
        bool fieldEdit;
    };
    QVector<State> states;
    int current=0;

    Panel(LiveLiquify &widget,Session &session):ui(widget),s(session),controls(new LiquifyControls(&widget)) {
        auto *layout=new QVBoxLayout(&ui);
        layout->setContentsMargins(0,0,0,0);
        layout->addWidget(controls);
        controls->closeRequested=[this]{if (ui.closeRequested) ui.closeRequested();};
        controls->changedSettings=[this]{redraw();};
        controls->compare=[this](bool on){compare(on);};
        controls->filterChanged=[this](LiquifyFilter f){sampleWith(f);};
        controls->resetRequested=[this]{reset();};
        controls->cancelRequested=[this]{cancel();};
        controls->splitRequested=[this]{
            if (painting || comparing || !ui.commit || !warning().isEmpty()) return;
            const auto previous=selected();
            const auto revision=s.version;
            const int at=s.target.frame;
            if (ui.prepare) ui.prepare();
            if (selected()!=previous || s.version!=revision || s.target.frame!=at || !warning().isEmpty()) return;
            auto next=s.project.doc;
            if (!next.layers[s.target.row].split(at,next.nextId)) return;
            ++next.nextId;
            if (ui.commit(std::move(next))) forget();
            sync();
        };
        hold.setInterval(60);
        QObject::connect(&hold,&QTimer::timeout,&ui,[this]{
            if (!painting || !hover) return;
            if (!validGesture()) {cancel();return;}
            if (QRectF({},surface.size).contains(last)) stamp(last);
        });
    }
    void redraw() const {if (ui.repaintCanvas) ui.repaintCanvas();}
    QImage mask() const {return ui.selectionMask ? ui.selectionMask() : QImage{};}
    std::optional<Target> selected() const {
        const auto *art=s.artwork();
        if (!art) return {};
        return Target{s.project.doc.activeScene,s.row().id,s.drawing()->id,s.target.art,
                      mask().cacheKey(),s.row().alphaLocked || art->alphaLocked};
    }
    bool here() const {
        return warp && target==selected() && states.at(current).version==s.version;
    }
    bool changed() const {return here() && warp->changed();}
    QString warning() const {
        if (s.row().special() || s.row().stack.group) return "Select a painted drawing in the timeline.";
        const auto reason=s.blocked();
        if (!reason.isEmpty()) return reason;
        if (!s.artwork() || (s.artwork()->pixels.tiles.isEmpty() && !changed()))
            return "Select a painted drawing.";
        if ((!ui.editingRest || !ui.editingRest()) && (s.row().mesh ||
            (s.row().binding.mode!=BindMode::Off && rigOwner(s.project.doc,s.target.row)>=0)))
            return "Choose Rig → Edit rest artwork to edit these pixels.";
        if (s.artwork()->opacity<=0) return "Increase artwork opacity to edit.";
        return {};
    }
    bool validGesture() const {
        return here() && frame==s.target.frame && warning().isEmpty();
    }
    QTransform matrix(const QTransform &view) const {
        if (ui.artworkTransform) return ui.artworkTransform();
        const auto &doc=s.project.doc;
        return worldTransform(doc,doc.size,s.target.row,s.target.frame)*view;
    }
    Document withPixels(const Surface &pixels) const {
        auto d=s.project.doc;
        auto &l=d.layers[s.target.row];
        l.drawings[l.indexAt(s.target.frame)].artwork[s.target.art].pixels=pixels;
        return d;
    }
    void preview(const Surface *value) {
        if (!ui.preview) return;
        if (!value) {ui.preview(nullptr);return;}
        const auto d=withPixels(*value);
        ui.preview(&d);
    }
    void forget() {
        warp.reset();
        surface={};
        target.reset();
        states.clear();
        current=0;
    }
    void alignHistory() {
        if (!warp || states.at(current).version==s.version) return;
        const bool back=current>0 && states.at(current-1).version==s.version;
        const bool forward=current+1<states.size() && states.at(current+1).version==s.version;
        // A different edit (or the field's bounded undo cache running out)
        // starts a new source. Never overwrite pixels restored by the project.
        if ((!back && !forward) || target!=selected()) {forget();return;}
        if (states.at(back?current:current+1).fieldEdit && !(back?warp->undo():warp->redo())) {
            forget();return;
        }
        current+=back?-1:1;
        const auto f=states.at(current).filter;
        warp->setFilter(f);
        warp->updateSurface(surface);
        if (surface.tiles!=s.artwork()->pixels.tiles) {forget();return;}
        controls->setFilter(f);
    }
    void sync() {
        if (committing) return;
        if ((painting || comparing) && !validGesture()) cancel();
        alignHistory();
        if (here() && controls->filter()!=warp->filter()) controls->setFilter(warp->filter());
        const auto *drawing=s.drawing();
        QString label=s.row().name,range;
        if (drawing) {
            if (s.artwork()->name!=label) label+="  ·  "+s.artwork()->name;
            range=drawing->end==drawing->begin+1 ? QString("Frame %1").arg(drawing->end)
                : QString("Frames %1–%2").arg(drawing->begin+1).arg(drawing->end);
            if (!mask().isNull()) range+="  ·  Selection";
            if (s.row().alphaLocked || s.artwork()->alphaLocked) range+="  ·  Alpha lock";
        }
        const auto reason=warning();
        controls->setSplitFrame(reason.isEmpty() && drawing && s.target.frame>drawing->begin &&
                                !painting && !comparing ? s.target.frame : -1);
        controls->sync(label,range,reason,reason.isEmpty(),changed(),painting);
    }
    bool cancel() {
        if (!painting && !comparing) return false;
        hold.stop();
        if (painting) {
            warp->cancelStroke();
            warp->updateSurface(surface);
        }
        painting=comparing=false;
        preview(nullptr);
        sync();
        return true;
    }
    void compare(bool on) {
        if (painting || comparing==on) return;
        if (!on) {cancel();return;}
        if (ui.prepare) ui.prepare();
        if (!changed() || !warning().isEmpty()) return;
        comparing=true;
        frame=s.target.frame;
        preview(&warp->source());
    }
    void accept(bool fieldEdit) {
        const auto f=warp->filter();
        bool ok=false;
        {
            QScopedValueRollback<bool> guard(committing,true);
            if (ui.commit) ok=ui.commit(withPixels(surface));
        }
        if (ok) {
            states.resize(current+1);
            states.append({s.version,f,fieldEdit});
            if (states.size()>65) states.removeFirst();
            current=int(states.size())-1;
        } else {
            // Storage limits or an invalid draft must not leak into a later stroke.
            forget();
        }
        sync();
    }
    void reset() {
        if (painting || comparing || !changed() || !warning().isEmpty()) return;
        if (ui.prepare) ui.prepare();
        if (!changed()) return;
        warp->reset();
        warp->updateSurface(surface);
        accept(true);
    }
    void sampleWith(LiquifyFilter f) {
        if (painting || comparing || !here() || !warning().isEmpty()) return;
        if (ui.prepare) ui.prepare();
        if (!here()) return;
        warp->setFilter(f);
        if (warp->updateSurface(surface)) accept(false);
        else states[current].filter=f;
    }
    bool begin(QPointF point,const QTransform &view) {
        if (painting || comparing || !warning().isEmpty()) return false;
        if (ui.prepare) ui.prepare();
        if (!warning().isEmpty() || (ui.canEditAt && !ui.canEditAt(point))) return false;
        const auto transform=matrix(view);
        if (!transform.isInvertible()) return false;
        last=transform.inverted().map(point);
        if (!QRectF({},s.artwork()->pixels.size).contains(last)) return false;
        if (!here() || surface.tiles!=s.artwork()->pixels.tiles) {
            forget();
            target=selected();
            warp=std::make_unique<LiquifyWarp>(s.artwork()->pixels,mask(),target->alpha);
            if (!warp->valid()) {
                forget();
                if (ui.notice) ui.notice("Liquify could not load this artwork.");
                return false;
            }
            surface=warp->source();
            warp->setFilter(controls->filter());
            states.append({s.version,warp->filter(),false});
        }
        const auto brush=controls->settings();
        frame=s.target.frame;
        force=controls->usePressure()?pressure:1.;
        painting=true;
        warp->begin(last,brush,force);
        if (warp->updateSurface(surface)) preview(&surface);
        if (brush.mode!=LiquifyMode::Push) hold.start();
        sync();
        return true;
    }
    void stamp(QPointF at) {
        last=at;
        warp->move(last,force);
        if (warp->updateSurface(surface)) preview(&surface);
    }
    void move(QPointF point,const QTransform &view,bool final) {
        if (!painting) return;
        const auto transform=matrix(view);
        if (!validGesture() || !transform.isInvertible()) {cancel();return;}
        const auto at=transform.inverted().map(point);
        if (!final || pressure>0.) force=controls->usePressure()?pressure:1.;
        if (at!=last) {
            stamp(at);
            if (hold.isActive()) hold.start();
        }
        if (!final) return;
        hold.stop();
        if (!warp->strokeModified() || surface.tiles==s.artwork()->pixels.tiles) {cancel();return;}
        warp->end();
        painting=false;
        preview(nullptr);
        accept(true);
    }
    void paint(QPainter &p,const QTransform &view) const {
        if (!s.artwork() || (!controls->grid() && !hover && !controls->previewBrush)) return;
        const auto transform=matrix(view);
        if (!transform.isInvertible()) return;
        const QRectF page({},s.artwork()->pixels.size);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (controls->grid()) {
            // Bound work to the visible region even at maximum canvas size
            // and zoom. Grid lines rotate, scale and mirror with the artwork.
            const auto visible=page.intersected(transform.inverted().mapRect(QRectF(p.viewport())));
            const double sx=std::hypot(transform.m11(),transform.m12());
            const double sy=std::hypot(transform.m21(),transform.m22());
            const double pitch=std::exp2(std::ceil(std::log2(36./std::min(sx,sy))));
            if (!visible.isEmpty() && pitch>0) {
                for (auto pen:{QPen(ui::alpha(QColor(ui::well),94),2.),QPen(QColor(255,255,255,128),.8)}) {
                    p.setPen(pen);
                    for (double x=std::ceil(visible.left()/pitch)*pitch;x<=visible.right();x+=pitch)
                        p.drawLine(transform.map(QLineF(x,visible.top(),x,visible.bottom())));
                    for (double y=std::ceil(visible.top()/pitch)*pitch;y<=visible.bottom();y+=pitch)
                        p.drawLine(transform.map(QLineF(visible.left(),y,visible.right(),y)));
                }
            }
        }
        auto center=hover;
        if (controls->previewBrush) {
            const auto visible=page.intersected(transform.inverted().mapRect(QRectF(p.viewport())));
            if (!visible.isEmpty()) center=transform.map(visible.center());
        }
        if (center && !comparing && warning().isEmpty()) {
            const auto at=transform.inverted().map(*center);
            if (page.contains(at) || painting) {
                const auto brush=controls->previewBrush.value_or(controls->settings());
                const double radius=brush.diameter*.5;
                const auto ring=[&](double r){
                    QPainterPath outline;
                    outline.addEllipse(at,r,r);
                    p.drawPath(transform.map(outline));
                };
                p.setBrush(Qt::NoBrush);
                if (controls->previewBrush) {
                    p.setBrush(ui::alpha(QColor(ui::accent),qRound(brush.intensity*.9)));
                    p.setPen(Qt::NoPen);
                    ring(radius);
                    p.setBrush(Qt::NoBrush);
                }
                for (auto pen:{QPen(ui::alpha(QColor(ui::well),220),3.2),
                         QPen(painting?QColor(ui::accent):QColor("#ffffff"),1.3)}) {
                    p.setPen(pen);
                    ring(radius);
                    p.drawLine(*center-QPointF(4,0),*center+QPointF(4,0));
                    p.drawLine(*center-QPointF(0,4),*center+QPointF(0,4));
                }
                if (brush.hardness>0 && brush.hardness<100) {
                    p.setPen(QPen(ui::alpha(QColor(ui::well),175),1.5,Qt::DashLine));
                    ring(radius*brush.hardness/100.);
                }
            }
        }
        p.restore();
    }
};

LiveLiquify::LiveLiquify(Session &s,QWidget *parent):CanvasInspector(parent),panel(std::make_unique<Panel>(*this,s)) {
    setObjectName("liveLiquify");
}
LiveLiquify::~LiveLiquify()=default;
void LiveLiquify::open() {
    panel->cancel();
    panel->sync();
    panel->redraw();
}
void LiveLiquify::closeTool() {
    panel->cancel();
    panel->forget();
    panel->hover.reset();
}
void LiveLiquify::resizeBrush(int direction) {panel->controls->resizeBrush(direction);}
void LiveLiquify::sync() {panel->sync();}
void LiveLiquify::overlay(QPainter &p,const QTransform &view) const {panel->paint(p,view);}
void LiveLiquify::pointer(std::optional<QPointF> point,double pressure) {
    panel->pressure=pressure;
    if (panel->hover!=point) {panel->hover=point;panel->redraw();}
}
bool LiveLiquify::press(QPointF point,const QTransform &view,Qt::KeyboardModifiers) {
    return panel->begin(point,view);
}
void LiveLiquify::move(QPointF point,const QTransform &view,Qt::KeyboardModifiers,bool final) {
    panel->move(point,view,final);
}
bool LiveLiquify::cancel() {return panel->cancel();}
Qt::CursorShape LiveLiquify::cursorAt(QPointF pos,const QTransform &view) const {
    if (panel->comparing || !panel->warning().isEmpty()) return Qt::ArrowCursor;
    const auto m=panel->matrix(view);
    if (!m.isInvertible() || !QRectF({},panel->s.artwork()->pixels.size).contains(m.inverted().map(pos)))
        return Qt::ArrowCursor;
    return panel->hover?Qt::BlankCursor:Qt::CrossCursor;
}
}
