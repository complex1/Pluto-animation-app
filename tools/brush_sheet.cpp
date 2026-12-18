// Render both recorded input paths through the real brush engine. Only the
// positions and brush widths are fitted to the sheet. Pressure is preserved.
#include "model.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPainter>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
void check(bool ok,const char *message) {
    if (!ok) throw std::runtime_error(message);
}
Stroke readTrace(const QDir &dir,QString device) {
    QFile file(dir.filePath(device+".json"));
    check(file.open(QIODevice::ReadOnly),"Could not read recording");
    const auto trace=Stroke::parse(QJsonDocument::fromJson(file.readAll()).object());
    check(trace && trace->device==device && !trace->erase,"Unexpected recording");
    return *trace;
}
QImage render(Stroke trace,int index,QSize area,bool pen) {
    trace.brush=defaultBrush(index);
    trace.color=QColor(pen ? "#006879" : "#ed644a");
    trace.secondary=QColor(pen ? "#35d4b3" : "#ffcf41");
    trace.width=index==5 ? 25 : pen ? 39 : 54;
    QPolygonF points;
    for (const auto &s:trace.points) points.append(s.position);
    const auto bounds=points.boundingRect();
    const auto scale=std::min((area.width()-72)/std::max(1.,bounds.width()),
                              (area.height()-64)/std::max(1.,bounds.height()));
    for (auto &s:trace.points) s.position=(s.position-bounds.center())*scale+QRectF({},area).center();
    Surface original{TileEdge,{},area};
    if (trace.brush.wetActive()) {
        // Give the blender an actual swatch from which to collect paint.
        Stroke stripe;
        stripe.width=38;
        stripe.color=pen ? QColor("#f1b930") : QColor("#6354b6");
        const double x=area.width()*.34;
        stripe.points={{0,{x,-1},1,0,0,{}},{1,{x,double(area.height())},1,0,0,{}}};
        original.replay(stripe);
    }
    Surface loaded=original;
    original.replay(trace);
    check(original.tiles!=loaded.tiles,"No visible effect from recorded stroke");
    const auto replay=Stroke::parse(QJsonDocument::fromJson(QJsonDocument(trace.toJson()).toJson()).object());
    check(replay.has_value(),"Could not parse brush trace");
    loaded.replay(*replay);
    check(!original.tiles.isEmpty() && original.tiles==loaded.tiles,"Recorded stroke changed on replay");
    QImage rendered(area,QImage::Format_ARGB32_Premultiplied);
    rendered.fill(Qt::transparent);
    QPainter p(&rendered);
    loaded.composite(p);
    return rendered;
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==3,"Pass a folder containing pen.json and mouse.json and a PNG destination");
        QDir dir(app.arguments()[1]);
        const auto pen=readTrace(dir,"pen"),mouse=readTrace(dir,"mouse");
        const auto names=brushNames();
        constexpr int margin=42,w=304,left=158;
        const int width=left+w*names.size()+margin;
        QImage sheet(width,557,QImage::Format_ARGB32_Premultiplied);
        sheet.fill(QColor("#fffcf5"));
        QPainter p(&sheet);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor ink("#152e3c"),subtle("#577170"),line("#dedfd5");
        auto label=[&](QRect r,const QString &text,int size,QColor color,bool bold=false,bool center=false) {
            auto font=app.font();
            font.setPixelSize(size);
            font.setWeight(bold ? QFont::DemiBold : QFont::Normal);
            p.setFont(font);
            p.setPen(color);
            p.drawText(r,(center ? Qt::AlignHCenter : Qt::AlignLeft)|Qt::AlignVCenter,text);
        };
        label({margin,12,900,76},"Pluto   /   Brush library",38,ink,true);
        const auto counts=QString("Recorded strokes     ·     %1 pen samples     ·     %2 mouse samples")
            .arg(pen.points.size()).arg(mouse.points.size());
        label({width-826,12,800,76},counts,24,subtle);
        p.setPen(line);
        p.drawLine(margin,94,width-margin,94);
        p.drawLine(margin,374,width-margin,374);
        label({margin,205,112,68},"Pen",28,QColor("#006879"),true);
        label({margin,395,114,68},"Mouse",28,QColor("#ca493a"),true);
        QVector<QImage> marks;
        for (int i=0;i<names.size();++i) {
            const int x=left+i*w;
            auto a=render(pen,i,{w,264},true);
            auto b=render(mouse,i,{w,102},false);
            check(!marks.contains(a),"Brush presets produced indistinguishable marks");
            marks.append(a);
            p.drawImage(x,102,a);
            p.drawImage(x,377,b);
            label({x,475,w,60},names[i],28,ink,true,true);
        }
        p.end();
        check(sheet.save(app.arguments()[2]),"Could not write comparison sheet");
        std::cout<<names.size()<<" presets × "<<pen.points.size()<<" pen and "<<mouse.points.size()
                 <<" mouse samples. All "<<names.size()*2<<" fitted recordings replayed pixel for pixel.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
