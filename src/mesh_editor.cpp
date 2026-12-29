#include "mesh_editor.h"
#include "model.h"
#include <QtWidgets>
#include <cmath>

namespace cel {
namespace {
const QColor aqua("#78ebde"),peach("#ffcf83"),warning("#ff827c"),dark("#171d2b");
enum class Tool { Move, Insert, Cut, Push };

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

class Board final : public QWidget {
public:
    Mesh mesh;
    QImage source;
    int frame=0;
    Tool tool=Tool::Move;
    bool animate=false,playing=false,wire=true;
    int radius=100,strength=70,spacing=32;
    Ease ease=Ease::EaseInOut;
    QSet<int> selected;
    QVector<Mesh> undo,redo;
    QString feedback;
    std::function<void()> refresh;
    QRect content;
    int painted=0,missing=0;
    bool dragging=false;
    QVector<QPointF> points() const {return animate ? meshPose(mesh,frame) : mesh.vertices;}
    void fit(bool all) {
        pan={};
        if (all) {
            fitBox=source.rect();
        } else {
            fitBox=QRectF(content);
            for (auto p : points()) fitBox|=QRectF(p,QSizeF(.001,.001));
            if (fitBox.isEmpty()) fitBox=source.rect();
        }
        zoom=1;
        update();
    }
    QTransform view() const {
        QTransform transform;
        const double scale=zoom*std::min((width()-68.)/fitBox.width(),(height()-68.)/fitBox.height());
        transform.translate(width()*.5+pan.x(),height()*.5+pan.y());
        transform.scale(scale,scale);
        transform.translate(-fitBox.center().x(),-fitBox.center().y());
        return transform;
    }
    void updateMask() {
        // The source and destination agree in Setup. Only pixels inside
        // actual faces contribute to the coverage readout.
        auto covered=warpMesh(source,mesh,mesh.vertices,source.size());
        missing=painted=0;
        outside=QImage(source.size(),QImage::Format_ARGB32_Premultiplied);
        outside.fill(Qt::transparent);
        if (covered.isNull()) {feedback="The mesh is too complex to draw.";return;}
        for (int y=content.top();y<=content.bottom();++y) {
            const auto *a=reinterpret_cast<const QRgb *>(source.constScanLine(y));
            const auto *b=reinterpret_cast<const QRgb *>(covered.constScanLine(y));
            auto *out=reinterpret_cast<QRgb *>(outside.scanLine(y));
            for (int x=content.left();x<=content.right();++x) if (qAlpha(a[x])) {
                ++painted;
                if (!qAlpha(b[x])) {out[x]=qPremultiply(qRgba(255,60,75,190));++missing;}
            }
        }
    }
    void history(bool back) {
        if (dragging) return;
        auto &from=back ? undo : redo;
        if (from.isEmpty()) return;
        (back ? redo : undo).append(mesh);
        mesh=from.takeLast();
        selected.clear();
        feedback.clear();
        updateMask();
        refresh();
    }
    void commit(const Mesh &previous) {
        if (mesh!=previous) {
            if (!validMesh(mesh)) {
                mesh=previous;
                selected.clear();
                feedback="This change exceeds the mesh or key limit.";
            } else {
                if (undo.size()>=32) undo.removeFirst();
                undo.append(previous);
                redo.clear();
                if (mesh.vertices!=previous.vertices || mesh.triangles!=previous.triangles) updateMask();
            }
        }
        refresh();
    }
    void change(const std::function<void()> &edit) {
        if (dragging || playing) return;
        feedback.clear();
        const auto previous=mesh;
        edit();
        commit(previous);
    }
    void key(int i,QPointF offset) {
        auto &track=mesh.offsets[i];
        if (track.isEmpty() && frame>0) track.insert(0,{{},ease});
        const auto timing=track.contains(frame) ? track.value(frame).ease : ease;
        track.insert(frame,{offset,timing});
    }
    bool restMove(const Mesh &initial,QPointF delta) {
        for (int i : std::as_const(selected)) mesh.vertices[i]=initial.vertices.at(i)+delta;
        for (auto t : std::as_const(mesh.triangles)) {
            if (area(mesh.vertices,t)*area(initial.vertices,t)<=0) {
                mesh=initial;
                feedback="A rest triangle would fold. Move a shorter distance.";
                return false;
            }
        }
        return true;
    }
    void nudge(QPointF delta) {
        if (selected.isEmpty() || delta.isNull()) return;
        change([&]{
            if (animate) {
                for (int i : std::as_const(selected)) key(i,pointAt(mesh.offsets.value(i),frame)+delta);
            } else {
                const auto initial=mesh;
                restMove(initial,delta);
            }
        });
    }
    void removeSelected() {
        change([&]{
            if (animate) {
                for (int idx : std::as_const(selected)) {
                    auto it=mesh.offsets.find(idx);
                    if (it==mesh.offsets.end()) continue;
                    it->remove(frame);
                    if (it->isEmpty()) mesh.offsets.erase(it);
                }
            } else {
                const auto copied=mesh.triangles;
                mesh.triangles.removeIf([&](const Triangle &t) {
                    return selected.contains(t[0]) || selected.contains(t[1]) || selected.contains(t[2]);
                });
                if (mesh.triangles.isEmpty()) {
                    mesh.triangles=copied;
                    feedback="Keep at least one triangle or use Remove mesh.";
                    return;
                }
                prune(mesh);
                selected.clear();
            }
        });
    }
    void setMode(bool enabled,Tool t=Tool::Move) {
        if (dragging) cancel();
        animate=enabled;
        tool=t;
        feedback.clear();
        if (t!=Tool::Move) selected.clear();
        setCursor(t==Tool::Move ? Qt::ArrowCursor : Qt::CrossCursor);
        refresh();
    }
    void cancel() {
        if (!dragging) return;
        mesh=baseline;
        dragging=false;
        selected.clear();
        refresh();
    }
private:
    QImage outside;
    Mesh baseline;
    QRectF fitBox;
    QPointF pan,cursorPos,origin,down,last;
    double zoom=1;
    bool panning=false,hover=false;
    int faceUnder(QPointF at) const {
        for (int i=0;i<mesh.triangles.size();++i)
            if (contains(weights(mesh,mesh.triangles[i],at))) return i;
        return -1;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(),QColor("#13151d"));
        const auto v=view();
        auto placed=points();
        const auto page=v.mapRect(QRectF(source.rect()));
        p.fillRect(page,QColor("#252939"));
        p.save();
        p.setTransform(v);
        if (animate) p.drawImage(0,0,warpMesh(source,mesh,placed,source.size()));
        else {
            p.drawImage(0,0,source);
            if (!dragging && missing) p.drawImage(0,0,outside);
        }
        p.restore();
        if (playing) return;
        if (wire || tool==Tool::Cut) {
            QVector<QPointF> screen;
            for (auto pt : std::as_const(placed)) screen.append(v.map(pt));
            const int hot=(hover && tool==Tool::Cut) ? faceUnder(v.inverted().map(cursorPos)) : -1;
            for (int i=0;i<mesh.triangles.size();++i) {
                const auto t=mesh.triangles.at(i);
                const bool folded=animate && area(placed,t)*area(mesh.vertices,t)<=0;
                p.setPen(QPen(folded || i==hot ? warning : QColor(98,230,219,156),.95));
                p.setBrush(i==hot || folded ? QColor(254,114,105,75) : QColor(24,116,128,22));
                const QPointF tri[]={screen[t[0]],screen[t[1]],screen[t[2]]};
                p.drawPolygon(tri,3);
            }
            for (int i=0;i<screen.size();++i) {
                const auto it=mesh.offsets.constFind(i);
                const bool keyed=it!=mesh.offsets.cend() && it->contains(frame);
                const auto color=selected.contains(i) ? peach : keyed ? QColor("#e8c2ff") : aqua;
                p.setPen(QPen(dark,1.1));
                p.setBrush(color);
                const double r=selected.contains(i) ? 4.8 : 3.3;
                if (keyed && animate) {
                    const auto at=screen[i];
                    p.drawPolygon(QPolygonF{at-QPointF(0,r+1),at+QPointF(r+1,0),
                                            at+QPointF(0,r+1),at-QPointF(r+1,0)});
                } else p.drawEllipse(screen[i],r,r);
            }
        }
        if (tool==Tool::Push && hover) {
            p.setPen(QPen(peach,1.25));
            p.setBrush(QColor(255,207,131,23));
            p.drawEllipse(cursorPos,radius*v.m11(),radius*v.m11());
        }
    }
    void wheelEvent(QWheelEvent *e) override {
        if (dragging) return;
        const auto point=view().inverted().map(e->position());
        zoom=std::clamp(zoom*std::pow(1.0015,e->angleDelta().y()),.2,18.);
        pan+=e->position()-view().map(point);
        update();
    }
    void insert(QPointF pos) {
        last=pos;
        if (subdivide(mesh,pos)) {
            selected={int(mesh.vertices.size()-1)};
            feedback.clear();
        } else feedback="Add a point inside a triangle, away from existing vertices.";
    }
    void cut(QPointF pos) {
        if (mesh.triangles.size()==1) {feedback="Keep one triangle or use Remove mesh.";return;}
        const int i=faceUnder(pos);
        if (i>=0) mesh.triangles.remove(i);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (playing || dragging || panning) return;
        setFocus();
        cursorPos=e->position();
        hover=true;
        feedback.clear();
        if (e->button()==Qt::RightButton || e->button()==Qt::MiddleButton) {
            down=e->position();panning=true;origin=pan;return;
        }
        if (e->button()!=Qt::LeftButton) return;
        const auto t=view();
        last=down=t.inverted().map(e->position());
        if (tool==Tool::Move) {
            const auto p=points();
            int nearest=-1;
            double distance=10;
            for (int i=0;i<p.size();++i) {
                const double d=QLineF(t.map(p[i]),e->position()).length();
                if (d<distance) {distance=d;nearest=i;}
            }
            if (nearest<0) {selected.clear();refresh();return;}
            if (e->modifiers().testFlag(Qt::ShiftModifier)) {
                if (selected.remove(nearest)) {refresh();return;}
                selected.insert(nearest);
            } else if (!selected.contains(nearest)) selected={nearest};
        }
        dragging=true;
        baseline=mesh;
        if (tool==Tool::Insert) insert(down);
        if (tool==Tool::Cut) cut(down);
        refresh();
    }
    void dragTo(QPointF pos) {
        if (tool==Tool::Cut || tool==Tool::Insert) {
            if (pos==last) return;
            const auto step=tool==Tool::Insert ? double(spacing) : std::max(1.,3./view().m11());
            const auto delta=pos-last;
            const double length=std::hypot(delta.x(),delta.y());
            const int count=std::min(128,int(length/step));
            const auto start=last;
            for (int i=1;i<=count;++i) {
                const auto at=start+delta*(step*i/length);
                if (tool==Tool::Insert) insert(at); else cut(at);
            }
            if (tool==Tool::Cut) {cut(pos);last=pos;}
        } else {
            mesh=baseline;
            const auto delta=pos-down;
            if (delta.isNull()) return;
            if (tool==Tool::Push) {
                selected.clear();
                const auto initial=meshPose(baseline,frame);
                for (int i=0;i<initial.size();++i) {
                    const double d=QLineF(initial[i],down).length()/radius;
                    if (d>=1) continue;
                    const double amount=(1-d)*(1-d)*(1+2*d)*strength/100.;
                    key(i,initial[i]-mesh.vertices.at(i)+delta*amount);
                    selected.insert(i);
                }
                feedback=selected.isEmpty() ? "Move closer to a vertex or increase the radius." : QString{};
            } else if (animate) {
                for (int i : std::as_const(selected)) key(i,pointAt(baseline.offsets.value(i),frame)+delta);
            } else {
                feedback.clear();
                restMove(baseline,delta);
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        cursorPos=e->position();
        hover=true;
        if (panning) pan=origin+cursorPos-down;
        if (dragging) dragTo(view().inverted().map(cursorPos));
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        panning=false;
        if (!dragging) return;
        dragTo(view().inverted().map(e->position()));
        if (tool==Tool::Cut && mesh.triangles.size()!=baseline.triangles.size()) prune(mesh);
        dragging=false;
        commit(baseline);
        baseline={};
    }
    void leaveEvent(QEvent *) override {hover=false;update();}
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key()==Qt::Key_Escape && dragging) return cancel();
        const int n=event->modifiers().testFlag(Qt::ShiftModifier) ? 10 : 1;
        if (event->key()==Qt::Key_Left) return nudge(QPointF(-n,0));
        if (event->key()==Qt::Key_Right) return nudge(QPointF(n,0));
        if (event->key()==Qt::Key_Up) return nudge(QPointF(0,-n));
        if (event->key()==Qt::Key_Down) return nudge(QPointF(0,n));
        if (event->key()==Qt::Key_Backspace || event->key()==Qt::Key_Delete) return removeSelected();
        if (event->matches(QKeySequence::SelectAll)) {
            for (int i=0;i<mesh.vertices.size();++i) selected.insert(i);
            refresh();
            return;
        }
        QWidget::keyPressEvent(event);
    }
};

class Scrub final : public QSlider {
public:
    QVector<int> keys;
    Scrub() : QSlider(Qt::Horizontal) {setMinimumHeight(36);}
    void paintEvent(QPaintEvent *e) override {
        QSlider::paintEvent(e);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        for (int f : keys) {
            const double x=7.+(width()-14.)*f/std::max(1,maximum());
            painter.setBrush(f==value() ? peach : aqua);
            painter.drawPolygon(QPolygonF{{x,0},{x-4,4},{x,8},{x+4,4}});
        }
    }
    void seek(double x) {
        const double t=(x-7.)/std::max(1,width()-14);
        setValue(qRound(maximum()*t));
    }
    void mousePressEvent(QMouseEvent *e) override {seek(e->position().x());}
    void mouseMoveEvent(QMouseEvent *e) override {if (e->buttons()&Qt::LeftButton) seek(e->position().x());}
};
} // namespace

