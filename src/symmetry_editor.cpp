#include "symmetry_editor.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
using Mode=SymmetryMode;

void setAngle(Symmetry &s,double value) {
    if (s.mode==Mode::Vertical || s.mode==Mode::Horizontal) s.mode=Mode::Mirror;
    s.angle=value;
}

// The demo uses the same stage-space copies as a live sketch.
QPainterPath sample(const Symmetry &s,QSize page) {
    const int count=s.rotationCount()*(s.mode==Mode::Rotation ? 1 : 2);
    const double w=.65*std::sin(qDegreesToRadians(180./count));
    QPainterPath path;
    path.moveTo(0,-.12);
    path.cubicTo(-w*.78,-.33,-w*.94,-.76,0,-1);
    path.cubicTo(w*.90,-.85,w*.72,-.32,0,-.12);
    path.cubicTo(-w*.48,-.47,w*.56,-.94,w*.24,-.58);
    const double radius=.425*std::min(page.width(),page.height());
    QTransform t;
    t.translate(s.center.x()*page.width(),s.center.y()*page.height());
    t.rotate(s.axisDegrees()+(count==2 ? 60. : 180./count));
    t.scale(radius,radius);
    return t.map(path);
}

class Preview final : public QWidget {
    Symmetry &s;
    QSize page;
    QPainterPath sketch;
    enum class Drag { None, Center, Angle, Stroke };
    Drag drag=Drag::None;
    QPointF grabOffset,lastPosition;

    QRectF paper() const {
        const auto scale=std::min((width()-94.)/page.width(),(height()-94.)/page.height());
        const auto size=QSizeF(page)*scale;
        return QRectF((width()-size.width())*.5,(height()-size.height())*.5,size.width(),size.height());
    }
    QPointF center() const {
        const auto box=paper();
        return box.topLeft()+QPointF(box.width()*s.center.x(),box.height()*s.center.y());
    }
    QPointF knob() const {
        const double a=qDegreesToRadians(s.axisDegrees());
        const auto c=center();
        const double distance=std::min({108.,c.x()-12,width()-12-c.x(),c.y()-12,height()-12-c.y()});
        return c+QPointF(std::sin(a),-std::cos(a))*distance;
    }
    Drag hit(QPointF pos) const {
        if (QLineF(pos,center()).length()<=12) return Drag::Center;
        if (s.mode!=Mode::Rotation && QLineF(pos,knob()).length()<=11) return Drag::Angle;
        return paper().contains(pos) ? Drag::Stroke : Drag::None;
    }
    QPointF stage(QPointF pos) const {
        const auto box=paper();
        return (pos-box.topLeft())*(page.width()/box.width());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#12141c"));
        p.setRenderHint(QPainter::Antialiasing);
        const auto box=paper();
        const double fit=box.width()/page.width();
        p.setPen(QPen(QColor("#414559"),1));
        p.setBrush(QColor("#202331"));
        p.drawRect(box);
        p.save();
        p.setClipRect(box);
        p.translate(box.topLeft());
        p.scale(fit,fit);
        drawSymmetry(p,s,page);
        const bool example=sketch.isEmpty();
        const auto path=example ? sample(s,page) : sketch;
        const auto copies=symmetryTransforms(s,page);
        const double line=std::clamp(.012*std::min(box.width(),box.height()),1.6,3.5);
        // Draw the source last so the author can always see the original.
        for (int i=int(copies.size())-1;i>=0;--i) {
            QColor color(i==0 ? "#ffd485" : "#6cdfd6");
            p.setPen(QPen(color,line/fit,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            color.setAlpha(example ? 31 : 0);
            p.setBrush(color);
            p.drawPath(copies[i].map(path));
        }
        p.restore();

        const auto c=center();
        const QColor accent("#cbb6ff");
        if (s.mode!=Mode::Rotation) {
            p.setPen(QPen(accent,1.5));
            p.drawLine(c,knob());
            p.setPen(QPen(QColor("#1d1a29"),2));
            p.setBrush(accent);
            const double r=drag==Drag::Angle ? 8 : 6;
            p.drawEllipse(knob(),r,r);
        }
        p.setPen(QPen(accent,2));
        p.setBrush(QColor("#161822"));
        const double r=drag==Drag::Center ? 11 : 8;
        p.drawEllipse(c,r,r);
        p.setBrush(accent);
        p.drawEllipse(c,1.5,1.5);
    }
    void dragTo(QMouseEvent *event) {
        lastPosition=event->position();
        const auto pos=lastPosition-grabOffset;
        switch (drag) {
        case Drag::Center: {
            const auto pt=stage(pos);
            s.center={std::clamp(pt.x()/page.width(),0.,1.),std::clamp(pt.y()/page.height(),0.,1.)};
            changed();
            break;
        }
        case Drag::Angle: {
            const auto delta=pos-center();
            if (QPointF::dotProduct(delta,delta)<9) return;
            double a=qRadiansToDegrees(std::atan2(delta.x(),-delta.y()));
            if (event->modifiers()&Qt::ShiftModifier) a=15.*std::round(a/15.);
            setAngle(s,a);
            changed();
            break;
        }
        case Drag::Stroke:
            sketch.lineTo(stage(pos));
            update();
            break;
        case Drag::None: {
            const auto hover=hit(pos);
            setCursor(hover==Drag::None ? Qt::ArrowCursor :
                      hover==Drag::Stroke ? Qt::CrossCursor : Qt::OpenHandCursor);
            break;
        }
        }
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button()!=Qt::LeftButton) return;
        drag=hit(event->position());
        lastPosition=event->position();
        if (drag==Drag::Stroke) {
            const auto pt=stage(event->position());
            sketch.moveTo(pt);
            sketch.lineTo(pt+QPointF(.001,0)); // A tap also leaves a dot.
        } else if (drag!=Drag::None) {
            grabOffset=lastPosition-(drag==Drag::Center ? center() : knob());
            setCursor(Qt::ClosedHandCursor);
        }
        update();
    }
    void mouseMoveEvent(QMouseEvent *event) override { dragTo(event); }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button()!=Qt::LeftButton) return;
        // A fast flick can release beyond the last coalesced mouse move.
        if (event->position()!=lastPosition) dragTo(event);
        drag=Drag::None;
        grabOffset={};
        dragTo(event);
        update();
    }
