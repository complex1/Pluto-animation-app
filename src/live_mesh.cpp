#include "inline_curve.h"
#include "live_mesh.h"
#include "pen_value.h"
#include "ui_theme.h"
#include "rig.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
const QColor meshColor(ui::accent),activeColor(ui::playhead),warning(ui::danger),dark(ui::well);
enum class MeshTool { Move, Insert, Cut, Push, Box };
QRect ink(const QImage &texture) {
    QRect result;
    for (int y=0;y<texture.height();++y) {
        const auto *line=reinterpret_cast<const QRgb *>(texture.constScanLine(y));
        int l=0,r=texture.width()-1;
        while (l<=r && !qAlpha(line[l])) ++l;
        while (l<=r && !qAlpha(line[r])) --r;
        if (l<=r) result|=QRect(l,y,r-l+1,1);
    }
    return result;
}
double cross(QPointF a,QPointF b) {return a.x()*b.y()-a.y()*b.x();}
double area(const QVector<QPointF> &points,Triangle t) {
    return cross(points[t[1]]-points[t[0]],points[t[2]]-points[t[0]]);
}
std::array<double,3> weights(const Mesh &m,Triangle t,QPointF p) {
    const auto &v=m.vertices;
    const auto a=v[t[0]],b=v[t[1]],c=v[t[2]];
    const double det=area(v,t);
    return {cross(b-p,c-p)/det,cross(c-p,a-p)/det,cross(a-p,b-p)/det};
}
bool contains(const std::array<double,3> &w) {
    return std::min({w[0],w[1],w[2]})>=-1.e-9;
}

// Split both faces on a shared edge. New vertices inherit interpolated
// offsets at each neighboring pose so adding detail keeps existing keys.
bool subdivide(Mesh &m,QPointF p) {
    if (m.vertices.size()>=MaxMeshVertices || m.triangles.size()+2>MaxMeshTriangles) return false;
    for (const auto &v : std::as_const(m.vertices)) if (QLineF(v,p).length()<.25) return false;
    Mesh next=m;
    const int added=int(m.vertices.size());
    next.vertices.append(p);
    next.triangles.clear();
    bool split=false;
    for (const auto &t : std::as_const(m.triangles)) {
        const auto w=weights(m,t,p);
        if (!contains(w)) {next.triangles.append(t);continue;}
        if (!split) {
            QSet<int> frames;
            for (int vertex : t) {
                auto track=m.offsets.constFind(vertex);
                if (track!=m.offsets.cend()) for (auto it=track->cbegin();it!=track->cend();++it) frames.insert(it.key());
            }
            for (int f : std::as_const(frames)) {
                PointKey key;
                for (int i=0;i<3;++i) {
                    auto it=m.offsets.constFind(t[i]);
                    if (it==m.offsets.cend() || w[i]<1.e-9) continue;
                    key.value+=pointAt(*it,f)*w[i];
                    if (it->contains(f)) {
                        key.ease=it->value(f).ease;
                        key.curve=it->value(f).curve;
                    }
                }
                next.offsets[added].insert(f,key);
            }
        }
        split=true;
        for (int i=0;i<3;++i)
            if (w[i]>1.e-9) next.triangles.append({t[(i+1)%3],t[(i+2)%3],added});
    }
    if (!split || !validMesh(next)) return false;
    m=std::move(next);
    return true;
}

void prune(Mesh &m) {
    QVector<int> index(m.vertices.size(),-1);
    for (const auto &triangle : std::as_const(m.triangles)) for (int i : triangle) index[i]=0;
    Mesh next;
    for (int i=0;i<index.size();++i) if (index.at(i)==0) {
        index[i]=int(next.vertices.size());
        next.vertices.append(m.vertices.at(i));
        const auto it=m.offsets.constFind(i);
        if (it!=m.offsets.cend()) next.offsets.insert(index[i],it.value());
    }
    next.triangles=m.triangles;
    for (auto &t : next.triangles) for (auto &i : t) i=index[i];
    m=std::move(next);
}

// Match RigPass::apply. The rest vertex determines its skin weights, while
// animation offsets live in source coordinates *before* skinning. Each vertex
// therefore needs its own inverse for an on-screen drag.
struct Projection {
    QTransform layer;
    QVector<QTransform> basis;
    QVector<QPointF> points;
    Projection()=default;
    Projection(const Session &s,const Mesh &m,const QTransform &view) {
        const auto &doc=s.project.doc;
        const auto &row=s.row();
        const int index=s.target.row,frame=s.target.frame,local=s.sourceFrame();
        const auto world=worldTransform(doc,doc.size,index,frame);
        layer=world*view;
        if (!layer.isInvertible() || local<0) return;
        const int owner=rigOwner(doc,index);
        const auto &binding=row.binding;
        if (owner>=0 && binding.mode!=BindMode::Off) {
            const auto &skeleton=*doc.layers.at(owner).skeleton;
            const auto bones=solve(skeleton,rigFrame(doc,owner,frame));
            const auto rig=worldTransform(doc,doc.size,owner,frame);
            if (!rig.isInvertible()) return;
            const auto relative=index==owner ? QTransform{} : world*rig.inverted();
            if (binding.mode==BindMode::Rigid) {
                const auto center=row.graphic()?row.graphicBounds(local).center():
                    row.video?QRectF(row.video->offset,row.video->size).center():
                              QPolygonF(m.vertices).boundingRect().center();
                layer=relative*rigidTransform(skeleton,bones,relative.map(center),binding.bones)*rig*view;
            } else {
                basis.reserve(m.vertices.size());
                for (auto v:m.vertices)
                    basis.append(relative*skinTransform(skeleton,bones,relative.map(v),binding.bones)*rig*view);
            }
        }
        if (basis.isEmpty()) basis.fill(layer,m.vertices.size());
        points=meshPose(m,local);
        for (int i=0;i<points.size();++i) points[i]=basis[i].map(points.at(i));
    }
    int hit(QPointF p) const {
        int nearest=-1;
        double distance=12.;
        for (int i=0;i<points.size();++i) {
            const auto d=QLineF(p,points[i]).length();
            if (d<distance) {distance=d;nearest=i;}
        }
        return nearest;
    }
    // Pick in the posed triangle, then map barycentrically to rest UVs.
    int face(const Mesh &m,QPointF p,QPointF *source=nullptr) const {
        if (points.isEmpty()) return -1;
        for (int i=int(m.triangles.size())-1;i>=0;--i) {
            const auto t=m.triangles.at(i);
            const auto a=points[t[0]],b=points[t[1]],c=points[t[2]];
            const double det=cross(b-a,c-a);
            if (std::abs(det)<1.e-8) continue;
            const std::array<double,3> w{cross(b-p,c-p)/det,cross(c-p,a-p)/det,cross(a-p,b-p)/det};
            if (!contains(w)) continue;
            if (source) *source=m.vertices[t[0]]*w[0]+m.vertices[t[1]]*w[1]+m.vertices[t[2]]*w[2];
            return i;
        }
        return -1;
    }
};

