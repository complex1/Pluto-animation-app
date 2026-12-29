#include "titles.h"
#include <QFont>
#include <atomic>
#include <QGuiApplication>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <deque>

namespace cel {
namespace {
bool inside(double n,double low,double high) { return n>=low && n<=high; }

// Keep the full paragraph in the shaping engine. Only the logical grapheme
// prefix is drawn, so revealing letters never realigns or rewraps the text.
int revealEnd(const QString &text,double progress) {
    if (progress>=1) return int(text.size());
    QTextBoundaryFinder boundary(QTextBoundaryFinder::Grapheme,text);
    QVector<int> ends{0};
    while (boundary.toNextBoundary()!=-1) ends.append(int(boundary.position()));
    return ends[int(std::floor(progress*(ends.size()-1)))];
}

struct Outline {
    QPainterPath ink;
    QList<QGlyphRun> native;
    double scale=1;
    bool clipped=false;
    void add(const QGlyphRun &run) {
        const auto raw=run.rawFont();
        // System emoji fonts can have bitmap or color glyphs with no path.
        if (raw.familyName().contains("Emoji",Qt::CaseInsensitive)) {
            native.append(run);
            return;
        }
        const auto ids=run.glyphIndexes();
        const auto origins=run.positions();
        const int before=ink.elementCount();
        for (int i=0;i<ids.size();++i) ink.addPath(raw.pathForGlyph(ids[i]).translated(origins[i]));
        if (before==ink.elementCount()) native.append(run);
    }
};

Outline shape(const Title &title,int end,QVector<QLineF> *carets=nullptr,int start=0) {
    Outline out;
    out.ink.setFillRule(Qt::WindingFill);
    // Pixel size is integral in QFont. Keep fractional sizes in document
    // coordinates and cap shaping size even for very large display text.
    const int pixels=std::clamp(qRound(title.size),12,256);
    out.scale=title.size/pixels;
    QFont font=title.family.isEmpty() ? QFont{} : QFont(title.family);
    font.setPixelSize(pixels);
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setBold(title.bold);
    font.setItalic(title.italic);
    if (title.letterSpacing!=0)
        font.setLetterSpacing(QFont::AbsoluteSpacing,title.letterSpacing/out.scale);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    option.setAlignment(title.alignment|Qt::AlignAbsolute);
    option.setUseDesignMetrics(true);
    const double width=title.box.width()/out.scale;
    const double height=title.box.height()/out.scale;
    double y=0;
    int offset=0;
    for (const auto &paragraph : title.text.split('\n')) {
        if (offset>=end && !carets) break;
        if (y>=height) { out.clipped=true; break; }
        QTextLayout layout(paragraph,font);
        layout.setTextOption(option);
        layout.setCacheEnabled(true);
        layout.beginLayout();
        while (true) {
            auto line=layout.createLine();
            if (!line.isValid()) break;
            line.setLineWidth(width);
            line.setPosition({0,y});
            if (carets) {
                const auto top=title.box.top()+y*out.scale;
                for (int i=line.textStart();i<=line.textStart()+line.textLength();++i) {
                    if (!layout.isValidCursorPosition(i)) continue;
                    const double x=title.box.left()+line.cursorToX(i)*out.scale;
                    (*carets)[offset+i]=QLineF(x,top,x,top+line.height()*out.scale);
                }
            }
            if (y+line.height()>height || line.naturalTextWidth()>width) out.clipped=true;
            if (y>=height) break;
            y+=line.height()*title.lineSpacing;
        }
        layout.endLayout();
        const int begin=std::max(0,start-offset);
        const int count=std::min(end-offset,int(paragraph.size()))-begin;
        if (!carets && count>0)
            for (const auto &run : layout.glyphRuns(begin,count)) out.add(run);
        offset+=int(paragraph.size())+1;
    }
    return out;
}

std::atomic<unsigned> fontRevision{0};
const Outline &cached(const Title &title,double progress,int frame=0) {
    // Each compositing tile can ask for the same title. Native glyph data
    // belongs to its shaping thread, so keep small independent render caches.
    struct Entry { Title title; int start,end; Outline outline; };
    static thread_local std::deque<Entry> entries;
    static thread_local unsigned revision=0;
    const auto current=fontRevision.load();
    if (revision!=current) {
        entries.clear();
        revision=current;
    }
    const int start=revealEnd(title.text,title.trimStart.value(frame)*.01);
    const int end=revealEnd(title.text,std::min(progress,title.trimEnd.value(frame)*.01));
    for (const auto &entry : entries)
        if (entry.start==start && entry.end==end && entry.title==title) return entry.outline;
    int elements=0;
    for (const auto &entry : entries) elements+=entry.outline.ink.elementCount();
    while (entries.size()>=12 || elements>200000) {
        elements-=entries.back().outline.ink.elementCount();
        entries.pop_back();
    }
    entries.push_front({title,start,end,shape(title,end,nullptr,start)});
    return entries.front().outline;
}
}

bool validTitle(const Title &t) {
    return validStyle(t.trimStart,100) && validStyle(t.trimEnd,100) && !t.text.isEmpty() && t.text.size()<=MaxTitleLength && !t.text.trimmed().isEmpty() &&
        t.text.isValidUtf16() && !t.text.contains(QChar::Null) &&
        t.family.size()<=256 && t.family.isValidUtf16() && !t.family.contains(QChar::Null) &&
        inside(t.size,1,2048) && inside(t.width,0,256) && t.fill.isValid() && t.stroke.isValid() &&
        inside(t.letterSpacing,-1024,1024) && inside(t.lineSpacing,.25,5) &&
        inside(t.box.x(),-131072,131072) && inside(t.box.y(),-131072,131072) &&
        inside(t.box.width(),.01,32768) && inside(t.box.height(),.01,32768) &&
        (t.alignment==Qt::AlignLeft || t.alignment==Qt::AlignRight || t.alignment==Qt::AlignHCenter);
}

void titleFontsChanged() { ++fontRevision; }
QVector<QLineF> titleCarets(const Title &t) {
    if (!validTitle(t)) return {};
    QVector<QLineF> positions(t.text.size()+1);
    shape(t,int(t.text.size()),&positions);
    return positions;
}

bool titleClipped(const Title &t) {
    return validTitle(t) && qobject_cast<QGuiApplication *>(QCoreApplication::instance()) && cached(t,1).clipped;
}

void drawTitle(QPainter &p,const Title &title,double progress,int frame) {
    if (!(progress>0) || !validTitle(title) || !qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return;
    const auto &plan=cached(title,progress,frame);
    p.save();
    p.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing);
    p.setClipRect(title.box,Qt::IntersectClip);
    p.translate(title.box.topLeft());
    p.scale(plan.scale,plan.scale);
    if (title.width>0 && title.stroke.alpha())
        p.strokePath(plan.ink,QPen(title.stroke,2*title.width/plan.scale,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (title.fill.alpha()) {
        p.fillPath(plan.ink,title.fill);
        p.setPen(title.fill);
        for (const auto &run : plan.native) p.drawGlyphRun({},run);
    }
    p.restore();
}

QJsonObject encodeTitle(const Title &t) {
    auto rgba=[](const QColor &color) {
        const auto c=color.rgba64();
        return QJsonArray{int(c.red()),int(c.green()),int(c.blue()),int(c.alpha())};
    };
    QJsonObject result{{"text",t.text},{"family",t.family},{"size",t.size},{"width",t.width},
        {"fill",rgba(t.fill)},{"stroke",rgba(t.stroke)},
        {"box",QJsonArray{t.box.x(),t.box.y(),t.box.width(),t.box.height()}},
        {"alignment",int(t.alignment)},{"letterSpacing",t.letterSpacing},{"lineSpacing",t.lineSpacing},
        {"bold",t.bold},{"italic",t.italic}};
    if (t.trimStart!=Track{}) result["trimStart"]=encodeStyle(t.trimStart);
    if (t.trimEnd!=Track{100,{}}) result["trimEnd"]=encodeStyle(t.trimEnd);
    return result;
}

std::optional<Title> decodeTitle(const QJsonObject &o) {
    const auto box=o["box"].toArray();
    if (box.size()!=4 || !o["text"].isString() || !o["family"].isString() ||
        !o["bold"].isBool() || !o["italic"].isBool()) return {};
    for (auto coord : box) if (!coord.isDouble()) return {};
    for (auto field : {"size","width","letterSpacing","lineSpacing"}) if (!o[field].isDouble()) return {};
    auto color=[](const QJsonValue &value) -> QColor {
        const auto rgba=value.toArray();
        if (rgba.size()!=4) return {};
        for (auto n : rgba) if (n.toInt(-1)<0 || n.toInt()>65535) return {};
        return QColor::fromRgba64(rgba[0].toInt(),rgba[1].toInt(),rgba[2].toInt(),rgba[3].toInt());
    };
    Title t;
    if (!readStyle(o["trimStart"],t.trimStart) || !readStyle(o["trimEnd"],t.trimEnd)) return {};
    t.text=o["text"].toString();
    t.family=o["family"].toString();
    t.size=o["size"].toDouble();
    t.width=o["width"].toDouble();
    t.fill=color(o["fill"]);
    t.stroke=color(o["stroke"]);
    t.box={box[0].toDouble(),box[1].toDouble(),box[2].toDouble(),box[3].toDouble()};
    t.alignment=Qt::Alignment(o["alignment"].toInt());
    t.letterSpacing=o["letterSpacing"].toDouble();
    t.lineSpacing=o["lineSpacing"].toDouble();
    t.bold=o["bold"].toBool();
    t.italic=o["italic"].toBool();
    if (!validTitle(t)) return {};
    return t;
}
} // namespace cel
