#include "exposure_edit.h"
#include <QDebug>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
using A=SheetAction;
using Spans=QList<QPair<int,int>>;
#define CHECK(...) do { if (!(__VA_ARGS__)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #__VA_ARGS__); } while(false)

Spans times(const Document &doc,int row=0) {
    Spans result;
    for (const auto &pose:doc.layers.at(row).drawings) result.append({pose.begin,pose.end});
    return result;
}

Document fixture() {
    auto doc=Document::create(false,{48,32},24,"Timing",16);
    auto &row=doc.layers[0];
    row.drawings.clear();
    for (auto span:Spans{{0,2},{4,8},{8,11},{13,16}})
        row.drawings.append(doc.blankDrawing(span.first,span.second));
    QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::blue);
    row.drawings.first().artwork.first().pixels.importImage(ink);
    row.motion.tracks[PositionX].keys[9].value=2;
    doc.layers.append({doc.nextId++,"Paper",true,true,{doc.blankDrawing(0,16)}});
    doc.audio.append({"Beat",QByteArray(2048,0),123,0,1024});
    doc.spacing.paths.append({0,17,{{0,0},{42,30}},{{0,0},{4,.33},{6,.51},{10,.88}}});
    CHECK(doc.valid());
    return doc;
}

SheetResult edit(const Document &doc,SheetRequest req) {
    const auto original=times(doc,req.row);
    const auto result=editSheet(doc,req);
    CHECK(times(doc,req.row)==original);
    CHECK(result.error.isEmpty() && result.next && result.next->valid());
    CHECK(result.next->length>=doc.length);
    CHECK(result.next->layers[req.row].motion==doc.layers[req.row].motion);
    CHECK(result.next->spacing==doc.spacing && result.next->audio==doc.audio);
    for (int i=0;i<doc.layers.size();++i) if (i!=req.row) CHECK(times(*result.next,i)==times(doc,i));
    CHECK(result.frame>=0 && result.frame<result.next->extent());
    CHECK(result.anchor>=0 && result.anchor<result.next->extent());
    return result;
}

void reject(const Document &doc,SheetRequest req) {
    const auto original=times(doc);
    const auto result=editSheet(doc,req);
    CHECK(!result.next && !result.error.isEmpty());
    CHECK(times(doc)==original);
}

void durations() {
    const auto doc=fixture();
    const auto wider=edit(doc,{A::Duration,0,1,8,5});
    CHECK(times(*wider.next)==Spans{{0,5},{7,12},{12,17},{19,22}});
    CHECK(wider.frame==0 && wider.anchor==16 && wider.next->length==22);
    for (int i=0;i<4;++i)
        CHECK(wider.next->layers[0].drawings[i].id==doc.layers[0].drawings[i].id);
    const auto shorter=edit(doc,{A::Duration,0,9,5,2});
    CHECK(times(*shorter.next)==Spans{{0,2},{4,6},{6,8},{10,13}});
    CHECK(shorter.anchor==4 && shorter.frame==7 && shorter.next->length==16);
    const auto fixed=edit(doc,{A::Duration,0,8,0,2,false});
    CHECK(times(*fixed.next)==Spans{{0,2},{4,6},{8,10},{13,16}});
    reject(doc,{A::Duration,0,8,0,5,false});
    reject(doc,{A::Duration,0,3,2,2});
    const auto unchanged=editSheet(doc,{A::Duration,0,0,0,2});
    CHECK(!unchanged.next && unchanged.error.isEmpty());
    auto trimmed=doc;
    trimmed.length=9;
    const auto partial=edit(trimmed,{A::Duration,0,0,0,4});
    CHECK(partial.next->length==11 && partial.next->layers[0].drawings.last().end==18);
    const auto outside=edit(trimmed,{A::Duration,0,13,13,8});
    CHECK(outside.next->length==9 && outside.next->extent()>=21);
}

void addSplitDuplicate() {
    const auto doc=fixture();
    const auto gap=edit(doc,{A::Add,0,3});
    CHECK(times(*gap.next)==Spans{{0,2},{3,4},{4,8},{8,11},{13,16}});
    CHECK(gap.frame==3 && gap.anchor==3);
    const auto blank=edit(doc,{A::Add,0,1});
    const auto copy=edit(doc,{A::Split,0,1});
    CHECK(times(*blank.next)==Spans{{0,1},{1,2},{4,8},{8,11},{13,16}});
    CHECK(times(*copy.next)==times(*blank.next));
    CHECK(blank.next->image(1).pixelColor(5,5).alpha()==0);
    CHECK(copy.next->image(1)==doc.image(1) && copy.next->image(1).pixelColor(5,5)==Qt::blue);
    CHECK(copy.next->layers[0].at(1)->id==doc.nextId && copy.next->nextId==doc.nextId+1);
    CHECK(blank.next->layers[0].at(1)->id==doc.nextId);
    reject(doc,{A::Split,0,2});
    reject(doc,{A::Split,0,4});
    reject(doc,{A::Add,0,4});
    reject(doc,{A::Duplicate,0,2});
    const auto twin=edit(doc,{A::Duplicate,0,1});
    CHECK(times(*twin.next)==Spans{{0,2},{2,4},{6,10},{10,13},{15,18}});
    CHECK(twin.frame==2 && twin.anchor==2 && twin.next->length==18);
    CHECK(twin.next->image(2)==doc.image(0));
    const auto fill=edit(doc,{A::Duplicate,0,0,0,1,false});
    CHECK(times(*fill.next)==Spans{{0,2},{2,4},{4,8},{8,11},{13,16}});
    reject(doc,{A::Duplicate,0,6,0,1,false});
    const auto end=edit(doc,{A::Duplicate,0,15,15,1,false});
    CHECK(end.frame==16 && end.next->length==19);
}