QHBoxLayout *line(QVBoxLayout *host) {
    auto *l=new QHBoxLayout;
    l->setSpacing(5);
    host->addLayout(l);
    return l;
}
QPushButton *button(QBoxLayout *host,QString name,QString text,Glyph icon,QString hint,bool tab=false) {
    auto *b=new QPushButton(text);
    b->setObjectName("mesh"+name);
    b->setCheckable(tab);
    if (text.isEmpty()) iconButton(b,icon,hint,28);
    else {
        b->setIcon(workspaceIcon(icon));
        b->setIconSize({16,16});
        b->setToolTip(hint);
        b->setAccessibleName(hint);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        b->setCursor(Qt::PointingHandCursor);
    }
    host->addWidget(b);
    return b;
}
QLabel *caption(QBoxLayout *host,QString text={}) {
    auto *label=new QLabel(text);
    label->setStyleSheet(ui::style("font-size:11px;color:@muted;font-weight:600;"));
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    host->addWidget(label);
    return label;
}
QComboBox *choice(QBoxLayout *host,QString name,QString hint,QStringList labels={}) {
    auto *menu=new QComboBox;
    menu->setObjectName("mesh"+name);
    menu->setAccessibleName(hint);
    menu->setToolTip(hint);
    menu->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    menu->addItems(labels);
    host->addWidget(menu,1);
    return menu;
}
template<typename T> T *field(QHBoxLayout *host,QString name,QString prefix,double min,double max,double initial) {
    auto *control=new T;
    control->setObjectName("mesh"+name);
    control->setAccessibleName(name);
    control->setRange(min,max);
    control->setValue(initial);
    control->setPrefix(prefix);
    control->setKeyboardTracking(false);
    control->setButtonSymbols(QAbstractSpinBox::NoButtons);
    control->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    penValue(control);
    host->addWidget(control,1);
    return control;
}
}

