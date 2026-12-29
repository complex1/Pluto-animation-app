#include "inline_curve.h"
#include "live_paths.h"
#include "anchor_bar.h"
#include "pen_value.h"
#include "slider_style.h"
#include "style_control.h"
#include "ui_theme.h"
#include "rig.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
const QColor pathColor(ui::accent),activeColor(ui::playhead),ink(ui::well);
enum class Mode { Select, Pen, Pencil, Box, Ellipse, Star, Add };
enum class Drag { None, Point, Shape, Place, Draw, Width };
enum class Handles { Free, Aligned, Mirrored };
enum class Modify { Smooth, Corner, Delete, Toggle };

// Keep Qt element numbers alongside the editable contour. Point animation is
// indexed by these numbers, so only explicit topology edits rebuild the path.
struct Node {
    QPointF p,in=p,out=p;
    int anchor=-1,incoming=-1,outgoing=-1,closing=-1;
    bool owns(int id) const {
        return id>=0 && (id==anchor || id==incoming || id==outgoing || id==closing);
    }
};
struct Contour {
    QVector<Node> nodes;
    bool closed=false;
    QPainterPath path() const {
        QPainterPath result;
        if (nodes.isEmpty()) return result;
        result.moveTo(nodes.first().p);
        for (int i=1;i<nodes.size()+int(closed);++i) {
            const Node &a=nodes[i-1],&b=nodes[i%nodes.size()];
            if (a.out==a.p && b.in==b.p) result.lineTo(b.p);
            else result.cubicTo(a.out,b.in,b.p);
        }
        if (closed) result.closeSubpath();
        return result;
    }
};
QVector<Contour> contours(const QPainterPath &path) {
    QVector<Contour> out;
    for (int i=0;i<path.elementCount();++i) {
        const auto e=path.elementAt(i);
        if (e.isMoveTo()) out.append(Contour{});
        if (out.isEmpty()) continue;
        auto &v=out.last().nodes;
        if (e.isCurveTo() && i+2<path.elementCount() && !v.isEmpty()) {
            v.last().out=e;
            v.last().outgoing=i;
            Node n{path.elementAt(i+2),path.elementAt(i+1)};
            n.anchor=i+2;
            n.incoming=i+1;
            v.append(n);
            i+=2;
        } else if (e.isMoveTo() || e.isLineTo()) {
            v.append(Node{e});
            v.last().anchor=i;
        }
    }
    for (auto &c:out) {
        auto &v=c.nodes;
        if (v.size()>1 && v.first().p==v.last().p) {
            c.closed=true;
            v.first().in=v.last().in;
            v.first().incoming=v.last().incoming;
            v.first().closing=v.last().anchor;
            v.removeLast();
        }
    }
    return out;
}
QPainterPath rebuild(const QVector<Contour> &parts,Qt::FillRule rule) {
    QPainterPath path;
    path.setFillRule(rule);
    for (const auto &c:parts) path.addPath(c.path());
    return path;
}
// Test straight segments by projection. Bracket the nearest point of a cubic
// with a short polyline and refine only the winning interval on that segment.
double nearest(const Node &a,const Node &b,QPointF at) {
    if (a.out==a.p && b.in==b.p) {
        const auto delta=b.p-a.p;
        const double length2=QPointF::dotProduct(delta,delta);
        return length2>0 ? std::clamp(QPointF::dotProduct(at-a.p,delta)/length2,0.,1.) : 0.;
    }
    auto distance=[&](double t) {
        const double u=1.-t;
        auto v=u*u*u*a.p+3*u*u*t*a.out+3*u*t*t*b.in+t*t*t*b.p-at;
        return QPointF::dotProduct(v,v);
    };
    constexpr double step=1./32.;
    double best=0;
    for (double t=step;t<=1;t+=step) if (distance(t)<distance(best)) best=t;
    double left=std::max(0.,best-step),right=std::min(1.,best+step);
    for (int i=0;i<48;++i) {
        const double third=(right-left)/3.;
        if (distance(left+third)<distance(right-third)) right-=third;
        else left+=third;
    }
    const auto refined=(left+right)*.5;
    return distance(best)<distance(refined) ? best : refined;
}
// de Casteljau subdivision preserves the exact curve on both sides.
Node split(Node &a,Node &b,double t) {
    auto lerp=[&](QPointF p,QPointF q){return p+(q-p)*t;};
    if (a.out==a.p && b.in==b.p) return {lerp(a.p,b.p)};
    const auto bridge=lerp(a.out,b.in);
    a.out=lerp(a.p,a.out);
    b.in=lerp(b.in,b.p);
    const auto in=lerp(a.out,bridge),out=lerp(bridge,b.in);
    return {lerp(in,out),in,out};
}
QPainterPath star(const QRectF &box) {
    QPainterPath path;
    for (int i=0;i<10;++i) {
        const double a=(i*.2-.5)*std::numbers::pi, r=i%2 ? .225 : .5;
        const QPointF p=box.center()+QPointF(std::cos(a)*r*box.width(),std::sin(a)*r*box.height());
        if (i) path.lineTo(p); else path.moveTo(p);
    }
    path.closeSubpath();
    return path;
}
QPainterPath freehand(const QVector<QPointF> &points) {
    QPainterPath path(points.first());
    for (int i=1;i<points.size();++i) {
        const auto a=points[i-1],b=points[i];
        const auto prev=i>1 ? points[i-2] : a, next=i+1<points.size() ? points[i+1] : b;
        path.cubicTo(a+(b-prev)/6.,b-(next-a)/6.,b);
    }
    return path;
}

// Keep hit tolerances in display pixels, including on a flipped stage.
int shapeAt(const VectorArt &art,QPointF point,const QTransform &view) {
    const auto local=view.inverted().map(point);
    QPainterPathStroker stroke;
    for (int i=int(art.shapes.size())-1;i>=0;--i) {
        const auto &v=art.shapes[i];
        if ((v.gradient || v.fill.alpha()) && v.path.contains(local)) return i;
        if (v.width>0 && v.stroke.alpha()) {
            stroke.setWidth(v.width);
            if (stroke.createStroke(v.path).contains(local)) return i;
        }
        const auto line=view.map(v.path);
        if (!line.controlPointRect().adjusted(-6,-6,6,6).contains(point)) continue;
        stroke.setWidth(12);
        if (stroke.createStroke(line).contains(point)) return i;
    }
    return -1;
}

QHBoxLayout *row(QVBoxLayout *box) {
    auto *bar=new QHBoxLayout;
    bar->setSpacing(4);
    box->addLayout(bar);
    return bar;
}
QPushButton *icon(QBoxLayout *bar,const QString &name,Glyph glyph,const QString &hint) {
    auto *b=new QPushButton;
    b->setObjectName(name);
    iconButton(b,glyph,hint,28);
    bar->addWidget(b);
    return b;
}
QPushButton *textButton(QBoxLayout *bar,const QString &name,const QString &label,const QString &hint) {
    auto *b=new QPushButton(label);
    b->setObjectName(name);
    b->setAutoDefault(false);
    b->setToolTip(hint);
    b->setAccessibleName(hint);
    b->setCursor(Qt::PointingHandCursor);
    b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    bar->addWidget(b,1);
    return b;
}
QLabel *heading(QBoxLayout *box,QString text) {
    auto *title=new QLabel(text);
    title->setStyleSheet(ui::style("font-size:11px;color:@muted;font-weight:600;padding-top:4px;"));
    box->addWidget(title);
    return title;
}
QComboBox *choice(QBoxLayout *bar,const QString &name,const QString &label,QStringList values) {
    auto *c=new QComboBox;
    c->setObjectName(name);
    c->setToolTip(label);
    c->setAccessibleName(label);
    c->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    c->addItems(values);
    bar->addWidget(c,1);
    return c;
}
template<class T> T *field(QBoxLayout *bar,const QString &name,const QString &label) {
    auto *f=new T;
    f->setObjectName(name);
    f->setAccessibleName(label);
    f->setToolTip(label);
    f->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    f->setKeyboardTracking(false);
    f->setButtonSymbols(QAbstractSpinBox::NoButtons);
    f->setAlignment(Qt::AlignCenter);
    f->setMinimumHeight(36);
    penValue(f);
    bar->addWidget(f,1);
    return f;
}
QVBoxLayout *section(QVBoxLayout *outer,QWidget *&body) {
    body=new QWidget;
    auto *column=new QVBoxLayout(body);
    column->setContentsMargins(0,0,0,0);
    column->setSpacing(6);
    outer->addWidget(body);
    return column;
}
QIcon toolIcon(Mode mode) {
    if (mode==Mode::Select) return workspaceIcon(Glyph::Move);
    if (mode==Mode::Pen) return workspaceIcon(Glyph::Path);
    if (mode==Mode::Pencil) return workspaceIcon(Glyph::Edit);
    if (mode==Mode::Add) return workspaceIcon(Glyph::Plus);
    QPixmap pix(40,40);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::text),3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (mode==Mode::Box) p.drawRoundedRect(QRectF(5,8,30,24),3,3);
    else if (mode==Mode::Ellipse) p.drawEllipse(QRectF(5,5,30,30));
    else p.drawPath(star(QRectF(2,3,36,36)));
    return QIcon(pix);
}
} // namespace

