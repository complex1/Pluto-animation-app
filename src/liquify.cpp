#include "liquify.h"
#include <QColorSpace>
#include <QRegion>
#include <algorithm>
#include <cmath>
#include <utility>

namespace cel {
namespace {
struct Offset {
    float x=0,y=0;
    bool operator==(const Offset &) const =default;
};
Offset lerp(Offset a,Offset b,float t) {
    return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};
}
constexpr int side=64;
using Block=QVector<Offset>;
struct Edit {
    QMap<int,Block> blocks;
};

bool usable(QPointF point,double pressure) {
    return std::abs(point.x())<=MaxCanvasDimension*3 && std::abs(point.y())<=MaxCanvasDimension*3 &&
           std::isfinite(pressure);
}
bool usable(const LiquifySettings &s) {
    return s.mode>=LiquifyMode::Push && s.mode<=LiquifyMode::Reconstruct &&
        s.diameter>=4 && s.diameter<=1024 && s.intensity>=0 && s.intensity<=100 &&
        s.hardness>=0 && s.hardness<=100;
}

// Interpolate premultiplied channels. Clamp cubic overshoot to alpha as well
// as to the byte range so transparent edges never acquire a colored fringe.
struct Color {
    double r,g,b,a;
    explicit Color(QRgb p):r(qRed(p)),g(qGreen(p)),b(qBlue(p)),a(qAlpha(p)) {}
    Color(double r,double g,double b,double a):r(r),g(g),b(b),a(a) {}
    Color operator+(Color c) const {return {r+c.r,g+c.g,b+c.b,a+c.a};}
    Color operator*(double t) const {return {r*t,g*t,b*t,a*t};}
    QRgb pixel() const {
        const int alpha=std::clamp(qRound(a),0,255);
        auto limit=[alpha](double c){return std::clamp(qRound(c),0,alpha);};
        return qRgba(limit(r),limit(g),limit(b),alpha);
    }
};
Color cubic(Color a,Color b,Color c,Color d,double t) {
    const double s=t*t,u=s*t;
    return a*(-.5*t+s-.5*u)+b*(1-2.5*s+1.5*u)+c*(.5*t+2*s-1.5*u)+d*(-.5*s+.5*u);
}
}

struct LiquifyWarp::Impl {
    Surface source;
    QImage selection,original,preview;
    bool locked=false,active=false;
    LiquifyFilter interpolation=LiquifyFilter::Bilinear;
    LiquifySettings settings;
    QPointF cursor;
    double lastPressure=1,travel=0;
    int columns=0,different=0;
    QVector<Block> field;
    QVector<Offset> scratch;
    Edit pending;
    QVector<Edit> past,future;
    // Tile coordinates, independent of the 64px displacement blocks.
    // Reset must also publish tiles touched by earlier strokes.
    QRegion touched,dirty;