struct LiveMesh::Panel {
    LiveMesh &ui;
    Session &s;
    InlineCurve *inlineCurve=nullptr;
    QComboBox *layers,*scope,*timing;
    QLabel *counts,*message,*coverage,*selection;
    QPushButton *setup,*animate,*wire,*move,*insert,*cut,*push,*boxSelect,*pin,*clearPins,*remove,*removePoint,
                *reset,*generate,*key,*keyAll,*clear,*previous,*next,*check;
    QWidget *restPage,*posePage,*common;
    QDoubleSpinBox *x,*y;
    QSpinBox *columns,*rows,*spacing,*radius,*strength;
    Ease ease=Ease::EaseInOut;
    MeshTool tool=MeshTool::Move;
    bool anim=false,updating=false;
    int scene=-1,layer=-1,frame=-1,n=-1;
    quint64 version=0;
    QSet<int> selected,pinned;
    QImage outside;
    struct Drag {
        int row,frame;
        quint64 version;
        QPointF start,last;
        Mesh next;
        Projection initial;
        QSet<int> selected;
        QString warning;
    };
    std::optional<Drag> drag;
    const Document &doc() const {return s.project.doc;}
    int local() const {return s.sourceFrame();}
    const Mesh *mesh() const {return drag?&drag->next:s.row().mesh?&*s.row().mesh:nullptr;}
    bool eligible() const {return !s.row().stack.group && !stackGuide(s.row());}
    bool editable() const {
        return eligible() && s.row().id==layer && doc().activeScene==scene && s.atSource() &&
               !stackLocked(doc().layers,s.target.row) && stackVisible(doc().layers,s.target.row);
    }
    bool currentDrag() const {
        return drag && drag->version==s.version && drag->row==s.target.row &&
               drag->frame==s.target.frame && editable();
    }
    void warn(const QString &reason) {if (ui.notice) ui.notice(reason);}
    void redraw() {if (ui.preview) ui.preview(nullptr);}
    bool cancel() {
        if (!drag) return false;
        selected=drag->selected;
        drag.reset();
        redraw();
        sync();
        return true;
    }
    bool begin() {
        if (updating || drag || !editable()) return false;
        if (ui.prepare) ui.prepare();
        return editable();
    }
    void accept(std::optional<Mesh> value) {
        if (value && !validMesh(*value)) {
            warn("Check the triangle area and mesh key limit.");
        } else if (editable() && value!=s.row().mesh && ui.commit) {
            auto next=doc();
            next.layers[s.target.row].mesh=std::move(value);
            ui.commit(std::move(next));
        }
        sync();
        redraw();
    }
    template<typename Fn> void edit(Fn fn) {
        if (!begin() || !s.row().mesh) return;
        auto next=*s.row().mesh;
        fn(next);
        accept(std::move(next));
    }
    int firstFrame() const {
        int first=0;
        for (int i=stackParent(doc().layers,s.target.row);i>=0;i=stackParent(doc().layers,i)) {
            const auto &group=doc().layers.at(i);
            if (group.playback) first=std::max(first,group.playback->begin);
        }
        return first;
    }
    void putKey(Mesh &m,int i,QPointF offset) const {
        auto &track=m.offsets[i];
        const int t=local();
        if (track.isEmpty()) {
            const int start=firstFrame();
            if (t>start) track.insert(start,{{},ease});
        }
        auto key=track.value(t,{{},ease});
        key.value=offset;
        track.insert(t,key);
    }
    void eraseKey(Mesh &m,int i) const {
        auto it=m.offsets.find(i);
        if (it==m.offsets.end()) return;
        it->remove(local());
        if (it->isEmpty()) m.offsets.erase(it);
    }
    bool allKeyed(const Mesh &m) const {
        if (selected.isEmpty()) return false;
        const int time=local();
        for (int i:selected) if (!m.offsets.value(i).contains(time)) return false;
        return true;
    }
    void keyPoints(bool every,bool toggle) {
        if (!anim || (!every && selected.isEmpty())) return;
        edit([&](Mesh &m) {
            const bool erase=toggle && allKeyed(m);
            for (int i=0;i<m.vertices.size();++i) if (every || selected.contains(i)) {
                if (erase) eraseKey(m,i);
                else putKey(m,i,pointAt(m.offsets.value(i),local()));
            }
        });
    }
    QVector<int> frames() const {
        if (!s.row().mesh) return {};
        const auto &m=*s.row().mesh;
        if (selected.isEmpty()) return meshFrames(m);
        QSet<int> times;
        for (int i:selected) {
            auto it=m.offsets.constFind(i);
            if (it==m.offsets.cend()) continue;
            for (auto k=it->cbegin();k!=it->cend();++k) times.insert(k.key());
        }
        auto list=times.values();
        std::sort(list.begin(),list.end());
        return list;
    }
    bool jump(int direction) {
        if (drag || !ui.seek || !anim || !direction) return false;
        const auto keys=frames();
        const int t=s.target.frame;
        const auto it=direction>0 ? std::upper_bound(keys.cbegin(),keys.cend(),t)
                                  : std::lower_bound(keys.cbegin(),keys.cend(),t);
        if (direction>0 && it!=keys.cend()) ui.seek(*it);
        else if (direction<0 && it!=keys.cbegin()) ui.seek(*std::prev(it));
        return true;
    }

    void removeSelected() {
        if (selected.isEmpty()) return;
        edit([&](Mesh &m){
            if (anim) {
                for (int v:selected) eraseKey(m,v);
            } else {
                m.triangles.removeIf([&](Triangle t){
                    return selected.contains(t[0]) || selected.contains(t[1]) || selected.contains(t[2]);
                });
                if (m.triangles.isEmpty()) {
                    warn("Keep at least one triangle or remove the mesh.");
                    m=*s.row().mesh;
                } else prune(m);
            }
        });
    }
    bool unfolded(const Mesh &m) const {
        for (auto t:m.triangles)
            if (area(m.vertices,t)*area(s.row().mesh->vertices,t)<=0) return false;
        return true;
    }
    void nudge(QPointF delta) {
        if (selected.isEmpty() || delta.isNull()) return;
        edit([&](Mesh &m) {
            for (int v:selected) {
                if (anim) putKey(m,v,pointAt(m.offsets.value(v),local())+delta);
                else m.vertices[v]+=delta;
            }
            if (!anim && !unfolded(m)) {
                m=*s.row().mesh;
                warn("A rest triangle would fold. Move a shorter distance.");
            }
        });
    }
    void generateGrid() {
        if (!begin()) return;
        QRect bounds({},doc().size);
        if (!scope->currentIndex()) {
            auto content=ink(layerTexture(doc(),s.target.row,local(),true)
                             .convertToFormat(QImage::Format_ARGB32_Premultiplied));
            if (!content.isEmpty()) bounds=content.adjusted(-4,-4,4,4).intersected(bounds);
        }
        const int x=columns->value(),y=rows->value();
        auto m=s.row().mesh ? regenerateMesh(*s.row().mesh,bounds,x,y) :
                              std::optional<Mesh>{gridMesh(bounds,x,y)};
        if (!m || !validMesh(*m)) {
            warn("Cannot keep all keys at this density. Try a smaller grid. The current mesh is unchanged.");
            return;
        }
        selected.clear();
        pinned.clear();
        tool=MeshTool::Move;
        wire->setChecked(true);
        const auto cell=std::max(double(bounds.width())/columns->value(),double(bounds.height())/rows->value());
        radius->setValue(std::clamp(qRound(cell*1.8),5,4096));
        spacing->setValue(std::clamp(qRound(cell*.7),5,120));
        accept(std::move(*m));
    }
    void checkCoverage() {
        if (!begin() || !s.row().mesh) return;
        const auto &m=*s.row().mesh;
        const auto source=layerTexture(doc(),s.target.row,local(),true).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const auto result=warpMesh(source,m,m.vertices,source.size());
        if (result.isNull()) {warn("Unable to measure mesh coverage.");return;}
        QImage mask(source.size(),QImage::Format_ARGB32_Premultiplied);
        if (mask.isNull()) return;
        mask.fill(Qt::transparent);
        int missing=0,painted=0;
        for (int row=0;row<source.height();++row) {
            const auto *a=reinterpret_cast<const QRgb *>(source.constScanLine(row));
            const auto *b=reinterpret_cast<const QRgb *>(result.constScanLine(row));
            auto *dest=reinterpret_cast<QRgb *>(mask.scanLine(row));
            for (int col=0;col<source.width();++col) if (qAlpha(a[col])) {
                ++painted;
                if (!qAlpha(b[col])) {++missing;dest[col]=qPremultiply(qRgba(255,66,91,194));}
            }
        }
        outside=missing?std::move(mask):QImage{};
        coverage->setText(painted ? QString("%1% covered · %2 px outside")
            .arg(std::floor(1000.*(painted-missing)/painted)/10.,0,'f',1).arg(missing) : "No visible artwork");
        coverage->setStyleSheet(ui::style(missing?"color:@playhead":"color:@accent"));
        coverage->show();
        redraw();
    }

