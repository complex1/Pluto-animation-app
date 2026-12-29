#include "effect_library.h"
#include "pen_text.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <algorithm>
#include <array>

namespace cel {
namespace {
enum Group {Style, Color, Distort, MotionGroup, Rig, GroupCount};
const QStringList headings{"Edges & focus","Color & pattern","Distortion","Motion","Rigging"};
struct Item {
    const char *id;
    Fx type;
    Group group;
    const char *tags;
    const char *description;
    QString title() const {return group==Rig ? QString::fromLatin1(id) : fxName(type);}
};
constexpr Item entries[]{
    {"Shadow",Fx::Shadow,Style,"shade cast offset glow","Cast a soft shadow behind the layer."},
    {"Stroke",Fx::Stroke,Style,"outline border contour edge","Outline the inside, outside or center of a silhouette."},
    {"Blur",Fx::Blur,Style,"soften defocus gaussian","Soften detail and fade edges."},
    {"Sharpness",Fx::Sharpness,Style,"sharpen unsharp detail","Bring out edges and fine details."},
    {"Adjustments",Fx::Adjustments,Color,"hue saturation brightness contrast colour tint","Shift hues and adjust brightness, saturation and contrast."},
    {"Chroma",Fx::Chroma,Color,"green screen greenscreen remove color key matte","Make the selected color transparent."},
    {"Pixelate",Fx::Pixelate,Color,"pixel size blocks mosaic","Break the image into square blocks."},
    {"Halftone",Fx::Halftone,Color,"dots screen print comic","Turn shading into a field of dots."},
    {"LineBoil",Fx::LineBoil,Distort,"boiling effect lineboil lines hand-drawn wobble squiggle","Give a held drawing a subtle, looping hand-drawn wobble."},
    {"Turbulence",Fx::Turbulence,Distort,"turbulent displacement fractal noise ripples heat shimmer","Animate ripples or a heat shimmer."},
    {"Perspective",Fx::Perspective,Distort,"corners pin skew","Adjust four corners to change perspective."},
    {"Warp",Fx::Warp,Distort,"grid bend deform","Bend artwork with a grid of sixteen points."},
    {"Noise",Fx::Noise,MotionGroup,"property noise jitter shake wiggle flicker random","Add seeded variation to a transform or opacity."},
    {"Spin",Fx::Spin,MotionGroup,"rotate rotation clockwise","Turn the layer around its pivot."},
    {"Orient",Fx::Orient,MotionGroup,"orient along motion path follow tangent","Turn the layer to follow its motion path."},
    {"Parallax",Fx::Parallax,MotionGroup,"camera depth distance","Change how the layer follows the camera."},
    {"Bones",Fx::Count,Rig,"skeleton inverse kinematics ik character","Open the bone rig and inverse kinematics tools."},
    {"Mesh",Fx::Count,Rig,"deform vertices triangles skin","Open the mesh deformation tools."}
};
static_assert(std::size(entries)==int(Fx::Count)+2);

const QColor cream("#ffefbd"),mint("#8df2d6");
void star(QPainter &p,QPointF pos,double size) {
    p.save();
    p.translate(pos);
    p.scale(size,size);
    p.setPen(Qt::NoPen);
    p.setBrush(cream);
    p.drawPolygon(QPolygonF{{0,-1.25},{.22,-.26},{1,0},{.22,.26},{0,1.25},{-.22,.26},{-1,0},{-.22,-.26}});
    p.restore();
}

// A small original cel rendered once per entry. Filters and distortions use
// the same pixel paths as the composition, independent of the open document.
QImage planet(bool lineArt=false) {
    QImage image({208,104},QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(104,52);
    p.rotate(-17);
    const QRectF ring(-69,-15,138,30);
    if (lineArt) {
        p.setPen(QPen(mint,4));
        p.drawEllipse(ring);
        p.setBrush(QColor("#28264d"));
        p.setPen(QPen(QColor("#ffaf81"),5));
        p.drawEllipse(QPointF(),37,37);
        p.setPen(QPen(cream,4,Qt::SolidLine,Qt::RoundCap));
        p.drawArc(QRectF(-27,-27,54,54),87*16,47*16);
        p.setPen(QPen(mint,4));
        p.drawArc(ring,180*16,180*16);
        p.end();
        return image;
    }
    p.setPen(QPen(QColor("#f99cb2"),6));
    p.drawEllipse(ring);
    QPainterPath globe;
    globe.addEllipse(QPointF(),37,37);
    p.save();
    p.setClipPath(globe);
    QRadialGradient light(-14,-23,62);
    light.setColorAt(0,QColor("#fff2a7"));light.setColorAt(.53,QColor("#ff9e56"));
    light.setColorAt(.82,QColor("#ea545a"));light.setColorAt(1,QColor("#923e86"));
    p.fillPath(globe,light);
    for (int y:{-18,-10,1,18,28}) {
        QPainterPath band({-38.,double(y)});
        band.cubicTo(-30,y+13,21,y+10,38,y+3);
        p.setPen(QPen(QColor(189,45,83,85),y==-10 ? 7 : 3));
        p.drawPath(band);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255,247,189,185));
    p.drawEllipse(QPointF(-13,-25),9,3.5);
    p.restore();
    p.setPen(QPen(QColor(114,42,111,120),6));
    p.drawArc(ring.translated(0,3),180*16,180*16);
    p.setPen(QPen(cream,5.5));
    p.drawArc(ring,180*16,180*16);
    p.setPen(QPen(QColor("#ffdb85"),1.6));
    p.drawArc(ring.adjusted(-6,-5,6,5),180*16,180*16);
    p.end();
    return image;
}

QImage thumbnail(const Item &item) {
    static const QImage base=planet();
    const auto type=item.type;
    QImage sprite=base;
    if (type!=Fx::Count) {
        auto effect=makeEffect(type);
        auto set=[&](int i,double value){effect.params[i].base=value;};
        switch (type) {
        case Fx::Shadow:
            effect.color=QColor("#130f37");set(0,9);set(1,10);set(2,5);set(3,100);break;
        case Fx::Stroke:effect.color=QColor("#fffbdc");set(0,5);break;
        case Fx::Adjustments:set(0,147);set(1,16);break;
        case Fx::Pixelate:set(0,11);break;
        case Fx::Sharpness:set(0,140);set(1,3);break;
        case Fx::Chroma: {
            QPainter g(&sprite);
            g.setCompositionMode(QPainter::CompositionMode_DestinationOver);
            g.fillRect(sprite.rect(),Qt::green);
            break;
        }
        case Fx::Halftone:set(0,7);break;
        case Fx::LineBoil:sprite=planet(true);set(0,5);set(1,12);break;
        case Fx::Turbulence:set(0,26);set(1,15);break;
        case Fx::Perspective:set(0,20);set(1,30);set(5,5);set(6,-7);break;
        case Fx::Warp:set(8,6);set(11,-30);set(13,25);set(19,-24);set(21,25);break;
        default:break;
        }
        sprite=type==Fx::Perspective || type==Fx::Warp ? distortImage(sprite,effect,0)
                                                      : filterImage(sprite,effect,0);
    }
    QImage image(base.size(),base.format());
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    QLinearGradient sky(25,0,180,104);
    sky.setColorAt(0,QColor(type==Fx::Shadow ? "#937cd2" : "#332758"));
    sky.setColorAt(1,QColor(type==Fx::Shadow ? "#7068bf" : "#172545"));
    p.fillRect(image.rect(),sky);
    star(p,{25,28},6);star(p,{179,77},5);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#d6bffb"));
    for (auto pt:QPolygonF{{12,61},{20,84},{57,13},{150,88},{181,15},{189,45},{65,85}})
        p.drawEllipse(pt,1.7,1.7);
    if (type==Fx::Chroma || type==Fx::Sharpness) {
        QPolygonF half{{0,0},{116,0},{92,104},{0,104}};
        QPainterPath mask;
        mask.addPolygon(half);
        p.save();
        p.setClipPath(mask);
        if (type==Fx::Chroma) p.fillRect(image.rect(),QColor("#44c570"));
        p.drawImage(0,0,type==Fx::Chroma ? base : filterImage(base,makeEffect(Fx::Blur),0));
        p.restore();
        p.save();
        p.setClipRegion(QRegion(image.rect()).subtracted(QRegion(half.toPolygon())));
        p.drawImage(0,0,sprite);
        p.restore();
        p.setPen(QPen(Qt::white,2));p.drawLine(half[1],half[2]);
    } else if (type==Fx::Parallax) {
        p.drawImage(QRectF(20,0,112,56),sprite);
        p.setBrush(QColor("#786abe"));
        p.drawPolygon(QPolygonF{{0,104},{0,50},{38,76},{89,44},{120,65},{171,27},{208,43},{208,104}});
        p.setBrush(QColor("#3d7193"));
        p.drawPolygon(QPolygonF{{0,104},{0,74},{54,52},{103,85},{137,57},{208,87},{208,104}});
        p.setBrush(QColor("#20425e"));
        p.drawPolygon(QPolygonF{{0,104},{0,75},{90,101},{128,79},{208,57},{208,104}});
    } else if (type==Fx::Orient) {
        QPainterPath path({4,88});
        path.cubicTo(80,-35,130,144,204,20);
        p.setPen(QPen(mint,3,Qt::DashLine));p.setBrush(Qt::NoBrush);p.drawPath(path);
        p.save();
        p.translate(111,59);p.rotate(21);
        p.setBrush(cream);p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF{{-35,-23},{36,0},{-35,23},{-18,0}});
        p.setBrush(QColor("#fa8856"));p.drawPolygon(QPolygonF{{36,0},{-35,23},{-18,0}});
        p.restore();
    } else {
        if (type==Fx::Noise) {
            p.setOpacity(.38);p.drawImage(-19,6,sprite);p.drawImage(19,-7,sprite);p.setOpacity(1);
        }
        p.drawImage(0,0,sprite);
        if (type==Fx::Spin) {
            p.setPen(QPen(mint,3,Qt::SolidLine,Qt::RoundCap));p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(46,6,116,92),200*16,92*16);
            p.drawArc(QRectF(46,6,116,92),20*16,92*16);
            p.setPen(Qt::NoPen);p.setBrush(mint);
            p.drawPolygon(QPolygonF{{99,16},{83,10},{92,23}});
            p.drawPolygon(QPolygonF{{109,88},{125,94},{116,81}});
        }
        if (item.group==Rig) {
            const bool mesh=QString::fromLatin1(item.id)=="Mesh";
            const QPolygonF nodes=mesh ? QPolygonF{{42,76},{83,22},{142,40},{169,29},{112,90},{80,77}}
                                       : QPolygonF{{30,81},{82,58},{122,61},{175,20}};
            p.setPen(QPen(QColor("#17405a"),mesh ? 4 : 9,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(nodes);
            p.setPen(QPen(mint,mesh ? 2 : 5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolyline(nodes);
            if (mesh) for (int i:{0,2,4}) {
                p.drawLine(nodes[i],nodes[(i+2)%6]);
                p.drawLine(nodes[i+1],nodes[(i+3)%6]);
            }
            p.setBrush(mint);p.setPen(QPen(QColor("#19334a"),2));
            for (auto pt:nodes) p.drawEllipse(pt,5,5);
        }
    }
    p.end();
    return image;
}

class Tile final : public QPushButton {
    const QImage picture;
    const bool opensRig;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
        const bool hot=isEnabled() && (underMouse() || hasFocus());
        if (!isEnabled()) p.setOpacity(.4);
        const QColor accent(ui::accent);
        const auto border=hot ? accent : QColor(ui::line);
        QPainterPath frame;
        frame.addRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),6,6);
        p.fillPath(frame,isDown() ? QColor(ui::selected) : hot ? QColor(ui::hover) : QColor(ui::bar));
        p.setClipPath(frame);
        p.drawImage(QRectF(0,0,width(),51),picture);
        p.setClipping(false);
        p.strokePath(frame,QPen(border,1));
        QFont label=font();
        label.setPixelSize(11);
        label.setWeight(QFont::Medium);
        p.setFont(label);
        p.setPen(hot ? accent : QColor(ui::text));
        p.drawText(QRect(1,51,width()-2,height()-52),Qt::AlignCenter|Qt::TextWordWrap,text());
        if (hot) {
            const QPointF center(width()-12,12);
            p.setPen(Qt::NoPen);p.setBrush(accent);p.drawEllipse(center,8,8);
            p.setPen(QPen(QColor(ui::well),1.6,Qt::SolidLine,Qt::RoundCap));
            if (opensRig) {
                p.drawLine(center+QPointF(-3,3),center+QPointF(3,-3));
                p.drawPolyline(QPolygonF{center+QPointF(-2,-3),center+QPointF(3,-3),center+QPointF(3,2)});
            } else {
                p.drawLine(center-QPointF(3.5,0),center+QPointF(3.5,0));
                p.drawLine(center-QPointF(0,3.5),center+QPointF(0,3.5));
            }
        }
    }
public:
    explicit Tile(const Item &item):QPushButton(item.title()),picture(thumbnail(item)),opensRig(item.group==Rig) {
        setObjectName("fxTile"+QString::fromLatin1(item.id));
        setAutoDefault(false);
        setAccessibleName(item.title());
        setAccessibleDescription(QString::fromLatin1(item.description));
        setToolTip(accessibleDescription());
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        QFont f=font();
        f.setPixelSize(11);
        f.setWeight(QFont::Medium);
        // The main window sets a small minimum height on every QPushButton.
        // Set the tile size at the same style level so polish cannot shrink it.
        const int h=QFontMetrics(f).horizontalAdvance(text())>95 ? 84 : 74;
        setStyleSheet(QString("padding:0;border:0;min-height:%1px;max-height:%1px;").arg(h));
    }
};
}