struct LivePaths::Panel {
    LivePaths &ui;
    Session &s;
    Mode mode=Mode::Select;
    Drag drag=Drag::None;
    bool morph=false,updating=false,committing=false;
    int index=-1,layer=-1,scene=-1,lastFrame=-1;
    quint64 revision=0;
    QSet<int> selected;
    QButtonGroup *pointMode;
    QPushButton *precision;
    QWidget *coordinates;
    mutable AnchorBar bar;
    int pendingMenu=-1;
    QPushButton *scope;
    QWidget *scopeActions;
    QLabel *scopeHint;
    StyleControl trimStart,trimEnd,cornerSize;
    QPushButton *restoreCuts=nullptr;
    QComboBox *alignment;
    QCheckBox *snapAnchors;
    Ease ease=Ease::EaseInOut;
    VectorShape brush;
    QColor inkColor{"#35296b"};
    QPointF down;
    QVector<QPointF> samples;
    // Each pen segment goes directly to session history. Keep only the
    // unfinished tangents and the pre-existing compound contours here.
    QVector<Node> pen;
    QPainterPath prefix;
    bool extending=false;
    struct Draft {
        Document doc;
        int row,frame;
        quint64 version;
    };
    std::optional<Draft> draft;
    InlineCurve *inlineCurve=nullptr;
    QComboBox *layers,*links,*caps,*joins,*curve;
    QSpinBox *pathNumber,*destination;
    QDoubleSpinBox *x,*y,*width,*radius;
    QSlider *weight;
    QLabel *status,*position,*summary,*title;
    QWidget *geometry,*drawing,*timing,*nodeTools,*penTools,*rounding,*style,*points;
    QPushButton *pathTab,*morphTab,*eye,*prevPath,*nextPath,*duplicate,*up,*downOrder,*remove,*closePath;
    QPushButton *finish,*closePen,*compound,*corner,*smooth,*deleteNode,*paint,*ghost,*first,*next,*key,*all,*movePose,*drop,*freeze;
    std::array<QPushButton *,7> tools{};
    const Document &doc() const {return s.project.doc;}
    int frame() const {return std::max(0,s.sourceFrame());}
    QTransform matrix(const QTransform &view) const {
        return s.graphicSpace()*view;
    }
    bool validDraft() const {
        return draft && draft->row==s.target.row && draft->frame==s.target.frame &&
            draft->version==s.version && s.graphicRow().id==layer && scene==doc().activeScene;
    }
    const Layer &rowData() const {
        return validDraft() ? draft->doc.layers.at(draft->row) : s.graphicRow();
    }
    int count() const {
        return s.graphicRow().vectorArt ? int(s.graphicRow().vectorArt->shapes.size()) : 0;
    }
    bool active() const {
        return layer==s.graphicRow().id && scene==doc().activeScene && index>=0 && index<count();
    }
    bool deformed() const {
        return s.row().mesh || (s.row().binding.mode!=BindMode::Off && rigOwner(doc(),s.target.row)>=0);
    }
    bool editable() const {
        return layer==s.graphicRow().id && scene==doc().activeScene && s.graphicRow().vectorArt && s.atSource() &&
            !s.targetLocked() && s.graphicVisible() &&
            !deformed() && s.graphicSpace().isInvertible();
    }
    bool topology() const {return !morph && s.graphicRow().morph.isEmpty();}
    bool creating() const {return mode!=Mode::Select && mode!=Mode::Add;}
    const VectorShape &shape() const {return s.graphicRow().vectorArt->shapes.at(index);}
    const VectorShape &styled() const {
        return !active() || (creating() && !extending && !compound->isChecked()) ?
            brush : rowData().vectorArt->shapes.at(index);
    }
    QPainterPath posed(const Layer &v,int at) const {
        auto path=v.vectorArt->shapes.at(index).path;
        for (auto t=v.morph.lowerBound({index,0});t!=v.morph.cend() && t.key().first==index;++t) {
            auto p=pointAt(t.value(),at);
            path.setElementPositionAt(t.key().second,p.x(),p.y());
        }
        return path;
    }
    void warn(QString text) {if (ui.notice) ui.notice(text);}
    void repaint() {
        if (!ui.preview) return;
        if (!validDraft()) {ui.preview(nullptr);return;}
        const auto preview=s.restoreGraphic(draft->doc);
        ui.preview(&preview);
    }
    void clearPen() {pen.clear();prefix={};extending=false;}
    void clearDrag() {
        pendingMenu=-1;
        draft.reset();
        drag=Drag::None;
        samples.clear();
        const QSignalBlocker block(weight);
        weight->setSliderDown(false);
    }
    bool cancel() {
        if (draft || drag!=Drag::None || pendingMenu>=0) {
            if (drag==Drag::Place && !pen.isEmpty()) pen.removeLast();
            clearDrag();
        } else if (!pen.isEmpty()) clearPen();
        else return false;
        sync();
        repaint();
        return true;
    }
    bool begin(Drag kind=Drag::None) {
        if (updating || draft || !editable()) return false;
        if (ui.prepare) ui.prepare();
        if (!editable()) return false;
        draft=Draft{s.graphicDraft(),s.target.row,s.target.frame,s.version};
        drag=kind;
        return true;
    }
    Layer &edited() {return draft->doc.layers[draft->row];}
    VectorShape &target() {return edited().vectorArt->shapes[index];}
    bool apply(int nextIndex=-1) {
        if (!validDraft()) {cancel();return false;}
        const auto &v=draft->doc.layers.at(draft->row);
        const bool changed=v.vectorArt!=s.graphicRow().vectorArt || v.morph!=s.graphicRow().morph;
        const bool valid=(v.vectorArt->shapes.isEmpty() || validVector(*v.vectorArt)) &&
                         validMorph(*v.vectorArt,v.morph);
        auto nextDoc=std::move(draft->doc);
        clearDrag();
        repaint();
        bool ok=false;
        if (changed && valid && ui.commit) {
            QScopedValueRollback<bool> guard(committing,true);
            ok=ui.commit(s.restoreGraphic(std::move(nextDoc)));
            if (ok && nextIndex>=0) {
                index=nextIndex;
                selected.clear();
            }
        } else if (!valid) warn("Path or key limits reached. Choose a smaller edit.");
        revision=s.version;
        sync();
        repaint();
        return ok;
    }
    template<class Fn> bool edit(Fn fn,int nextIndex=-1) {
        if (!begin()) return false;
        fn(edited());
        return apply(nextIndex);
    }

