#include "artwork_space.h"
#include "motion_handles.h"
#include "key_intent.h"
#include "composite.h"
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace cel {
namespace {
const QColor violet("#c5afff"), mint("#75efd1"), dark("#221a38"), gold("#ffd57a"), cyan("#72e4ff");

QPointF middle(const QPolygonF &box, int edge) {
    return (box[edge] + box[edge+1]) / 2.;
}

bool near(QPointF a, QPointF b, double range = 8.) {
    return QLineF(a,b).length() <= range;
}

QTransform parentSpace(const Document &doc, int row, int frame) {
    // A camera's keys are measured in its original frame, which can sit
    // anywhere on an expanded canvas. Include the placement exactly once.
    if (doc.layers[row].camera) {
        const auto origin=doc.aperture().topLeft();
        return QTransform::fromTranslate(origin.x(),origin.y());
    }
    return cel::parentSpace(doc,doc.size,row,frame);
}

// Reuse the layer handle geometry, with the containing row as the parent.
// This projected document is display-only. Commits edit the source child.
Document handleView(const Session &s,const Document &doc) {
    if (!s.childTarget()) {
        if (!s.artworkScope) return doc;
        auto blocked=doc;
        blocked.layers[s.target.row].locked=true;
        return blocked;
    }
    auto projected=doc;
    const auto &d=*doc.layers.at(s.target.row).at(s.target.frame);
    const auto &a=d.artwork.at(s.target.art);
    auto &row=projected.layers[s.target.row];
    const int depth=row.stack.depth;
    row=artworkLayer(a,row.id);
    row.stack={};
    row.stack.depth=depth;
    row.parentId=-1;
    row.parentOffset=artworkSpace(doc,s.target.row,d,s.target.art,s.target.frame,s.target.frame,false)*
                     worldTransform(doc,doc.size,s.target.row,s.target.frame);
    row.locked=s.targetLocked();
    if (!a.special()) {
        Drawing content{d.id,d.begin,d.end,{}};
        if (a.stack.group) {
            const int end=stackEnd(d.artwork,s.target.art);
            for (int i=s.target.art+1;i<end;++i) {
                auto child=d.artwork.at(i);
                child.stack.depth-=a.stack.depth+1;
                content.artwork.append(std::move(child));
            }
        } else {
            auto child=a;
            child.motion={};
            child.effects.clear();
            child.stack={};
            content.artwork.append(std::move(child));
        }
        row.drawings={std::move(content)};
    }
    return projected;
}

QPointF pivotAt(const Document &doc, int row, int frame) {
    if (doc.layers[row].camera)
        return doc.cameraFrame(frame).map(doc.layers[row].motion.pivot(doc.outputSize(),frame));
    return worldTransform(doc,doc.size,row,frame).map(doc.layers[row].motion.pivot(doc.size,std::max(0,layerFrame(doc,row,frame))));
}

// A full-length path may cover hours. Sample around authored keys rather
// than drawing a point for every frame. Short moves inside long holds keep
// their endpoints and intermediate samples.
QVector<int> pathFrames(const Document &doc, int row, int frame) {
    constexpr int budget = 256;
    const int last = std::max(frame,doc.length-1);
    QVector<int> knots{0,frame,last};
    bool animated = false;
    for (int r=row; r>=0; r=transformParent(doc,r)) {
        for (int c=0; c<Opacity; ++c) {
            if (r==row && (c==Rotation || c==ScaleX || c==ScaleY)) continue;
            const auto &keys=doc.layers[r].motion.tracks[c].keys;
            if (keys.size()<2) continue;
            animated = true;
            if (keys.size()+knots.size() <= budget/2) {
                for (auto it=keys.cbegin(); it!=keys.cend() && it.key()<=last; ++it)
                    knots.append(it.key());
            } else if (knots.size()<budget/2) {
                // Dense tracks still show exact keys around the playhead.
                const auto next=keys.upperBound(frame);
                if (next!=keys.cbegin()) knots.append(std::prev(next).key());
                if (next!=keys.cend() && next.key()<=last) knots.append(next.key());
            }
        }
    }
    if (!animated || !last) return {};
    if (last<budget) {
        QVector<int> frames(last+1);
        std::iota(frames.begin(),frames.end(),0);
        return frames;
    }
    std::sort(knots.begin(),knots.end());
    knots.erase(std::unique(knots.begin(),knots.end()),knots.end());
    QVector<int> samples{0};
    const int perInterval = budget/(int(knots.size())-1);
    for (int i=1; i<knots.size(); ++i) {
        const int span=knots[i]-knots[i-1];
        const int count=std::min(span,perInterval);
        for (int j=1;j<=count;++j) samples.append(knots[i-1]+span*j/count);
    }
    return samples;
}

bool editable(const Document &doc, int row, int frame) {
    return layerFrame(doc,row,frame)==frame && stackVisible(doc.layers,row) && !stackLocked(doc.layers,row) &&
           parentSpace(doc,row,frame).isInvertible();
}
}

QRect MotionHandles::ink(const Surface &surface) const {
    QRect result;
    for (auto it = surface.tiles.cbegin(); it != surface.tiles.cend(); ++it) {
        const auto &tile = it.value();
        const auto offset = surface.tileRect(it.key()).topLeft();
        if (const auto *known = extents.object(tile.cacheKey())) {
            if (!known->isEmpty()) result |= known->translated(offset);
            continue;
        }
        QRect bounds;
        for (int y = 0; y < tile.height(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(tile.constScanLine(y));
            int left = 0, right = tile.width() - 1;
            while (left <= right && !qAlpha(line[left])) ++left;
            if (left > right) continue;
            while (right > left && !qAlpha(line[right])) --right;
            bounds |= QRect(QPoint(left,y),QPoint(right,y));
        }
        extents.insert(tile.cacheKey(),new QRect(bounds));
        if (!bounds.isEmpty()) result |= bounds.translated(offset);
    }
    return result;
}

QRectF MotionHandles::bounds(const Document &doc, int row, int frame) const {
    if (doc.layers[row].camera) return QRectF({},doc.outputSize());
    // A transform can drive non-adjacent rows, including rows above it.
    // Accumulate in local space without inverting a zero-scale ancestor.
    QRectF result;
    const auto &rows = doc.layers;
    for (int i=0; i<rows.size(); ++i) {
        if (rows[i].camera || rows[i].transformOnly || rows[i].stack.group || !stackVisible(rows,i)) continue;
        const int source=layerFrame(doc,i,frame);
        if (source<0 || (rows[i].clip && !rows[i].clip->contains(source))) continue;
        if (const auto *clip=doc.symbol(rows[i].instance.source);
            clip && clip->video && symbolFrame(*clip,rows[i].instance,source,doc.fps)<0) continue;
        int child=i;
        QTransform local;
        while (child>=0 && child!=row) {
            local *= rows[child].motion.matrix(doc.size,std::max(0,layerFrame(doc,child,frame)));
            local *= rows[child].parentOffset;
            child=transformParent(doc,child);
        }
        if (child<0) continue;
        QRectF pixels;
        if (rows[i].graphic()) pixels=rows[i].graphicBounds(source);
        else if (!rows[i].instance.source.isEmpty()) pixels=symbolBounds(doc,i,frame);
        else if (const auto *pose=rows[i].at(source)) {
            const auto sample=sampledDrawing(doc,*pose,source,i,frame);
            pose=&sample;
            for (int a=0; a<pose->artwork.size(); ++a)
                if (stackVisible(pose->artwork,a)) pixels |= QRectF(ink(pose->artwork[a].pixels));
        }
        if (pixels.isEmpty()) continue;
        result |= local.mapRect(pixels);
    }
    if (result.isEmpty() && rows[row].transformOnly) {
        const QPointF pivot=rows[row].motion.pivot(doc.size,frame);
        const double radius=.15*std::min(doc.size.width(),doc.size.height());
        return QRectF(pivot-QPointF(radius,radius),QSizeF(2*radius,2*radius));
    }
    return result.isEmpty() ? QRectF({},doc.size) : result;
}

MotionHandles::Geometry MotionHandles::geometry(const Document &doc, int row, int frame,
                                               const QTransform &view) const {
    const bool camera=doc.layers[row].camera;
    const auto &motion=doc.layers[row].motion;
    const auto size=camera ? doc.outputSize() : doc.size;
    const auto screen = (camera ? doc.cameraFrame(frame) : worldTransform(doc,doc.size,row,frame)) * view;
    auto area = bounds(doc,row,frame);
    // Keep controls usable around tiny marks. Their screen size is independent
    // of document zoom and animated scale.
    auto pad = [](double span, double x, double y) {
        const double scale = std::hypot(x,y);
        return scale > 1.e-6 ? std::max(0., (36./scale-span)*.5) : 0.;
    };
    const double dx = pad(area.width(), screen.m11(),screen.m12());
    const double dy = pad(area.height(),screen.m21(),screen.m22());
    if (!camera) area.adjust(-dx,-dy,dx,dy);
    const auto box = screen.map(QPolygonF(area));
    const QPointF top = middle(box,0);
    QLineF line(top,top + (box[0] - box[3]));
    line.setLength(17.);
    QPolygonF curve;
    const auto path=motion.pathAt(frame);
    if (path.curved) {
        // Evaluate the parent at each knot, including its rotation and zoom.
        const auto first=parentSpace(doc,row,path.first)*view;
        const auto last=parentSpace(doc,row,path.last)*view;
        const auto a=motion.pivot(size,path.first)+path.start;
        const auto b=motion.pivot(size,path.last)+path.end;
        curve << first.map(a) << first.map(a+path.outgoing)
              << last.map(b+path.incoming) << last.map(b);
    }
    return {box,screen.map(motion.pivot(size,frame)),line.p2(),curve};
}

MotionHandles::Part MotionHandles::Geometry::hit(QPointF point) const {
    if (!curve.isEmpty()) {
        if (near(point,curve[1])) return Part::Outgoing;
        if (near(point,curve[2])) return Part::Incoming;
    }
    if (near(point,knob)) return Part::Rotate;
    if (near(point,pivot)) return Part::Pivot;
    for (int i=0; i<4; ++i) {
        if (near(point,corners[i])) return Part::Scale;
        if (near(point,middle(corners,i))) return i%2 ? Part::Width : Part::Height;
    }
    return Part::Move;
}

Qt::CursorShape MotionHandles::cursor(const Session &s, const QTransform &view, QPointF point) const {
    const auto doc = handleView(s,s.project.doc);
    if (!editable(doc,s.target.row,s.target.frame)) return Qt::ForbiddenCursor;
    const auto part = drag ? drag->part : geometry(doc,s.target.row,s.target.frame,view).hit(point);
    switch (part) {
    case Part::Pivot: return Qt::CrossCursor;
    case Part::Move: return Qt::SizeAllCursor;
    case Part::Incoming: case Part::Outgoing:
    case Part::Rotate: return drag ? Qt::ClosedHandCursor : Qt::OpenHandCursor;
    case Part::Width: return Qt::SizeHorCursor;
    case Part::Height: return Qt::SizeVerCursor;
    case Part::Scale: return Qt::SizeFDiagCursor;
    }
    return Qt::ArrowCursor;
}

void MotionHandles::paint(QPainter &p, const Session &s, const QTransform &view) const {
    const int row = s.target.row, frame = s.target.frame;
    const auto *next = preview(s);
    const auto doc = handleView(s,next ? *next : s.project.doc);
    if (!editable(doc,row,frame)) return;
    const auto &motion = doc.layers[row].motion;
    const auto shape = geometry(doc,row,frame,view);
    const auto &box = shape.corners;
    p.save();
    p.setClipping(false);
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);

    if (doc.layers[row].camera) {
        QPainterPath shade;
        shade.setFillRule(Qt::OddEvenFill);
        shade.addRect(p.viewport());
        shade.addPolygon(box);
        p.fillPath(shade,QColor(7,9,18,136));
        p.setPen(QPen(QColor(255,255,255,106),1.,Qt::DashLine));
        for (double t : {1./3.,2./3.}) {
            p.drawLine(QLineF(box[0],box[1]).pointAt(t),QLineF(box[3],box[2]).pointAt(t));
            p.drawLine(QLineF(box[0],box[3]).pointAt(t),QLineF(box[1],box[2]).pointAt(t));
        }
    }

    if (doc.layers[row].camera) {
        const auto map=doc.cameraFrame(frame);
        const auto x=std::hypot(map.m11(),map.m12()),y=std::hypot(map.m21(),map.m22());
        auto zoom=[](double n){return QString::number(1./std::max(.0001,n),'g',3)+"×";};
        const auto label=qFuzzyCompare(x,y)?zoom(x):zoom(x)+" / "+zoom(y);
        QRectF badge(0,0,p.fontMetrics().horizontalAdvance(label)+16,24);
        const auto at=(box[0]+box[1])/2;
        badge.moveCenter({std::clamp(at.x(),badge.width()/2+3,std::max(badge.width()/2+3,p.viewport().width()-badge.width()/2-3)),
                          std::clamp(at.y()+24,15.,std::max(15.,p.viewport().height()-15.))});
        p.setPen(Qt::NoPen); p.setBrush(QColor(25,28,33,230));p.drawRoundedRect(badge,5,5);
        p.setPen(Qt::white);p.drawText(badge,Qt::AlignCenter,label);
    }

    // Show the direct parent and children as editor-only guide lines.
    const auto pivot=view.map(pivotAt(doc,row,frame));
    for (int i=0;i<doc.layers.size();++i) {
        const bool parent=doc.layers[row].parentId>0 && i==transformParent(doc,row);
        const bool child=doc.layers[i].parentId==doc.layers[row].id;
        if ((!parent && !child) || !stackVisible(doc.layers,i)) continue;
        const auto point=view.map(pivotAt(doc,i,frame));
        if (QLineF(pivot,point).length()<10.) continue;
        p.setPen(QPen(parent ? QColor(255,206,119,186) : QColor(133,224,210,150),1.3,Qt::DashLine));
        p.setBrush(dark);
        p.drawLine(pivot,point);
        p.drawEllipse(point,3.,3.);
    }

    // Sample the evaluated pivot in world space. Parent animation, easing
    // and held intervals therefore agree with the rendered playback frames.
    const auto times=pathFrames(doc,row,frame);
    QPolygonF path;
    for (int i : times) path << view.map(pivotAt(doc,row,i));
    const auto span = path.boundingRect();
    if (span.width() > 2 || span.height() > 2) {
        p.setPen(QPen(QColor(38,29,57,155),3));
        p.drawPolyline(path);
        p.setPen(QPen(gold,1.3));
        p.drawPolyline(path);
        p.setPen(QPen(dark,1.));
        p.setBrush(gold);
        for (int index=0; index<path.size(); ++index) {
            const int i = times[index];
            const QPointF a = path[index];
            if (motion.tracks[PositionX].keys.contains(i) || motion.tracks[PositionY].keys.contains(i) ||
                motion.tracks[PivotX].keys.contains(i) || motion.tracks[PivotY].keys.contains(i)) {
                p.drawPolygon(QPolygonF{a+QPointF(0,-4),a+QPointF(4,0),a+QPointF(0,4),a+QPointF(-4,0)});
            } else p.drawEllipse(a,1.7,1.7);
        }
    }
    for (const auto &pen : {QPen(QColor(36,22,61,185),2.8), QPen(violet,1.25)}) {
        p.setPen(pen);
        p.drawPolyline(box);
        p.drawLine(middle(box,0),shape.knob);
    }
    p.setPen(QPen(dark,1.3));
    for (int i=0; i<4; ++i) {
        p.setBrush(Qt::white);
        p.drawRect(QRectF(box[i]-QPointF(4,4),QSizeF(8,8)));
        p.setBrush(violet);
        p.drawEllipse(middle(box,i),3.5,3.5);
    }
    p.drawEllipse(shape.knob,5.5,5.5);
    p.setBrush(mint);
    p.drawEllipse(shape.pivot,6,6);
    p.drawLine(shape.pivot-QPointF(9,0),shape.pivot+QPointF(9,0));
    p.drawLine(shape.pivot-QPointF(0,9),shape.pivot+QPointF(0,9));
    if (!shape.curve.isEmpty()) {
        const auto &c=shape.curve;
        // The dotted cubic shows the editable control polygon. The gold
        // samples also include time steps and any motion of the parent.
        QPainterPath cubic(c[0]);
        cubic.cubicTo(c[1],c[2],c[3]);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(114,228,255,175),1.3,Qt::DotLine));
        p.drawPath(cubic);
        for (int side : {0,3}) {
            const auto endPoint=c[side];
            const auto control=c[side==0 ? 1 : 2];
            p.setPen(QPen(QColor(31,30,66,170),3));
            p.drawLine(endPoint,control);
            p.setPen(QPen(cyan,1.4));
            p.drawLine(endPoint,control);
            p.setBrush(cyan);
            p.setPen(QPen(dark,1.5));
            p.drawEllipse(control,5.5,5.5);
            p.setBrush(dark);
            p.drawEllipse(control,1.2,1.2);
        }
    }
    if (next) {
        auto value = [&](int index) { return QString::number(motion.value(index,frame),'f',1); };
        QString text;
        switch (property) {
        case PositionX: case PositionY: text = "Position  " + value(PositionX) + ", " + value(PositionY) + " px"; break;
        case PivotX: case PivotY: text = "Pivot  " + value(PivotX) + ", " + value(PivotY) + " px"; break;
        case ScaleX: case ScaleY: text = "Scale  " + value(ScaleX) + "% × " + value(ScaleY) + "%"; break;
        default: text = "Rotation  " + value(Rotation) + "°"; break;
        }
        if (drag->part==Part::Outgoing || drag->part==Part::Incoming) {
            const auto segment=motion.pathAt(frame);
            const bool outgoing=drag->part==Part::Outgoing;
            const auto offset=outgoing ? segment.outgoing : segment.incoming;
            text=QString("%1 handle   %2, %3 px").arg(outgoing ? "Start" : "End")
                 .arg(offset.x(),0,'f',1).arg(offset.y(),0,'f',1);
        }
        const QString target=s.childTarget()?s.artwork()->name:s.row().name;
        QStringList outcomes;
        for(int c=0;c<ChannelCount;++c) {
            const auto &before=s.propertyMotion().tracks[c];
            const auto &after=motion.tracks[c];
            if (before==after) continue;
            const QString how=keyIntent(s.propertyMotion(),c,frame,after.keys.contains(frame));
            if (!outcomes.contains(how)) outcomes.append(how);
        }
        if (drag->part==Part::Outgoing || drag->part==Part::Incoming) outcomes={"Bézier path"};
        text=p.fontMetrics().elidedText(target,Qt::ElideRight,110)+" · "+outcomes.join(" / ")+" · "+text;
        text=p.fontMetrics().elidedText(text,Qt::ElideRight,std::max(30,p.viewport().width()-48));
        QRect badge(12,12,p.fontMetrics().horizontalAdvance(text)+22,p.fontMetrics().height()+12);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(34,29,51,238));
        p.drawRoundedRect(badge,6,6);
        p.setPen(mint);
        p.drawText(badge,Qt::AlignCenter,text);
    }
    p.restore();
}