    void publish(bool final) {
        if (!currentDrag()) {cancel();return;}
        auto &d=*drag;
        if (final) {
            if (tool==MeshTool::Cut && d.next.triangles!=s.row().mesh->triangles) prune(d.next);
            if (!d.warning.isEmpty()) warn(d.warning);
            auto next=std::move(d.next);
            drag.reset();
            redraw();
            accept(std::move(next));
            return;
        }
        if (!validMesh(d.next)) {
            cancel();
            warn("Mesh edit exceeds the point, triangle or key limit.");
            return;
        }
        if (ui.preview) {
            auto preview=doc();
            preview.layers[s.target.row].mesh=d.next;
            ui.preview(&preview);
        }
        sync();
    }
    void detail(QPointF pt) {
        auto &d=*drag;
        d.last=pt;
        if (tool==MeshTool::Insert) {
            // Continue to locate the stroke in the original surface as
            // triangles split under the cursor.
            QPointF rest;
            if (d.initial.face(*s.row().mesh,pt,&rest)>=0 && subdivide(d.next,rest)) {
                selected={int(d.next.vertices.size())-1};
                d.warning.clear();
            } else d.warning="Insert inside a triangle away from existing points.";
        } else {
            const auto i=d.initial.face(d.next,pt);
            if (i<0) return;
            if (d.next.triangles.size()==1) d.warning="Keep at least one triangle or remove the mesh.";
            else d.next.triangles.removeAt(i);
        }
    }
    bool start(QPointF pt,const QTransform &view,Qt::KeyboardModifiers mods) {
        if (!s.row().mesh || !wire->isChecked() || !begin()) return false;
        Projection mapped(s,*s.row().mesh,view);
        if (mapped.points.isEmpty()) {warn("Restore a nonzero layer scale first.");return false;}
        const auto original=selected;
        if (tool==MeshTool::Move) {
            const auto i=mapped.hit(pt);
            if (i<0) {selected.clear();sync();redraw();return false;}
            if (mods.testFlag(Qt::ShiftModifier)) {
                if (selected.remove(i)) {sync();redraw();return false;}
                selected.insert(i);
            } else if (!selected.contains(i)) selected={i};
        } else selected.clear();
        drag.emplace(Drag{s.target.row,s.target.frame,s.version,pt,pt,*s.row().mesh,std::move(mapped),original,{}});
        if (tool==MeshTool::Cut || tool==MeshTool::Insert) {
            detail(pt);
            publish(false);
        } else {sync();redraw();}
        return true;
    }
    void moveTo(QPointF pt,bool final) {
        if (!currentDrag()) {cancel();return;}
        auto &d=*drag;
        const auto &m=*s.row().mesh;
        const auto &map=d.initial;
        if (tool==MeshTool::Box) {
            // Work in screen coordinates so bone poses, rotation and mirrored
            // views all select the points actually visible under the pen.
            d.last=pt;
            const auto box=QRectF(d.start,pt).normalized();
            selected.clear();
            if (QLineF(d.start,pt).length()<=5.) {
                // A tap toggles just the nearest posed vertex. Empty space
                // clears the picks without changing pins, keys or geometry.
                const int i=map.hit(d.start);
                if (i>=0) {
                    selected=d.selected;
                    if (!selected.remove(i)) selected.insert(i);
                }
            } else {
                for (int i=0;i<map.points.size();++i)
                    if (box.contains(map.points.at(i))) selected.insert(i);
            }
            if (final) drag.reset();
            sync();
            redraw();
            return;
        }
        if (tool==MeshTool::Insert || tool==MeshTool::Cut) {
            const double scale=std::hypot(map.layer.m11(),map.layer.m12());
            const double step=tool==MeshTool::Insert ? std::max(1.,scale*spacing->value()) : 3.;
            const auto start=d.last,delta=pt-start;
            const double length=std::hypot(delta.x(),delta.y());
            const int count=std::min(128,int(length/step));
            for (int i=1;i<=count;++i) detail(start+delta*(step*i/length));
            if (tool==MeshTool::Cut && d.last!=pt) detail(pt);
        } else {
            d.next=m;
            d.warning.clear();
            const auto inv=map.layer.inverted();
            const bool brush=tool==MeshTool::Push;
            if (brush) selected.clear();
            if (pt!=d.start) {
                for (int i=0;i<m.vertices.size();++i) {
                    double weight=1.;
                    if (brush) {
                        if (pinned.contains(i)) continue;
                        const double t=QLineF(inv.map(d.start),inv.map(map.points[i])).length()/radius->value();
                        if (t>=1.) continue;
                        weight=(1.-t)*(1.-t)*(1.+2.*t)*strength->value()/100.;
                        selected.insert(i);
                    } else if (!selected.contains(i)) continue;
                    const auto &basis=map.basis[i];
                    if (!basis.isInvertible()) {d.warning="A collapsed point cannot be moved.";continue;}
                    const auto inverse=basis.inverted();
                    const auto delta=(inverse.map(pt)-inverse.map(d.start))*weight;
                    if (anim) putKey(d.next,i,pointAt(m.offsets.value(i),local())+delta);
                    else d.next.vertices[i]+=delta;
                }
                if (brush && selected.isEmpty()) d.warning="Increase the radius or move closer to a free point.";
                if (!anim && !unfolded(d.next)) {
                    d.warning="A rest triangle would fold. Move a shorter distance.";
                    d.next=m;
                }
            }
        }
        publish(final);
    }