struct EffectLibrary::Panel {
    QLineEdit *search=new QLineEdit;
    QComboBox *group=new QComboBox;
    QLabel *matches=new QLabel,*empty=new QLabel("No effects match.\nTry a different search.");
    QScrollArea *scroll=new QScrollArea;
    std::array<Tile *,std::size(entries)> tiles{};
    std::array<QLabel *,GroupCount> labels{};
    QGridLayout *grid=new QGridLayout;

    void rebuild() {
        while (auto *item=grid->takeAt(0)) delete item;
        const auto terms=search->text().simplified().split(' ',Qt::SkipEmptyParts);
        const int category=group->currentIndex()-1;
        int row=0,column=0,count=0,previous=-1;
        for (auto *label:labels) label->hide();
        for (size_t i=0;i<tiles.size();++i) {
            const auto &entry=entries[i];
            auto *tile=tiles[i];
            const auto words=tile->text()+" "+headings.at(entry.group)+" "+QString::fromLatin1(entry.tags);
            const bool show=(category<0 || category==entry.group) &&
                std::all_of(terms.cbegin(),terms.cend(),[&](const QString &term){return words.contains(term,Qt::CaseInsensitive);});
            tile->setVisible(show);
            if (!show) continue;
            if (entry.group!=previous && category<0) {
                if (column) {++row;column=0;}
                auto *label=labels[entry.group];
                grid->addWidget(label,row++,0,1,2);
                label->show();
                previous=entry.group;
            }
            grid->addWidget(tile,row,column);
            if (++column==2) {++row;column=0;}
            ++count;
        }
        empty->setVisible(!count);
        if (!count) grid->addWidget(empty,0,0,1,2);
        matches->setText(QString::number(count));
        scroll->verticalScrollBar()->setValue(0);
    }
    explicit Panel(EffectLibrary &library) {
        auto *box=new QVBoxLayout(&library);
        box->setContentsMargins(10,10,5,8);
        box->setSpacing(7);
        auto *top=new QHBoxLayout;
        auto *heading=new QLabel("EFFECT LIBRARY");
        heading->setStyleSheet(ui::style("font-weight:600;font-size:11px;color:@muted;"));
        matches->setObjectName("fxLibraryCount");
        matches->setStyleSheet(ui::style("font-weight:600;font-size:11px;color:@accent;"));
        top->addWidget(heading);top->addStretch();top->addWidget(matches);top->addSpacing(5);
        box->addLayout(top);
        search->setObjectName("fxLibrarySearch");
        penText(search);
        search->setClearButtonEnabled(true);
        search->setPlaceholderText("Find an effect…");
        search->setAccessibleName("Search effect library");
        group->setObjectName("fxLibraryGroup");
        group->setAccessibleName("Effect category");
        group->addItem("All effects");group->addItems(headings);
        box->addWidget(search);box->addWidget(group);
        scroll->setObjectName("fxLibraryScroll");
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *body=new QWidget;
        body->setObjectName("fxLibraryBody");
        body->setLayout(grid);
        grid->setContentsMargins(0,0,4,3);
        grid->setSpacing(6);
        grid->setColumnStretch(0,1);grid->setColumnStretch(1,1);
        grid->setAlignment(Qt::AlignTop);
        empty->setAlignment(Qt::AlignCenter);
        empty->setMinimumHeight(90);
        empty->setStyleSheet(ui::style("color:@muted;"));
        empty->setParent(body);
        for (int i=0;i<GroupCount;++i) {
            auto *label=labels[i]=new QLabel(headings.at(i),body);
            label->setStyleSheet(ui::style("font-size:11px;color:@muted;font-weight:600;padding-top:3px;"));
        }
        for (size_t i=0;i<tiles.size();++i) {
            auto *tile=tiles[i]=new Tile(entries[i]);
            tile->setParent(body);
            connect(tile,&QPushButton::clicked,&library,[&library,i]{
                const auto &entry=entries[i];
                if (entry.group==Rig) {
                    if (library.rig) library.rig(QString::fromLatin1(entry.id)=="Mesh");
                } else if (library.add) library.add(entry.type);
            });
        }
        scroll->setWidget(body);
        box->addWidget(scroll,1);
        connect(group,&QComboBox::currentIndexChanged,&library,[this]{rebuild();});
        connect(search,&QLineEdit::textChanged,&library,[this]{rebuild();});
        connect(search,&QLineEdit::returnPressed,&library,[this]{
            Tile *match=nullptr;
            for (auto *tile:tiles) {
                if (tile->isHidden()) continue;
                if (!tile->text().compare(search->text().trimmed(),Qt::CaseInsensitive)) {
                    tile->click();
                    return;
                }
                if (!match) match=tile;
            }
            if (match) match->setFocus();
        });
        rebuild();
    }
};

