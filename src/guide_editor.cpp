#include "guide_editor.h"
#include <QtWidgets>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
bool grid(const DrawingGuide &guide) {
    return guide.mode==GuideMode::Grid || guide.mode==GuideMode::Isometric;
}
int handles(const DrawingGuide &guide) {
    if (guide.mode==GuideMode::ThreePoint) return 3;
    if (guide.mode==GuideMode::TwoPoint) return 2;
    return 1;
}
QPointF &point(DrawingGuide &guide,int i) {
    if (grid(guide) || guide.mode==GuideMode::Fisheye) return guide.origin;
    return i==0 ? guide.first : i==1 ? guide.second : guide.third;
}
QColor &color(DrawingGuide &guide,int i) {
    return i==0 ? guide.color : i==1 ? guide.secondColor : guide.thirdColor;
}
QPointF bounded(QPointF p) { return {std::clamp(p.x(),-5.,6.),std::clamp(p.y(),-5.,6.)}; }

class GuidePreview final : public QWidget {
    DrawingGuide &g;
    QSize page;
    QImage backdrop;
    QRectF fixed;
    int dragging=-1,axis=-1;
    bool testing=false;
    QPolygonF test;
    QPointF start;

    bool lens() const { return g.mode==GuideMode::Fisheye; }
    int handleCount() const { return lens() ? 5 : handles(g); }
    double side() const { return std::min(page.width(),page.height()); }
    QPointF pixel(QPointF pt) const { return {pt.x()*page.width(),pt.y()*page.height()}; }
    QRectF paper() const {
        if (dragging>=0) return fixed;
        QRectF area(QPointF(),page);
        if (lens()) {
            const auto radius=side()*g.radius;
            area|=QRectF(pixel(g.origin)-QPointF(radius,radius),QSizeF(2*radius,2*radius));
        }
        for (int i=0;i<handles(g);++i) {
            const auto pt=pixel(point(g,i));
            area|=QRectF(pt-QPointF(.5,.5),QSizeF(1,1));
        }
        const double fit=std::min((width()-50.)/area.width(),(height()-50.)/area.height());
        return QRectF(QPointF(width()*.5,height()*.5)-area.center()*fit,QSizeF(page)*fit);
    }
    QPointF handle(int i) const {
        auto pt=pixel(point(g,i));
        if (lens() && i>0) {
            const double a=(g.angle+90*(i-1))*std::numbers::pi/180;
            pt+=QPointF(std::cos(a),std::sin(a))*(side()*g.radius);
        }
        const auto box=paper();
        return box.topLeft()+pt*(box.width()/page.width());
    }
    int hit(QPointF pt) const {
        int closest=-1;
        double distance=14;
        for (int i=0;i<handleCount();++i) {
            const auto d=QLineF(handle(i),pt).length();
            if (d<distance) {closest=i;distance=d;}
        }
        return closest;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#13151b"));
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const auto paperRect=paper();
        const double fit=paperRect.width()/page.width();
        p.fillRect(paperRect,QColor("#323540"));
        if (!backdrop.isNull()) p.drawImage(paperRect,backdrop);
        p.save();
        p.translate(paperRect.topLeft());
        p.scale(fit,fit);
        drawGuide(p,g,page);
        if (test.size()>1) {
            p.setClipRect(QRectF(QPointF(),page));
            p.setPen(QPen(QColor("#221937"),5./fit,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolyline(test);
            p.setPen(QPen(QColor("#ffe89c"),2./fit,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolyline(test);
        }
        p.restore();
        if (lens()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor("#777e93"),1,Qt::DashLine));
            QPainterPath outside;
            outside.setFillRule(Qt::OddEvenFill);
            outside.addRect(QRectF(rect()));
            outside.addRect(paperRect);
            p.save();
            p.setClipPath(outside);
            p.drawEllipse(handle(0),g.radius*side()*fit,g.radius*side()*fit);
            p.restore();
        }
        for (int i=0;i<handleCount();++i) {
            const auto c=color(g,lens() ? (i==0 ? 2 : (i-1)%2) : i);
            const auto pos=handle(i);
            const auto label=lens() || grid(g) ? QString("+") : QString(QChar('A'+i));
            if (!lens() && !paperRect.contains(pos)) {
                p.setPen(QPen(c,1,Qt::DashLine));
                const QPointF edge(std::clamp(pos.x(),paperRect.left(),paperRect.right()),
                                   std::clamp(pos.y(),paperRect.top(),paperRect.bottom()));
                p.drawLine(pos,edge);
            }
            p.setPen(QPen(c,2));
            p.setBrush(QColor("#171923"));
            const bool rim=lens() && i>0;
            const double radius=(dragging==i ? 12 : 10)*(rim?.72:1.);
            p.drawEllipse(pos,radius,radius);
            if (rim) continue;
            p.setPen(Qt::white);
            p.drawText(QRectF(pos.x()-10,pos.y()-10,20,20),Qt::AlignCenter,label);
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        fixed=paper();
        dragging=hit(e->position());
        test.clear();
        if (dragging>=0) setCursor(Qt::ClosedHandCursor);
        else if (fixed.contains(e->position())) {
            testing=true;
            axis=-1;
            start=(e->position()-fixed.topLeft())*(page.width()/fixed.width());
            test.append(start);
        }
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging>=0) {
            const auto offset=e->position()-fixed.topLeft();
            if (lens() && dragging>0) {
                const auto arm=offset*(page.width()/fixed.width())-pixel(g.origin);
                const double pixels=std::hypot(arm.x(),arm.y());
                if (pixels<.1) return;
                g.radius=std::min(4.,pixels/side());
                auto degrees=std::atan2(arm.y(),arm.x())*180/std::numbers::pi-90*(dragging-1);
                if (e->modifiers()&Qt::ShiftModifier) degrees=qRound(degrees/15)*15;
                g.angle=std::remainder(degrees,360.);
            } else {
                point(g,dragging)=bounded({offset.x()/fixed.width(),offset.y()/fixed.height()});
            }
            changed();
        } else if (testing) {
            const auto pos=(e->position()-fixed.topLeft())*(page.width()/fixed.width());
            test.append(guidePoint(g,page,start,pos,axis));
            update();
        } else setCursor(hit(e->position())>=0 ? Qt::OpenHandCursor : Qt::CrossCursor);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        dragging=-1;
        testing=false;
        setCursor(Qt::CrossCursor);
        update();
    }
public:
    std::function<void()> changed;
    GuidePreview(DrawingGuide &guide,QSize size,const QImage &image):g(guide),page(size),backdrop(image) {
        setMinimumSize(396,292);
        setMouseTracking(true);
        setCursor(Qt::CrossCursor);
        setObjectName("guidePreview");
    }
    void clearTest() { test.clear();update(); }
};
} // namespace

bool editGuide(QWidget *parent,DrawingGuide &guide,QSize page,const QImage &backdrop,bool fisheye) {
    if (page.isEmpty()) return false;
    DrawingGuide g=guide;
    if (fisheye) {
        if (g.mode!=GuideMode::Fisheye) g.assist=true;
        g.mode=GuideMode::Fisheye;
        g.visible=true;
    }
    if (!g.visible && !g.assist) g.visible=true;
    QDialog dialog(parent);
    dialog.setWindowTitle("Drawing guides");
    dialog.resize(878,490);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setSpacing(12);
    auto *top=new QHBoxLayout;
    auto *heading=new QLabel("Drawing guides");
    heading->setStyleSheet("font-size:15px;font-weight:600;");
    top->addWidget(heading);
    top->addStretch();
    auto *visible=new QCheckBox("Show guide");
    auto *assist=new QCheckBox("Drawing assist");
    visible->setObjectName("showGuide");
    assist->setObjectName("guideAssist");
    assist->setToolTip("Constrain pen and eraser strokes to the closest direction, even when the guide is hidden.");
    top->addWidget(visible);
    top->addSpacing(12);
    top->addWidget(assist);
    layout->addLayout(top);
    auto *body=new QHBoxLayout;
    layout->addLayout(body,1);
    body->setSpacing(18);
    auto *preview=new GuidePreview(g,page,backdrop);
    body->addWidget(preview,1);
    auto *panel=new QWidget;
    panel->setFixedWidth(284);
    auto *controls=new QVBoxLayout(panel);
    controls->setContentsMargins(0,0,0,0);
    controls->setSpacing(12);
    body->addWidget(panel);
    auto *modes=new QComboBox;
    modes->setObjectName("guideMode");
    modes->setAccessibleName("Guide type");
    modes->addItems({"Square grid","Isometric grid","One-point perspective","Two-point perspective",
                     "Three-point perspective","Fisheye · Five-point perspective"});
    controls->addWidget(modes);

    auto *form=new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *opacity=new QSlider(Qt::Horizontal);
    opacity->setObjectName("guideOpacity");
    opacity->setRange(0,100);
    auto *level=new QLabel;
    level->setMinimumWidth(38);
    level->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *opRow=new QHBoxLayout;
    opRow->addWidget(opacity,1);
    opRow->addWidget(level);
    form->addRow("Opacity",opRow);
    auto *spacing=new QSpinBox;
    spacing->setObjectName("guideSpacing");
    spacing->setSuffix(" px");
    const int side=std::min(page.width(),page.height());
    spacing->setRange(1,side);
    spacing->setKeyboardTracking(false);
    form->addRow("Spacing",spacing);
    auto *angle=new QDoubleSpinBox;
    angle->setObjectName("guideRotation");
    angle->setDecimals(1);
    angle->setRange(-180,180);
    angle->setSuffix("°");
    angle->setKeyboardTracking(false);
    form->addRow("Rotation",angle);
    auto *radius=new QDoubleSpinBox;
    radius->setObjectName("guideRadius");
    radius->setDecimals(1);
    radius->setRange(.1,4.*side);
    radius->setSuffix(" px");
    radius->setKeyboardTracking(false);
    radius->setToolTip("Distance from the center to each of the four vanishing points on the rim.");
    form->addRow("Lens radius",radius);
    controls->addLayout(form);
    auto *group=new QGridLayout;
    auto *caption=new QLabel;
    group->addWidget(caption,0,0,1,4);
    auto *pointLabel=new QLabel("Coordinates are percentages of the page.");
    pointLabel->setStyleSheet("color:#aeb5c7;font-size:11px;");
    group->addWidget(pointLabel,1,0,1,4);
    std::array<QPushButton *,3> colors;
    std::array<QLabel *,3> labels;
    std::array<QDoubleSpinBox *,6> coords;
    auto *tip=new QLabel;
    const QStringList names={"Horizontal","Vertical","Depth"};
    auto *families=new QWidget;
    auto *familyRow=new QHBoxLayout(families);
    familyRow->setContentsMargins(0,0,0,0);
    familyRow->setSpacing(5);
    std::array<QPushButton *,3> lensColors;
    auto swatch=[&](int i) {
        return QString("QPushButton{background:%1;border:1px solid #9096a7;border-radius:5px;padding:0;}")
            .arg(color(g,i).name());
    };
    auto refresh=[&] {
        const QSignalBlocker a(visible),b(assist),c(modes),d(opacity),e(spacing),f(angle),r(radius);
        const bool lens=g.mode==GuideMode::Fisheye;
        visible->setChecked(g.visible);
        assist->setChecked(g.assist);
        modes->setCurrentIndex(int(g.mode));
        opacity->setValue(qRound(100*g.opacity));
        level->setText(QString::number(opacity->value())+"%");
        spacing->setValue(qRound(g.spacing*side));
        angle->setValue(g.angle);
        radius->setValue(g.radius*side);
        form->setRowVisible(angle,grid(g) || lens);
        form->setRowVisible(radius,lens);
        caption->setText(lens ? "Lens center" : grid(g) ? "Origin" : "Vanishing points");
        families->setVisible(lens);
        tip->setText(lens ? "Drag the center to move the lens. Drag a rim point to resize and rotate. Hold Shift for 15° steps." :
                            "Drag a handle or enter coordinates beyond 0–100% to move it off the canvas.");
        assist->setToolTip(lens ? "Inside the lens, follow a curved grid line or a ray through the center. Strokes started outside remain freehand." :
                                  "Constrain pen and eraser strokes to the closest direction, even when the guide is hidden.");
        for (int i=0;i<3;++i) {
            const bool shown=i<handles(g);
            colors[i]->setVisible(shown && !lens);
            labels[i]->setVisible(shown && !lens);
            if (lens) lensColors[i]->setStyleSheet(swatch(i));
            else if (shown) {
                colors[i]->setStyleSheet(swatch(i));
                labels[i]->setText(grid(g) ? "+" : QString(QChar('A'+i)));
            }
            for (int j=0;j<2;++j) {
                auto *field=coords[2*i+j];
                field->setVisible(shown);
                const QSignalBlocker block(field);
                field->setValue(100*(j ? point(g,i).y() : point(g,i).x()));
            }
        }
        preview->clearTest();
    };
    preview->changed=refresh;
    for (int i=0;i<3;++i) {
        auto *label=labels[i]=new QLabel;
        auto *button=colors[i]=new QPushButton;
        button->setFixedSize(23,23);
        button->setAutoDefault(false);
        button->setToolTip("Choose the color of these guide lines");
        button->setAccessibleName(QString("Guide color %1").arg(i+1));
        group->addWidget(label,2+i,0);
        group->addWidget(button,2+i,1);
        auto *lensColor=lensColors[i]=new QPushButton;
        lensColor->setObjectName(QString("guideLensColor%1").arg(i));
        lensColor->setFixedSize(19,19);
        lensColor->setAutoDefault(false);
        lensColor->setAccessibleName(names[i]+" line color");
        familyRow->addWidget(lensColor);
        familyRow->addWidget(new QLabel(names[i]));
        if (i<2) familyRow->addStretch();
        const auto choose=[&,i]{
            const auto selected=QColorDialog::getColor(color(g,i),&dialog,"Guide color");
            if (selected.isValid()) color(g,i)=selected;
            refresh();
        };
        QObject::connect(button,&QPushButton::clicked,&dialog,choose);
        QObject::connect(lensColor,&QPushButton::clicked,&dialog,choose);
        for (int j=0;j<2;++j) {
            auto *field=coords[2*i+j]=new QDoubleSpinBox;
            field->setObjectName(QString("guide%1%2").arg(i).arg(j ? "Y" : "X"));
            field->setPrefix(j ? "Y " : "X ");
            field->setKeyboardTracking(false);
            field->setRange(-500,600);
            field->setDecimals(1);
            field->setSuffix("%");
            field->setButtonSymbols(QAbstractSpinBox::NoButtons);
            group->addWidget(field,2+i,2+j);
            QObject::connect(field,&QDoubleSpinBox::valueChanged,&dialog,[&,i,j](double n){
                (j ? point(g,i).ry() : point(g,i).rx())=n/100;
                preview->clearTest();
            });
        }
    }
    group->setColumnStretch(2,1);
    group->setColumnStretch(3,1);
    controls->addLayout(group);
    controls->addWidget(families);
    controls->addStretch();
    tip->setStyleSheet("color:#adb5c7;");
    tip->setWordWrap(true);
    controls->addWidget(tip);
    auto *actions=new QHBoxLayout;
    auto *hint=new QLabel("Try a stroke in the preview. Guides stay out of exports.");
    hint->setStyleSheet("color:#acb5c8;");
    actions->addWidget(hint);
    actions->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Reset|QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("accent");
    actions->addWidget(buttons);
    layout->addLayout(actions);

    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons->button(QDialogButtonBox::Reset),&QPushButton::clicked,&dialog,[&]{
        g=DrawingGuide{};
        g.visible=true;
        refresh();
    });
    QObject::connect(modes,&QComboBox::currentIndexChanged,&dialog,[&](int index){
        const bool single=g.mode==GuideMode::OnePoint;
        g.mode=GuideMode(index);
        if (g.mode==GuideMode::OnePoint && g.first==DrawingGuide{}.first) g.first={.5,.44};
        if (single && g.mode!=GuideMode::OnePoint && g.first==QPointF(.5,.44)) g.first=DrawingGuide{}.first;
        refresh();
    });
    QObject::connect(visible,&QCheckBox::toggled,&dialog,[&](bool show){g.visible=show;preview->update();});
    QObject::connect(assist,&QCheckBox::toggled,&dialog,[&](bool on){g.assist=on;preview->clearTest();});
    QObject::connect(spacing,&QSpinBox::valueChanged,&dialog,[&](int pixels){g.spacing=double(pixels)/side;preview->update();});
    QObject::connect(angle,&QDoubleSpinBox::valueChanged,&dialog,[&](double degrees){g.angle=degrees;preview->clearTest();});
    QObject::connect(radius,&QDoubleSpinBox::valueChanged,&dialog,[&](double pixels){g.radius=pixels/side;preview->clearTest();});
    QObject::connect(opacity,&QSlider::valueChanged,&dialog,[&](int value){
        g.opacity=value/100.;
        level->setText(QString::number(value)+"%");
        preview->update();
    });
    refresh();
    if (dialog.exec()!=QDialog::Accepted || guide==g) return false;
    guide=g;
    return true;
}
} // namespace cel