    // Each block stores the inverse mapping from the displayed image to the
    // original. Blocks are allocated independently of document tile geometry.
    int key(int x,int y) const {return y/side*columns+x/side;}
    int index(int x,int y) const {return (y%side)*side+x%side;}
    QRect blockRect(int k) const {
        return QRect(k%columns*side,k/columns*side,side,side).intersected(original.rect());
    }
    Offset at(int x,int y) const {
        const auto &block=field.at(key(x,y));
        return block.isEmpty() ? Offset{} : block.at(index(x,y));
    }
    Offset displaced(int x,int y,double dx,double dy) const {
        const double px=std::clamp(x+dx,0.,double(original.width()-1));
        const double py=std::clamp(y+dy,0.,double(original.height()-1));
        const int x0=int(px),x1=std::min(x0+1,original.width()-1);
        const int y0=int(py),y1=std::min(y0+1,original.height()-1);
        const auto v=lerp(lerp(at(x0,y0),at(x1,y0),px-x0),
                          lerp(at(x0,y1),at(x1,y1),px-x0),py-y0);
        return {float(px-x+v.x),float(py-y+v.y)};
    }
    QRgb sample(double x,double y,QRgb fallback) const {
        const int right=original.width()-1,bottom=original.height()-1;
        auto pixel=[&](int i,int j) {
            i=std::clamp(i,0,right);j=std::clamp(j,0,bottom);
            if (!selection.isNull() && !selection.constScanLine(j)[i]) return fallback;
            return reinterpret_cast<const QRgb *>(original.constScanLine(j))[i];
        };
        if (interpolation==LiquifyFilter::Nearest) return pixel(qRound(x),qRound(y));
        const int i=int(std::floor(x)),j=int(std::floor(y));
        const double u=x-i,v=y-j;
        if (interpolation==LiquifyFilter::Bilinear) {
            auto line=[&](int k){return Color(pixel(i,k))*(1-u)+Color(pixel(i+1,k))*u;};
            return (line(j)*(1-v)+line(j+1)*v).pixel();
        }
        auto line=[&](int k) {
            return cubic(Color(pixel(i-1,k)),Color(pixel(i,k)),Color(pixel(i+1,k)),Color(pixel(i+2,k)),u);
        };
        return cubic(line(j-1),line(j),line(j+1),line(j+2),v).pixel();
    }
    void render(QRect area) {
        if (area.isEmpty()) return;
        const int edge=source.edge;
        const QRect tiles(QPoint(area.left()/edge,area.top()/edge),
                          QPoint(area.right()/edge,area.bottom()/edge));
        dirty+=tiles;
        touched+=tiles;
        for (int y=area.top();y<=area.bottom();++y) {
            const auto *base=reinterpret_cast<const QRgb *>(original.constScanLine(y));
            auto *dest=reinterpret_cast<QRgb *>(preview.scanLine(y));
            const auto *mask=selection.isNull() ? nullptr : selection.constScanLine(y);
            for (int x=area.left();x<=area.right();++x) {
                const auto originalPixel=base[x];
                if ((mask && !mask[x]) || (locked && !qAlpha(originalPixel))) continue;
                const auto v=at(x,y);
                QRgb value=originalPixel;
                if (v!=Offset{}) {
                    value=sample(x+double(v.x),y+double(v.y),originalPixel);
                    if (locked && qAlpha(value)!=qAlpha(originalPixel)) {
                        if (!qAlpha(value)) value=originalPixel;
                        else {
                            const auto rgb=qUnpremultiply(value);
                            value=qPremultiply(qRgba(qRed(rgb),qGreen(rgb),qBlue(rgb),qAlpha(originalPixel)));
                        }
                    }
                    if (mask && mask[x]<255) {
                        const double weight=mask[x]/255.;
                        value=(Color(value)*weight+Color(originalPixel)*(1-weight)).pixel();
                    }
                }
                different+=int(value!=originalPixel)-int(dest[x]!=originalPixel);
                dest[x]=value;
            }
        }
    }
    bool publishTile(Surface &out,int k) const {
        const auto rect=source.tileRect(k);
        // A null tile represents transparent pixels. Compare in place so a
        // brush grazing the corner of a tile need not allocate a copy.
        auto matches=[&](const QImage &tile) {
            if (!tile.isNull() && (tile.size()!=rect.size() || tile.format()!=preview.format())) return false;
            for (int y=0;y<rect.height();++y) {
                const auto *row=reinterpret_cast<const QRgb *>(preview.constScanLine(y+rect.y()))+rect.x();
                if (tile.isNull()) {
                    if (std::any_of(row,row+rect.width(),[](QRgb p){return qAlpha(p)>0;})) return false;
                } else if (!std::equal(row,row+rect.width(),reinterpret_cast<const QRgb *>(tile.constScanLine(y))))
                    return false;
            }
            return true;
        };
        const auto previous=out.tiles.value(k);
        if (matches(previous)) return false;
        const auto base=source.tiles.value(k);
        if (!base.isNull() && base.cacheKey()!=previous.cacheKey() && matches(base))
            out.tiles.insert(k,base);
        else if (!previous.isNull() && matches({})) out.tiles.remove(k);
        else out.tiles.insert(k,preview.copy(rect));
        return true;
    }
    bool publish(Surface &out,const QRegion &tiles) const {
        const int cols=(source.size.width()+source.edge-1)/source.edge;
        bool updated=false;
        for (const auto &area:tiles)
            for (int y=area.top();y<=area.bottom();++y)
                for (int x=area.left();x<=area.right();++x)
                    updated|=publishTile(out,y*cols+x);
        return updated;
    }
    QRect dab(QPointF p,QPointF delta,double pressure) {
        const double radius=settings.diameter*.5,amount=settings.intensity*.01*pressure;
        if (amount<=0) return {};
        const auto mode=settings.mode;
        if (mode==LiquifyMode::Push && delta.isNull()) return {};
        const auto box=QRectF(p-QPointF(radius,radius),QSizeF(radius*2,radius*2))
            .toAlignedRect().intersected(original.rect());
        if (box.isEmpty()) return {};
        scratch.resize(box.width()*box.height());
        const double core=settings.hardness*.01;
        // First compose the inverse warp for the entire footprint. Writing
        // during this pass would smear the field in scan-line order.
        for (int y=box.top();y<=box.bottom();++y) {
            const auto *mask=selection.isNull() ? nullptr : selection.constScanLine(y);
            auto *row=scratch.data()+(y-box.top())*box.width();
            const double dy=y+.5-p.y();
            for (int x=box.left();x<=box.right();++x) {
                auto &out=row[x-box.left()];
                out=at(x,y);
                const double dx=x+.5-p.x(),r2=dx*dx+dy*dy;
                if (r2>=radius*radius || (mask && !mask[x])) continue;
                const double r=std::sqrt(r2)/radius;
                const double t=r<=core ? 1. : (1.-r)/(1.-core);
                const double weight=amount*t*t*(3.-2.*t);
                switch (mode) {
                case LiquifyMode::Push:
                    out=displaced(x,y,-delta.x()*weight,-delta.y()*weight);
                    break;
                case LiquifyMode::Clockwise:
                case LiquifyMode::Counterclockwise: {
                    const double angle=(mode==LiquifyMode::Clockwise ? -.55 : .55)*weight;
                    const double c=std::cos(angle)-1,s=std::sin(angle);
                    out=displaced(x,y,c*dx-s*dy,s*dx+c*dy);
                    break;
                }
                case LiquifyMode::Pinch:
                case LiquifyMode::Expand: {
                    const double scale=std::expm1((mode==LiquifyMode::Pinch ? .32 : -.32)*weight);
                    out=displaced(x,y,dx*scale,dy*scale);
                    break;
                }
                case LiquifyMode::Reconstruct:
                    out=lerp(out,{},weight);
                    break;
                }
            }
        }
        bool modified=false;
        for (int y=box.top();y<=box.bottom();++y) {
            const auto *row=scratch.constData()+(y-box.top())*box.width();
            // Detach each changed block once. Keep the original block for
            // the entire stroke, even if many stamps overlap it.
            for (int left=box.left();left<=box.right();) {
                const int k=key(left,y),end=std::min(box.right()+1,left+side-left%side);
                auto &block=field[k];
                Offset *pixels=nullptr;
                for (int x=left;x<end;++x) {
                    const auto v=row[x-box.left()];
                    const int j=index(x,y);
                    if (v==(block.isEmpty() ? Offset{} : block.at(j))) continue;
                    if (!pixels) {
                        if (!pending.blocks.contains(k)) pending.blocks.insert(k,block);
                        if (block.isEmpty()) block.resize(side*side);
                        pixels=block.data();
                    }
                    pixels[j]=v;
                    modified=true;
                }
                left=end;
            }
        }
        if (!modified) return {};
        return box;
    }
    void record() {
        if (pending.blocks.isEmpty()) return;
        future.clear();
        past.append(std::move(pending));
        pending={};
        // Count both empty and filled blocks so redo fits the same budget.
        int total=0;
        for (const auto &edit:std::as_const(past)) total+=edit.blocks.size();
        constexpr int maxBlocks=96*1024*1024/(side*side*sizeof(Offset));
        while (past.size()>1 && (past.size()>32 || total>maxBlocks)) {
            total-=past.first().blocks.size();
            past.removeFirst();
        }
    }
    void swap(Edit &edit) {
        // Even undoing a reset only needs to revisit allocated blocks.
        for (auto it=edit.blocks.begin();it!=edit.blocks.end();++it) {
            field[it.key()].swap(it.value());
            render(blockRect(it.key()));
        }
    }
};