    void paint(QPainter &p,const QTransform &view) const {
        const int time=local();
        if (!wire->isChecked() || !mesh() || !eligible() || time<0 ||
            !stackVisible(doc().layers,s.target.row)) return;
        const auto &m=*mesh();
        const Projection map(s,m,view);
        const auto &pts=map.points;
        if (pts.isEmpty()) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (!anim && !outside.isNull() && !drag) {
            p.save();
            p.setTransform(map.layer);
            p.drawImage(0,0,outside);
            p.restore();
        }
        if (!editable()) p.setOpacity(.45);
        const bool mirrored=map.layer.determinant()<0;
        QPainterPath edges;
        for (const auto &t:m.triangles) {
            const bool flipped=area(pts,t)*area(m.vertices,t)*(mirrored?-1.:1.)<=0;
            if (flipped) {
                p.setPen(QPen(warning,1.25));
                p.setBrush(ui::alpha(warning,52));
                p.drawPolygon(QPolygonF{pts[t[0]],pts[t[1]],pts[t[2]]});
            } else {
                edges.moveTo(pts[t[0]]);
                edges.lineTo(pts[t[1]]);
                edges.lineTo(pts[t[2]]);
                edges.closeSubpath();
            }
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ui::alpha(dark,145),2.35));
        p.drawPath(edges);
        p.setPen(QPen(ui::alpha(meshColor,180),1.05));
        p.drawPath(edges);
        const double regular=pts.size()>1000 ? 1.9 : pts.size()>320 ? 2.65 : 3.75;
        for (int i=0;i<pts.size();++i) {
            const bool active=selected.contains(i);
            const bool keyed=anim && m.offsets.value(i).contains(time);
            const auto at=pts.at(i);
            const double r=active ? 5.75 : regular;
            p.setPen(QPen(dark,1.45));
            p.setBrush(active?activeColor:keyed?QColor(ui::text):meshColor);
            if (pinned.contains(i)) {
                const double size=r+1.;
                p.drawRoundedRect(QRectF(at-QPointF(size,size),QSizeF(size*2,size*2)),1.6,1.6);
                p.setBrush(dark);
                p.drawEllipse(at,1.2,1.2);
            } else if (keyed) {
                p.drawPolygon(QPolygonF{at-QPointF(0,r+1),at+QPointF(r+1,0),
                                        at+QPointF(0,r+1),at-QPointF(r+1,0)});
            } else p.drawEllipse(at,r,r);
        }
        if (tool==MeshTool::Box && drag) {
            const auto box=QRectF(drag->start,drag->last).normalized();
            p.setBrush(ui::alpha(activeColor,30));
            p.setPen(QPen(dark,2.5));
            p.drawRect(box);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(activeColor,1.5,Qt::DashLine));
            p.drawRect(box);
        }
        if (tool==MeshTool::Push && drag) {
            auto brush=map.layer;
            const auto center=brush.inverted().map(drag->start);
            p.setTransform(brush);
            QPen outline(activeColor,1.5);
            outline.setCosmetic(true);
            p.setPen(outline);
            p.setBrush(ui::alpha(activeColor,24));
            p.drawEllipse(center,radius->value(),radius->value());
        }
        p.restore();
    }

    void setMode(bool pose,MeshTool t=MeshTool::Move) {
        cancel();
        anim=pose;
        tool=t;
        if (tool!=MeshTool::Move && tool!=MeshTool::Box) selected.clear();
        wire->setChecked(true);
        sync();
        redraw();
    }
    void sync() {
        if (updating) return;
        QScopedValueRollback<bool> guard(updating,true);
        if (drag && !currentDrag()) cancel();
        const bool switched=layer!=s.row().id || scene!=doc().activeScene;
        if (switched || s.version!=version || frame!=s.target.frame) {
            coverage->hide();
            outside={};
            frame=s.target.frame;
            version=s.version;
        }
        const auto *m=mesh();
        const auto count=s.row().mesh ? int(s.row().mesh->vertices.size()) : 0;
        if (switched || n!=count) {
            layer=s.row().id;
            scene=doc().activeScene;
            // Subdivision appends vertices without changing existing indices.
            if (switched || n>=count || tool!=MeshTool::Insert) {
                selected.clear();
                pinned.clear();
            }
            if (switched || !m) {
                anim=m && !m->offsets.isEmpty();
                tool=MeshTool::Move;
            }
            n=count;
        }
        // A rejected insertion can leave the preview point outside the committed grid.
        selected.removeIf([m](int i){return !m || i>=m->vertices.size();});
        int shown=0;
        for (int i=0;i<doc().layers.size();++i) {
            const auto &row=doc().layers.at(i);
            if (row.stack.group || stackGuide(row) || stackHidden(doc().layers,i)) continue;
            if (shown>=layers->count()) layers->addItem(row.name,i);
            else if (layers->itemData(shown).toInt()!=i || layers->itemText(shown)!=row.name) {
                layers->setItemText(shown,row.name);
                layers->setItemData(shown,i);
            }
            ++shown;
        }
        while (layers->count()>shown) layers->removeItem(layers->count()-1);
        layers->setCurrentIndex(layers->findData(s.target.row));
        const bool enabled=editable();
        QString issue;
        if (!eligible()) issue="Choose an artwork layer.";
        else if (!stackVisible(doc().layers,s.target.row)) issue="Show this layer and its parents to edit.";
        else if (!s.atSource()) issue=frameEditWarning(doc(),s.target.row,s.target.frame);
        else if (!enabled) issue="Unlock this layer and its parents to edit.";
        else if (drag) issue=drag->warning;
        else if (tool==MeshTool::Box) issue="Tap points or drag a box. Tap empty space to clear.";
        message->setText(issue);
        message->setVisible(!issue.isEmpty());
        common->setVisible(m);
        check->setVisible(m);
        common->setEnabled(enabled);
        restPage->setVisible(!anim);
        restPage->setEnabled(enabled);
        posePage->setVisible(anim);
        posePage->setEnabled(enabled);
        setup->setChecked(!anim);
        animate->setChecked(anim);
        animate->setEnabled(m);
        remove->setVisible(m);
        remove->setEnabled(enabled);
        wire->setEnabled(m);
        counts->setVisible(m);
        generate->setText(m?"Replace grid":"Create mesh");
        if (!m) return;
        counts->setText(QString("%1 POINTS   ·   %2 FACES").arg(m->vertices.size()).arg(m->triangles.size()));
        selection->setText(QString("%1 selected%2").arg(selected.size()).arg(pinned.isEmpty() ?
            QString() : QString("   ·   %1 pinned").arg(pinned.size())));
        move->setChecked(tool==MeshTool::Move);
        insert->setChecked(tool==MeshTool::Insert);
        cut->setChecked(tool==MeshTool::Cut);
        push->setChecked(tool==MeshTool::Push);
        boxSelect->setText(tool==MeshTool::Box?"Done":"Select");
        boxSelect->setChecked(tool==MeshTool::Box);
        insert->setVisible(!anim);
        cut->setVisible(!anim);
        push->setVisible(anim);
        pin->setVisible(anim);
        const bool any=!selected.isEmpty();
        pin->setEnabled(any && !drag);
        pin->setChecked(any && pinned.contains(selected));
        pin->setText(pin->isChecked()?"Unpin":"Pin");
        clearPins->setVisible(anim);
        clearPins->setEnabled(!pinned.isEmpty() && !drag);
        removePoint->setVisible(!anim);
        removePoint->setEnabled(any);
        spacing->setVisible(!anim && tool==MeshTool::Insert);
        x->setEnabled(selected.size()==1);
        y->setEnabled(selected.size()==1);
        if (selected.size()==1) {
            const auto v=*selected.cbegin();
            auto position=m->vertices.at(v);
            if (anim) position+=pointAt(m->offsets.value(v),local());
            x->setValue(position.x());
            y->setValue(position.y());
        } else {x->clear();y->clear();}
        if (!anim) return;
        const auto keys=frames();
        previous->setEnabled(!keys.isEmpty() && keys.first()<s.target.frame);
        next->setEnabled(!keys.isEmpty() && keys.last()>s.target.frame);
        inlineCurve->hide();
        if (any && keys.contains(local())) {
            for (auto i=m->offsets.cbegin();i!=m->offsets.cend();++i)
                if (selected.contains(i.key()) && i->contains(local())) {
                    ease=i->value(local()).ease;
                    inlineCurve->showKey(ease,i->value(local()).curve);
                    break;
                }
        }
        const bool keyed=allKeyed(*m);
        key->setIcon(workspaceIcon(keyed?Glyph::Keyed:!any || keys.isEmpty()?Glyph::Key:Glyph::KeyBetween,meshColor));
        key->setText(keyed ? "Remove keys" : "Key selected");
        key->setEnabled(any && !drag);
        timing->setEnabled(any && !drag);
        clear->setEnabled(any && keys.contains(local()));
        reset->setEnabled(any);
        timing->setCurrentIndex(int(ease));
    }

    explicit Panel(LiveMesh &owner,Session &session):ui(owner),s(session) {
        ui.setObjectName("liveMesh");
        ui.setAccessibleName("Mesh deformation");
        ui.setStyleSheet(R"(
            QWidget#liveMesh QScrollArea {background:transparent;border:none;}
            QWidget#liveMesh QWidget#meshContent {background:transparent;}
            QWidget#liveMesh QPushButton {padding:4px 6px;}
            QWidget#liveMesh QLabel {background:transparent;}
            QWidget#liveMesh QSpinBox, QWidget#liveMesh QDoubleSpinBox {padding:5px 6px;}
        )");
        auto *root=new QVBoxLayout(&ui);
        root->setContentsMargins(10,5,10,10);
        root->setSpacing(7);
        auto *header=line(root);
        caption(header,"MESH");
        wire=button(header,"Wire",{},Glyph::Eye,"Show mesh handles",true);
        wire->setChecked(true);
        auto *close=button(header,"Close",{},Glyph::Close,"Close mesh inspector");
        connect(close,&QPushButton::clicked,&ui,[this]{if (ui.closeRequested) ui.closeRequested();});
        connect(wire,&QPushButton::toggled,&ui,[this](bool on) {
            wire->setIcon(workspaceIcon(on?Glyph::Eye:Glyph::EyeOff));
            redraw();
        });
        layers=choice(root,"Layer","Mesh layer");
        connect(layers,&QComboBox::activated,&ui,[this](int i){
            if (!updating && i>=0 && ui.chooseRow) ui.chooseRow(layers->itemData(i).toInt());
        });
        auto *tabs=line(root);
        setup=button(tabs,"Setup","Setup",Glyph::Mesh,"Edit triangle topology without creating keys",true);
        animate=button(tabs,"Animate","Animate",Glyph::Key,"Animate mesh offsets at the playhead",true);
        connect(setup,&QPushButton::clicked,&ui,[this]{setMode(false);});
        connect(animate,&QPushButton::clicked,&ui,[this]{setMode(true);});
        message=new QLabel;
        message->setWordWrap(true);
        message->setStyleSheet(ui::style("color:@playhead;"));
        root->addWidget(message);
        auto *scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        root->addWidget(scroll,1);
        auto *content=new QWidget;
        content->setObjectName("meshContent");
        auto *stack=new QVBoxLayout(content);
        stack->setContentsMargins(0,3,3,0);
        stack->setSpacing(9);
        scroll->setWidget(content);
        auto block=[stack](QWidget *&w){
            w=new QWidget;
            w->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            auto *box=new QVBoxLayout(w);
            box->setContentsMargins(0,0,0,0);
            box->setSpacing(8);
            stack->addWidget(w);
            return box;
        };
        counts=caption(stack);
        auto *tools=block(common);
        auto *modes=line(tools);
        move=button(modes,"Move","Move",Glyph::Move,"Drag vertices. Shift-click to add to selection.",true);
        insert=button(modes,"Insert","Add",Glyph::Plus,"Split faces with a click or a continuous stroke",true);
        cut=button(modes,"Cut","Cut",Glyph::Eraser,"Cut triangles, including the artwork they contain",true);
        push=button(modes,"Push","Push",Glyph::Liquify,"Drag to pose nearby vertices",true);
        boxSelect=button(modes,"Box","Select",Glyph::Frame,"Tap to toggle vertices or drag a box. Switch to Move to pose.",true);
        boxSelect->setIcon({});
        connect(boxSelect,&QPushButton::clicked,&ui,[this]{setMode(anim,tool==MeshTool::Box?MeshTool::Move:MeshTool::Box);});
        connect(move,&QPushButton::clicked,&ui,[this]{setMode(anim);});
        connect(insert,&QPushButton::clicked,&ui,[this]{setMode(false,MeshTool::Insert);});
        connect(cut,&QPushButton::clicked,&ui,[this]{setMode(false,MeshTool::Cut);});
        connect(push,&QPushButton::clicked,&ui,[this]{setMode(true,MeshTool::Push);});
        auto *sel=line(tools);
        selection=caption(sel);
        selection->setObjectName("meshSelection");
        auto *all=button(sel,"SelectAll",{},Glyph::Frame,"Select all vertices");
        removePoint=button(sel,"Delete",{},Glyph::Trash,"Remove selected points and adjacent triangles");
        connect(all,&QPushButton::clicked,&ui,[this]{selectAll();});
        connect(removePoint,&QPushButton::clicked,&ui,[this]{removeSelected();});
        auto *protection=line(tools);
        pin=button(protection,"Pin","Pin",Glyph::Lock,"Protect selected vertices from Push",true);
        clearPins=button(protection,"ClearPins","Clear all pins",Glyph::Unlock,"Clear all Push protection on this mesh");
        protection->setStretch(0,2);
        protection->setStretch(1,3);
        connect(pin,&QPushButton::clicked,&ui,[this]{
            if (selected.isEmpty() || drag || !editable()) return;
            if (pinned.contains(selected)) pinned.subtract(selected);
            else pinned.unite(selected);
            sync();redraw();
        });
        connect(clearPins,&QPushButton::clicked,&ui,[this]{
            if (drag || !editable()) return;
            pinned.clear();sync();redraw();
        });
        auto *coords=line(tools);
        x=field<QDoubleSpinBox>(coords,"X","X   ",-HandleLimit,HandleLimit,0);
        y=field<QDoubleSpinBox>(coords,"Y","Y   ",-HandleLimit,HandleLimit,0);
        for (auto *spin:{x,y}) {
            spin->setToolTip("Selected vertex in layer pixels, before bone deformation");
            connect(spin,&QDoubleSpinBox::valueChanged,&ui,[this,spin](double value){
                if (updating || !mesh() || selected.size()!=1) return;
                const auto i=*selected.cbegin();
                auto pt=mesh()->vertices.at(i);
                if (anim) pt+=pointAt(mesh()->offsets.value(i),local());
                nudge(spin==x?QPointF(value-pt.x(),0):QPointF(0,value-pt.y()));
            });
        }
        spacing=field<QSpinBox>(line(tools),"Spacing","Add spacing    ",1,1024,32);
        spacing->setSuffix(" px");

        auto *rest=block(restPage);
        caption(rest,"GRID");
        scope=choice(rest,"Scope","Mesh area",{"Artwork bounds","Full page"});
        auto *grid=line(rest);
        columns=field<QSpinBox>(grid,"Columns","Cols   ",1,63,8);
        rows=field<QSpinBox>(grid,"Rows","Rows   ",1,63,6);
        generate=button(rest,"Generate","Create mesh",Glyph::Grid,"Rebuild the grid and keep keyed vertices and their animation");
        connect(generate,&QPushButton::clicked,&ui,[this]{generateGrid();});
        check=button(rest,"Check","Check coverage",Glyph::Eye,"Measure coverage on this source frame. Missing pixels appear in red.");
        connect(check,&QPushButton::clicked,&ui,[this]{checkCoverage();});
        coverage=caption(rest);
        coverage->setObjectName("meshCoverage");
        coverage->hide();

        auto *pose=block(posePage);
        caption(pose,"POINT KEYS");
        auto *nav=line(pose);
        previous=button(nav,"Previous",{},Glyph::Previous,"Previous point key");
        timing=choice(nav,"Ease","Outgoing easing for point keys");
        for (int i=0;i<int(Ease::Count);++i) timing->addItem(easeName(Ease(i)));
        next=button(nav,"Next",{},Glyph::Next,"Next point key");
        connect(previous,&QPushButton::clicked,&ui,[this]{jump(-1);});
        connect(next,&QPushButton::clicked,&ui,[this]{jump(1);});
        connect(timing,&QComboBox::activated,&ui,[this](int index) {
            if (updating || selected.isEmpty() || index<0 || index>=int(Ease::Count)) return;
            ease=Ease(index);
            edit([&](Mesh &m) {
                for (auto i=m.offsets.begin();i!=m.offsets.end();++i)
                    if (selected.contains(i.key()) && i->contains(local()))
                        (*i)[local()].ease=ease;
            });
        });
        inlineCurve=new InlineCurve(pose,"meshInlineCurve");
        inlineCurve->changed=[this](EaseCurve c) {
            if (updating || !anim) return;
            edit([&](Mesh &m){
                for (auto i=m.offsets.begin();i!=m.offsets.end();++i)
                    if (selected.contains(i.key()) && i->contains(local()))
                        (*i)[local()].curve=c;
            });
        };
        auto *keys=line(pose);
        key=button(keys,"Key","Key selected",Glyph::Key,"Toggle keys for selected vertices at the playhead");
        keyAll=button(keys,"KeyAll","Key all",Glyph::KeyAll,"Key all vertices at the playhead");
        keys->setStretch(0,3);
        keys->setStretch(1,2);
        connect(key,&QPushButton::clicked,&ui,[this]{keyPoints(false,true);});
        auto *actions=line(pose);
        reset=button(actions,"Reset","Reset",Glyph::Reset,"Key zero offsets on the selected vertices");
        clear=button(actions,"Clear",{},Glyph::Trash,"Delete this frame’s selected point keys");
        connect(keyAll,&QPushButton::clicked,&ui,[this]{keyPoints(true,false);});
        connect(reset,&QPushButton::clicked,&ui,[this]{
            edit([&](Mesh &m){for (int i:selected) putKey(m,i,{});});
        });
        connect(clear,&QPushButton::clicked,&ui,[this]{removeSelected();});
        caption(pose,"PUSH BRUSH");
        radius=field<QSpinBox>(line(pose),"Radius","Radius      ",1,4096,100);
        radius->setSuffix(" px");
        strength=field<QSpinBox>(line(pose),"Strength","Strength   ",1,100,70);
        strength->setSuffix("%");
        stack->addStretch();
        remove=button(root,"Remove","Remove mesh",Glyph::Trash,"Remove the deformation and restore the original artwork");
        connect(remove,&QPushButton::clicked,&ui,[this]{if (begin()) accept(std::nullopt);});
        sync();
    }
    void selectAll() {
        if (!mesh() || drag || !editable()) return;
        for (int i=0;i<mesh()->vertices.size();++i) selected.insert(i);
        sync();
        redraw();
    }
};

