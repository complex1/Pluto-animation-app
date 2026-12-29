#pragma once

#include "ui_theme.h"
#include <QIcon>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPushButton>
#include <array>

namespace cel {
enum class Glyph {
    Effects, Eye, EyeOff, Plus, Minus, Trash, More, Up, Down, Left, Right,
    Duplicate, Copy, Paste, Undo, Redo, Reset, Close, Adjust, Check, Key,
    Keyed, KeyAll, Play, Pause, Loop, Grid, Split, Picker, Search, Back,
    Power, Pen, Swap, Grip, Target, Sliders, Lock, Unlock, HalfResolution,
    Curve, KeyBetween, New, Open, Save, Export, Audio, SoundOn, Sidebar,
    Camera, AddCamera, Preview, Assets, Symbols, Motion, Drawing, Onion,
    Timeline, ExpandTimeline, Fit, Rig, Bones, Mesh, Poses, Marker, Morph,
    Reveal, Edit, Text, Import, Input, Magnet, Move, Symmetry, Path, Clip,
    Previous, Next, Graphic, Demo, KeyList, Frame, Parent,
    Eraser, Hand, Fill, Transform, Liquify, Gradient, Colors, Background, Layers, Spacing, SpacingLine, Pin, Sheet, References, Grayscale, Workspace, Keyboard,
    Navigator, AutoFit, MirrorX, MirrorY, Level, Mask, Smudge
};

inline QPixmap glyphPixmap(Glyph glyph, QColor tint) {
    // Only one drawing per icon/tint, even if the playhead updates at 36 fps.
    const auto cacheKey=QString("pluto-%1-%2").arg(int(glyph)).arg(tint.rgba());
    QPixmap cached;
    if (QPixmapCache::find(cacheKey,&cached)) return cached;
    QPixmap px(48,48);
    px.fill(Qt::transparent);
    QPainter p(&px);
    p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(tint,1.75,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto line=[&](QPolygonF points){p.drawPolyline(points);};
    auto loop=[&](QPolygonF points){p.drawPolygon(points);};
    auto box=[&](double x,double y,double width,double height,double r=2.){
        p.drawRoundedRect(QRectF(x,y,width,height),r,r);
    };
    auto circle=[&](double x,double y,double r){p.drawEllipse(QPointF(x,y),r,r);};
    auto dot=[&](double x,double y,double r=1.55){
        p.save();p.setPen(Qt::NoPen);p.setBrush(tint);circle(x,y,r);p.restore();
    };
    auto mirror=[&]{p.translate(24,0);p.scale(-1,1);};
    auto diamond=[&](double x,double y,double r){loop({{x,y-r},{x+r,y},{x,y+r},{x-r,y}});};
    auto sparkle=[&](int x,int y,int r){
        QPainterPath path(QPointF(x,y-r));
        path.quadTo(x,y,x+r,y);path.quadTo(x,y,x,y+r);
        path.quadTo(x,y,x-r,y);path.quadTo(x,y,x,y-r);p.drawPath(path);
    };
    switch (glyph) {
    case Glyph::Navigator:
        box(2,4,20,16,2.5);box(7,7.5,11.5,8,1);
        p.drawLine(4,12,6,12);p.drawLine(12,17,12,18);break;
    case Glyph::AutoFit:
        line({{8,3},{3,3},{3,8}});line({{16,3},{21,3},{21,8}});
        line({{3,16},{3,21},{8,21}});line({{16,21},{21,21},{21,16}});
        line({{7.5,16.5},{11.5,7},{12.5,7},{16.5,16.5}});p.drawLine(10,14,14,14);break;
    case Glyph::MirrorY: p.translate(24,0);p.rotate(90); [[fallthrough]];
    case Glyph::MirrorX:
        for (int y:{2,8,14,20}) p.drawLine(12,y,12,y+2);
        loop({{2,18},{8,6},{8,18}});p.setBrush(tint);loop({{22,18},{16,6},{16,18}});break;
    case Glyph::Level:
        p.drawLine(2,18,22,18);p.drawLine(3,18,17,4);p.drawArc(QRectF(-7,8,20,20),0,45*16);break;
    case Glyph::Workspace:
        box(2.5,3.5,19,17,3);p.drawLine(8,4,8,20);p.drawLine(8,14,21,14);break;
    case Glyph::Keyboard:
        box(1.5,5,21,14,2.5);
        for (int i=0;i<5;++i) {dot(5+3.5*i,9,.83);dot(5+3.5*i,12,.83);}
        p.drawLine(8,15,16,15);break;
    case Glyph::References:
        p.save();p.translate(10,10);p.rotate(-14);
        line({{-7,6},{-7,-7},{7,-7},{7,-5}});p.restore();
        box(6,7,15,13);circle(16.5,11,1.1);
        line({{7,17},{11,13},{15,17},{17,15},{21,18}});break;
    case Glyph::Grayscale:
        circle(12,12,8.5);p.setBrush(tint);p.drawChord(QRectF(3.5,3.5,17,17),90*16,180*16);break;
    case Glyph::SpacingLine:
        p.drawLine(4,19,20,5);dot(4,19,2.5);dot(20,5,2.5);break;
    case Glyph::Spacing: {
        QPainterPath arc(QPointF(3,17));
        arc.cubicTo(7,2,17,2,21,17);
        p.drawPath(arc);
        dot(3,17,2.35); dot(7,9,1.8); dot(12,6,2.4); dot(17,9,1.8); dot(21,17,2.35);
        break;
    }
    case Glyph::Gradient: {
        QLinearGradient blend(3,3,21,21);
        blend.setColorAt(0,tint);blend.setColorAt(1,QColor(ui::line));
        p.setBrush(blend);p.setPen(Qt::NoPen);box(2,3,20,18,4);
        p.setPen(QPen(QColor(ui::well),1.4));p.drawLine(6,17,18,7);
        p.setBrush(Qt::white);circle(6,17,2.2);circle(18,7,2.2);break;
    }
    case Glyph::Colors: {
        QPainterPath palette(QPointF(12,21.5));
        palette.cubicTo(-1,21.5,-1,2.5,12,2.5);
        palette.cubicTo(23,2.5,26,16,16,14.5);
        palette.cubicTo(10,13.5,18,21.5,12,21.5);
        p.drawPath(palette);
        dot(6.5,13,1.4);dot(8,8.5,1.4);dot(12.5,6.7,1.4);dot(17,9,1.4);break;
    }
    case Glyph::Background:
        p.save();p.setClipRect(3,3,18,18);
        for (int y=0;y<4;++y) for (int x=0;x<4;++x)
            p.fillRect(QRectF(3+x*4.5,3+y*4.5,4.5,4.5),(x+y)%2?tint:QColor(ui::line));
        p.restore();box(3,3,18,18);break;
    case Glyph::Layers:
        loop({{2,8},{12,3},{22,8},{12,13}});
        line({{2,12},{12,17},{22,12}});line({{2,16},{12,21},{22,16}});break;
    case Glyph::Effects:
        sparkle(10,14,8);sparkle(18,5,3);dot(20,18,1.25);break;
    case Glyph::Eye:
    case Glyph::EyeOff: {
        QPainterPath eye({2,12});
        eye.cubicTo(7,2,17,2,22,12);
        eye.cubicTo(17,22,7,22,2,12);
        p.drawPath(eye);circle(12,12,3);
        if(glyph==Glyph::EyeOff)p.drawLine(3,3,21,21);
        break;
    }
    case Glyph::Plus: p.drawLine(12,4,12,20); [[fallthrough]];
    case Glyph::Minus:p.drawLine(4,12,20,12);break;
    case Glyph::Trash:
        line({{5,6},{6,21},{18,21},{19,6}});
        line({{9,6},{9,3},{15,3},{15,6}});p.drawLine(3,6,21,6);
        p.drawLine(10,10,10,17);p.drawLine(14,10,14,17);break;
    case Glyph::More:for(int i:{5,12,19})dot(i,12,1.8);break;
    case Glyph::Up:line({{6,14},{12,8},{18,14}});break;
    case Glyph::Down:line({{6,10},{12,16},{18,10}});break;
    case Glyph::Right:mirror(); [[fallthrough]];
    case Glyph::Left:line({{15,6},{9,12},{15,18}});break;
    case Glyph::Duplicate:
    case Glyph::Copy:
        box(8,8,13,13);line({{16,5},{16,3},{3,3},{3,16},{5,16}});
        if (glyph==Glyph::Duplicate) {p.drawLine(11,14,18,14);p.drawLine(14,11,14,18);}
        break;
    case Glyph::Paste:
        line({{8,5},{4,5},{4,21},{20,21},{20,5},{16,5}});
        box(8,2,8,5,1.);p.drawLine(8,11,16,11);p.drawLine(8,15,14,15);break;
    case Glyph::Redo:mirror(); [[fallthrough]];
    case Glyph::Undo: {
        line({{8,4},{3,9},{8,14}});
        QPainterPath path({4,9});path.lineTo(15,9);
        path.cubicTo(23,9,23,20,15,20);path.lineTo(11,20);p.drawPath(path);break;
    }
    case Glyph::Reset:
        p.drawArc(QRectF(4,4,16,16),0,-320*16);line({{13,8},{18,10},{20,4}});break;
    case Glyph::Close:p.drawLine(6,6,18,18);p.drawLine(6,18,18,6);break;
    case Glyph::Adjust:
        circle(12,12,9);p.setBrush(tint);p.drawPie(QRectF(3,3,18,18),90*16,180*16);break;
    case Glyph::Check:line({{4,12},{10,18},{21,6}});break;
    case Glyph::Keyed:p.setBrush(tint); [[fallthrough]];
    case Glyph::Key:
    case Glyph::KeyBetween:
        diamond(12,12,8);
        if(glyph==Glyph::KeyBetween)dot(12,12,1.8);
        break;
    case Glyph::KeyAll:
        diamond(12,9,7);line({{4,14},{12,21},{20,14}});break;
    case Glyph::Play:p.setBrush(tint);loop({{6,4},{20,12},{6,20}});break;
    case Glyph::Pause:p.setBrush(tint);box(6,5,3,14,1);box(15,5,3,14,1);break;
    case Glyph::Loop:
        line({{3,12},{3,6},{19,6}});line({{16,3},{20,6},{16,9}});
        line({{21,12},{21,18},{5,18}});line({{8,15},{4,18},{8,21}});break;
    case Glyph::Grid:
        box(3,3,18,18);for(int n:{9,15}){p.drawLine(3,n,21,n);p.drawLine(n,3,n,21);}break;
    case Glyph::Split:
        circle(6,6,3);circle(6,18,3);
        p.drawLine(8,8,21,20);p.drawLine(8,16,21,4);break;
    case Glyph::Picker:
        line({{10,6},{18,14}});line({{12,8},{4,16},{3,21},{8,20},{16,12}});
        p.setBrush(tint);p.drawLine(14,9,19,4);circle(19,5,2);break;
    case Glyph::Search:circle(10,10,7);p.drawLine(15,15,21,21);break;
    case Glyph::Back:p.drawLine(3,12,21,12);line({{10,5},{3,12},{10,19}});break;
    case Glyph::Power:p.drawArc(QRectF(4,5,16,16),130*16,280*16);p.drawLine(12,2,12,12);break;
    case Glyph::Pen:
        loop({{3,21},{6,11},{16,5},{19,8},{13,18}});
        p.drawLine(3,21,9,15);circle(10,14,1.5);p.drawLine(15,3,21,9);break;
    case Glyph::Swap:
        line({{3,7},{21,7},{17,3}});line({{21,17},{3,17},{7,21}});break;
    case Glyph::Grip:for(int x:{9,15})for(int y:{5,12,19})dot(x,y);break;
    case Glyph::Target:
        circle(12,12,7);dot(12,12);for(int n:{2,22}){
            p.drawLine(12,n,12,n<12?6:18);p.drawLine(n,12,n<12?6:18,12);
        }break;
    case Glyph::Sliders:
        for(int n:{5,12,19}){
            const int x=n==12?16:8;p.drawLine(2,n,x-2,n);p.drawLine(x+2,n,22,n);circle(x,n,2);
        }break;
    case Glyph::Lock:
    case Glyph::Unlock:
        box(4,10,16,11);p.drawArc(QRectF(7,2,10,10),0,180*16);
        p.drawLine(7,7,7,10);if(glyph==Glyph::Lock)p.drawLine(17,7,17,10);
        p.drawLine(12,14,12,17);break;
    case Glyph::HalfResolution:
        box(3,3,18,18);p.setPen(Qt::NoPen);p.setBrush(tint);
        for(int x=0;x<3;++x)for(int y=0;y<3;++y)if((x+y)%2==0)p.drawRect(3+x*6,3+y*6,6,6);break;
    case Glyph::Curve:
    case Glyph::Path: {
        QPainterPath path({4,19});path.cubicTo(5,4,19,20,20,5);
        p.drawPath(path);
        if(glyph==Glyph::Curve) {p.drawLine(4,19,4,6);p.drawLine(20,5,20,18);dot(4,6);dot(20,18);}
        p.setBrush(tint);box(2,17,4,4,.5);box(18,3,4,4,.5);break;
    }
    case Glyph::New:
        loop({{5,2},{14,2},{20,8},{20,22},{5,22}});line({{14,2},{14,8},{20,8}});
        p.drawLine(9,14,16,14);p.drawLine(12,11,12,17);break;
    case Glyph::Open:
        line({{3,20},{2,5},{9,5},{11,7},{20,7},{20,11}});
        loop({{3,20},{6,11},{22,11},{19,20}});break;
    case Glyph::Save:
        loop({{3,3},{16,3},{21,8},{21,21},{3,21}});
        line({{8,3},{8,9},{15,9},{15,3}});line({{7,21},{7,14},{17,14},{17,21}});break;
    case Glyph::Export:
        line({{4,10},{4,21},{20,21},{20,10}});
        line({{7,7},{12,2},{17,7}});p.drawLine(12,2,12,15);break;
    case Glyph::Audio:
    case Glyph::SoundOn:
        for(int x=0;x<5;++x) {
            const auto h=std::array<int,5>{3,9,5,7,2}[x];p.drawLine(4+x*4,12-h,4+x*4,12+h);
        }
        if(glyph==Glyph::SoundOn){p.setPen(Qt::NoPen);p.setBrush(QColor(ui::accent));circle(20,5,2.3);}
        break;
    case Glyph::Sidebar:box(2,4,20,16);p.drawLine(15,4,15,20);break;
    case Glyph::Camera:
    case Glyph::AddCamera:
        box(2,6,13,12);loop({{15,10},{22,6},{22,18},{15,14}});
        if (glyph==Glyph::AddCamera){p.drawLine(6,12,11,12);p.drawLine(8,9,8,15);}break;
    case Glyph::Preview:
        box(2,4,20,16);p.setBrush(tint);loop({{10,9},{15,12},{10,15}});break;
    case Glyph::Assets:for(int x:{3,14})for(int y:{3,14})box(x,y,7,7,1.25);break;
    case Glyph::Symbols:
        for(int n:{5,19}){diamond(n,12,3);diamond(12,n,3);}break;
    case Glyph::Motion:
        diamond(12,12,6);line({{6,5},{1,12},{6,19}});line({{18,5},{23,12},{18,19}});break;
    case Glyph::Drawing:
        line({{4,20},{4,4},{19,4},{19,9}});line({{4,20},{10,20}});
        p.drawLine(13,15,21,15);p.drawLine(17,11,17,19);break;
    case Glyph::Sheet:
        box(3,2,18,20,2);
        p.drawLine(3,7,21,7);p.drawLine(9,7,9,22);p.drawLine(15,7,15,22);
        p.drawLine(4,12,8,12);p.drawLine(10,16,14,16);p.drawLine(16,12,20,12);break;
    case Glyph::Pin:
        loop({{12,3},{21,12},{17,12},{13,16},{13,20},{4,11},{8,11},{12,7}});
        p.drawLine(8,16,3,21);break;
    case Glyph::Onion:circle(9,12,7);circle(15,12,7);break;
    case Glyph::ExpandTimeline:p.translate(0,24);p.scale(1,-1); [[fallthrough]];
    case Glyph::Timeline:
        p.drawLine(4,19,20,19);line({{5,7},{12,14},{19,7}});break;
    case Glyph::Fit:
        for(int i=0;i<4;++i){line({{3,9},{3,3},{9,3}});p.translate(24,0);p.rotate(90);}
        break;
    case Glyph::Rig:
        circle(12,5,2.6);line({{7,22},{12,15},{17,22}});p.drawLine(12,8,12,15);
        line({{3,9},{12,11},{21,9}});break;
    case Glyph::Bones:
        circle(5,18,2.5);circle(18,5,2.5);
        loop({{7,16},{8,10},{16,7},{13,15}});break;
    case Glyph::Mesh:
        loop({{4,4},{20,6},{21,20},{3,18}});p.drawLine(4,4,21,20);
        p.drawLine(20,6,3,18);dot(12,12,2);break;
    case Glyph::Poses:
        box(8,4,13,17);line({{4,16},{2,7},{5,6}});dot(14,9,2);
        line({{11,16},{14,14},{17,16}});break;
    case Glyph::Marker:p.drawLine(5,3,5,22);loop({{5,4},{20,4},{17,9},{20,14},{5,14}});break;
    case Glyph::Morph:circle(9,9,6);box(10,10,11,11,1);break;
    case Glyph::Reveal:
        p.drawArc(QRectF(3,3,18,18),90*16,265*16);
        line({{12,3},{12,12},{21,12}});dot(17,4,1);dot(20,7,1);break;
    case Glyph::Edit:loop({{3,21},{4,16},{17,3},{21,7},{8,20}});p.drawLine(14,6,18,10);break;
    case Glyph::Text:line({{4,8},{4,4},{20,4},{20,8}});p.drawLine(12,4,12,20);p.drawLine(8,20,16,20);break;
    case Glyph::Import:
        line({{3,14},{3,20},{21,20},{21,14}});line({{7,10},{12,15},{17,10}});p.drawLine(12,2,12,15);break;
    case Glyph::Input:
        box(2,3,20,18);line({{5,12},{8,12},{10,8},{13,16},{15,12},{19,12}});break;
    case Glyph::Magnet:
        p.drawArc(QRectF(4,5,16,16),180*16,180*16);p.drawArc(QRectF(9,10,6,6),180*16,180*16);
        for(double x:{4.,15.}){line({{x,13},{x,3},{x+5,3},{x+5,13}});p.drawLine(x,8,x+5,8);}break;
    case Glyph::Move:
        for(int i=0;i<4;++i){line({{8,6},{12,2},{16,6}});p.drawLine(12,2,12,12);p.translate(24,0);p.rotate(90);}
        break;
    case Glyph::Symmetry:
        p.drawLine(12,2,12,22);loop({{8,6},{2,18},{8,18}});loop({{16,6},{22,18},{16,18}});break;
    case Glyph::Mask: {
        QPainterPath mask({3,4});
        mask.quadTo(12,8,21,4);
        mask.cubicTo(21,15,18,19,12,21);
        mask.cubicTo(6,19,3,15,3,4);
        p.drawPath(mask);
        p.drawLine(7,11,10,12);p.drawLine(17,11,14,12);break;
    }
    case Glyph::Clip:box(3,4,18,16);p.drawLine(7,4,7,20);p.drawLine(17,4,17,20);break;
    case Glyph::Next:mirror(); [[fallthrough]];
    case Glyph::Previous:p.drawLine(5,5,5,19);line({{17,5},{9,12},{17,19}});break;
    case Glyph::Graphic:
        loop({{9,3},{16,15},{2,15}});circle(15,15,6);break;
    case Glyph::Demo:
        box(3,5,18,14);p.setBrush(tint);loop({{10,9},{15,12},{10,15}});break;
    case Glyph::KeyList:
        for(int n:{5,12,19}){diamond(5,n,2);p.drawLine(11,n,21,n);}break;
    case Glyph::Frame:box(3,5,18,14,1);p.drawLine(12,5,12,19);break;
    case Glyph::Parent:
        box(3,3,7,6,1.);box(13,15,8,6,1.);line({{6,9},{6,18},{13,18}});break;
    case Glyph::Eraser:
        loop({{3,14},{14,3},{21,10},{11,20},{9,20}});
        p.drawLine(8,9,15,16);p.drawLine(10,20,21,20);break;
    case Glyph::Hand:
        line({{8,21},{3,14},{4,12},{8,15},{8,6},{10,6},{10,12},
              {10,3},{13,3},{13,11},{13,5},{16,5},{16,12},{16,8},
              {19,8},{19,16},{16,21},{8,21}});break;
    case Glyph::Fill:
        p.drawLine(6,2,15,11);
        loop({{3,12},{11,4},{20,13},{12,21}});
        p.setBrush(tint);loop({{4,13},{19,13},{12,20}});
        p.drawEllipse(QPointF(20,18),1.3,2);break;
    case Glyph::Transform:
        p.drawRect(QRectF(5,5,14,14));
        p.setBrush(tint);
        for (int x : {5,19}) for (int y : {5,19}) p.drawRect(QRectF(x-1.5,y-1.5,3,3));
        p.drawLine(9,12,15,12);p.drawLine(12,9,12,15);break;
    case Glyph::Smudge: {
        // Fingertip pulling a short trail of pigment.
        QPainterPath finger({21,9});
        finger.lineTo(12,17);
        finger.cubicTo(7,21,3,15,7,11);
        finger.lineTo(16,3);
        p.drawPath(finger);
        p.drawLine(11,8,15,12);
        p.drawLine(3,20,13,20);
        p.drawLine(3,16,5,16);
        break;
    }
    case Glyph::Liquify: {
        QPainterPath whirl({12,12});
        whirl.cubicTo(9,9,16,7,16,12);
        whirl.cubicTo(16,19,5,19,5,12);
        whirl.cubicTo(5,1,22,1,21,13);
        whirl.cubicTo(21,19,14,23,8,20);
        p.drawPath(whirl);break;
    }
    }
    p.end();
    px.setDevicePixelRatio(2);
    QPixmapCache::insert(cacheKey,px);
    return px;
}

// Long-lived buttons and actions must follow the active workspace too.
class WorkspaceGlyph final : public QIconEngine {
    Glyph glyph;
    QColor color;
    const ui::Role *role=nullptr;
public:
    WorkspaceGlyph(Glyph g,QColor c):glyph(g),color(c) {
        for (auto *r:ui::roles) if (c==r->color) {role=r;break;}
    }
    QIconEngine *clone() const override {return new WorkspaceGlyph(*this);}
    QPixmap pixmap(const QSize &size,QIcon::Mode mode,QIcon::State state) override {
        if (size.isEmpty()) return {};
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        paint(&painter,result.rect(),mode,state);
        painter.end();
        return result;
    }
    QPixmap scaledPixmap(const QSize &size,QIcon::Mode mode,QIcon::State state,qreal scale) override {
#if QT_VERSION < QT_VERSION_CHECK(6,8,0)
        auto px=pixmap(size,mode,state);
#else
        auto px=pixmap(size*scale,mode,state);
#endif
        px.setDevicePixelRatio(scale);
        return px;
    }
    void paint(QPainter *p,const QRect &r,QIcon::Mode mode,QIcon::State) override {
        p->save();
        if (mode==QIcon::Disabled) p->setOpacity(.45*p->opacity());
        const auto image=glyphPixmap(glyph,role ? role->color : color);
        p->drawPixmap(r,image,image.rect());
        p->restore();
    }
};
inline QIcon workspaceIcon(Glyph glyph,QColor tint=QColor(ui::glyph)) {
    return QIcon(new WorkspaceGlyph(glyph,tint));
}

inline void iconButton(QPushButton *b, Glyph icon, QString hint={}, int side=30) {
    if (hint.isEmpty()) hint=b->toolTip().isEmpty() ? b->text() : b->toolTip();
    b->setText({});
    b->setToolTip(hint);
    b->setAccessibleName(hint);
    b->setIcon(workspaceIcon(icon));
    b->setIconSize({18,18});
    b->setFixedSize(side,side);
    b->setAutoDefault(false);
    b->setFocusPolicy(Qt::TabFocus);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(ui::style(R"(
        QPushButton { padding:0; min-height:0; background:transparent; border:1px solid transparent; border-radius:6px; }
        QPushButton:hover { background:@hover; }
        QPushButton:pressed { background:@line; }
        QPushButton:checked { background:@selected; border-color:@edge; }
        QPushButton:focus { border-color:@accent; }
        QPushButton::menu-indicator { image:none; width:0; height:0; }
    )"));
}
}