public:
    std::function<void()> changed;
    Preview(Symmetry &symmetry,QSize size):s(symmetry),page(size) {
        setMinimumSize(398,310);
        setMouseTracking(true);
        setObjectName("symmetryPreview");
        setAccessibleName("Symmetry preview");
    }
    void example() { sketch.clear();update(); }
};
} // namespace

bool editSymmetry(QWidget *parent,Symmetry &symmetry,QSize page) {
    if (page.isEmpty()) return false;
    auto s=symmetry;
    s.enabled=true;
    QDialog dialog(parent);
    dialog.setWindowTitle("Symmetry");
    dialog.resize(888,510);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setSpacing(12);
    auto *top=new QHBoxLayout;
    auto *heading=new QLabel("Symmetry");
    heading->setStyleSheet("font-size:15px;font-weight:600;");
    auto *visible=new QCheckBox("Show axes");
    visible->setObjectName("symmetryVisible");
    visible->setToolTip("Hide the guide lines on the canvas and keep drawing copies.");
    auto *enabled=new QCheckBox("Enable symmetry");
    enabled->setObjectName("symmetryEnabled");
    top->addWidget(heading);
    top->addStretch();
    top->addWidget(visible);
    top->addSpacing(12);
    top->addWidget(enabled);
    layout->addLayout(top);

    auto *body=new QHBoxLayout;
    body->setSpacing(18);
    auto *preview=new Preview(s,page);
    body->addWidget(preview,1);
    layout->addLayout(body,1);
    auto *panel=new QWidget;
    panel->setFixedWidth(258);
    auto *controls=new QVBoxLayout(panel);
    controls->setContentsMargins(0,0,0,0);
    controls->setSpacing(12);
    body->addWidget(panel);

    auto *mode=new QComboBox;
    mode->setAccessibleName("Symmetry pattern");
    mode->setObjectName("symmetryMode");
    mode->addItems({"Vertical mirror","Horizontal mirror","Four quadrants","Mirror at angle",
                    "Rotation","Kaleidoscope","Octagon"});
    controls->addWidget(mode);
    auto *form=new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(10);
    auto *sectors=new QSpinBox;
    sectors->setObjectName("symmetrySectors");
    sectors->setRange(2,12);
    sectors->setKeyboardTracking(false);
    form->addRow("Sectors",sectors);
    auto *angle=new QDoubleSpinBox;
    angle->setObjectName("symmetryAngle");
    angle->setRange(-180,180);
    angle->setDecimals(1);
    angle->setSuffix("°");
    angle->setKeyboardTracking(false);
    angle->setToolTip("Clockwise from vertical");
    form->addRow("Axis angle",angle);
    controls->addLayout(form);
    auto *count=new QLabel;
    count->setStyleSheet("color:#afa3db;font-weight:600;");
    controls->addWidget(count);
    auto *row=new QHBoxLayout;
    auto *recenter=new QPushButton("Recenter");
    recenter->setObjectName("symmetryRecenter");
    recenter->setAutoDefault(false);
    row->addWidget(new QLabel("Center"));
    row->addStretch();
    row->addWidget(recenter);
    controls->addLayout(row);
    auto *position=new QHBoxLayout;
    auto coordinate=[&](const QString &axis) {
        auto *field=new QDoubleSpinBox;
        field->setObjectName("symmetry"+axis);
        field->setAccessibleName("Center "+axis);
        field->setRange(0,100);
        field->setDecimals(1);
        field->setPrefix(axis+"  ");
        field->setSuffix("%");
        field->setKeyboardTracking(false);
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);
        position->addWidget(field);
        return field;
    };
    auto *x=coordinate("X"),*y=coordinate("Y");
    controls->addLayout(position);
    controls->addStretch();
    auto *tip=new QLabel;
    tip->setWordWrap(true);
    tip->setStyleSheet("color:#adb5c7;");
    controls->addWidget(tip);
    auto *legend=new QHBoxLayout;
    legend->addWidget(new QLabel("<span style='color:#ffd485'>●</span> Original"));
    legend->addWidget(new QLabel("<span style='color:#6cdfd6'>●</span> Copies"));
    auto *example=new QPushButton("Example");
    example->setObjectName("symmetryExample");
    example->setToolTip("Clear the preview strokes and show the example again");
    example->setAutoDefault(false);
    legend->addWidget(example);
    controls->addLayout(legend);

    auto *footer=new QHBoxLayout;
    auto *hint=new QLabel("Try a stroke in the preview. Only the settings are applied.");
    hint->setStyleSheet("color:#acb5c8;");
    footer->addWidget(hint);
    footer->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel|QDialogButtonBox::Reset);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("accent");
    footer->addWidget(buttons);
    layout->addLayout(footer);

    auto refresh=[&] {
        const QSignalBlocker a(mode),b(enabled),c(visible),d(sectors),e(angle),f(x),g(y);
        const bool radial=s.mode==Mode::Rotation;
        mode->setCurrentIndex(int(s.mode));
        enabled->setChecked(s.enabled);
        visible->setChecked(s.visible);
        sectors->setValue(s.sectors);
        angle->setValue(s.axisDegrees());
        form->setRowVisible(sectors,radial || s.mode==Mode::Kaleidoscope);
        form->setRowVisible(angle,!radial);
        x->setValue(s.center.x()*100.);
        y->setValue(s.center.y()*100.);
        const int copies=s.rotationCount()*(radial ? 1 : 2);
        count->setText(s.enabled ? QString("%1 strokes including the original").arg(copies) : "Symmetry off");
        tip->setText(radial ? "Drag the ring to move the center. Each stroke repeats around it." :
                    "Drag the ring to move the center. Drag the dot to rotate the axis. Hold Shift for 15° steps.");
        preview->update();
    };
    preview->changed=refresh;
    QObject::connect(mode,&QComboBox::currentIndexChanged,&dialog,[&](int i){
        if (Mode(i)==Mode::Mirror && (s.mode==Mode::Vertical || s.mode==Mode::Horizontal)) s.angle=45;
        s.mode=Mode(i);
        if (s.mode==Mode::Vertical || s.mode==Mode::Horizontal) s.angle=s.axisDegrees();
        refresh();
    });
    QObject::connect(sectors,&QSpinBox::valueChanged,&dialog,[&](int n){s.sectors=n;refresh();});
    QObject::connect(angle,&QDoubleSpinBox::valueChanged,&dialog,[&](double n){setAngle(s,n);refresh();});
    QObject::connect(x,&QDoubleSpinBox::valueChanged,&dialog,[&](double n){s.center.setX(n/100.);preview->update();});
    QObject::connect(y,&QDoubleSpinBox::valueChanged,&dialog,[&](double n){s.center.setY(n/100.);preview->update();});
    QObject::connect(enabled,&QCheckBox::toggled,&dialog,[&](bool on){s.enabled=on;refresh();});
    QObject::connect(visible,&QCheckBox::toggled,&dialog,[&](bool on){s.visible=on;preview->update();});
    QObject::connect(recenter,&QPushButton::clicked,&dialog,[&]{s.center={.5,.5};refresh();});
    QObject::connect(example,&QPushButton::clicked,preview,&Preview::example);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons->button(QDialogButtonBox::Reset),&QPushButton::clicked,&dialog,[&]{
        s=Symmetry{};
        s.enabled=true;
        preview->example();
        refresh();
    });
    refresh();
    if (dialog.exec()!=QDialog::Accepted || s==symmetry) return false;
    symmetry=s;
    return true;
}
} // namespace cel
