#include "canvas_size.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <array>

namespace cel {
namespace {
const QColor cameraColor(ui::playhead),stageColor(ui::accent);

QString dimensions(QSize s) {return QString("%1 × %2 px").arg(s.width()).arg(s.height());}

class CanvasPlan final : public QWidget {
    const QSize original;
    QPolygonF camera;
    QImage scene;
    QPointF pressed;
    QMargins initial;
    int drag=-1;
    double pixelsPerUnit=1;

    QRectF outline() const {
        const auto scaled=QSizeF(stage()).scaled(QSizeF(width()-76,height()-76),Qt::KeepAspectRatio);
        return QRectF((width()-scaled.width())*.5,(height()-scaled.height())*.5,scaled.width(),scaled.height());
    }
    std::array<QPointF,4> anchors() const {
        const auto r=outline();
        const auto c=r.center();
        return {{{r.left(),c.y()},{c.x(),r.top()},{r.right(),c.y()},{c.x(),r.bottom()}}};
    }
    int hit(QPointF point) const {
        auto handles=anchors();
        int best=-1;
        double distance=15;
        for (int i=0;i<4;++i) {
            double d=QLineF(point,handles[i]).length();
            if (d<distance) {best=i;distance=d;}
        }
        return best;
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        drag=hit(e->position());
        pressed=e->position();
        initial=margins;
        pixelsPerUnit=outline().width()/stage().width();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag<0) {
            const int edge=hit(e->position());
            setCursor(edge<0?Qt::ArrowCursor:edge%2?Qt::SizeVerCursor:Qt::SizeHorCursor);
            return;
        }
        const auto move=(e->position()-pressed)/pixelsPerUnit;
        const std::array<int,4> base{initial.left(),initial.top(),initial.right(),initial.bottom()};
        // Anchor the gesture to the original scale, even as the diagram refits.
        change(drag,base[drag]+qRound((drag<2?-1:1)*(drag%2?move.y():move.x())));
    }
    void mouseReleaseEvent(QMouseEvent *) override {drag=-1;unsetCursor();}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::well));
        p.drawRoundedRect(rect(),9,9);
        const auto target=outline();
        const double factor=target.width()/stage().width();
        const auto content=target.topLeft()+QPointF(margins.left(),margins.top())*factor;
        p.save();
        p.setClipRect(target);
        p.fillRect(target,QColor(ui::control));
        p.setPen(QPen(QColor(ui::line),1));
        for (int i=-height();i<width();i+=10) p.drawLine(i,0,i+height(),height());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRectF(content,QSizeF(original)*factor),scene);
        p.translate(content);p.scale(factor,factor);
        // Camera animation is evaluated in the old coordinate system.
        QPainterPath aperture,shade;
        aperture.addPolygon(camera);
        shade.addRect(QRectF({},original));
        p.fillPath(shade.subtracted(aperture),QColor(0,0,0,80));
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(stageColor,1.5));
        p.drawRect(target);
        auto frame=QTransform::fromScale(factor,factor).map(camera);
        frame.translate(content);
        p.setPen(QPen(ui::alpha(QColor(ui::well),145),4));
        p.drawPolygon(frame);
        p.setPen(QPen(cameraColor,2));
        p.drawPolygon(frame);
        const auto handles=anchors();
        for (int i=0;i<4;++i) {
            p.setPen(QPen(QColor(ui::well),1.5));
            p.setBrush(i==drag?Qt::white:stageColor);
            QRectF box=i%2?QRectF(-13,-5,26,10):QRectF(-5,-13,10,26);
            p.drawRoundedRect(box.translated(handles[i]),4,4);
        }
        p.setPen(stageColor);
        p.drawText(QRectF(0,target.top()-32,width(),18),Qt::AlignCenter,dimensions(stage()));
    }
