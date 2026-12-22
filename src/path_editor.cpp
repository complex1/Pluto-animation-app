#include "path_editor.h"
#include "brush.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
const QColor violet("#bfabff"),mint("#77e3cc"),ink("#1d202b");
enum class Tool { Select, Pen, Pencil, Box, Ellipse, Star, Gradient };
enum class Drag { None, Pan, Add, Pen, Nodes, Path, Incoming, Outgoing, Gradient, First, Last };
enum class Handles { Free, Aligned, Mirrored };

// Keep the joined ends of a closed contour as a single editable node.
// Rebuild only on a geometry edit so untouched SVG curves remain exact.
struct Node {
    QPointF p, in=p, out=p;
    void shift(QPointF delta) { p+=delta; in+=delta; out+=delta; }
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
    QVector<Contour> result;
    for (int i=0;i<path.elementCount();++i) {
        const auto e=path.elementAt(i);
        if (e.isMoveTo()) result.append(Contour{});
        if (result.isEmpty()) continue;
        auto &nodes=result.last().nodes;
        if (e.isCurveTo() && i+2<path.elementCount() && !nodes.isEmpty()) {
            nodes.last().out=e;
            nodes.append(Node{path.elementAt(i+2),path.elementAt(i+1)});
            i+=2;
        } else if (e.isMoveTo() || e.isLineTo()) nodes.append(Node{e});
    }
    for (auto &c : result) {
        auto &v=c.nodes;
        if (v.size()>1 && v.first().p==v.last().p) {
            c.closed=true;
            v.first().in=v.last().in;
            v.removeLast();
        }
    }
    return result;
}
using Index=QPair<int,int>;
void setHandle(Node &node,bool outgoing,QPointF at,Handles mode) {
    auto &handle=outgoing ? node.out : node.in;
    auto &other=outgoing ? node.in : node.out;
    handle=at;
    if (mode==Handles::Free) return;
    const auto d=node.p-at;
    const double length=QLineF(node.p,at).length();
    if (mode==Handles::Mirrored) other=node.p+d;
    else if (length>0) other=node.p+d*(QLineF(other,node.p).length()/length);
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
Gradient defaultGradient(const VectorShape &shape,bool radial,bool conical=false) {
    auto box=shape.path.boundingRect();
    if (box.width()<1) box.adjust(-8,0,8,0);
    auto from=box.center(),to=from;
    if (!radial && !conical) from.setX(box.left());
    to.setX(box.right());
    Gradient g{radial,from,to,shape.fill.alpha() ? shape.fill : violet,mint};
    g.conical=conical;
    return g;
}

struct Snapshot {
    VectorArt art;
    int index=-1;
};
class Board final : public QWidget {
    QSize page;
    QImage backdrop;
    QBrush checks;
    QPointF pan,down,anchor,lastMouse;
    double zoom=1;
    bool space=false;
    Snapshot before;
    QVector<Snapshot> undo,redo;
    QVector<Contour> geometry;
    Index dragged;
    QVector<QPointF> samples;
    QVector<Node> pen,undone;
    bool append=false;
    VectorShape draft;
    Drag drag=Drag::None;

    double scale() const {
        return zoom*std::min((width()-36.)/page.width(),(height()-36.)/page.height());
    }
    QTransform view() const {
        QTransform t;
        t.translate(width()*.5+pan.x(),height()*.5+pan.y());
        t.scale(scale(),scale());
        return t.translate(-page.width()*.5,-page.height()*.5);
    }
    QPointF local(QPointF point) const { return view().inverted().map(point); }
    bool near(QPointF a,QPointF b,double pixels=7) const { return QLineF(a,b).length()*scale()<pixels; }
    int hitPath(QPointF at) const {
        const auto &shapes=state.art.shapes;
        for (int i=int(shapes.size())-1;i>=0;--i) {
            const auto &shape=shapes[i];
            if ((shape.fill.alpha() || shape.gradient) && shape.path.contains(at)) return i;
            QPainterPathStroker test;
            test.setWidth(std::max(12./scale(),shape.width+6./scale()));
            if (test.createStroke(shape.path).contains(at)) return i;
        }
        return -1;
    }
    void sync() { update(); if (changed) changed(); }
    void keepValidSelection() {
        if (!selected()) { nodes.clear(); return; }
        if (nodes.isEmpty()) return;
        // Qt coalesces zero-length segments when nodes meet.
        const auto paths=contours(current().path);
        nodes.removeIf([&](const Index &idx) {
            return idx.first>=paths.size() || idx.second>=paths[idx.first].nodes.size();
        });
    }
    void commit() {
        keepValidSelection();
        if (state.art==before.art) return sync();
        if (!state.art.shapes.isEmpty() && !validVector(state.art)) {
            state=before;
            nodes.clear();
            sync();
            warn("That edit exceeds the path, coordinate or layer limits.");
            return;
        }
        if (undo.size()>=64) undo.removeFirst();
        undo.append(before);
        redo.clear();
        sync();
    }
    void add(QPainterPath path) {
        if (path.isEmpty()) return sync();
        before=state;
        if (append && selected()) {
            auto &target=shape().path;
            target.addPath(path);
            target.setFillRule(Qt::OddEvenFill);
        } else {
            auto item=brush;
            item.path=path;
            if (item.gradient) {
                auto gradient=defaultGradient(item,item.gradient->radial,item.gradient->conical);
                item.gradient->start=gradient.start;
                item.gradient->end=gradient.end;
            }
            state.art.shapes.append(item);
            state.index=int(state.art.shapes.size())-1;
        }
        nodes.clear();
        append=false;
        tool=Tool::Select;
        commit();
    }
    void rebuild() {
        QPainterPath path;
        path.setFillRule(shape().path.fillRule());
        for (const auto &c : std::as_const(geometry)) path.addPath(c.path());
        shape().path=path;
    }
    bool insertNode(QPointF at) {
        geometry=contours(current().path);
        double distance=7./scale(),best=0;
        int row=-1,segment=0;
        for (int i=0;i<geometry.size();++i) {
            const auto &c=geometry.at(i);
            const auto &v=c.nodes;
            for (int j=0;j+1<v.size()+int(c.closed);++j) {
                auto a=v[j],b=v[(j+1)%v.size()];
                if (near(a.p,at) || near(b.p,at)) continue;
                const double t=nearest(a,b,at);
                const auto point=split(a,b,t);
                const double d=QLineF(at,point.p).length();
                if (d<distance) {distance=d;best=t;row=i;segment=j;}
            }
        }
        if (row<0) return false;
        before=state;
        auto &v=geometry[row].nodes;
        const auto node=split(v[segment],v[(segment+1)%v.size()],best);
        v.insert(segment+1,node);
        nodes={{row,segment+1}};
        rebuild();
        commit();
        return true;
    }
    bool pickNode(QPointF pos,bool extend) {
        geometry=contours(shape().path);
        for (const Index &index : std::as_const(nodes)) {
            const Node &node=geometry.at(index.first).nodes.at(index.second);
            if (node.in!=node.p && near(node.in,pos)) drag=Drag::Incoming;
            else if (node.out!=node.p && near(node.out,pos)) drag=Drag::Outgoing;
            else continue;
            dragged=index;
            return true;
        }
        for (int i=0;i<geometry.size();++i) {
            const auto &contour=geometry.at(i);
            for (int j=0;j<contour.nodes.size();++j) {
                if (!near(contour.nodes[j].p,pos)) continue;
                const Index idx{i,j};
                if (extend && nodes.contains(idx)) nodes.remove(idx);
                else {
                    if (!extend && !nodes.contains(idx)) nodes.clear();
                    nodes.insert(idx);
                    drag=Drag::Nodes;
                }
                return true;
            }
        }
        return false;
    }
    void drawNodes(QPainter &p,const QVector<Contour> &paths,bool constructing=false) const {
        const auto t=view();
        auto point=[&](QPointF xy,bool active) {
            p.setPen(QPen(active ? ink : QColor("#7056cf"),1.4));
            p.setBrush(active ? violet : Qt::white);
            p.drawRect(QRectF(xy-QPointF(3.4,3.4),QSizeF(6.8,6.8)));
        };
        for (int i=0;i<paths.size();++i) {
            const auto &c=paths[i];
            for (int j=0;j<c.nodes.size();++j) {
                const auto &n=c.nodes[j];
                const auto center=t.map(n.p);
                const bool active=constructing || nodes.contains({i,j});
                if (active) for (auto h : {n.in,n.out}) if (h!=n.p) {
                    const auto pos=t.map(h);
                    p.setPen(QPen(ink,2.8));
                    p.drawLine(center,pos);
                    p.setPen(QPen(mint,1.2));
                    p.drawLine(center,pos);
                    p.setBrush(mint);
                    p.setPen(QPen(ink,1.2));
                    p.drawEllipse(pos,4.,4.);
                }
                point(center,active);
            }
        }
    }
    void move(QPointF screen,Qt::KeyboardModifiers modifiers) {
        const auto at=local(screen);
        if (drag==Drag::Pan) { pan+=screen-lastMouse; lastMouse=screen; }
        else if (drag==Drag::Pen) {
            auto &node=pen.last();
            node.out=near(at,node.p,2) ? node.p : at;
            node.in=node.p*2-node.out;
        } else if (drag==Drag::Add) {
            if (tool==Tool::Pencil) {
                if (!near(samples.last(),at,4) && samples.size()<MaxVectorElements/3) samples.append(at);
                auto stroke=samples;
                if (stroke.last()!=at) stroke.append(at);
                draft.path=freehand(stroke);
            } else {
                auto delta=at-anchor;
                if (modifiers&Qt::ShiftModifier) {
                    const double side=std::max(std::abs(delta.x()),std::abs(delta.y()));
                    delta={std::copysign(side,delta.x()),std::copysign(side,delta.y())};
                }
                const auto box=QRectF(anchor,anchor+delta).normalized();
                draft.path={};
                if (tool==Tool::Box) draft.path.addRoundedRect(box,radius,radius);
                else if (tool==Tool::Ellipse) draft.path.addEllipse(box);
                else draft.path=star(box);
            }
            if (draft.gradient) {
                const auto g=defaultGradient(draft,draft.gradient->radial,draft.gradient->conical);
                draft.gradient->start=g.start;
                draft.gradient->end=g.end;
            }
        } else if (drag==Drag::Path) {
            const auto delta=at-anchor;
            const auto &original=before.art.shapes.at(state.index);
            shape().path=original.path.translated(delta);
            if (shape().gradient) {
                shape().gradient->start=original.gradient->start+delta;
                shape().gradient->end=original.gradient->end+delta;
            }
        } else if (drag==Drag::Nodes) {
            const auto delta=at-local(lastMouse);
            for (auto [i,j] : std::as_const(nodes)) geometry[i].nodes[j].shift(delta);
            lastMouse=screen;
            rebuild();
        } else if (drag==Drag::Incoming || drag==Drag::Outgoing) {
            auto &node=geometry[dragged.first].nodes[dragged.second];
            setHandle(node,drag==Drag::Outgoing,at,(modifiers&Qt::AltModifier) ? Handles::Free : handles);
            rebuild();
        } else if (drag==Drag::Gradient || drag==Drag::First || drag==Drag::Last) {
            auto &g=*shape().gradient;
            if (drag==Drag::First) g.start=at;
            else {
                if (drag==Drag::Gradient) g.start=anchor;
                g.end=at;
            }
        }
        update();
    }
public:
    Snapshot state;
    bool styleOnly=false;
    Tool tool=Tool::Pen;
    Handles handles=Handles::Aligned;
    QSet<Index> nodes;
    VectorShape brush;
    std::optional<Gradient> gradientPreview;
    bool showBackdrop=true;
    double radius=0;
    std::function<void()> changed;
    std::function<void(QString)> warn;

    Board(const VectorArt &art,QSize size,const QImage &reference) : page(size),backdrop(reference) {
        state.art=art;
        setObjectName("pathCanvas");
        setAccessibleName("Vector drawing area");
        setMinimumSize(390,355);
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        brush.stroke=QColor("#342959");
        brush.width=std::clamp(std::min(size.width(),size.height())/120.,1.,12.);
        if (!art.shapes.isEmpty()) {
            tool=Tool::Select;
            state.index=int(art.shapes.size())-1;
            brush=shape();
            brush.path={};
        }
        QPixmap pattern(24,24);
        pattern.fill(QColor("#efeff4"));
        QPainter p(&pattern);
        p.fillRect(0,0,12,12,QColor("#e0e1e9"));
        p.fillRect(12,12,12,12,QColor("#e0e1e9"));
        p.end();
        checks=QBrush(pattern);
    }
    bool selected() const { return state.index>=0 && state.index<state.art.shapes.size(); }
    VectorShape &shape() { return selected() ? state.art.shapes[state.index] : brush; }
    const VectorShape &current() const { return selected() ? state.art.shapes.at(state.index) : brush; }
    bool pending() const { return !pen.isEmpty(); }
    bool canFinish() const { return pen.size()>=2; }
    bool canUndo() const { return pending() || !undo.isEmpty(); }
    bool canRedo() const { return !undone.isEmpty() || (!pending() && !redo.isEmpty()); }
    int percent() const { return qRound(100*scale()); }
    void fit() { zoom=1; pan={}; sync(); }
    void magnify(double factor,QPointF at) {
        if (drag!=Drag::None) return;
        const auto fixed=local(at);
        zoom=std::clamp(factor*zoom,.2,64.);
        pan+=at-view().map(fixed);
        sync();
    }
    void finish(bool closed=false) {
        if (!pending()) return;
        if (canFinish()) {
            Contour contour{pen,closed};
            pen.clear();
            undone.clear();
            add(contour.path());
        } else {
            append=false;
            pen.clear();
            sync();
        }
    }
    void choose(Tool next,bool subpath=false) {
        finish();
        undone.clear();
        nodes.clear();
        append=subpath;
        if (next!=Tool::Select && next!=Tool::Gradient && !append) {
            if (selected()) {
                brush=shape();
                brush.path={};
            }
            state.index=-1;
        }
        tool=next;
        setCursor(tool==Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
        setFocus();
        sync();
    }
    void select(int index) {
        finish();
        if (index<0 || index>=state.art.shapes.size()) return;
        state.index=index;
        choose(Tool::Select);
    }
    void change(const std::function<void(VectorShape &)> &edit) {
        before=state;
        edit(shape());
        commit();
    }
    void order(int offset) {
        if (!selected()) return;
        before=state;
        const int dest=std::clamp(state.index+offset,0,int(state.art.shapes.size())-1);
        state.art.shapes.move(state.index,dest);
        state.index=dest;
        commit();
    }
    void remove() {
        if (!selected()) return;
        before=state;
        state.art.shapes.removeAt(state.index);
        state.index=std::min(state.index,int(state.art.shapes.size())-1);
        nodes.clear();
        tool=Tool::Select;
        commit();
    }
    void duplicate() {
        if (!selected()) return;
        before=state;
        auto copy=shape();
        const QPointF step(12/scale(),12/scale());
        copy.path.translate(step);
        if (copy.gradient) { copy.gradient->start+=step; copy.gradient->end+=step; }
        state.art.shapes.insert(++state.index,copy);
        nodes.clear();
        commit();
    }
    void history(bool back) {
        if (drag!=Drag::None) return;
        if (back && pending()) undone.append(pen.takeLast());
        else if (!back && !undone.isEmpty()) pen.append(undone.takeLast());
        else {
            auto &from=back ? undo : redo;
            auto &to=back ? redo : undo;
            if (from.isEmpty() || pending()) return;
            to.append(state);
            state=from.takeLast();
            nodes.clear();
            undone.clear();
            append=false;
            tool=Tool::Select;
        }
        sync();
    }
    enum class Modify { Smooth, Corner, Delete, Toggle };
    void modify(Modify operation) {
        if (!selected()) return;
        geometry=contours(shape().path);
        if (geometry.isEmpty()) return;
        before=state;
        if (operation==Modify::Toggle) {
            auto &c=nodes.isEmpty() ? geometry.last() : geometry[nodes.cbegin()->first];
            c.closed=!c.closed;
        } else if (operation==Modify::Delete) {
            for (int i=0;i<geometry.size();++i) {
                auto &v=geometry[i].nodes;
                for (int j=int(v.size())-1;j>=0;--j) if (nodes.contains({i,j})) v.removeAt(j);
                if (v.size()<2) v.clear();
            }
        } else for (auto [i,j] : std::as_const(nodes)) {
            auto &c=geometry[i];
            auto &v=c.nodes;
            auto &node=v[j];
            QPointF offset;
            if (operation==Modify::Smooth) {
                const auto prev=j ? v[j-1].p : (c.closed ? v.last().p : node.p);
                const auto next=j+1<v.size() ? v[j+1].p : (c.closed ? v.first().p : node.p);
                offset=(next-prev)/6.;
            }
            node.in=node.p-offset;
            node.out=node.p+offset;
        }
        rebuild();
        if (shape().path.isEmpty()) { state=before; return remove(); }
        if (operation==Modify::Delete || operation==Modify::Toggle) nodes.clear();
        commit();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#12141a"));
        const auto matrix=view();
        const auto frame=matrix.mapRect(QRectF(QPointF{},page));
        p.fillRect(frame,checks);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.save();
        p.setClipRect(frame);
        p.setTransform(matrix);
        if (showBackdrop && !backdrop.isNull()) p.drawImage(QRectF(QPointF{},page),backdrop);
        if (selected() && gradientPreview) {
            auto preview=state.art;
            preview.shapes[state.index].gradient=gradientPreview;
            drawVector(p,preview);
        } else drawVector(p,state.art);
        if (drag==Drag::Add && !draft.path.isEmpty()) drawVector(p,VectorArt{{draft}});
        if (pending()) {
            auto drawing=current();
            drawing.path=Contour{pen}.path();
            if (!drawing.path.isEmpty()) drawVector(p,VectorArt{{drawing}});
        }
        p.restore();
        p.setPen(QPen(QColor("#5a6073"),1));
        p.drawRect(frame);
        if (selected() && (tool==Tool::Select || tool==Tool::Gradient)) {
            const auto &s=current();
            const auto path=matrix.map(s.path);
            p.setPen(QPen(QColor(47,33,91,165),2));
            p.drawPath(path);
            p.setPen(QPen(violet,1,Qt::DashLine));
            p.drawPath(path);
            if (!styleOnly && tool==Tool::Select) drawNodes(p,contours(s.path));
            else if (s.gradient) {
                const auto &g=*s.gradient;
                const auto a=matrix.map(g.start),b=matrix.map(g.end);
                p.setPen(QPen(ink,3));
                p.drawLine(a,b);
                p.setPen(QPen(Qt::white,1));
                p.drawLine(a,b);
                if (g.radial) {
                    p.setPen(QPen(QColor("#7056cf"),1,Qt::DashLine));
                    const double r=QLineF(a,b).length();
                    p.drawEllipse(a,r,r);
                }
                auto handle=[&](QPointF at,QColor c) {
                    p.setPen(QPen(ink,2));
                    p.setBrush(Qt::white);
                    p.drawEllipse(at,7.,7.);
                    p.setPen(Qt::NoPen);
                    p.setBrush(c);
                    p.drawEllipse(at,5.,5.);
                };
                handle(a,g.first);
                handle(b,g.last);
            }
        }
        if (pending()) {
            drawNodes(p,{{pen}},true);
            if (drag==Drag::None) {
                const auto &last=pen.last();
                const auto b=near(local(lastMouse),pen.first().p) ? matrix.map(pen.first().p) : lastMouse;
                QPainterPath wire(matrix.map(last.p));
                wire.cubicTo(matrix.map(last.out),b,b);
                p.setPen(QPen(QColor("#7056cf"),1.25,Qt::DashLine));
                p.setBrush(Qt::NoBrush);
                p.drawPath(wire);
            }
        }
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (drag!=Drag::None) return;
        setFocus();
        down=lastMouse=event->position();
        anchor=local(down);
        if (event->button()==Qt::MiddleButton || (space && event->button()==Qt::LeftButton)) {
            drag=Drag::Pan;
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        if (event->button()!=Qt::LeftButton) return;
        before=state;
        if (tool==Tool::Select) {
            if (styleOnly) {
                const int index=hitPath(anchor);
                if (index>=0) select(index);
                return;
            }
            if (selected() && pickNode(anchor,event->modifiers()&Qt::ShiftModifier)) return sync();
            nodes.clear();
            state.index=hitPath(anchor);
            if (selected()) drag=Drag::Path;
        } else if (tool==Tool::Gradient) {
            if (!selected()) state.index=hitPath(anchor);
            if (!selected()) return;
            drag=Drag::Gradient;
            if (current().gradient) {
                const auto &g=*current().gradient;
                if (near(anchor,g.start)) drag=Drag::First;
                else if (near(anchor,g.end)) drag=Drag::Last;
            } else shape().gradient=defaultGradient(current(),false);
        } else if (tool==Tool::Pen) {
            if (canFinish() && near(anchor,pen.first().p)) return finish(true);
            if (!pen.isEmpty() && near(anchor,pen.last().p,1)) return;
            if (pen.size()>=MaxVectorElements) return warn("Finish this contour before adding more points.");
            undone.clear();
            pen.append(Node{anchor});
            drag=Drag::Pen;
        } else {
            draft=brush;
            samples={anchor};
            drag=Drag::Add;
        }
        sync();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (drag!=Drag::None) move(event->position(),event->modifiers());
        else if (pending()) { lastMouse=event->position(); update(); }
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (drag==Drag::None) return;
        const auto action=drag;
        const bool moved=QLineF(down,event->position()).length()>1;
        if (moved || action==Drag::Pen || action==Drag::Add) move(event->position(),event->modifiers());
        drag=Drag::None;
        if (action==Drag::Pan) {
            setCursor(space ? Qt::OpenHandCursor : tool==Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
        } else if (action==Drag::Add) {
            if (moved) return add(draft.path);
        } else if (action!=Drag::Pen) {
            if (action==Drag::Gradient && !moved && before.index==state.index) state=before;
            return commit();
        }
        sync();
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button()==Qt::LeftButton) {
            if (pending()) return finish();
            if (!styleOnly && tool==Tool::Select && selected() && insertNode(local(event->position()))) return;
        }
        mousePressEvent(event);
    }
    void wheelEvent(QWheelEvent *event) override {
        magnify(std::pow(1.15,event->angleDelta().y()/120.),event->position());
        event->accept();
    }
    void keyPressEvent(QKeyEvent *event) override {
        const auto key=event->key();
        if (key==Qt::Key_Space) {space=true; setCursor(Qt::OpenHandCursor); return;}
        if (key==Qt::Key_Escape) {
            if (drag!=Drag::None) {
                if (drag==Drag::Pen) pen.removeLast();
                else if (drag!=Drag::Pan) { state=before; nodes.clear(); }
                drag=Drag::None;
                return sync();
            }
            if (pending() || append) { pen.clear(); undone.clear(); append=false; return sync(); }
        }
        if (drag!=Drag::None) return;
        if ((key==Qt::Key_Return || key==Qt::Key_Enter) && pending()) return finish();
        if (styleOnly) return QWidget::keyPressEvent(event);
        if (key==Qt::Key_Backspace || key==Qt::Key_Delete) {
            if (pending()) return history(true);
            if (!nodes.isEmpty()) return modify(Modify::Delete);
            return remove();
        }
        if (selected() && event->matches(QKeySequence::SelectAll)) {
            const auto paths=contours(shape().path);
            for (int i=0;i<paths.size();++i)
                for (int j=0;j<paths[i].nodes.size();++j) nodes.insert({i,j});
            return sync();
        }
        QWidget::keyPressEvent(event);
    }
    void keyReleaseEvent(QKeyEvent *event) override {
        if (event->key()!=Qt::Key_Space) return QWidget::keyReleaseEvent(event);
        if (!event->isAutoRepeat()) {
            space=false;
            setCursor(tool==Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
        }
    }
    void focusOutEvent(QFocusEvent *event) override {
        space=false;
        QWidget::focusOutEvent(event);
    }
};

// A drag previews one stop on the board without making a history entry
// for every mouse sample. Only releasing the pointer commits the edit.
class StopRamp final : public QWidget {
    Board *board;
    int index=0, pathIndex=-1;
    double x(double t) const { return 9+t*(width()-18); }
    double position(double pixel) const {
        return std::clamp(std::round((pixel-9)*1000/(width()-18))/1000.,0.,1.);
    }
    void refresh() {
        update();
        if (changed) changed();
    }
    void apply(Gradient g) {
        board->change([&](VectorShape &s){s.gradient=g;});
    }
    void insert(double t) {
        if (count()>=MaxGradientStops) return;
        auto g=gradient();
        const auto stops=g.colors();
        int i=1;
        while (i<stops.size() && stops[i].first<t) ++i;
        if (i>=stops.size()) return;
        const auto &[start,a]=stops[i-1];
        const auto &[end,b]=stops[i];
        if (!(t>start && t<end)) return;
        // Match QGradient's premultiplied interpolation when splitting a ramp.
        const double f=(t-start)/(end-start),u=(1-f)*a.alphaF(),v=f*b.alphaF();
        auto mix=[&](double l,double r){return u+v>0 ? (l*u+r*v)/(u+v) : l*(1-f)+r*f;};
        const auto color=QColor::fromRgbF(mix(a.redF(),b.redF()),mix(a.greenF(),b.greenF()),
                                          mix(a.blueF(),b.blueF()),u+v);
        g.stops.insert(i-1,QGradientStop{t,color});
        index=i;
        apply(g);
    }
    void moveTo(double t,bool preview) {
        if (!interior()) return;
        auto g=gradient();
        const auto stops=g.colors();
        const double lo=std::min(stops[index].first,stops[index-1].first+.001);
        const double hi=std::max(stops[index].first,stops[index+1].first-.001);
        g.stops[index-1].first=std::clamp(t,lo,hi);
        if (!preview) return apply(g);
        board->gradientPreview=g;
        board->update();
        refresh();
    }
public:
    std::function<void()> changed;
    explicit StopRamp(Board *b):board(b) {
        setObjectName("gradientStops");
        setAccessibleName("Gradient color stops");
        setToolTip("Click to add a color. Drag a stop to move it. Left and Right select adjacent stops.");
        setFixedHeight(40);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
    }
    void sync() {
        board->gradientPreview.reset();
        if (pathIndex!=board->state.index || !board->current().gradient) index=0;
        pathIndex=board->state.index;
        if (!board->current().gradient) return;
        index=std::clamp(index,0,count()-1);
        refresh();
    }
    const Gradient &gradient() const {
        return board->gradientPreview ? *board->gradientPreview : *board->current().gradient;
    }
    int count() const {return int(gradient().stops.size())+2;}
    bool interior() const {return index>0 && index<count()-1;}
    QGradientStop current() const {return gradient().colors().at(index);}
    void setPosition(double t) {moveTo(t,false);}
    void setColor(QColor c) {
        auto g=gradient();
        if (!index) g.first=c;
        else if (index==count()-1) g.last=c;
        else g.stops[index-1].second=c;
        apply(g);
    }
    void addStop() {
        const auto stops=gradient().colors();
        auto gap=[&](int i){return stops[i+1].first-stops[i].first;};
        int best=std::min(index,count()-2);
        for (int i=0;i+1<count();++i) if (gap(i)>gap(best)) best=i;
        insert(stops[best].first+gap(best)/2);
    }
    void removeStop() {
        if (!interior()) return;
        auto g=gradient();
        g.stops.removeAt(--index);
        apply(g);
    }
    void reverse() {
        auto g=gradient();
        std::swap(g.first,g.last);
        std::reverse(g.stops.begin(),g.stops.end());
        for (auto &stop:g.stops) stop.first=1.-stop.first;
        index=count()-1-index;
        apply(g);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        if (!board->current().gradient) return;
        QPainter p(this);
        const auto stops=gradient().colors();
        QLinearGradient ramp(x(0),0,x(1),0);
        ramp.setStops(stops);
        const QRectF rect(x(0),2,x(1)-x(0),19);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(rect,4,4);
        p.setClipPath(clip);
        for (int j=0;j<4;++j) for (int i=0;i<width();i+=5)
            p.fillRect(i,2+5*j,5,5,((i/5+j)%2) ? QColor("#9698a5") : QColor("#d6d7e2"));
        p.fillRect(rect,ramp);
        p.setClipping(false);
        p.setPen(hasFocus() ? violet : QColor("#8d91a6"));
        p.drawPath(clip);
        auto handle=[&](int i) {
            const auto &[t,c]=stops[i];
            const auto at=x(t);
            p.setBrush(c);
            QPolygonF poly{{at,21},{at+6,26},{at+6,37},{at-6,37},{at-6,26}};
            p.setPen(QPen(ink,4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolygon(poly);
            p.setPen(QPen(i==index ? Qt::white : QColor("#979bae"),i==index ? 2.4 : 1.25,
                          Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolygon(poly);
        };
        for (int i=0;i<count();++i) if (i!=index) handle(i);
        handle(index);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        setFocus();
        const auto at=e->position().x();
        const auto stops=gradient().colors();
        double best=8.;
        int hit=-1;
        for (int i=0;i<count();++i) {
            const double distance=std::abs(at-x(stops[i].first));
            if (distance<best) {best=distance;hit=i;}
        }
        if (hit<0) return insert(position(at));
        index=hit;
        if (interior()) board->gradientPreview=gradient();
        refresh();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (board->gradientPreview) moveTo(position(e->position().x()),true);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton && board->gradientPreview) apply(gradient());
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (board->gradientPreview) {
            if (e->key()==Qt::Key_Escape) {sync();board->update();}
            return;
        }
        if (e->key()==Qt::Key_Left) index=std::max(0,index-1);
        else if (e->key()==Qt::Key_Right) index=std::min(count()-1,index+1);
        else if (e->key()==Qt::Key_Delete || e->key()==Qt::Key_Backspace) return removeStop();
        else return QWidget::keyPressEvent(e);
        refresh();
    }
};

QIcon icon(Tool tool) {
    QPixmap image(36,36);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#d3c6f4"),1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (tool==Tool::Select) {
        p.drawPolygon(QPolygonF{{3,2},{15,9},{9,10},{6,16}});
        p.drawLine(9,10,13,16);
    } else if (tool==Tool::Box) p.drawRoundedRect(QRectF(2,3,14,12),2,2);
    else if (tool==Tool::Ellipse) p.drawEllipse(QRectF(2,2,14,14));
    else if (tool==Tool::Star) p.drawPath(star({1,1,16,16}));
    else if (tool==Tool::Pencil) p.drawPolygon(QPolygonF{{2,16},{3,12},{13,2},{16,5},{6,15}});
    else if (tool==Tool::Pen) {
        QPainterPath arc({3,14});
        arc.cubicTo(7,3,11,15,15,4);
        p.drawPath(arc);
        p.drawEllipse(QPointF(3,14),2.,2.);
        p.drawEllipse(QPointF(15,4),2.,2.);
    } else {
        QLinearGradient color(2,0,16,0);
        color.setColorAt(0,violet);
        color.setColorAt(1,mint);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(2,3,14,12),2,2);
    }
    p.end();
    return QIcon(image);
}
void swatch(QPushButton *button,QColor color) {
    QPixmap image(26,22);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QColor("#9296ae"));
    p.setBrush(color);
    p.drawRoundedRect(QRectF(1,1,11,9),2,2);
    if (color.alpha()==0) {
        p.setPen(QColor("#ff9297"));
        p.drawLine(1,10,12,1);
    }
    p.end();
    button->setIcon(QIcon(image));
    button->setText(color.alpha() ? color.name().toUpper() : "None");
    button->setToolTip(QString("%1% opacity").arg(qRound(100*color.alphaF())));
}
QPushButton *button(QString text,QString id,QString help={}) {
    auto *b=new QPushButton(text);
    b->setAutoDefault(false);
    b->setObjectName(id);
    b->setAccessibleName(text);
    b->setToolTip(help);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
QHBoxLayout *row(QVBoxLayout *layout) {
    auto *line=new QHBoxLayout;
    line->setSpacing(5);
    layout->addLayout(line);
    return line;
}
QLabel *label(QString text) {
    auto *item=new QLabel(text);
    item->setStyleSheet("font-size:11px;color:#aeb3c7;font-weight:600;");
    return item;
}
QComboBox *combo(QString name,QStringList items) {
    auto *box=new QComboBox;
    box->setAccessibleName(name);
    box->setObjectName(name);
    box->addItems(items);
    return box;
}
QDoubleSpinBox *measure(QString name,double maximum=4096) {
    auto *input=new QDoubleSpinBox;
    input->setAccessibleName(name);
    input->setObjectName(name);
    input->setRange(0,maximum);
    input->setKeyboardTracking(false);
    input->setSuffix(" px");
    input->setDecimals(2);
    return input;
}
} // namespace

bool editPaths(QWidget *parent,VectorArt &art,QSize page,const QImage &backdrop,bool styleOnly) {
    if (page.isEmpty()) return false;
    QDialog dialog(parent);
    dialog.setWindowTitle(styleOnly ? "Style animated paths" : art.shapes.isEmpty() ? "Draw vector paths" : "Edit vector paths");
    dialog.setObjectName("editPaths");
    dialog.setStyleSheet(R"(
        QDialog#editPaths {background:#1b1d23;}
        QFrame#inspector {background:#20222b;border:1px solid #343745;border-radius:8px;}
        QFrame#inspector QLabel {background:transparent;}
        QDialog#editPaths QScrollBar:vertical {width:9px;background:#1b1d23;}
        QDialog#editPaths QScrollBar::handle:vertical {background:#53576a;border-radius:4px;min-height:28px;}
        QDialog#editPaths QScrollBar::add-line:vertical, QDialog#editPaths QScrollBar::sub-line:vertical {height:0;}
        QDialog#editPaths QPushButton {padding:4px 7px;}
    )");
    auto *layout=new QVBoxLayout(&dialog);
    layout->setSpacing(10);
    layout->setContentsMargins(14,12,14,12);
    auto *bar=row(layout);
    auto *board=new Board(art,page,backdrop);
    board->styleOnly=styleOnly;
    if (styleOnly) {
        for (int i=0;i<art.shapes.size();++i) {
            const auto &shape=art.shapes.at(i);
            if (!shape.gradient) continue;
            board->state.index=i;
            board->tool=Tool::Gradient;
            break;
        }
    }
    auto on=[&](QPushButton *b,auto action){QObject::connect(b,&QPushButton::clicked,&dialog,action);};
    const QStringList names{"Select","Pen","Pencil","Box","Ellipse","Star","Gradient"};
    const QStringList help{
        "Drag a path or point to move it. Double-click a line to add a point. Shift-click for multiple points.",
        "Click to add a corner or drag for a curve. Click the first point to close. Return finishes an open path.",
        "Draw a smooth, editable freehand line.",
        "Drag to draw a rectangle. Hold Shift for a square. Radius rounds the corners of new boxes.",
        "Drag to draw an ellipse. Hold Shift for a circle.",
        "Drag to draw a star. Hold Shift for equal width and height.",
        "Drag on the path to set the gradient axis. Click the color strip to add a stop, then drag to move it."
    };
    QVector<QPushButton *> tools;
    for (int i=0;i<names.size();++i) {
        auto *b=button(names[i],"path"+names[i],help[i]);
        b->setCheckable(true);
        b->setIcon(icon(Tool(i)));
        if (styleOnly && Tool(i)!=Tool::Select && Tool(i)!=Tool::Gradient) b->hide();
        bar->addWidget(b);
        tools.append(b);
        on(b,[=]{board->choose(Tool(i));});
    }
    bar->addStretch();
    auto *undo=button("Undo","pathUndo"),*redo=button("Redo","pathRedo");
    bar->addWidget(undo);
    bar->addWidget(redo);
    on(undo,[=]{board->history(true);});
    on(redo,[=]{board->history(false);});
    auto shortcut=[&](QKeySequence key,auto action){
        auto *item=new QShortcut(key,&dialog);
        QObject::connect(item,&QShortcut::activated,&dialog,action);
    };
    shortcut(QKeySequence::Undo,[=]{board->history(true);});
    shortcut(QKeySequence::Redo,[=]{board->history(false);});

    auto *body=row(layout);
    body->setSpacing(12);
    layout->setStretch(1,1);
    auto *center=new QVBoxLayout;
    body->addLayout(center,1);
    center->addWidget(board,1);
    auto *nav=row(center);
    auto *fit=button("Fit","pathFit");
    auto *minus=button("−","pathZoomOut","Zoom out"),*plus=button("+","pathZoomIn","Zoom in");
    auto *zoom=label({});
    zoom->setMinimumWidth(48);
    zoom->setAlignment(Qt::AlignCenter);
    auto *context=new QCheckBox("Scene");
    context->setChecked(true);
    context->setVisible(!backdrop.isNull());
    context->setToolTip("Show the other layers behind this vector artwork.");
    QObject::connect(context,&QCheckBox::toggled,&dialog,[=](bool visible){
        board->showBackdrop=visible;
        board->update();
    });
    nav->addWidget(fit);nav->addWidget(minus);nav->addWidget(zoom);nav->addWidget(plus);
    nav->addSpacing(10); nav->addWidget(context);
    nav->addStretch();
    nav->addWidget(label("Scroll to zoom    ·    Space + drag to pan"));
    on(fit,[=]{board->fit();});
    on(minus,[=]{board->magnify(1/1.35,board->rect().center());});
    on(plus,[=]{board->magnify(1.35,board->rect().center());});

    auto *scroll=new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);
    scroll->setFixedWidth(284);
    body->addWidget(scroll);
    auto *panel=new QFrame;
    panel->setObjectName("inspector");
    scroll->setWidget(panel);
    auto *side=new QVBoxLayout(panel);
    side->setSpacing(4);
    side->setContentsMargins(12,8,12,8);
    auto *pathTitle=label("PATHS");
    side->addWidget(pathTitle);
    auto *list=combo("pathList",{});
    list->setToolTip("Select a path. The frontmost path is at the top.");
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    side->addWidget(list);
    auto *order=row(side);
    auto *up=button("Raise","pathRaise","Bring forward"),*down=button("Lower","pathLower","Send backward");
    auto *copy=button("Copy","pathCopy","Duplicate the selected path");
    auto *remove=button("Delete","pathDelete","Delete the entire selected path");
    for (auto *b : {up,down,copy,remove}) order->addWidget(b);
    on(up,[=]{board->order(1);});
    on(down,[=]{board->order(-1);});
    on(copy,[=]{board->duplicate();});
    on(remove,[=]{board->remove();});
    QObject::connect(list,&QComboBox::activated,&dialog,[=](int i){board->select(list->itemData(i).toInt());});
    side->addSpacing(3);
    side->addWidget(label("APPEARANCE"));
    auto *form=new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(4);
    side->addLayout(form);
    auto *kind=combo("fillType",{"No fill","Solid","Linear gradient","Radial gradient","Conical gradient"});
    auto *fill=button("Fill","pathFill");
    auto *stroke=button("Stroke","pathStroke");
    auto *none=button("Off","pathNoStroke","Remove the outline");
    auto *width=measure("pathWidth",MaxBrushSize);
    auto *cap=combo("pathCap",{"Round","Flat","Square"});
    auto *join=combo("pathJoin",{"Round","Bevel","Miter"});
    form->addRow("Fill",kind);
    form->addRow("Color",fill);
    auto *colors=new QWidget;
    auto *controls=new QVBoxLayout(colors);
    controls->setContentsMargins(0,0,0,0);
    controls->setSpacing(4);
    auto *ramp=new StopRamp(board);
    controls->addWidget(ramp);
    auto *stopRow=row(controls);
    auto *color=button("Stop color","gradientColor");
    auto *add=button("+","gradientAdd","Insert a color stop in the largest gap");
    auto *drop=button("−","gradientRemove","Remove this interior stop");
    auto *reverse=button("Reverse","gradientReverse","Reverse the colors of this gradient");
    stopRow->addWidget(color,1);
    for (auto *b : {add,drop,reverse}) stopRow->addWidget(b);
    auto *settings=new QFormLayout;
    settings->setVerticalSpacing(4);
    settings->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    controls->addLayout(settings);
    auto *position=measure("gradientPosition"),*opacity=measure("gradientOpacity");
    for (auto *input : {position,opacity}) {
        input->setDecimals(1);
        input->setRange(0,100);
        input->setSuffix("%");
    }
    auto *spread=combo("gradientSpread",{"Pad","Reflect","Repeat"});
    settings->addRow("Position",position);
    settings->addRow("Opacity",opacity);
    settings->addRow("Spread",spread);
    form->addRow(colors);
    ramp->changed=[=]{
        const auto &[t,c]=ramp->current();
        const auto &g=ramp->gradient();
        const QSignalBlocker a(position),b(opacity),d(spread);
        position->setEnabled(ramp->interior());
        position->setValue(100*t);
        opacity->setValue(100*c.alphaF());
        swatch(color,c);
        add->setEnabled(ramp->count()<MaxGradientStops);
        drop->setEnabled(ramp->interior());
        spread->setCurrentIndex(int(g.spread));
        settings->setRowVisible(spread,!g.conical);
    };
    on(add,[=]{ramp->addStop();});
    on(drop,[=]{ramp->removeStop();});
    on(reverse,[=]{ramp->reverse();});
    on(color,[=,&dialog] {
        const auto chosen=QColorDialog::getColor(ramp->current().second,&dialog,"Stop color",
                                                 QColorDialog::ShowAlphaChannel|QColorDialog::DontUseNativeDialog);
        if (chosen.isValid()) ramp->setColor(chosen);
    });
    QObject::connect(position,&QDoubleSpinBox::valueChanged,&dialog,[=](double v){ramp->setPosition(v/100);});
    QObject::connect(opacity,&QDoubleSpinBox::valueChanged,&dialog,[=](double v){
        auto c=ramp->current().second;
        c.setAlphaF(v/100);
        ramp->setColor(c);
    });
    QObject::connect(spread,&QComboBox::currentIndexChanged,&dialog,[=](int i){
        board->change([=](VectorShape &s){s.gradient->spread=QGradient::Spread(i);});
    });
    auto *outline=new QHBoxLayout;
    outline->addWidget(stroke,1);
    outline->addWidget(none);
    form->addRow("Stroke",outline);
    form->addRow("Width",width);
    form->addRow("Cap",cap);
    form->addRow("Join",join);
    QObject::connect(kind,&QComboBox::currentIndexChanged,&dialog,[=](int index){
        board->change([=](VectorShape &s){
            if (index<2) {
                if (s.gradient) s.fill=s.gradient->first;
                s.gradient.reset();
                if (!index) s.fill=Qt::transparent;
                else if (!s.fill.alpha()) s.fill=violet;
            } else {
                if (!s.gradient) s.gradient=defaultGradient(s,index==3,index==4);
                s.gradient->radial=index==3;
                s.gradient->conical=index==4;
                if (s.gradient->conical) s.gradient->spread=QGradient::PadSpread;
            }
        });
        if (board->selected() && board->tool!=Tool::Pen) {
            if (index>=2) board->choose(Tool::Gradient);
            else if (board->tool==Tool::Gradient) board->choose(Tool::Select);
        }
    });
    for (auto *b : {fill,stroke}) on(b,[=,&dialog] {
        const auto &shape=board->current();
        QColor prior=b==stroke ? shape.stroke : shape.fill;
        if (!prior.alpha()) prior=b==stroke ? ink : violet;
        const auto color=QColorDialog::getColor(prior,&dialog,b==stroke ? "Stroke" : "Fill color",
                                                QColorDialog::ShowAlphaChannel|QColorDialog::DontUseNativeDialog);
        if (!color.isValid()) return;
        board->change([=](VectorShape &s){
            if (b==stroke) {
                s.stroke=color;
                if (!s.width) s.width=1;
            } else s.fill=color;
        });
    });
    on(none,[=]{ board->change([](VectorShape &s){s.stroke=Qt::transparent;}); });
    QObject::connect(width,&QDoubleSpinBox::valueChanged,&dialog,[=](double v){
        board->change([=](VectorShape &s){s.width=v;});
    });
    QObject::connect(cap,&QComboBox::currentIndexChanged,&dialog,[=](int i){
        board->change([=](VectorShape &s){s.cap=i==0 ? Qt::RoundCap : i==1 ? Qt::FlatCap : Qt::SquareCap;});
    });
    QObject::connect(join,&QComboBox::currentIndexChanged,&dialog,[=](int i){
        board->change([=](VectorShape &s){s.join=i==0 ? Qt::RoundJoin : i==1 ? Qt::BevelJoin : Qt::MiterJoin;});
    });
    side->addSpacing(3);
    auto *pointTitle=label("GEOMETRY");
    side->addWidget(pointTitle);
    auto *mode=combo("pathHandles",{"Independent handles","Aligned handles","Mirrored handles"});
    mode->setCurrentIndex(1);
    mode->setToolTip("When dragging a handle hold Option or Alt to move it independently.");
    side->addWidget(mode);
    QObject::connect(mode,&QComboBox::currentIndexChanged,&dialog,[=](int i){board->handles=Handles(i);});
    auto *options=row(side);
    auto *smooth=button("Smooth","pathSmooth","Give selected points curve handles");
    auto *corner=button("Corner","pathCorner","Collapse both handles of selected points");
    auto *cut=button("Remove","pathCut","Remove selected points");
    for (auto *b : {smooth,corner,cut}) options->addWidget(b);
    on(smooth,[=]{board->modify(Board::Modify::Smooth);});
    on(corner,[=]{board->modify(Board::Modify::Corner);});
    on(cut,[=]{board->modify(Board::Modify::Delete);});
    auto *penControls=row(side);
    auto *finish=button("Finish","pathFinish","Finish this pen contour as an open path");
    auto *close=button("Close","pathClose","Connect the last point back to the first");
    auto *append=button("Subpath","pathSubpath","Draw another contour on this path. Nested contours create holes.");
    auto *toggle=button("Open / close","pathToggle","Toggle closure of the active contour");
    for (auto *b : {finish,close,append,toggle}) penControls->addWidget(b);
    on(finish,[=]{board->finish();});
    on(close,[=]{board->finish(true);});
    on(append,[=]{board->choose(Tool::Pen,true);});
    on(toggle,[=]{board->modify(Board::Modify::Toggle);});
    auto *radius=measure("pathRadius");
    auto *box=row(side);
    auto *boxTitle=new QLabel("Corner radius");
    box->addWidget(boxTitle);
    box->addWidget(radius);
    QObject::connect(radius,&QDoubleSpinBox::valueChanged,&dialog,[=](double v){board->radius=v;});
    side->addStretch();
    auto *actions=row(layout);
    auto *hint=new QLabel;
    hint->setObjectName("pathHint");
    hint->setWordWrap(true);
    hint->setMinimumHeight(32);
    hint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    actions->addWidget(hint,1);
    auto *cancel=button("Cancel","pathCancel");
    auto *apply=button("Apply","accent");
    apply->setMinimumWidth(72);
    actions->addWidget(cancel);
    actions->addWidget(apply);
    on(cancel,[&]{dialog.reject();});
    on(apply,[&]{
        board->finish();
        if (styleOnly) {
            const auto &paths=board->state.art.shapes;
            if (paths.size()!=art.shapes.size()) return;
            for (int i=0;i<paths.size();++i) if (paths[i].path!=art.shapes.at(i).path) return;
        }
        if (validVector(board->state.art)) dialog.accept();
    });
    board->warn=[=](QString message){
        hint->setStyleSheet("color:#ffbd81;");
        hint->setText(message);
    };
    board->changed=[&]{
        const auto &state=std::as_const(board->state);
        const auto &s=board->current();
        const int count=int(state.art.shapes.size());
        const bool selected=board->selected();
        const bool drawing=board->tool==Tool::Pen;
        const bool editing=selected && !drawing;
        for (int i=0;i<tools.size();++i) tools[i]->setChecked(board->tool==Tool(i));
        undo->setEnabled(board->canUndo());
        redo->setEnabled(board->canRedo());
        zoom->setText(QString("%1%").arg(board->percent()));
        pathTitle->setText(QString("PATHS    %1").arg(count));
        list->clear();
        if (!selected) list->addItem("New path",-1);
        for (int i=count-1;i>=0;--i) {
            const auto &item=state.art.shapes[i];
            const auto bounds=item.path.boundingRect();
            list->addItem(QString("Path %1    ·    %2 × %3").arg(i+1).arg(qRound(bounds.width())).arg(qRound(bounds.height())),i);
        }
        list->setCurrentIndex(selected ? count-1-state.index : 0);
        list->setEnabled(count && !board->pending());
        up->setEnabled(editing && state.index<count-1);
        down->setEnabled(editing && state.index>0);
        copy->setEnabled(editing && count<MaxVectorShapes);
        remove->setEnabled(editing);
        const QSignalBlocker a(kind),b(width),c(cap),d(join);
        kind->setCurrentIndex(s.gradient ? (s.gradient->conical ? 4 : s.gradient->radial ? 3 : 2) : int(s.fill.alpha()!=0));
        form->setRowVisible(fill,!s.gradient);
        form->setRowVisible(colors,bool(s.gradient));
        if (!s.gradient) swatch(fill,s.fill);
        ramp->sync();
        swatch(stroke,s.stroke);
        width->setValue(s.width);
        cap->setCurrentIndex(s.cap==Qt::RoundCap ? 0 : s.cap==Qt::FlatCap ? 1 : 2);
        join->setCurrentIndex(s.join==Qt::RoundJoin ? 0 : s.join==Qt::BevelJoin ? 1 : 2);
        radius->setVisible(board->tool==Tool::Box);
        boxTitle->setVisible(board->tool==Tool::Box);
        pointTitle->setText(board->nodes.isEmpty() ? "GEOMETRY" :
            QString("SELECTED POINTS    %1").arg(board->nodes.size()));
        mode->setEnabled(editing);
        for (auto *b : {smooth,corner,cut}) b->setEnabled(!board->nodes.isEmpty());
        const bool geometry=!styleOnly && board->tool!=Tool::Gradient;
        if (styleOnly) for (auto *action : {up,down,copy,remove}) action->hide();
        pointTitle->setVisible(geometry);
        mode->setVisible(geometry);
        for (auto *b : {smooth,corner,cut}) b->setVisible(geometry);
        for (auto *b : {finish,close}) {
            b->setVisible(drawing);
            b->setEnabled(board->canFinish());
        }
        for (auto *b : {append,toggle}) { b->setVisible(geometry && !drawing); b->setEnabled(editing); }
        apply->setEnabled((!board->pending() && count) || board->canFinish());
        hint->setStyleSheet("color:#bcbfd1;");
        hint->setText(styleOnly && board->tool==Tool::Select ?
            "Select a path to change its appearance. Use Morph to move animated points." : help[int(board->tool)]);
        if (!s.fill.alpha() && !s.gradient && (!s.stroke.alpha() || s.width==0))
            board->warn("This path has no visible fill or stroke. Choose a fill or enable an outline.");
    };
    board->changed();
    dialog.resize(QSize(1080,670).boundedTo(dialog.screen()->availableGeometry().size()-QSize(34,60)));
    board->setFocus();
    if (dialog.exec()!=QDialog::Accepted || !validVector(board->state.art)) return false;
    art=board->state.art;
    return true;
}
} // namespace cel