    // Include both stored copies of the seam and move the tangents with
    // their anchor. A handle selected by itself remains independent.
    QSet<int> targets(bool entire=false) const {
        QSet<int> ids;
        if (!active()) return ids;
        if (entire) {
            for (int i=0;i<shape().path.elementCount();++i) ids.insert(i);
        } else {
            ids=selected;
            for (const auto &c:contours(shape().path)) for (const auto &n:c.nodes)
                if (selected.contains(n.anchor))
                    for (int id:{n.incoming,n.outgoing,n.closing}) if (id>=0) ids.insert(id);
        }
        return ids;
    }
    void write(Layer &v,int id,QPointF pos) const {
        if (morph) {
            auto &keys=v.morph[{index,id}];
            const int firstFrame=v.reveal.reverse ? 0 : v.reveal.start;
            if (keys.isEmpty() && frame()>firstFrame)
                keys.insert(firstFrame,{shape().path.elementAt(id),ease});
            auto k=keys.value(frame(),{pos,ease});
            k.value=pos;
            keys.insert(frame(),k);
        } else v.vectorArt->shapes[index].path.setElementPositionAt(id,pos.x(),pos.y());
    }
    void shift(Layer &v,QPointF delta,bool whole,Qt::KeyboardModifiers mods) const {
        if (delta.isNull()) return;
        const auto path=posed(s.graphicRow(),frame());
        if (whole && !morph) {
            auto &dest=v.vectorArt->shapes[index];
            dest.path.translate(delta);
            if (dest.strokeGradient) {dest.strokeGradient->start+=delta;dest.strokeGradient->end+=delta;}
            if (dest.gradient) {dest.gradient->start+=delta;dest.gradient->end+=delta;}
            return;
        }
        for (int id:targets(whole)) write(v,id,QPointF(path.elementAt(id))+delta);
        if (whole || selected.size()!=1 || (mods & Qt::AltModifier)) return;
        const auto link=Handles(links->currentIndex());
        if (link==Handles::Free) return;
        const auto which=*selected.cbegin();
        for (const auto &part:contours(shape().path)) for (const auto &n:part.nodes) {
            if (n.incoming!=which && n.outgoing!=which) continue;
            int other=n.incoming==which ? n.outgoing:n.incoming;
            if (other<0) return;
            const QPointF anchor=path.elementAt(n.anchor);
            auto d=anchor-QPointF(path.elementAt(which))-delta;
            if (link==Handles::Aligned) {
                double length=std::hypot(d.x(),d.y());
                if (length<1e-6) return;
                d*=QLineF(anchor,path.elementAt(other)).length()/length;
            }
            write(v,other,anchor+d);
            return;
        }
    }
    bool offset(QPointF delta) {
        if (!active() || creating() || (!morph && !topology()) || delta.isNull()) return false;
        return edit([&](Layer &v){shift(v,delta,selected.isEmpty(),{});});
    }
    bool keyed() const {
        if (!active()) return false;
        for (int i:targets()) {
            auto it=s.graphicRow().morph.constFind({index,i});
            if (it!=s.graphicRow().morph.cend() && it->contains(frame())) return true;
        }
        return false;
    }
    void setKey(bool entire) {
        if (!morph || !active() || (!entire && selected.isEmpty())) return;
        edit([&](Layer &v){
            const auto path=posed(s.graphicRow(),frame());
            for (int id:targets(entire)) write(v,id,path.elementAt(id));
        });
    }
    void eraseKeys(bool pose) {
        if (!morph || !active() || (!pose && selected.isEmpty())) return;
        const auto ids=targets();
        edit([&](Layer &v){
            for (auto k=v.morph.begin();k!=v.morph.end();) {
                if (pose || (k.key().first==index && ids.contains(k.key().second))) k->remove(frame());
                if (k->isEmpty()) k=v.morph.erase(k);
                else ++k;
            }
        });
    }
    bool toggle() {
        if (!morph) return false;
        if (!active() || selected.isEmpty()) warn("Select an anchor or control point to key.");
        else if (keyed()) eraseKeys(false);
        else setKey(false);
        return true;
    }
    bool jump(int direction) {
        if (!morph || !ui.seek || !active()) return false;
        auto frames=morphFrames(s.graphicRow().morph);
        if (direction<0) std::reverse(frames.begin(),frames.end());
        for (int to:frames) if ((to-frame())*direction>0 && layerFrame(doc(),s.target.row,to)==to) {
            ui.seek(to);
            break;
        }
        return true;
    }
    void retime() {
        const int to=destination->value()-1;
        if (!morph || !active() || to==frame() || morphFrames(s.graphicRow().morph).contains(to)) return;
        if (layerFrame(doc(),s.target.row,to)!=to) {
            warn("Move the pose to a source frame.");
            return;
        }
        if (edit([&](Layer &v){
            for (auto &track:v.morph) if (track.contains(frame())) track.insert(to,track.take(frame()));
        }) && ui.seek) ui.seek(to);
    }
    void freezeAtFrame() {
        if (!active() || !morph || s.graphicRow().morph.isEmpty()) return;
        if (edit([&](Layer &v){
            v.vectorArt=v.vectorAt(frame());
            v.morph.clear();
        })) switchMode(false);
    }
    void selectAnchor() {
        selected.clear();
        if (!active()) return;
        for (auto it=s.graphicRow().morph.lowerBound({index,0});it!=s.graphicRow().morph.cend() && it.key().first==index;++it) {
            for (const auto &c:contours(shape().path)) for (const auto &n:c.nodes)
                if (n.owns(it.key().second)) {selected.insert(n.anchor);return;}
        }
        selected.insert(0);
    }
    void select(int i) {
        if (updating || i<0 || i>=count()) return;
        clearPen();
        compound->setChecked(false);
        index=i;
        mode=Mode::Select;
        selectAnchor();
        sync();
        repaint();
    }
    void switchMode(bool animate) {
        if (draft) cancel();
        clearPen();
        compound->setChecked(false);
        morph=animate || !s.graphicRow().morph.isEmpty();
        mode=Mode::Select;
        if (selected.isEmpty()) selectAnchor();
        sync();
        repaint();
    }
    void choose(Mode m) {
        if (updating || (!topology() && m!=Mode::Select)) return;
        if (draft) cancel();
        clearPen();
        mode=m;
        if (m!=Mode::Pen) compound->setChecked(false);
        if (creating()) selected.clear();
        eye->setChecked(true);
        sync();
        repaint();
    }
    void removePath() {
        if (!active() || !topology()) return;
        clearPen();
        mode=Mode::Select;
        selected.clear();
        edit([&](Layer &v){v.vectorArt->shapes.removeAt(index);},std::min(index,count()-2));
    }
    void raisePath(int offset) {
        if (!active() || !topology()) return;
        const auto to=index+offset;
        if (to<0 || to>=count()) return;
        edit([&](Layer &v){v.vectorArt->shapes.move(index,to);},to);
    }
    void copyPath() {
        if (!active() || !topology()) return;
        auto v=shape();
        const QPointF d(12,12);
        v.path.translate(d);
        if (v.strokeGradient) {v.strokeGradient->start+=d;v.strokeGradient->end+=d;}
        if (v.gradient) {v.gradient->start+=d;v.gradient->end+=d;}
        edit([&](Layer &l){l.vectorArt->shapes.insert(index+1,v);},index+1);
    }
    void modify(Modify op) {
        if (!active() || !topology()) return;
        if (!shape().hiddenSegments.isEmpty() && (op==Modify::Delete || op==Modify::Toggle))
            return warn("Restore cuts before changing the segment count.");
        auto parts=contours(shape().path);
        if (parts.isEmpty()) return;
        if (op==Modify::Toggle) {
            int part=int(parts.size())-1;
            for (int i=0;i<parts.size();++i) for (const auto &n:parts.at(i).nodes)
                if (selected.contains(n.anchor)) part=i;
            parts[part].closed=!parts[part].closed;
        } else for (auto &c:parts) {
            auto &v=c.nodes;
            if (op==Modify::Delete) {
                v.removeIf([&](const Node &n){return selected.contains(n.anchor);});
                if (v.size()<2) v.clear();
            }
            for (int j=0;j<v.size();++j) {
                auto &n=v[j];
                if (op==Modify::Delete) {
                    if (selected.contains(n.incoming)) n.in=n.p;
                    if (selected.contains(n.outgoing)) n.out=n.p;
                } else if (selected.contains(n.anchor)) {
                    QPointF d;
                    if (op==Modify::Smooth) {
                        const auto a=j ? v[j-1].p : c.closed ? v.last().p:n.p;
                        const auto b=j+1<v.size() ? v[j+1].p : c.closed ? v.first().p:n.p;
                        d=(b-a)/6.;
                    }
                    n.in=n.p-d;
                    n.out=n.p+d;
                }
            }
        }
        const auto result=rebuild(parts,shape().path.fillRule());
        if (result.isEmpty()) {removePath();return;}
        // Rebuilding can add or remove cubic elements before a selection.
        QSet<int> anchors;
        auto rebuilt=contours(result);
        if (op!=Modify::Delete && parts.size()==rebuilt.size()) {
            for (int i=0;i<parts.size();++i) {
                const auto &a=parts[i].nodes,&b=rebuilt[i].nodes;
                for (int j=0;j<std::min(a.size(),b.size());++j)
                    if (selected.contains(a[j].anchor)) anchors.insert(b[j].anchor);
            }
        }
        if (edit([&](Layer &v){v.vectorArt->shapes[index].path=result;})) selected=anchors;
        sync();repaint();
    }
    bool insertNode(QPointF point,const QTransform &view) {
        if (!active() || !topology()) return false;
        if (!shape().hiddenSegments.isEmpty()) {warn("Restore cuts before adding nodes.");return false;}
        auto parts=contours(shape().path);
        double best=10,t=0;
        int part=-1,segment=-1;
        for (int i=0;i<parts.size();++i) {
            const auto &c=parts.at(i);
            const auto &v=c.nodes;
            for (int j=0;j+1<v.size()+int(c.closed);++j) {
                Node a=v.at(j),b=v.at((j+1)%v.size());
                a.p=view.map(a.p);a.out=view.map(a.out);
                b.p=view.map(b.p);b.in=view.map(b.in);
                const auto u=nearest(a,b,point);
                const auto d=QLineF(split(a,b,u).p,point).length();
                if (u>1.e-4 && u<.9999 && d<best) {t=u;best=d;part=i;segment=j;}
            }
        }
        if (part<0) {warn("Click an edge on the selected path.");return false;}
        auto &v=parts[part].nodes;
        const auto n=split(v[segment],v[(segment+1)%v.size()],t);
        v.insert(segment+1,n);
        const auto result=rebuild(parts,shape().path.fillRule());
        if (!edit([&](Layer &l){l.vectorArt->shapes[index].path=result;})) return false;
        const auto fresh=contours(result);
        if (part<fresh.size() && segment+1<fresh[part].nodes.size())
            selected={fresh[part].nodes.at(segment+1).anchor};
        choose(Mode::Select);
        return true;
    }