bool editMesh(QWidget *parent,std::optional<Mesh> &value,const QImage &texture,int frame,int length,int fps) {
    if (texture.isNull() || !Document::supportsCanvas(texture.size()) ||
        frame<0 || frame>=MaxFrames || length<=0 || length>MaxFrames || fps<=0 ||
        (value && !validMesh(*value))) return false;
    QDialog dialog(parent);
    dialog.setWindowTitle("Mesh deformation");
    dialog.setObjectName("meshEditor");
    dialog.setStyleSheet(R"(
        QDialog#meshEditor {background:#1b1d23;}
        QFrame#meshPanel {background:#20232c;border:1px solid #363946;border-radius:8px;}
        QLabel[heading="true"] {color:#aeb5c9;font-size:11px;font-weight:600;letter-spacing:1px;}
        QDialog#meshEditor QPushButton {padding:4px 8px;}
        QDialog#meshEditor QCheckBox, QFrame#meshPanel QLabel {background:transparent;color:#e4e6ef;}
        QFrame#meshPanel QLabel[heading="true"] {color:#aeb5c9;}
        QFrame#meshPanel QLabel#meshTip {color:#b9bed2;}
        QStackedWidget, QWidget#meshSetupPage, QWidget#meshPosePage {background:transparent;}
    )");
    auto *stack=new QVBoxLayout(&dialog);
    auto row=[](QVBoxLayout *parent){
        auto *line=new QHBoxLayout;parent->addLayout(line);return line;
    };
    auto button=[](QBoxLayout *layout,const QString &name,const QString &label,bool toggle=false){
        auto *b=new QPushButton(label);
        b->setAutoDefault(false);
        b->setObjectName(name);
        b->setCheckable(toggle);
        layout->addWidget(b);
        return b;
    };
    auto field=[](QString name,int lo,int hi,int initial){
        auto *box=new QSpinBox;
        box->setRange(lo,hi);
        box->setObjectName(name);
        box->setKeyboardTracking(false);
        box->setValue(initial);
        return box;
    };
    auto *bar=row(stack);
    auto *middle=row(stack);
    stack->setStretch(1,1);
    auto *transport=row(stack);
    auto *footer=row(stack);
    auto *setup=button(bar,"meshSetup","Setup",true);
    auto *pose=button(bar,"meshAnimate","Animate",true);
    bar->addSpacing(12);
    auto *fit=button(bar,"meshFit","Fit mesh");
    auto *allPage=button(bar,"meshPage","Fit page");
    auto *wire=new QCheckBox("Show mesh");
    wire->setChecked(true);
    wire->setObjectName("meshWire");
    bar->addWidget(wire);
    bar->addStretch();
    auto *undo=button(bar,"meshUndo","Undo");
    auto *redo=button(bar,"meshRedo","Redo");
    auto *board=new Board;
    board->setObjectName("meshBoard");
    board->setAccessibleName("Mesh canvas");
    board->setFocusPolicy(Qt::StrongFocus);
    board->setMouseTracking(true);
    board->setMinimumSize(360,230);
    board->source=texture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    board->frame=frame;
    board->content=ink(board->source);
    const auto bounds=board->content.isEmpty() ? texture.rect() :
        board->content.adjusted(-4,-4,4,4).intersected(texture.rect());
    const auto cell=std::max(bounds.width(),bounds.height())/8.;
    const int cols=std::clamp(qRound(bounds.width()/cell),2,8);
    const int rows=std::clamp(qRound(bounds.height()/cell),2,8);
    board->mesh=value ? *value : gridMesh(bounds,cols,rows);
    auto &mesh=board->mesh;
    board->animate=!mesh.offsets.isEmpty();
    board->fit(false);
    board->updateMask();
    middle->addWidget(board,1);
    auto *inspector=new QFrame;
    inspector->setObjectName("meshPanel");
    inspector->setFixedWidth(256);
    auto *panel=new QVBoxLayout(inspector);
    panel->setSpacing(7);
    middle->addWidget(inspector);
    auto section=[](QVBoxLayout *layout,QString name) {
        auto *label=new QLabel(name);
        label->setProperty("heading",true);
        layout->addWidget(label);
        return label;
    };
    auto *counts=section(panel,{});
    auto *coverage=new QLabel;
    coverage->setObjectName("meshCoverage");
    panel->addWidget(coverage);
    auto *tools=row(panel);
    auto *move=button(tools,"meshMove","Move",true);
    auto *insert=button(tools,"meshInsert","Add",true);
    auto *cut=button(tools,"meshCut","Cut",true);
    auto *push=button(tools,"meshPush","Push",true);
    auto *coords=row(panel);
    auto coord=[&](const QString &axis) {
        auto *field=new QDoubleSpinBox;
        field->setObjectName("mesh"+axis);
        field->setRange(-HandleLimit,HandleLimit);
        field->setDecimals(2);
        field->setPrefix(axis+"   ");
        field->setToolTip("Selected point in layer pixels. Arrow keys on the canvas nudge by 1 px, Shift by 10.");
        field->setKeyboardTracking(false);
        field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        coords->addWidget(field,1);
        return field;
    };
    auto *x=coord("X"),*y=coord("Y");
    auto *modes=new QStackedWidget;
    panel->addWidget(modes,1);
    auto *setupPage=new QWidget,*posePage=new QWidget;
    setupPage->setObjectName("meshSetupPage");
    posePage->setObjectName("meshPosePage");
    modes->addWidget(setupPage);
    modes->addWidget(posePage);
    auto *rest=new QVBoxLayout(setupPage);
    auto *keys=new QVBoxLayout(posePage);
    for (auto *layout : {rest,keys}) {
        layout->setContentsMargins(0,7,0,0);
        layout->setSpacing(7);
    }
    auto form=[](QVBoxLayout *layout) {
        auto *f=new QFormLayout;
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->addLayout(f);
        return f;
    };
    section(rest,"REST MAPPING");
    auto *edit=form(rest);
    auto *spacing=field("meshSpacing",1,1024,std::clamp(qRound(cell*.7),5,120));
    spacing->setSuffix(" px");
    edit->addRow("Add spacing",spacing);
    auto *removePoint=button(rest,"meshDelete","Remove selected points");
    rest->addSpacing(4);
    section(rest,"GENERATE GRID");
    auto *settings=form(rest);
    auto *width=field("meshColumns",1,63,cols);
    auto *height=field("meshRows",1,63,rows);
    auto *scope=new QComboBox;
    scope->addItems({"Artwork bounds","Full page"});
    scope->setObjectName("meshScope");
    settings->addRow("Area",scope);
    settings->addRow("Columns",width);
    settings->addRow("Rows",height);
    auto *generate=button(rest,"meshGenerate","Generate grid");
    generate->setToolTip("Replace the current mesh and its vertex keys. You can undo before applying.");
    rest->addStretch();
    auto *selected=section(keys,"POINT KEYS");
    auto *timing=form(keys);
    auto *ease=new QComboBox;
    ease->setObjectName("meshEase");
    for (int i=0;i<int(Ease::Custom);++i) ease->addItem(easeName(Ease(i)));
    timing->addRow("Timing",ease);
    auto *actions=row(keys);
    auto *key=button(actions,"meshKey","Key selection");
    auto *all=button(actions,"meshKeyAll","Key all");
    auto *removeKeys=button(keys,"meshClear","Remove selected keys");
    keys->addSpacing(4);
    section(keys,"PUSH BRUSH");
    auto *brush=form(keys);
    auto *radius=field("meshRadius",1,4096,std::clamp(qRound(cell*1.8),5,4096));
    auto *strength=field("meshStrength",1,100,board->strength);
    radius->setSuffix(" px");
    strength->setSuffix("%");
    brush->addRow("Radius",radius);
    brush->addRow("Strength",strength);
    keys->addStretch();
    board->radius=radius->value();
    board->spacing=spacing->value();
    auto *tip=new QLabel;
    tip->setObjectName("meshTip");
    tip->setWordWrap(true);
    tip->setMinimumHeight(55);
    panel->addWidget(tip);
    auto *play=button(transport,"meshPlay","Play",true);
    auto *prev=button(transport,"meshPrevious","‹  Key");
    auto *slider=new Scrub;
    slider->setObjectName("meshScrub");
    length=std::max({length,frame+1,mesh.offsets.isEmpty()?1:meshFrames(mesh).last()+1});
    slider->setRange(0,length-1);
    transport->addWidget(slider,1);
    auto *next=button(transport,"meshNext","Key  ›");
    auto *at=field("meshFrame",1,length,frame+1);
    at->setPrefix("Frame  ");
    transport->addWidget(at);
    auto *status=new QLabel;
    status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    status->setMinimumHeight(30);
    status->setWordWrap(true);
    footer->addWidget(status,1);
    auto *remove=button(footer,"meshRemove","Remove mesh");
    remove->setVisible(value.has_value());
    auto *cancel=button(footer,"meshCancel","Cancel");
    auto *apply=button(footer,"accent","Apply");
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    bool discard=false;
    const auto &ids=board->selected;
    const auto &time=board->frame;
    board->refresh=[&]{
        const QSignalBlocker a(at),b(slider),c(ease),d(wire),sx(x),sy(y);
        const bool one=ids.size()==1;
        x->setEnabled(one);y->setEnabled(one);
        if (one) {
            const auto pos=board->points().at(*ids.cbegin());
            x->setValue(pos.x());y->setValue(pos.y());
        } else {
            x->clear();y->clear();
        }
        const bool anim=board->animate;
        modes->setCurrentIndex(int(anim));
        setup->setChecked(!anim);
        pose->setChecked(anim);
        setup->setEnabled(!board->playing);
        pose->setEnabled(!board->playing);
        for (auto *b : {insert,cut}) b->setVisible(!anim);
        push->setVisible(anim);
        move->setChecked(board->tool==Tool::Move);
        insert->setChecked(board->tool==Tool::Insert);
        cut->setChecked(board->tool==Tool::Cut);
        push->setChecked(board->tool==Tool::Push);
        undo->setEnabled(!board->undo.isEmpty() && !board->playing);
        redo->setEnabled(!board->redo.isEmpty() && !board->playing);
        removePoint->setEnabled(!ids.isEmpty());
        counts->setText(QString("%1 POINTS   ·   %2 TRIANGLES").arg(mesh.vertices.size()).arg(mesh.triangles.size()));
        coverage->setStyleSheet(board->missing ? "color:#ffae93;" : "color:#78ebde;");
        coverage->setText(!board->painted ? "No visible artwork" : board->missing ?
            QString("%1% covered   ·   %2 px outside")
                .arg(std::floor(1000.*(board->painted-board->missing)/board->painted)/10.,0,'f',1).arg(board->missing)
            : "100% artwork coverage");
        bool keyed=false;
        for (int i : ids) {
            const auto it=mesh.offsets.constFind(i);
            if (it!=mesh.offsets.cend() && it->contains(time)) {
                keyed=true;
                board->ease=it->value(time).ease;
                break;
            }
        }
        ease->setCurrentIndex(int(board->ease));
        key->setEnabled(!ids.isEmpty());
        removeKeys->setEnabled(keyed);
        selected->setText(QString("POINT KEYS   ·   %1 SELECTED").arg(ids.size()));
        slider->keys=meshFrames(mesh);
        slider->setValue(time);
        slider->update();
        at->setValue(time+1);
        at->setEnabled(anim);
        slider->setEnabled(anim);
        play->setEnabled(anim);
        prev->setEnabled(anim && !slider->keys.isEmpty() && slider->keys.first()<time);
        next->setEnabled(anim && !slider->keys.isEmpty() && slider->keys.last()>time);
        QString help;
        switch (board->tool) {
        case Tool::Move:
            help=anim ? "Drag points to key them. Shift-click to select more. The first edit anchors frame 1." :
                        "Move points on the source image. Setup creates no keys. Generating a grid keeps keyed vertices and their animation.";
            break;
        case Tool::Insert: help="Click inside a face or drag to add points at the chosen spacing. An edge splits both faces.";break;
        case Tool::Cut: help="Click or drag to cut triangles. Red pixels lie outside the mesh and disappear after Apply.";break;
        case Tool::Push: help="Drag near a group of points to bend the texture. Influence fades toward the brush edge.";break;
        }
        tip->setText(help);
        QString message=board->feedback;
        if (message.isEmpty() && board->missing) message="Uncovered pixels will be hidden. Undo or regenerate to restore coverage.";
        status->setStyleSheet(message.isEmpty() ? "color:#b4bdd1;" : "color:#ffae93;");
        if (message.isEmpty()) message=anim ? "Mesh preview only   ·   Right-drag to pan   ·   Scroll to zoom" :
            "Meshed vectors render as pixels. The original paths stay editable.";
        status->setText(message);
        board->update();
    };
    auto click=[&](QPushButton *b,auto action){QObject::connect(b,&QPushButton::clicked,&dialog,action);};
    auto bind=[&](QKeySequence sequence,auto action){
        QObject::connect(new QShortcut(sequence,&dialog),&QShortcut::activated,&dialog,action);
    };
    click(setup,[&]{board->setMode(false);});
    click(pose,[&]{board->setMode(true);});
    click(move,[&]{board->setMode(board->animate);});
    click(cut,[&]{board->setMode(false,Tool::Cut);});
    click(insert,[&]{board->setMode(false,Tool::Insert);});
    click(push,[&]{board->setMode(true,Tool::Push);});
    click(fit,[&]{board->fit(false);});
    click(allPage,[&]{board->fit(true);});
    click(undo,[&]{board->history(true);});
    click(redo,[&]{board->history(false);});
    bind(QKeySequence::Undo,[&]{undo->click();});
    bind(QKeySequence::Redo,[&]{redo->click();});
    for (auto *field : {x,y}) QObject::connect(field,&QDoubleSpinBox::valueChanged,&dialog,[&,field](double value){
        if (ids.size()!=1) return;
        const auto pos=board->points().at(*ids.cbegin());
        board->nudge(field==x ? QPointF(value-pos.x(),0) : QPointF(0,value-pos.y()));
    });
    QObject::connect(wire,&QCheckBox::toggled,&dialog,[&](bool on){board->wire=on;board->update();});
    QObject::connect(radius,&QSpinBox::valueChanged,&dialog,[&](int v){board->radius=v;board->update();});
    QObject::connect(strength,&QSpinBox::valueChanged,&dialog,[&](int v){board->strength=v;});
    QObject::connect(spacing,&QSpinBox::valueChanged,&dialog,[&](int v){board->spacing=v;});
    click(generate,[&]{board->change([&]{
        const auto grid=regenerateMesh(mesh,scope->currentIndex() ? texture.rect() : bounds,width->value(),height->value());
        if (!grid) {board->feedback="Choose a smaller grid to keep all keys.";return;}
        mesh=*grid;
        board->selected.clear();
        board->fit(false);
    });});
    click(removePoint,[&]{board->removeSelected();});
    click(removeKeys,[&]{board->removeSelected();});
    auto addKeys=[&](bool every) {
        board->change([&]{
            for (int i=0;i<mesh.vertices.size();++i) if (every || ids.contains(i))
                board->key(i,pointAt(mesh.offsets.value(i),time));
        });
    };
    click(key,[&]{addKeys(false);});
    click(all,[&]{addKeys(true);});
    QObject::connect(ease,&QComboBox::activated,&dialog,[&](int idx){
        board->ease=Ease(idx);
        board->change([&]{
            for (int i : ids) {
                auto it=mesh.offsets.find(i);
                if (it!=mesh.offsets.end() && it->contains(time)) (*it)[time].ease=board->ease;
            }
        });
    });
    auto seek=[&](int f){
        if (board->dragging) board->cancel();
        board->frame=f;
        board->feedback.clear();
        board->refresh();
    };
    QObject::connect(at,&QSpinBox::valueChanged,&dialog,[&](int f){seek(f-1);});
    QObject::connect(slider,&QSlider::valueChanged,&dialog,seek);
    click(prev,[&]{const auto frames=slider->keys;seek(*std::prev(std::lower_bound(frames.cbegin(),frames.cend(),time)));});
    click(next,[&]{const auto frames=slider->keys;seek(*std::upper_bound(frames.cbegin(),frames.cend(),time));});
    QObject::connect(play,&QPushButton::toggled,&dialog,[&](bool enabled){
        if (board->dragging) board->cancel();
        board->playing=enabled;
        inspector->setEnabled(!enabled);
        play->setText(enabled ? "Stop" : "Play");
        if (enabled) timer.start(std::max(1,qRound(1000./fps))); else timer.stop();
        board->refresh();
    });
    bind(Qt::Key_Space,[&]{play->click();});
    QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{seek((time+1)%length);});
    click(remove,[&]{discard=true;dialog.accept();});
    click(cancel,[&]{dialog.reject();});
    click(apply,[&]{if (validMesh(mesh)) dialog.accept();});
    board->refresh();
    board->setFocus();
    dialog.resize(QSize(1050,650).boundedTo(dialog.screen()->availableGeometry().size()-QSize(36,64)));
    if (dialog.exec()!=QDialog::Accepted) return false;
    if (discard) value.reset();
    else if (validMesh(mesh)) value=mesh;
    else return false;
    return true;
}
} // namespace cel