LiquifyWarp::LiquifyWarp(const Surface &source,const QImage &mask,bool locked):data(std::make_unique<Impl>()) {
    auto &d=*data;
    if (!Document::supportsCanvas(source.size) ||
        source.edge<=0 || source.edge>MaxDimension ||
        (!mask.isNull() && (mask.size()!=source.size || mask.format()!=QImage::Format_Alpha8))) return;
    for (auto it=source.tiles.cbegin();it!=source.tiles.cend();++it)
        if (it->size()!=source.tileRect(it.key()).size() || it->format()!=QImage::Format_ARGB32_Premultiplied) return;
    d.source=source;
    d.selection=mask;
    d.locked=locked;
    d.columns=(source.size.width()+side-1)/side;
    d.field.resize(d.columns*((source.size.height()+side-1)/side));
    d.original=QImage(source.size,QImage::Format_ARGB32_Premultiplied);
    if (d.original.isNull()) return;
    d.original.setColorSpace(QColorSpace::SRgb);
    d.original.fill(0);
    QPainter paint(&d.original);
    source.composite(paint);
    paint.end();
    d.preview=d.original;
}
LiquifyWarp::~LiquifyWarp()=default;
bool LiquifyWarp::valid() const {return !data->original.isNull();}
const Surface &LiquifyWarp::source() const {return data->source;}
const QImage &LiquifyWarp::original() const {return data->original;}
const QImage &LiquifyWarp::image() const {return data->preview;}
LiquifyFilter LiquifyWarp::filter() const {return data->interpolation;}
void LiquifyWarp::setFilter(LiquifyFilter filter) {
    auto &d=*data;
    if (filter==d.interpolation || filter<LiquifyFilter::Nearest || filter>LiquifyFilter::Bicubic) return;
    d.interpolation=filter;
    for (int k=0;k<d.field.size();++k) {
        if (d.field.at(k).isEmpty()) continue;
        d.render(d.blockRect(k));
    }
}
void LiquifyWarp::begin(QPointF point,const LiquifySettings &settings,double pressure) {
    if (!valid() || data->active || !usable(point,pressure) || !usable(settings)) return;
    auto &d=*data;
    d.active=true;
    d.settings=settings;
    d.cursor=point;
    d.lastPressure=std::clamp(pressure,0.,1.);
    d.travel=0;
    d.render(d.dab(point,{},d.lastPressure));
}
void LiquifyWarp::move(QPointF point,double pressure) {
    auto &d=*data;
    if (!d.active || !usable(point,pressure)) return;
    pressure=std::clamp(pressure,0.,1.);
    const QPointF delta=point-d.cursor;
    const double length=std::hypot(delta.x(),delta.y());
    const double step=std::max(1.,d.settings.diameter*.09);
    QRect dirty;
    if (d.settings.mode==LiquifyMode::Push) {
        const int n=std::max(1,int(std::ceil(length/step)));
        for (int i=1;i<=n;++i) {
            const double t=double(i)/n;
            dirty|=d.dab(d.cursor+delta*t,delta/n,std::lerp(d.lastPressure,pressure,t));
        }
    } else if (length<1.e-6) {
        dirty=d.dab(point,{},pressure);
    } else {
        for (double pos=step-d.travel;pos<=length;pos+=step) {
            const double t=pos/length;
            dirty|=d.dab(d.cursor+delta*t,{},std::lerp(d.lastPressure,pressure,t));
        }
        d.travel=std::fmod(d.travel+length,step);
    }
    d.cursor=point;
    d.lastPressure=pressure;
    d.render(dirty);
}
bool LiquifyWarp::strokeModified() const {return data->active && !data->pending.blocks.isEmpty();}
void LiquifyWarp::end() {
    data->active=false;
    data->record();
}
void LiquifyWarp::cancelStroke() {
    if (!data->active) return;
    data->active=false;
    data->swap(data->pending);
    data->pending={};
}
bool LiquifyWarp::canUndo() const {return !data->active && !data->past.isEmpty();}
bool LiquifyWarp::canRedo() const {return !data->active && !data->future.isEmpty();}
bool LiquifyWarp::undo() {
    if (!canUndo()) return false;
    data->future.append(data->past.takeLast());
    data->swap(data->future.last());
    return true;
}
bool LiquifyWarp::redo() {
    if (!canRedo()) return false;
    data->past.append(data->future.takeLast());
    data->swap(data->past.last());
    return true;
}
void LiquifyWarp::reset() {
    end();
    auto &d=*data;
    for (int k=0;k<d.field.size();++k)
        if (!d.field.at(k).isEmpty()) d.pending.blocks.insert(k,std::exchange(d.field[k],{}));
    if (d.pending.blocks.isEmpty()) return;
    d.dirty+=d.touched;
    d.touched={};
    d.preview=d.original;
    d.different=0;
    d.record();
}
bool LiquifyWarp::changed() const {return data->different!=0;}
bool LiquifyWarp::updateSurface(Surface &out) {
    auto &d=*data;
    if (!valid() || out.edge!=d.source.edge || out.size!=d.source.size || d.dirty.isEmpty()) return false;
    const bool updated=d.publish(out,d.dirty);
    d.dirty={};
    return updated;
}
Surface LiquifyWarp::result() const {
    const auto &d=*data;
    Surface out=d.source;
    if (changed()) d.publish(out,d.touched);
    return out;
}
bool LiquifyWarp::commit(Session &s,QString &error) const {
    error.clear();
    if (!valid() || data->active || !changed()) return false;
    error=s.blocked();
    if (!error.isEmpty()) return false;
    const auto *art=s.artwork();
    if (!art || (s.row().alphaLocked || art->alphaLocked)!=data->locked ||
        art->pixels.size!=data->source.size || art->pixels.edge!=data->source.edge ||
        art->pixels.tiles!=data->source.tiles) {
        error="The source artwork changed. Reopen Liquify to continue.";
        return false;
    }
    auto next=s.project.doc;
    auto &row=next.layers[s.target.row];
    row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].pixels=result();
    if (!fitsStorage(next,error)) return false;
    if (s.commit(std::move(next),s.target)) return true;
    error="Cannot apply Liquify to this drawing.";
    return false;
}
}