public:
    QMargins margins;
    std::function<void(int,int)> change;
    QSize stage() const {return original.grownBy(margins);}
    CanvasPlan(const Document &doc,int frame):original(doc.size),
        camera(doc.cameraFrame(frame).map(QPolygonF(QRectF({},doc.outputSize())))) {
        setMouseTracking(true);
        setMinimumSize(324,222);
        setObjectName("canvasPlan");
        setToolTip("Drag a blue handle to add room on that side.");
        // Render the existing artwork just once, independent of proposed size.
        const auto size=doc.size.scaled(1250,840,Qt::KeepAspectRatio).expandedTo({1,1});
        scene=QImage(size,QImage::Format_ARGB32_Premultiplied);
        scene.fill(Qt::white);
        QPainter p(&scene);
        p.scale(double(size.width())/original.width(),double(size.height())/original.height());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        doc.renderStage(p,frame,true);
    }
};

QSpinBox *dimension(const QString &id,int minimum) {
    auto *box=new QSpinBox;
    box->setRange(minimum,MaxCanvasDimension);
    box->setObjectName(id);
    box->setValue(minimum);
    box->setSuffix(" px");
    box->setKeyboardTracking(false);
    box->setAccelerated(true);
    return box;
}
}

std::optional<QMargins> chooseCanvasExtension(QWidget *parent,const Document &doc,int frame) {
    QDialog dialog(parent);
    dialog.setObjectName("canvasExtension");
    dialog.setWindowTitle("Extend canvas");
    dialog.resize(870,478);
    dialog.setStyleSheet(ui::style(R"(
        QDialog#canvasExtension{background:@panel;color:@text;}
        QLabel#header{font-size:19px;font-weight:600;color:@text;}
        QLabel#dim{color:@muted;}
        QLabel#frame{color:@playhead;font-weight:600;}
        QLabel#section{font-size:13px;font-weight:600;}
        QPushButton{padding:5px 11px;}
        QSpinBox,QComboBox{min-height:19px;padding:4px 6px;}
    )"));
    auto label=[](QString text,const char *style="dim"){
        auto *l=new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setObjectName(style);
        return l;
    };
    auto *root=new QVBoxLayout(&dialog);
    root->setContentsMargins(22,18,22,18);root->setSpacing(16);
    auto *title=new QHBoxLayout;
    title->addWidget(label("Extend canvas","header"));
    title->addStretch();
    title->addWidget(label("Camera    "+dimensions(doc.outputSize()),"frame"));
    root->addLayout(title);
    auto *body=new QHBoxLayout;
    body->setSpacing(20);root->addLayout(body,1);
    auto *left=new QVBoxLayout;
    auto *plan=new CanvasPlan(doc,frame);
    left->addWidget(plan,1);
    left->addWidget(label("Drag a handle to extend the canvas. The amber outline shows the shot."));
    body->addLayout(left,1);
    auto *right=new QVBoxLayout;
    right->setSpacing(9);
    body->addLayout(right);
    right->addWidget(label("Drawing canvas","section"));
    auto *w=dimension("canvasWidth",doc.size.width()),*h=dimension("canvasHeight",doc.size.height());
    auto *size=new QGridLayout;
    size->addWidget(label("Width"),0,0);size->addWidget(label("Height"),0,1);
    size->addWidget(w,1,0);size->addWidget(h,1,1);
    right->addLayout(size);
    auto *placement=new QComboBox;
    placement->setObjectName("canvasAnchor");
    placement->addItems({"Keep artwork at top left","Center existing artwork","Keep artwork at top right",
                         "Keep artwork at bottom left","Keep artwork at bottom right","Custom margins"});
    right->addWidget(placement);
    right->addSpacing(4);
    right->addWidget(label("Add space per side","section"));
    auto *form=new QGridLayout;
    std::array<QSpinBox *,4> edges{};
    const QStringList names{"Left","Top","Right","Bottom"};
    for (int i=0;i<4;++i) {
        const int column=i/2,row=i%2*2;
        edges[i]=dimension("extra"+names[i],0);
        form->addWidget(label(names[i]),row,column);
        form->addWidget(edges[i],row+1,column);
    }
    right->addLayout(form);
    right->addSpacing(4);
    auto *shortcuts=new QHBoxLayout;
    auto *wide=new QPushButton("+ Frame width"),*tall=new QPushButton("+ Frame height");
    wide->setObjectName("addFrameWidth");tall->setObjectName("addFrameHeight");
    shortcuts->addWidget(wide);shortcuts->addWidget(tall);
    right->addLayout(shortcuts);right->addStretch();
    auto *bottom=new QHBoxLayout;
    auto *note=label({});
    note->setWordWrap(true);note->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    bottom->addWidget(note,1);
    auto *reset=new QPushButton("Reset"),*cancel=new QPushButton("Cancel"),*apply=new QPushButton("Extend canvas");
    apply->setObjectName("accent");reset->setObjectName("canvasReset");
    for (auto *button:{reset,cancel,wide,tall}) button->setAutoDefault(false);
    for (auto *button:{reset,cancel,apply}) bottom->addWidget(button);
    root->addLayout(bottom);
    apply->setDefault(true);
    auto update=[&] {
        plan->margins={edges[0]->value(),edges[1]->value(),edges[2]->value(),edges[3]->value()};
        const QSize next=plan->stage();
        const QSignalBlocker widthBlock(w),heightBlock(h);
        w->setValue(next.width());h->setValue(next.height());
        wide->setEnabled(next.width()+doc.outputSize().width()<=MaxCanvasDimension);
        tall->setEnabled(next.height()+doc.outputSize().height()<=MaxCanvasDimension);
        const bool valid=Document::supportsCanvas(next);
        apply->setEnabled(valid && !plan->margins.isNull());
        note->setStyleSheet(ui::style(valid?"color:@muted":"color:@playhead"));
        note->setText(valid?"Applies to all scenes. Artwork keeps its size and the video frame stays fixed.":
                     "Canvas limit reached. Keep each side within 16,384 px and the area within 33,554,432 pixels.");
        plan->update();
    };
    plan->change=[&](int i,int value){
        const int original=i%2?doc.size.height():doc.size.width();
        edges[i]->setValue(std::clamp(value,0,MaxCanvasDimension-original-edges[(i+2)%4]->value()));
    };
    for (int i=0;i<4;++i)
        QObject::connect(edges[i],&QSpinBox::valueChanged,&dialog,[&,i](int v){
            QSignalBlocker block(edges[i]);
            const QSignalBlocker manual(placement);
            placement->setCurrentIndex(5);
            plan->change(i,v);
            update();
        });
    auto resize=[&] {
        const int dx=w->value()-doc.size.width(),dy=h->value()-doc.size.height();
        const int index=placement->currentIndex();
        const int x=index==5?std::min(dx,edges[0]->value()):index==1?dx/2:index==2 || index==4?dx:0;
        const int y=index==5?std::min(dy,edges[1]->value()):index==1?dy/2:index>=3?dy:0;
        const std::array<int,4> values{x,y,dx-x,dy-y};
        for (int i=0;i<4;++i) {
            QSignalBlocker block(edges[i]);
            edges[i]->setValue(values[i]);
        }
        update();
    };
    QObject::connect(w,&QSpinBox::valueChanged,&dialog,resize);
    QObject::connect(h,&QSpinBox::valueChanged,&dialog,resize);
    QObject::connect(placement,&QComboBox::currentIndexChanged,&dialog,resize);
    QObject::connect(wide,&QPushButton::clicked,&dialog,[&]{w->setValue(w->value()+doc.outputSize().width());});
    QObject::connect(tall,&QPushButton::clicked,&dialog,[&]{h->setValue(h->value()+doc.outputSize().height());});
    QObject::connect(reset,&QPushButton::clicked,&dialog,[&]{
        placement->setCurrentIndex(0);w->setValue(doc.size.width());h->setValue(doc.size.height());resize();
    });
    QObject::connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    update();
    if (dialog.exec()!=QDialog::Accepted || !apply->isEnabled()) return {};
    return plan->margins;
}
}