EffectLibrary::EffectLibrary(QWidget *parent):QWidget(parent) {
    setObjectName("fxLibrary");
    setFixedWidth(240);
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(ui::style(R"(
        QWidget#fxLibrary{background:@panel;border:1px solid @line;border-radius:8px;}
        QWidget#fxLibraryBody,QWidget#fxLibrary QLabel,QWidget#fxLibrary QScrollArea{background:transparent;}
        QWidget#fxLibrary QLineEdit,QWidget#fxLibrary QComboBox {background:@well;border:1px solid @line;
            border-radius:5px;padding:4px 6px;color:@text;min-height:18px;margin-right:5px;}
        QWidget#fxLibrary QLineEdit:focus,QWidget#fxLibrary QComboBox:focus{border:1px solid @accent;}
        QWidget#fxLibrary QScrollBar:vertical{width:7px;background:@panel;}
        QWidget#fxLibrary QScrollBar::handle:vertical{background:@hover;border-radius:3px;min-height:30px;}
    )"));
    panel=std::make_unique<Panel>(*this);
}
EffectLibrary::~EffectLibrary()=default;

void EffectLibrary::filter(const QString &query) {
    const QSignalBlocker locked(panel->group);
    panel->group->setCurrentIndex(0);
    if (panel->search->text()==query) panel->rebuild();
    else panel->search->setText(query);
}
void EffectLibrary::setAvailable(bool canAdd,bool canRig) {
    for (size_t i=0;i<panel->tiles.size();++i) {
        auto *tile=panel->tiles[i];
        const bool rigEntry=entries[i].group==Rig;
        const bool enabled=rigEntry ? canRig : canAdd;
        tile->setEnabled(enabled);
        tile->setToolTip(enabled ? tile->accessibleDescription() :
            rigEntry ? "Select a layer that supports rigging." : "No free slots on this layer.");
    }
}
}