    int hit(QPointF pos,const QTransform &view) const {
        if (!active() || !eye->isChecked()) return -1;
        const auto path=posed(s.graphicRow(),frame());
        int best=-1;
        double distance=13;
        auto test=[&](int id) {
            if (id<0) return;
            const auto d=QLineF(pos,view.map(QPointF(path.elementAt(id)))).length();
            if (d<distance) {distance=d;best=id;}
        };
        for (const auto &c:contours(shape().path)) for (const auto &n:c.nodes) {
            test(n.anchor);
            if (selected.contains(n.anchor) || selected.contains(n.incoming) || selected.contains(n.outgoing)) {
                test(n.incoming);
                test(n.outgoing);
            }
        }
        return best;
    }
    void add(QPainterPath path) {
        if (path.isEmpty()) return;
        if (mode==Mode::Pen && (extending || compound->isChecked()) && active()) {
            if (!prefix.isEmpty()) {
                auto combined=prefix;
                combined.addPath(path);
                combined.setFillRule(Qt::OddEvenFill);
                path=combined;
            }
            target().path=path;
            return;
        }
        auto item=brush;
        item.path=path;
        edited().vectorArt->shapes.append(item);
    }
    void finishPen(bool closed) {
        if (closed && pen.size()>=2 && extending && active() && begin()) {
            add(Contour{pen,true}.path());
            apply();
        }
        clearPen();
        choose(Mode::Select);
        selectAnchor();
        sync();
        repaint();
    }
    QPointF snapToRuler(QPointF screen,const QTransform &stage,const QTransform &view) const {
        if (snapAnchors->isChecked()) {
            QPointF best;
            double distance=9;
            for (int i=0;i<doc().layers.size();++i) {
                const auto &layer=doc().layers.at(i);
                const int local=layerFrame(doc(),i,s.target.frame);
                if (!layer.vectorArt || !stackVisible(doc().layers,i) || local<0 ||
                    layer.reveal.at(local)<=0 || layer.mesh) continue;
                const auto matrix=worldTransform(doc(),doc().size,i,s.target.frame)*stage;
                const auto art=layer.vectorAt(local);
                for (int j=0;j<art.shapes.size();++j) {
                    if (i==s.target.row && j==index && drag==Drag::Point) continue;
                    const auto &p=art.shapes.at(j).path;
                    for (int n=0;n<p.elementCount();++n) {
                        if (p.elementAt(n).isCurveTo()) n+=2;
                        const auto point=matrix.map(QPointF(p.elementAt(n)));
                        const auto d=QLineF(point,screen).length();
                        if (d<distance) {best=point;distance=d;}
                    }
                }
            }
            if (distance<9) return view.inverted().map(best);
        }
        if (doc().rulers.isEmpty() || !stage.isInvertible()) return view.inverted().map(screen);
        const auto raw=stage.inverted().map(screen);
        const int i=snapRuler(doc().rulers,raw,10./std::max(.001,std::hypot(stage.m11(),stage.m12())));
        if (i<0) return view.inverted().map(screen);
        const auto pos=rulerPoint(doc().rulers.at(i),raw,raw);
        return view.inverted().map(stage.map(pos));
    }
    void options(bool handles) {
        auto *menu=new QMenu(&ui);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if (handles) {
            for (int i=0;i<links->count();++i) {
                auto *a=menu->addAction(links->itemText(i),&ui,[this,i]{links->setCurrentIndex(i);});
                a->setCheckable(true);a->setChecked(links->currentIndex()==i);
            }
        } else {
            auto action=[&](QString name,QPushButton *button){
                menu->addAction(name,button,&QPushButton::click)->setEnabled(button->isEnabled());
            };
            action("Open or close contour",closePath);
            action("Insert anchor",tools[int(Mode::Add)]);
            action("Delete selected points",deleteNode);
            action("Duplicate path",duplicate);
        }
        menu->popup(QCursor::pos());
    }
    bool press(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods) {
        if (!editable() || draft) return false;
        const int action=bar.hit(pos);
        if (action>=0 && eye->isChecked()) {
            if (mode==Mode::Pen && pen.size()>=2) finishPen(action==1);
            else if (mode==Mode::Select && active() && !selected.isEmpty()) {
                if (morph && action<2) setKey(action==1);
                else if (morph) {
                    scope->setChecked(true);
                    if (auto *scroll=ui.findChild<QScrollArea *>()) scroll->ensureWidgetVisible(scopeActions);
                } else if (action<2) modify(action==0?Modify::Smooth:Modify::Corner);
                else pendingMenu=action;
            }
            bar.cells.clear();
            return true;
        }
        const auto view=matrix(stage);
        if (!view.isInvertible()) return false;
        down=(mode==Mode::Pen || creating()) ? snapToRuler(pos,stage,view) : view.inverted().map(pos);
        if (mode==Mode::Add) return insertNode(pos,view);
        if (mode==Mode::Pen) {
            if (pen.size()>=2 && QLineF(view.map(pen.first().p),pos).length()<=8) {
                finishPen(true);return true;
            }
            if (!pen.isEmpty() && QLineF(view.map(pen.last().p),pos).length()<1) {
                if (pen.size()>=2) finishPen(false);
                return true;
            }
            if (!begin(Drag::Place)) return false;
            if (pen.isEmpty()) prefix=compound->isChecked() && active() ? shape().path : QPainterPath{};
            pen.append(Node{down});
            repaint();
            return true;
        }
        if (creating()) {
            if (!begin(Drag::Draw)) return false;
            samples={down};
            return true;
        }
        const int id=hit(pos,view);
        if (id>=0) {
            if (mods.testFlag(Qt::ShiftModifier)) {
                if (!selected.remove(id)) selected.insert(id);
            } else if (pointMode->checkedId()==2) {
                selected.remove(id);
            } else if (pointMode->checkedId()==1) {
                selected.insert(id);
            } else if (!selected.contains(id)) selected={id};
            if (selected.contains(id)) begin(Drag::Point);
            sync();repaint();
            return true;
        }
        if (pointMode->checkedId()!=0 && active()) return true;
        const auto art=s.graphicRow().vectorAt(frame());
        const int picked=shapeAt(art,pos,view);
        selected.clear();
        if (picked>=0) {
            index=picked;
            eye->setChecked(true);
            if (morph) selectAnchor();
            begin(Drag::Shape);
        }
        sync();
        repaint();
        return picked>=0;
    }
    void move(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods,bool final) {
        if (pendingMenu>=0 && final) {
            const bool handles=pendingMenu==2;
            pendingMenu=-1;
            if (editable() && active() && !morph) options(handles);
            return;
        }
        if (drag==Drag::None || drag==Drag::Width) return;
        const auto view=matrix(stage);
        if (!validDraft() || !editable() || !view.isInvertible()) {cancel();return;}
        const QPointF at=(drag==Drag::Point || drag==Drag::Draw) ? snapToRuler(pos,stage,view) : view.inverted().map(pos);
        const double distance=QLineF(pos,view.map(down)).length();
        auto delta=at-down;
        const auto kind=drag;
        // Calculate each sample from the committed layer to avoid accumulating
        // roundoff or applying the interpolation repeatedly.
        edited()=s.graphicRow();
        int newIndex=-1;
        if (kind==Drag::Place) {
            auto &n=pen.last();
            n.out=distance<2 ? n.p : at;
            n.in=2*n.p-n.out;
            if (pen.size()>1) {
                newIndex=(extending || compound->isChecked())?index:count();
                add(Contour{pen}.path());
            }
        } else if (kind==Drag::Draw) {
            QPainterPath path;
            if (mode==Mode::Pencil) {
                if (samples.size()<MaxVectorElements/3 && QLineF(view.map(samples.last()),pos).length()>=4)
                    samples.append(at);
                auto points=samples;
                if (points.last()!=at) points.append(at);
                path=freehand(points);
            } else {
                if (mods.testFlag(Qt::ShiftModifier)) {
                    const double side=std::max(std::abs(delta.x()),std::abs(delta.y()));
                    delta={std::copysign(side,delta.x()),std::copysign(side,delta.y())};
                }
                const auto box=QRectF(down,down+delta).normalized();
                if (box.width()>.001 && box.height()>.001) {
                    if (mode==Mode::Box) path.addRoundedRect(box,radius->value(),radius->value());
                    else if (mode==Mode::Ellipse) path.addEllipse(box);
                    else path=star(box);
                }
            }
            if (!path.isEmpty()) {newIndex=count();add(path);}
        } else if (distance>(kind==Drag::Point?5.:.01)) shift(edited(),delta,kind==Drag::Shape,mods);
        if (!final) {refreshPosition();repaint();return;}
        const bool ok=apply(newIndex);
        if (kind==Drag::Place) {
            if (pen.size()>=2) {
                if (ok) extending=true;
                else pen.removeLast();
            }
        } else if (kind==Drag::Draw && ok) {
            mode=Mode::Select;
            selectAnchor();
        }
        sync();repaint();
    }
    void draw(QPainter &p,const QTransform &stage) const {
        bar.visible=ui.actionViewport ? ui.actionViewport() : QRect{};
        bar.cells.clear();
        if (!editable() || !eye->isChecked()) return;
        const auto view=matrix(stage);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        auto marker=[&](QPointF pos,bool focused,bool keyed=false) {
            p.setPen(QPen(ink,1.4));
            p.setBrush(focused ? activeColor : keyed ? pathColor : QColor(ui::text));
            const double d=focused ? 5.2 : 3.9;
            p.drawRect(QRectF(pos-QPointF(d,d),QSizeF(2*d,2*d)));
        };
        auto tangent=[&](QPointF from,QPointF to,bool hot) {
            if (from==to) return;
            p.setPen(QPen(ink,2.6));p.drawLine(from,to);
            p.setPen(QPen(activeColor,1.25));p.drawLine(from,to);
            p.setPen(QPen(ink,1.5));p.setBrush(hot?activeColor:pathColor);
            p.drawEllipse(to,4.7,4.7);
        };
        auto outline=[&](const QPainterPath &path) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(ui::alpha(ink,172),2.7));p.drawPath(path);
            p.setPen(QPen(pathColor,1.12));p.drawPath(path);
        };
        if (mode==Mode::Pen && !pen.isEmpty()) {
            QVector<QPointF> avoid;
            outline(view.map(Contour{pen}.path()));
            for (int i=0;i<pen.size();++i) {
                const auto &n=pen.at(i);
                const auto pt=view.map(n.p);
                avoid<<pt<<view.map(n.in)<<view.map(n.out);
                if (!i || i==pen.size()-1) {
                    tangent(pt,view.map(n.in),false);
                    tangent(pt,view.map(n.out),true);
                }
                marker(pt,i==pen.size()-1);
            }
            if (!draft && pen.size()>=2)
                bar.draw(p,view.map(pen.last().p),{"Finish","Close"},avoid);
        } else if (drag==Drag::Draw && validDraft()) {
            const auto &v=rowData().vectorArt->shapes;
            if (v.size()>count()) outline(view.map(v.last().path));
        } else if (active() && !creating()) {
            const auto &v=rowData();
            if (morph && ghost->isChecked()) {
                int before=-1,after=-1;
                for (int f:morphFrames(s.graphicRow().morph)) {
                    if (f<frame()) before=f;
                    else if (f>frame()) {after=f;break;}
                }
                for (int f:{before,after}) {
                    if (f<0) continue;
                    p.setBrush(Qt::NoBrush);
                    p.setPen(QPen(QColor(f<frame()?"#c6ff8bac":"#c57caaff"),1.4,Qt::DashLine));
                    p.drawPath(view.map(posed(s.graphicRow(),f)));
                }
            }
            const auto path=posed(v,frame());
            QVector<QPointF> avoid;
            outline(view.map(path));
            auto point=[&](int i){return view.map(QPointF(path.elementAt(i)));};
            for (const auto &c:contours(shape().path)) for (const auto &n:c.nodes) {
                const auto pt=point(n.anchor);
                avoid<<pt;
                if (selected.contains(n.anchor) || selected.contains(n.incoming) || selected.contains(n.outgoing)) {
                    for (int j:{n.incoming,n.outgoing}) if (j>=0) {avoid<<point(j);tangent(pt,point(j),selected.contains(j));}
                }
                marker(pt,selected.contains(n.anchor),v.morph.contains({index,n.anchor}));
            }
            if (!draft && mode==Mode::Select && !selected.isEmpty()) {
                const auto at=point(*std::min_element(selected.cbegin(),selected.cend()));
                bar.draw(p,at,morph ? QStringList{QString("Key selection (%1)").arg(selected.size()),"Key path","More"}
                                     : QStringList{"Smooth","Corner","Handles","More"},avoid);
            }
        }
        p.restore();
    }
    bool keyboard(int code,Qt::KeyboardModifiers mods) {
        if (!editable() || drag!=Drag::None || (mods & (Qt::ControlModifier|Qt::MetaModifier))) return false;
        if (code==Qt::Key_Backspace || code==Qt::Key_Delete) {
            if (morph) eraseKeys(false);
            else if (mode==Mode::Pen && !pen.isEmpty()) {
                if (pen.size()==1) clearPen();
                else if (extending && active()) {
                    pen.removeLast();
                    if (pen.size()>1) {
                        if (begin()) {add(Contour{pen}.path());apply();}
                    } else {
                        if (!prefix.isEmpty()) {
                            edit([&](Layer &v){v.vectorArt->shapes[index].path=prefix;});
                        } else {
                            edit([&](Layer &v){v.vectorArt->shapes.removeAt(index);},std::min(index,count()-2));
                        }
                        extending=false;
                    }
                }
                sync();repaint();
            } else if (active() && !creating()) {
                if (selected.isEmpty()) removePath();else modify(Modify::Delete);
            }
            return true;
        }
        if (code==Qt::Key_Return || code==Qt::Key_Enter) {
            if (mode!=Mode::Pen) return false;
            finishPen(false);
            return true;
        }
        if (creating()) return false;
        QPointF d;
        if (code==Qt::Key_Left) d.setX(-1);
        else if (code==Qt::Key_Right) d.setX(1);
        else if (code==Qt::Key_Up) d.setY(-1);
        else if (code==Qt::Key_Down) d.setY(1);
        else return false;
        offset(d*(mods.testFlag(Qt::ShiftModifier)?10:1));
        return true;
    }

    void refreshPosition() {
        const bool single=active() && selected.size()==1 && !creating();
        const auto n=selected.size();
        position->setText(single?"POINT":n>1 ? QString("%1 SELECTED").arg(n):"POINTS");
        precision->setEnabled(single);
        coordinates->setVisible(single && precision->isChecked());
        x->setEnabled(single);y->setEnabled(single);
        if (single) {
            const auto id=*selected.cbegin();
            const auto path=posed(rowData(),frame());
            if (id>=0 && id<path.elementCount()) {
                const QSignalBlocker blockX(x),blockY(y);
                const auto p=path.elementAt(id);
                x->setValue(p.x);y->setValue(p.y);
                return;
            }
        }
        x->clear();y->clear();
    }
    void sync() {
        if (updating || committing) return;
        QScopedValueRollback<bool> guard(updating,true);
        const bool changed=layer!=s.graphicRow().id || scene!=doc().activeScene;
        const bool external=revision!=s.version || changed || lastFrame!=s.target.frame;
        if (external) {
            if (draft) {clearDrag();repaint();}
            clearPen();
            compound->setChecked(false);
            revision=s.version;
            lastFrame=s.target.frame;
        }
        if (!s.graphicRow().morph.isEmpty()) morph=true;
        if (changed || !active()) {
            layer=s.graphicRow().id;
            scene=doc().activeScene;
            index=count()-1;
            if (morph && !s.graphicRow().morph.isEmpty()) index=s.graphicRow().morph.firstKey().first;
            selectAnchor();
            if (changed) mode=(count() || morph) ? Mode::Select:Mode::Pen;
        }
        if (morph) mode=Mode::Select;
        if (active()) selected.removeIf([&](int id){return id<0 || id>=shape().path.elementCount();});
        else selected.clear();
        int shown=0;
        for (int i=0;i<doc().layers.size();++i) {
            const auto &v=doc().layers.at(i);
            if (!v.vectorArt || stackHidden(doc().layers,i)) continue;
            if (shown>=layers->count()) layers->addItem(v.name,i);
            else {
                if (layers->itemText(shown)!=v.name) layers->setItemText(shown,v.name);
                if (layers->itemData(shown).toInt()!=i) layers->setItemData(shown,i);
            }
            ++shown;
        }
        while (layers->count()>shown) layers->removeItem(shown);
        layers->setCurrentIndex(layers->findData(s.target.row));
        pathNumber->setRange(count()?1:0,count());
        pathNumber->setSuffix(QString(" / %1").arg(count()));
        pathNumber->setValue(index+1);
        prevPath->setEnabled(index>0);
        nextPath->setEnabled(index+1<count());
        pathNumber->setEnabled(count()>0);
        title->setText(morph?"MORPH PATHS":"VECTOR PATHS");
        morphTab->setChecked(morph);
        morphTab->setEnabled(count()>0);
        pathTab->setChecked(!morph);
        pathTab->setEnabled(s.graphicRow().vectorArt && s.graphicRow().morph.isEmpty());
        pathTab->setToolTip(s.graphicRow().morph.isEmpty() ? "Edit path geometry" :
                            "Freeze the animation before changing the point count");
        eye->setEnabled(bool(s.graphicRow().vectorArt));
        const bool can=editable();
        geometry->setEnabled(can);
        geometry->setVisible(s.graphicRow().vectorArt.has_value());
        drawing->setVisible(!morph);
        timing->setVisible(morph);
        points->setVisible(active() && !creating());
        nodeTools->setVisible(!morph);
        penTools->setVisible(mode==Mode::Pen);
        rounding->setVisible(mode==Mode::Box);
        for (int i=0;i<int(tools.size());++i) tools[i]->setChecked(i==int(mode));
        const bool canSplit=active() && shape().hiddenSegments.isEmpty();
        tools[int(Mode::Add)]->setEnabled(canSplit);
        compound->setEnabled(active() && pen.isEmpty());
        finish->setEnabled(pen.size()>=2);
        closePen->setEnabled(pen.size()>=2);
        closePath->setEnabled(canSplit);
        const bool hasPoints=active() && !selected.isEmpty();
        smooth->setEnabled(hasPoints);corner->setEnabled(hasPoints);deleteNode->setEnabled(hasPoints && canSplit);
        up->setEnabled(index>=0 && index+1<count());
        downOrder->setEnabled(index>0);
        duplicate->setEnabled(active() && count()<MaxVectorShapes);
        remove->setEnabled(active());
        refreshPosition();

        style->setVisible(active() || creating());
        paint->setEnabled(active() && !creating());
        const auto &v=styled();
        width->setValue(v.width);
        alignment->setCurrentIndex(v.alignment);
        trimStart.sync(v.trimStart,frame(),!editingBrush());
        trimEnd.sync(v.trimEnd,frame(),!editingBrush());
        cornerSize.sync(v.corners,frame(),!editingBrush());
        restoreCuts->setVisible(!editingBrush() && !v.hiddenSegments.isEmpty());
        weight->setMaximum(std::max(640,qRound(v.width*10)));
        weight->setValue(qRound(v.width*10));
        caps->setCurrentIndex(v.cap==Qt::RoundCap?0:v.cap==Qt::FlatCap?1:2);
        joins->setCurrentIndex(v.join==Qt::RoundJoin?0:v.join==Qt::BevelJoin?1:2);
        if (morph) {
            const auto frames=morphFrames(s.graphicRow().morph);
            const bool here=frames.contains(frame());
            first->setEnabled(!frames.isEmpty() && frames.first()<frame());
            next->setEnabled(!frames.isEmpty() && frames.last()>frame());
            freeze->setEnabled(!frames.isEmpty());
            scopeHint->setText(QString("Delete clears frame %1 across all paths. Freeze keeps this pose and removes all %2 poses on this layer.").arg(frame()+1).arg(frames.size()));
            summary->setText(QString("%1 poses  ·  %2 tracks").arg(frames.size()).arg(s.graphicRow().morph.size()));
            key->setEnabled(hasPoints);
            all->setEnabled(active());
            const bool hasKey=keyed();
            key->setIcon(workspaceIcon(hasKey?Glyph::Keyed:Glyph::Key,hasKey?pathColor:QColor(ui::text)));
            key->setText(hasKey?"Remove key":"Add key");
            curve->setEnabled(hasPoints);
            inlineCurve->hide();
            for (int i:targets()) {
                const auto it=s.graphicRow().morph.constFind({index,i});
                if (it!=s.graphicRow().morph.cend() && it->contains(frame())) {
                    ease=it->value(frame()).ease;
                    inlineCurve->showKey(ease,it->value(frame()).curve);break;
                }
            }
            curve->setCurrentIndex(int(ease));
            destination->setRange(1,std::max(doc().extent(),frame()+1));
            if (external) destination->setValue(frame()+1);
            destination->setEnabled(here);
            movePose->setEnabled(here && !frames.contains(destination->value()-1));
            drop->setEnabled(here);
        }
        QString msg;
        if (!s.graphicRow().vectorArt) msg="Select a vector layer.";
        else if (s.targetLocked()) msg="Unlock this layer or its parent to edit.";
        else if (!s.graphicVisible()) msg="Show this layer and its parents to edit.";
        else if (!s.atSource()) msg=frameEditWarning(doc(),s.target.row,s.target.frame);
        else if (deformed()) msg="Edit the undeformed source before binding.";
        else if (!can) msg="Restore a nonzero layer scale.";
        else if (s.graphicRow().reveal.at(frame())==0) msg="The reveal hides the artwork here.";
        else if (mode==Mode::Pen) msg=pen.isEmpty()?"Click to place a point. Drag to curve.":
            "Return to finish. Click the first point to close.";
        else if (mode==Mode::Add) msg="Click an edge to add an anchor.";
        else if (!v.gradient && !v.fill.alpha() && (v.width==0 || !v.stroke.alpha())) msg="No visible fill or stroke.";
        status->setText(msg);
        status->setVisible(!msg.isEmpty());
    }

    void buildTools(QVBoxLayout *box) {
        auto *toolsRow=row(section(box,drawing));
        const QStringList ids={"Select","Pen","Pencil","Box","Ellipse","Star","AddNode"};
        const QStringList hints={"Select and drag paths, anchors or handles. Shift-click to select more.",
            "Pen · Click for corners or drag for Bézier handles","Pencil · Draw a freehand curve",
            "Rectangle · Hold Shift for a square","Ellipse · Hold Shift for a circle",
            "Star · Hold Shift for even proportions","Insert an anchor on a path"};
        for (int i=0;i<ids.size();++i) {
            auto *b=tools[i]=icon(toolsRow,"path"+ids[i],Glyph::Path,hints[i]);
            b->setIcon(toolIcon(Mode(i)));
            b->setCheckable(true);
            connect(b,&QPushButton::clicked,&ui,[this,i]{choose(Mode(i));});
        }
        auto *penRow=row(section(box,penTools));
        compound=textButton(penRow,"pathCompound","Subpath","Add a contour to this path using odd-even fill");
        compound->setCheckable(true);
        finish=textButton(penRow,"pathFinish","Finish","Finish an open curve  ·  Return");
        closePen=textButton(penRow,"pathClose","Close","Join both ends of the curve");
        connect(compound,&QPushButton::clicked,&ui,[this]{sync();});
        connect(finish,&QPushButton::clicked,&ui,[this]{finishPen(false);});
        connect(closePen,&QPushButton::clicked,&ui,[this]{finishPen(true);});
        auto *roundRow=row(section(box,rounding));
        roundRow->addWidget(new QLabel("Radius"));
        radius=field<QDoubleSpinBox>(roundRow,"pathRadius","Rectangle corner radius");
        radius->setRange(0,4096);
        radius->setSuffix(" px");
        auto *pointBox=section(box,points);
        auto *modes=row(pointBox);
        pointMode=new QButtonGroup(&ui);
        for (const QString &name:QStringList{"Replace","Add","Subtract"}) {
            auto *option=textButton(modes,"point"+name,name,name+" point selection");
            option->setCheckable(true);
            option->setFixedHeight(38);
            pointMode->addButton(option,pointMode->buttons().size());
        }
        pointMode->button(0)->setChecked(true);
        connect(pointMode,&QButtonGroup::idClicked,&ui,[this](int id){
            if (id==0 && selected.size()>1) {
                selected.clear();
                sync();repaint();
            }
        });
        auto *detail=row(pointBox);
        position=heading(detail,"POINT");
        precision=textButton(detail,"pointPrecision","X / Y","Edit the selected point's coordinates");
        precision->setCheckable(true);
        precision->setFixedHeight(36);
        auto *xy=row(section(pointBox,coordinates));
        connect(precision,&QPushButton::toggled,&ui,[this]{refreshPosition();});
        x=field<QDoubleSpinBox>(xy,"pathX","X in layer coordinates");
        y=field<QDoubleSpinBox>(xy,"pathY","Y in layer coordinates");
        for (auto *spin:{x,y}) {
            spin->setRange(-HandleLimit,HandleLimit);
            spin->setPrefix(spin==x?"X   ":"Y   ");
            connect(spin,&QDoubleSpinBox::valueChanged,&ui,[this,spin](double value){
                if (updating || !active() || selected.size()!=1) return;
                const QPointF pos=posed(s.graphicRow(),frame()).elementAt(*selected.cbegin());
                offset(spin==x ? QPointF(value-pos.x(),0):QPointF(0,value-pos.y()));
            });
        }
        links=choice(pointBox,"pathHandles","Bézier handle constraint. Option to move one handle.",
                     {"Free handles","Aligned handles","Mirrored handles"});
        links->setCurrentIndex(1);
        auto *modifyBox=section(pointBox,nodeTools);
        auto *bar=row(modifyBox);
        smooth=textButton(bar,"pathSmooth","Smooth","Smooth the selected anchors");
        corner=textButton(bar,"pathCorner","Corner","Remove handles from the selected anchors");
        deleteNode=icon(bar,"pathDeleteNode",Glyph::Minus,"Remove selected points");
        closePath=icon(bar,"pathToggle",Glyph::Loop,"Open or close the contour");
        connect(smooth,&QPushButton::clicked,&ui,[this]{modify(Modify::Smooth);});
        connect(corner,&QPushButton::clicked,&ui,[this]{modify(Modify::Corner);});
        connect(deleteNode,&QPushButton::clicked,&ui,[this]{modify(Modify::Delete);});
        connect(closePath,&QPushButton::clicked,&ui,[this]{modify(Modify::Toggle);});

        auto *order=row(modifyBox);
        up=icon(order,"pathUp",Glyph::Up,"Bring forward");
        downOrder=icon(order,"pathDown",Glyph::Down,"Send backward");
        order->addStretch();
        duplicate=icon(order,"pathDuplicate",Glyph::Duplicate,"Duplicate path");
        remove=icon(order,"pathRemove",Glyph::Trash,"Remove path");
        connect(up,&QPushButton::clicked,&ui,[this]{raisePath(1);});
        connect(downOrder,&QPushButton::clicked,&ui,[this]{raisePath(-1);});
        connect(duplicate,&QPushButton::clicked,&ui,[this]{copyPath();});
        connect(remove,&QPushButton::clicked,&ui,[this]{removePath();});
    }
    void buildTiming(QVBoxLayout *box) {
        auto *column=section(box,timing);
        auto *caption=row(column);
        summary=heading(caption,{});
        caption->addStretch();
        ghost=icon(caption,"morphGhost",Glyph::Onion,"Previous and next poses");
        ghost->setCheckable(true);
        ghost->setChecked(true);
        connect(ghost,&QPushButton::clicked,&ui,[this]{repaint();});
        auto *bar=row(column);
        first=icon(bar,"morphPrevious",Glyph::Previous,"Previous pose");
        key=textButton(bar,"morphKey","Add key","Toggle selected point keys");
        all=icon(bar,"morphAll",Glyph::KeyAll,"Key all anchors and handles on this path");
        next=icon(bar,"morphNext",Glyph::Next,"Next pose");
        connect(first,&QPushButton::clicked,&ui,[this]{jump(-1);});
        connect(next,&QPushButton::clicked,&ui,[this]{jump(1);});
        connect(key,&QPushButton::clicked,&ui,[this]{toggle();});
        connect(all,&QPushButton::clicked,&ui,[this]{setKey(true);});
        auto *easing=row(column);
        easing->addWidget(new QLabel("Easing"));
        QStringList names;
        for (int i=0;i<int(Ease::Count);++i) names.append(easeName(Ease(i)));
        curve=choice(easing,"morphEase","Outgoing easing for selected keys",names);
        connect(curve,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (updating || i<0) return;
            ease=Ease(i);
            if (!keyed()) return;
            const auto ids=targets();
            edit([&](Layer &v){
                for (int id:ids) {
                    auto it=v.morph.find({index,id});
                    if (it!=v.morph.end() && it->contains(frame())) (*it)[frame()].ease=ease;
                }
            });
        });
        inlineCurve=new InlineCurve(column,"morphInlineCurve");
        inlineCurve->changed=[this](EaseCurve c) {
            if (updating || !keyed()) return;
            const auto ids=targets();
            edit([&](Layer &v){
                for (int id:ids) {
                    auto it=v.morph.find({index,id});
                    if (it!=v.morph.end() && it->contains(frame())) (*it)[frame()].curve=c;
                }
            });
        };
        auto *time=row(column);
        destination=field<QSpinBox>(time,"morphDestination","Destination frame for this layer pose");
        destination->setPrefix("F  ");
        movePose=textButton(time,"morphMove","Move pose","Move all keys on this frame to an empty frame");
        scope=new QPushButton("More · Layer actions");
        scope->setObjectName("morphScope");scope->setCheckable(true);
        column->addWidget(scope);
        auto *actions=section(column,scopeActions);
        scopeHint=new QLabel;
        scopeHint->setWordWrap(true);
        actions->addWidget(scopeHint);
        drop=new QPushButton("Delete pose on this frame");
        drop->setObjectName("morphDelete");
        actions->addWidget(drop);
        scopeActions->hide();
        connect(scope,&QPushButton::toggled,scopeActions,&QWidget::setVisible);
        connect(destination,&QSpinBox::valueChanged,&ui,[this]{if (!updating) sync();});
        connect(movePose,&QPushButton::clicked,&ui,[this]{retime();});
        connect(drop,&QPushButton::clicked,&ui,[this]{eraseKeys(true);});
        freeze=new QPushButton("Freeze at this frame");
        freeze->setObjectName("morphFreeze");
        freeze->setToolTip("Keep this pose and clear all morph keys on the layer. Undo restores the animation.");
        actions->addWidget(freeze);
        auto *cancelScope=new QPushButton("Cancel");
        cancelScope->setObjectName("morphCancelScope");actions->addWidget(cancelScope);
        connect(cancelScope,&QPushButton::clicked,&ui,[this]{scope->setChecked(false);});
        connect(freeze,&QPushButton::clicked,&ui,[this]{scope->setChecked(false);});
        connect(drop,&QPushButton::clicked,&ui,[this]{scope->setChecked(false);});
        connect(freeze,&QPushButton::clicked,&ui,[this]{freezeAtFrame();});
    }

    bool editingBrush() const {
        return !active() || (creating() && !extending && !compound->isChecked());
    }
    template<class Fn> void changeStyle(Fn fn) {
        if (updating || !editable()) return;
        if (editingBrush()) {fn(brush);sync();return;}
        edit([&](Layer &v){fn(v.vectorArt->shapes[index]);});
    }
    void buildStyle(QVBoxLayout *box) {
        snapAnchors=new QCheckBox("Snap to visible path anchors");
        snapAnchors->setObjectName("pathSnapAnchors");
        box->addWidget(snapAnchors);
        auto *column=section(box,style);
        auto *bar=row(column);
        bar->addWidget(new QLabel("Stroke width"));
        weight=makePropertySlider();
        weight->setObjectName("pathWeight");
        weight->setAccessibleName("Stroke width");
        weight->setRange(0,640);
        bar->addWidget(weight,1);
        width=field<QDoubleSpinBox>(bar,"pathWidth","Stroke width");
        styleSliderValue(width,84);
        bar->setStretchFactor(width,0);
        width->setRange(0,MaxBrushSize);
        width->setSuffix(" px");
        width->setSingleStep(.5);
        connect(width,&QDoubleSpinBox::valueChanged,&ui,[this](double px){
            changeStyle([&](VectorShape &v){v.width=px;});
        });
        connect(weight,&QSlider::sliderPressed,&ui,[this]{
            if (!updating && !editingBrush()) begin(Drag::Width);
        });
        connect(weight,&QSlider::valueChanged,&ui,[this](int value){
            if (updating) return;
            const auto px=value/10.;
            if (drag==Drag::Width && validDraft()) {
                target().width=px;
                const QSignalBlocker block(width);
                width->setValue(px);
                repaint();
            } else changeStyle([&](VectorShape &v){v.width=px;});
        });
        connect(weight,&QSlider::sliderReleased,&ui,[this]{if (drag==Drag::Width) apply();});
        auto *details=row(column);
        caps=choice(details,"pathCap","Stroke cap",{"Round cap","Flat cap","Square cap"});
        joins=choice(details,"pathJoin","Stroke join",{"Round join","Bevel join","Miter join"});
        connect(caps,&QComboBox::currentIndexChanged,&ui,[this](int i){
            changeStyle([&](VectorShape &v){v.cap=i==0?Qt::RoundCap:i==1?Qt::FlatCap:Qt::SquareCap;});
        });
        connect(joins,&QComboBox::currentIndexChanged,&ui,[this](int i){
            changeStyle([&](VectorShape &v){v.join=i==0?Qt::RoundJoin:i==1?Qt::BevelJoin:Qt::MiterJoin;});
        });
        alignment=choice(row(column),"pathAlignment","Closed stroke alignment",{"Center","Inside","Outside"});
        connect(alignment,&QComboBox::currentIndexChanged,&ui,[this](int i){
            changeStyle([&](VectorShape &v){v.alignment=i;});
        });
        auto *detailsToggle=textButton(row(column),"pathTrimDetails","Trim && corners","Show trim and corner values");
        detailsToggle->setCheckable(true);
        detailsToggle->setFixedHeight(36);
        QWidget *trimBox;
        auto *trimColumn=section(column,trimBox);
        trimBox->hide();
        connect(detailsToggle,&QPushButton::toggled,trimBox,&QWidget::setVisible);
        auto bind=[this,trimColumn](StyleControl &control,QString id,QString name,Track VectorShape::*member){
            control.build(row(trimColumn),id,name,[this,member](bool toggle,double value){
                changeStyle([&](VectorShape &v){StyleControl::set(v.*member,frame(),toggle,value);});
            },member==&VectorShape::corners);
            penValue(control.value);
            control.value->setFixedHeight(36);
            QObject::connect(control.timing,&QPushButton::clicked,&ui,[this,name]{
                if (ui.propertyRequested) ui.propertyRequested(QString("Path %1 · ").arg(index+1)+name);
            });
        };
        bind(trimStart,"pathTrimStart","Trim start",&VectorShape::trimStart);
        bind(trimEnd,"pathTrimEnd","Trim end",&VectorShape::trimEnd);
        bind(cornerSize,"pathCorners","Corners",&VectorShape::corners);
        restoreCuts=new QPushButton("Restore cuts");
        restoreCuts->setObjectName("pathRestoreCuts");
        restoreCuts->setToolTip("Reveal all erased sections of this stroke and keep its point animation.");
        column->addWidget(restoreCuts);
        connect(restoreCuts,&QPushButton::clicked,&ui,[this]{
            changeStyle([](VectorShape &v){v.hiddenSegments.clear();});
        });
        paint=new QPushButton("Fill, stroke && gradient");
        paint->setIcon(workspaceIcon(Glyph::Gradient));
        paint->setObjectName("pathStyle");
        column->addWidget(paint);
        connect(paint,&QPushButton::clicked,&ui,[this]{
            if (active() && ui.gradientRequested) ui.gradientRequested(index);
        });
    }

    explicit Panel(LivePaths &owner,Session &session):ui(owner),s(session) {
        ui.setObjectName("livePaths");
        auto *outer=new QVBoxLayout(&ui);
        outer->setContentsMargins(10,7,10,8);
        outer->setSpacing(6);
        auto *header=row(outer);
        title=heading(header,"VECTOR PATHS");
        header->addStretch();
        eye=icon(header,"pathEye",Glyph::Eye,"Show points and controls");
        eye->setCheckable(true);
        eye->setChecked(true);
        connect(eye,&QPushButton::toggled,&ui,[this]{
            eye->setIcon(workspaceIcon(eye->isChecked()?Glyph::Eye:Glyph::EyeOff));
            repaint();
        });
        auto *exit=icon(header,"pathsClose",Glyph::Close,"Close path inspector");
        connect(exit,&QPushButton::clicked,&ui,[this]{if (ui.closeRequested) ui.closeRequested();});
        layers=choice(outer,"pathLayer","Vector layer",{});
        layers->setPlaceholderText("Choose a vector layer");
        connect(layers,&QComboBox::activated,&ui,[this](int i){
            if (!updating && i>=0 && ui.chooseRow) ui.chooseRow(layers->itemData(i).toInt());
        });
        auto *tabs=row(outer);
        pathTab=textButton(tabs,"pathEdit","Edit","Edit path geometry");
        morphTab=textButton(tabs,"pathMorph","Morph","Animate path points at the current frame");
        pathTab->setIcon(workspaceIcon(Glyph::Path));
        morphTab->setIcon(workspaceIcon(Glyph::Morph));
        pathTab->setCheckable(true);
        morphTab->setCheckable(true);
        connect(pathTab,&QPushButton::clicked,&ui,[this]{switchMode(false);});
        connect(morphTab,&QPushButton::clicked,&ui,[this]{switchMode(true);});
        auto *bar=row(outer);
        bar->addWidget(new QLabel("Path"));
        prevPath=icon(bar,"pathPrevious",Glyph::Left,"Previous path");
        pathNumber=field<QSpinBox>(bar,"pathIndex","Path number");
        nextPath=icon(bar,"pathNext",Glyph::Right,"Next path");
        connect(prevPath,&QPushButton::clicked,&ui,[this]{select(index-1);});
        connect(nextPath,&QPushButton::clicked,&ui,[this]{select(index+1);});
        connect(pathNumber,&QSpinBox::valueChanged,&ui,[this](int i){if (!updating) select(i-1);});
        auto *scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setMinimumHeight(112);
        outer->addWidget(scroll,1);
        geometry=new QWidget;
        auto *box=new QVBoxLayout(geometry);
        box->setContentsMargins(0,4,4,2);
        box->setSpacing(8);
        buildTools(box);
        buildTiming(box);
        buildStyle(box);
        box->addStretch();
        scroll->setWidget(geometry);
        status=new QLabel;
        status->setWordWrap(true);
        status->setStyleSheet(ui::style("color:@muted;padding:4px;font-size:11px;"));
        outer->addWidget(status);
        sync();
    }
};