void MotionHandles::cancel() {
    drag.reset();
    staged.reset();
}

bool MotionHandles::current(const Session &s) const {
    return drag && drag->art==(s.childTarget()?s.target.art:-1) && drag->row == s.target.row && drag->frame == s.target.frame &&
           drag->version == s.version && drag->layerId == s.row().id;
}

bool MotionHandles::begin(const Session &s, const QTransform &view, QPointF point) {
    cancel();
    const auto doc = handleView(s,s.project.doc);
    const int row = s.target.row, frame = s.target.frame;
    if (!editable(doc,row,frame)) return false;
    const auto part = geometry(doc,row,frame,view).hit(point);
    int knot=frame;
    if (part==Part::Outgoing || part==Part::Incoming) {
        const auto path=s.propertyMotion().pathAt(frame);
        knot=part==Part::Outgoing ? path.first : path.last;
    }
    bool ok=false;
    const auto inverse = (parentSpace(doc,row,knot) * view).inverted(&ok);
    if (!ok) return false;
    const auto anchor = inverse.map(point);
    drag = Drag{part,row,s.row().id,frame,s.version,inverse,anchor,anchor};
    drag->art=s.childTarget()?s.target.art:-1;
    return true;
}

void MotionHandles::move(const Session &s, QPointF point, bool snap, bool autoKey, bool anchorFirst,int axis) {
    if (!current(s)) { cancel(); return; }
    const int frame = drag->frame;
    const auto &doc = s.project.doc;
    const auto size = s.row().camera ? doc.outputSize() : doc.size;
    const auto &initial = s.propertyMotion();
    auto updated = initial;
    const auto anchor = drag->anchor;
    const auto position = drag->screenToParent.map(point);
    const auto rawPivot = initial.pivot(size,frame);
    const auto local = s.row().camera ? doc.cameraFrame(frame)*parentSpace(doc,drag->row,frame).inverted() :
                                       initial.matrix(size,frame);
    const auto pivot = local.map(rawPivot);
    const auto last = std::exchange(drag->last,position);
    if (position == anchor && !drag->angle) { staged.reset(); return; }
    auto value = [&](int ch) { return initial.value(ch,frame); };
    auto change = [&](int ch, double number) {
        if (!std::isfinite(number)) return;
        number = std::clamp(number,channelMin(ch),channelMax(ch));
        if (std::abs(number-value(ch)) > 1.e-7)
            s.setMotionValue(updated,ch,frame,number,autoKey,anchorFirst);
    };
    if (drag->part==Part::Outgoing || drag->part==Part::Incoming) {
        const bool incoming=drag->part==Part::Incoming;
        const auto path=initial.pathAt(frame);
        auto offset=(incoming ? path.incoming : path.outgoing) + position-anchor;
        if (snap) {
            auto line=QLineF({},offset);
            line.setAngle(std::round(line.angle()/15.)*15.);
            offset=line.p2();
        }
        updated.setPathHandle(frame,incoming,offset);
        property=PositionX;
    } else if (drag->part == Part::Move) {
        auto delta = position - anchor;
        if (axis==1) delta.setY(0);
        else if (axis==2) delta.setX(0);
        else if (snap) {
            if (std::abs(delta.x()) > std::abs(delta.y())) delta.setY(0);
            else delta.setX(0);
        }
        property = std::abs(delta.x()) >= std::abs(delta.y()) ? PositionX : PositionY;
        change(PositionX,value(PositionX)+delta.x());
        change(PositionY,value(PositionY)+delta.y());
    } else if (drag->part == Part::Pivot) {
        if (!local.isInvertible()) return;
        auto delta = position - anchor;
        if (axis==1) delta.setY(0);
        else if (axis==2) delta.setX(0);
        if (snap) delta = QPointF(delta.toPoint());
        const auto moved = local.inverted().map(pivot+delta) - rawPivot;
        // Counter-translate as the local pivot changes so that the displayed
        // artwork stays still, even after non-uniform scaling and rotation.
        property = std::abs(moved.x()) >= std::abs(moved.y()) ? PivotX : PivotY;
        change(PivotX,value(PivotX)+moved.x());
        change(PivotY,value(PivotY)+moved.y());
        change(PositionX,value(PositionX)+delta.x()-moved.x());
        change(PositionY,value(PositionY)+delta.y()-moved.y());
    } else if (drag->part == Part::Rotate) {
        property = Rotation;
        if (last != pivot && position != pivot)
            drag->angle += std::remainder(QLineF(pivot,last).angle()-QLineF(pivot,position).angle(),360.);
        const double rotation = value(Rotation) + drag->angle;
        change(Rotation,snap ? std::round(rotation/15.) * 15. : rotation);
    } else {
        QTransform axes;
        axes.rotate(-value(Rotation));
        const auto a = axes.map(anchor-pivot), b = axes.map(position-pivot);
        const auto ratio = QPointF::dotProduct(a,b) / std::max(1.e-8,QPointF::dotProduct(a,a));
        auto scale = [&](int channel, double start, double end) {
            const auto factor = drag->part == Part::Scale ? ratio : std::abs(start)<1.e-6 ? 1. : end/start;
            double result = value(channel)*factor;
            if (snap) result = std::round(result / 5.)*5.;
            change(channel,s.row().camera ? std::max(1.,result) :
                   std::copysign(std::max(1.,std::abs(result)),result));
        };
        property = drag->part == Part::Height ? ScaleY : ScaleX;
        if (drag->part != Part::Height) scale(ScaleX,a.x(),b.x());
        if (drag->part != Part::Width) scale(ScaleY,a.y(),b.y());
    }
    if (updated == initial) { staged.reset(); return; }
    staged = s.project.doc;
    s.propertyMotion(*staged) = std::move(updated);
}

bool MotionHandles::commit(Session &s, QString &error) {
    bool edited = false;
    if (current(s) && staged && editable(s.project.doc,drag->row,drag->frame) && fitsStorage(*staged,error))
        edited = s.commit(std::move(*staged),s.target);
    cancel();
    return edited;
}
}