void deletion() {
    auto doc=fixture();
    const auto ripple=edit(doc,{A::Delete,0,9,1});
    CHECK(times(*ripple.next)==Spans{{4,7}});
    CHECK(ripple.anchor==0 && ripple.frame==0 && ripple.next->length==16);
    const auto fixed=edit(doc,{A::Delete,0,9,6,1,false});
    CHECK(times(*fixed.next)==Spans{{0,2},{13,16}});
    CHECK(fixed.frame==4 && fixed.anchor==4);
    const auto all=edit(doc,{A::Delete,0,0,15});
    CHECK(all.next->layers[0].drawings.isEmpty());
    CHECK(times(*edit(*all.next,{A::Add,0,8}).next)==Spans{{8,9}});
    doc.layers[0].drawings[2].artwork[0].locked=true;
    reject(doc,{A::Delete,0,1,10});
    CHECK(doc.layers[0].drawings[2].artwork[0].locked);
}

void spacing() {
    auto doc=fixture();
    const auto fixed=edit(doc,{A::MatchSpacing,0,8,4,1,false});
    CHECK(times(*fixed.next)==Spans{{0,2},{4,6},{6,10},{13,16}});
    CHECK(fixed.anchor==4 && fixed.frame==9);
    const auto held=edit(doc,{A::MatchSpacing,0,4,15});
    CHECK(times(*held.next)==Spans{{0,2},{4,6},{6,10},{10,18}});
    CHECK(held.frame==4 && held.anchor==17 && held.next->length==18);
    const auto ripple=edit(doc,{A::MatchSpacing,0,6,8});
    CHECK(times(*ripple.next)==Spans{{0,2},{4,6},{6,10},{12,15}});
    reject(doc,{A::MatchSpacing,0,8,8});
    reject(doc,{A::MatchSpacing,0,0,4,1,true,1});
    doc.spacing.paths[0].points.removeLast();
    reject(doc,{A::MatchSpacing,0,0,15});
    reject(doc,{A::MatchSpacing,0,4,10,1,false});
}

void puppetHolds() {
    auto doc=fixture();
    PuppetPinTrack pin{{11,10},{11,{}},{10,{}},{}};
    pin.x.keys={{0,{11}},{1,{15}}};
    doc.layers[0].drawings[0].artwork[0].puppet.emplace().pins.append(pin);
    const auto copy=edit(doc,{A::Duplicate,0,0});
    const auto &drawings=copy.next->layers[0].drawings;
    CHECK(puppetFrames(*drawings[0].artwork[0].puppet)==QVector<int>{0,1});
    CHECK(puppetFrames(*drawings[1].artwork[0].puppet)==QVector<int>{2,3});
    const auto ripple=edit(*copy.next,{A::Duration,0,0,0,4});
    const auto &moved=ripple.next->layers[0].drawings[1];
    CHECK(puppetFrames(*moved.artwork[0].puppet)==QVector<int>{4,5});
}

void guardrails() {
    auto doc=fixture();
    reject(doc,{A::Duration,-1});
    reject(doc,{A::Duration,2});
    reject(doc,{A::Duration,0,-1});
    reject(doc,{A::Duration,0,doc.extent()});
    reject(doc,{A::Duration,0,0,-1});
    reject(doc,{A::Duration,0,0,0,0});
    reject(doc,{A::Duration,0,0,0,std::numeric_limits<int>::max()});
    reject(doc,{A::Duration,0,0,0,MaxFrames});
    reject(doc,{A::Duration,1,0,0,2});
    Layer group{doc.nextId++,"Group",true,false,{}};
    group.stack.group=true;
    doc.layers[0].stack.depth=1;
    doc.layers.prepend(group);
    CHECK(doc.valid());
    reject(doc,{A::Add,0,1});
    doc.layers[0].stack.collapsed=true;
    reject(doc,{A::Add,1,1});
    doc.layers[0].stack.collapsed=false;
    doc.layers[0].locked=true;
    reject(doc,{A::Add,1,1});
    doc.layers[0].locked=false;
    doc.layers[0].playback=GroupPlayback{0,16,48,Playback::PingPong};
    CHECK(doc.valid());
    reject(doc,{A::Add,1,19});
    reject(doc,{A::Duration,1,0,17,1});
    reject(doc,{A::Duration,1,0,0,4});
    CHECK(edit(doc,{A::Split,1,1}).frame==1);
    doc=fixture();
    doc.layers.append({doc.nextId++,"Control",true,false,{}});
    doc.layers.last().transformOnly=true;
    CHECK(doc.valid());
    reject(doc,{A::Add,2,7});
    doc.layers[0].drawings.last().end=MaxFrames;
    doc.length=MaxFrames;
    CHECK(doc.valid());
    reject(doc,{A::Duplicate,0,MaxFrames-1});
    reject(doc,{A::Duplicate,0,0});
    const auto split=edit(doc,{A::Split,0,MaxFrames-1});
    CHECK(split.next->layers[0].drawings.last().begin==MaxFrames-1);
    doc.nextId=1000000000;
    reject(doc,{A::Add,0,3});
}
}

int main() {
    try {
        durations();addSplitDuplicate();deletion();spacing();puppetHolds();guardrails();
        qInfo()<<"Exposure edits, ripple, timing marks and protection tests passed";
        return 0;
    } catch (const std::exception &error) {
        qWarning()<<error.what();
        return 1;
    }
}