LivePaths::LivePaths(Session &session,QWidget *parent)
    : CanvasInspector(parent),panel(std::make_unique<Panel>(*this,session)) {}
LivePaths::~LivePaths()=default;
void LivePaths::setInk(QColor c) {if (c.isValid()) panel->inkColor=c;}
void LivePaths::open(bool morph,bool drawing) {
    auto &p=*panel;
    p.clearDrag();
    p.clearPen();
    p.layer=-1;
    p.morph=morph;
    p.brush=VectorShape{};
    p.brush.stroke=p.inkColor;
    p.brush.width=std::clamp(std::min(p.doc().size.width(),p.doc().size.height())/120.,1.,12.);
    p.links->setCurrentIndex(morph || !p.s.graphicRow().morph.isEmpty()?0:1);
    p.eye->setChecked(true);
    p.eye->setIcon(workspaceIcon(Glyph::Eye));
    p.sync();
    if (drawing && !p.morph) p.choose(Mode::Pen);
    p.repaint();
}
bool LivePaths::morphing() const {return panel->morph;}
void LivePaths::sync() {panel->sync();}
void LivePaths::overlay(QPainter &p,const QTransform &view) const {panel->draw(p,view);}
bool LivePaths::press(QPointF point,const QTransform &view,Qt::KeyboardModifiers mods) {
    return panel->press(point,view,mods);
}
void LivePaths::move(QPointF point,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
    panel->move(point,view,mods,final);
}
bool LivePaths::cancel() {return panel->cancel();}
bool LivePaths::keyPress(int code,Qt::KeyboardModifiers mods) {return panel->keyboard(code,mods);}
bool LivePaths::toggleKey() {return panel->toggle();}
bool LivePaths::jumpKey(int dir) {return panel->jump(dir);}
Qt::CursorShape LivePaths::cursorAt(QPointF p,const QTransform &view) const {
    if (!panel->editable()) return Qt::ArrowCursor;
    if (panel->bar.hit(p)>=0) return Qt::PointingHandCursor;
    if (panel->mode!=Mode::Select) return Qt::CrossCursor;
    if (panel->drag!=Drag::None) return Qt::ClosedHandCursor;
    return panel->hit(p,panel->matrix(view))>=0 ? Qt::OpenHandCursor:Qt::ArrowCursor;
}
}