LiveMesh::LiveMesh(Session &s,QWidget *parent):CanvasInspector(parent),panel(std::make_unique<Panel>(*this,s)) {}
LiveMesh::~LiveMesh()=default;
void LiveMesh::open() {
    panel->cancel();
    panel->layer=-1;
    panel->wire->setChecked(true);
    panel->sync();
    panel->redraw();
}
void LiveMesh::sync() {panel->sync();}
void LiveMesh::overlay(QPainter &p,const QTransform &view) const {panel->paint(p,view);}
bool LiveMesh::press(QPointF pt,const QTransform &view,Qt::KeyboardModifiers mods) {
    return panel->start(pt,view,mods);
}
void LiveMesh::move(QPointF pt,const QTransform &,Qt::KeyboardModifiers,bool final) {
    panel->moveTo(pt,final);
}
bool LiveMesh::cancel() {return panel->cancel();}
Qt::CursorShape LiveMesh::cursorAt(QPointF,const QTransform &) const {
    if (!panel->editable() || !panel->wire->isChecked() || !panel->mesh()) return Qt::ArrowCursor;
    if (panel->tool!=MeshTool::Move) return Qt::CrossCursor;
    return panel->drag?Qt::ClosedHandCursor:Qt::OpenHandCursor;
}
bool LiveMesh::keyPress(int key,Qt::KeyboardModifiers mods) {
    if ((mods & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))==Qt::ControlModifier && key==Qt::Key_A) {
        panel->selectAll();
        return true;
    }
    if (mods & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier)) return false;
    if (key==Qt::Key_Backspace || key==Qt::Key_Delete) {
        panel->removeSelected();
        return true;
    }
    if (panel->selected.isEmpty()) return false;
    const double step=mods.testFlag(Qt::ShiftModifier)?10:1;
    switch (key) {
    case Qt::Key_Up:panel->nudge({0,-step});break;
    case Qt::Key_Down:panel->nudge({0,step});break;
    case Qt::Key_Left:panel->nudge({-step,0});break;
    case Qt::Key_Right:panel->nudge({step,0});break;
    default:return false;
    }
    return true;
}
bool LiveMesh::toggleKey() {
    if (!panel->anim || !panel->mesh()) return false;
    panel->keyPoints(false,true);
    return true;
}
bool LiveMesh::jumpKey(int direction) {return panel->jump(direction);}
}
