#include "psd.h"
#include <QtEndian>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

namespace {
// Hand-built 2x2 documents, independent of the Cel Studio writer.
QByteArray word(quint16 n) {
    n=qToBigEndian(n);
    return {reinterpret_cast<const char *>(&n),2};
}
QByteArray number(quint32 n) {
    n=qToBigEndian(n);
    return {reinterpret_cast<const char *>(&n),4};
}
QByteArray block(QByteArray bytes) { return number(bytes.size())+bytes; }
QByteArray hex(const char *text) { return QByteArray::fromHex(text); }
QByteArray tag(QByteArray key,QByteArray data) { return "8BIM"+key+block(data); }
QByteArray resource(int id,QByteArray bytes) {
    return "8BIM"+word(id)+word(0)+block(bytes)+QByteArray(bytes.size()%2,'\0');
}
QByteArray doc(QByteArray merged,QByteArray layers={},int channels=3,QByteArray resources={}) {
    return "8BPS"+word(1)+QByteArray(6,'\0')+word(channels)+number(2)+number(2)+word(8)+word(3)+
           number(0)+block(resources)+block(layers.isEmpty() ? QByteArray{} : block(layers)+number(0))+merged;
}
QByteArray rect(int top,int left,int bottom,int right) {
    return number(top)+number(left)+number(bottom)+number(right);
}
QByteArray divider(int type) {
    const auto tags=tag("lsct",number(type)+"8BIMpass");
    return rect(0,0,0,0)+word(0)+"8BIMnorm"+hex("ff001800")+block(number(0)+number(0)+hex("03466f6c")+tags);
}
QByteArray art(QByteArray tags={},QByteArray mask={},QByteArray bounds=rect(0,0,2,2)) {
    const auto extra=block(mask)+number(0)+hex("01410000")+tags;
    return bounds+word(mask.isEmpty()?4:5)+word(-1)+number(6)+word(2)+number(6)+word(0)+number(6)+
           word(1)+number(6)+(mask.isEmpty()?QByteArray{}:word(-2)+number(4))+
           "8BIMmul "+hex("7f010b00")+block(extra);
}
const auto color=hex("0000ff80ff00 000001020304 0000ff000102 0000ff000304");
const auto rgb=hex("806060ff 010200ff 001234ff");
const auto raw=word(0)+rgb;

PsdFile accepted(const QByteArray &data) {
    QString error="previous failure";
    auto result=decodePsd(data,error);
    if (!result) throw std::runtime_error(error.toStdString());
    CHECK(error.isEmpty() && result->size==QSize(2,2));
    return *result;
}
void rejected(const QByteArray &data) {
    QString error;
    CHECK(!decodePsd(data,error));
    CHECK(!error.isEmpty());
}

void editableTags() {
    const auto object=number(0)+number(0)+"null";
    const auto descriptor=number(16)+object;
    const auto engine=QByteArray("/StyleRun << /RunArray [ << /Font 0 /FontSize 18 >> ] >> /FontSet [ << /Name (")+
                      hex("feff 0041 0072 0069 0061 006c")+") >> ]";
    const auto type=descriptor+number(2)+number(0)+"Txt TEXT"+number(3)+hex("0048 0069 0000")+
                    block("EngineData")+"tdta"+block(engine);
    const auto identity=hex("3ff0000000000000")+QByteArray(16,0)+hex("3ff0000000000000")+QByteArray(16,0);
    const auto text=word(1)+identity+word(50)+type+word(1)+descriptor+number(0)+QByteArray(16,0);
    auto read=[&](const QByteArray &tags){return accepted(doc(raw,word(1)+art(tags)+color)).layers.first();};
    const auto title=read(tag("TySh",text));
    CHECK(title.title && title.title->text=="Hi" && title.title->family=="Arial" && title.title->size==18);
    CHECK(!title.image.isNull() && title.title->alignment==Qt::AlignLeft);
    auto broken=text;
    broken.replace(broken.indexOf("TEXT")+4,4,number(0xffffffff));
    CHECK(!read(tag("TySh",broken)).title && !read(tag("TySh",broken)).image.isNull());
    CHECK(!read(tag("TySh",text.left(text.size()-9))).title);
    auto rotated=text;
    rotated.replace(10,8,hex("3ff0000000000000"));
    CHECK(!read(tag("TySh",rotated)).title);
    auto knot=[](int x,int y){return word(2)+(number(y<<24)+number(x<<24)).repeated(3);};
    const auto path=number(3)+number(0)+word(0)+word(4)+word(1)+word(2)+QByteArray(18,0)+
                    knot(0,0)+knot(1,0)+knot(1,1)+knot(0,1);
    const auto fill=descriptor+number(1)+number(0)+"Clr Objc"+object+number(3)+
                    number(0)+"Rd  long"+number(255)+number(0)+"Grn long"+number(32)+number(0)+"Bl  long"+number(16);
    const auto vector=read(tag("SoCo",fill)+tag("vmsk",path));
    CHECK(vector.vectorArt && vector.vectorArt->shapes.size()==1);
    CHECK(vector.vectorArt->shapes.first().fill==QColor(255,32,16));
    CHECK(vector.vectorArt->shapes.first().path.boundingRect()==QRectF(0,0,2,2));
    const auto cached=accepted(doc(raw,word(1)+art(tag("SoCo",fill)+tag("vmsk",path),
        rect(0,0,2,1)+hex("00080000"))+color+hex("000080ff")));
    CHECK(cached.layers.first().vectorArt && cached.layers.first().mask.isNull());
    CHECK(qAlpha(cached.layers.first().image.pixel(0,0))==128);
    CHECK(!read(tag("vmsk",path)).vectorArt);
    CHECK(!read(tag("vmsk",path.left(path.size()-1))+tag("SoCo",fill)).vectorArt);
}

void advancedTags() {
    const auto descriptor=number(16)+number(0)+number(0)+"null";
    const auto obj=[](const QByteArray &type,int count) {
        return "Objc"+number(0)+number(0)+type+number(count);
    };
    const auto integer=[](QByteArray key,int n){return number(0)+key+"long"+number(n);};
    const auto stop=[&](int x,int r,int b) {
        return obj("Clrt",2)+integer("Lctn",x)+number(0)+"Clr "+obj("RGBC",3)+
               integer("Rd  ",r)+integer("Grn ",80)+integer("Bl  ",b);
    };
    const auto alpha=[&](int x,int a){return obj("TrnS",2)+integer("Lctn",x)+integer("Opct",a);};
    const auto ramp=descriptor+number(2)+number(0)+"Typeenum"+number(0)+"GrdT"+number(0)+"Rdl "+
        number(0)+"Grad"+obj("Grdn",2)+number(0)+"ClrsVlLs"+number(2)+stop(0,255,0)+stop(4096,0,255)+
        number(0)+"TrnsVlLs"+number(3)+alpha(0,100)+alpha(2048,25)+alpha(4096,0);
    auto read=[&](const QByteArray &tags){return accepted(doc(raw,word(1)+art(tags)+color)).layers.first();};
    auto row=read(tag("GdFl",ramp));
    CHECK(row.vectorArt && row.vectorArt->shapes[0].gradient);
    const auto g=*row.vectorArt->shapes[0].gradient;
    CHECK(g.radial && g.first==QColor(255,80,0) && g.last.alpha()==0);
    CHECK(g.stops.size()==1 && g.stops.first().first==.5 && g.stops.first().second.alpha()==64);
    CHECK(!read(tag("GdFl",ramp.chopped(7))).vectorArt);
    QByteArray corners="VlLs"+number(8);
    for (int x:{0,0,2,0,2,2,0,2}) corners+="long"+number(x);
    const auto blur=obj("null",1)+number(0)+"Fltr"+obj("GsnB",1)+integer("Rds ",5);
    const auto smart="soLD"+number(4)+descriptor+number(3)+number(0)+"IdntTEXT"+number(2)+hex("00410000")+
        number(0)+"Trnf"+corners+block("filterFX")+obj("null",1)+block("filterFXList")+"VlLs"+number(1)+blur;
    row=read(tag("SoLd",smart));
    CHECK(row.smartId=="A" && row.filters.size()==1 && row.corners.size()==4);
    CHECK(row.filters.first().type==Fx::Blur && row.filters.first().params[0].base==5);
    CHECK(read(tag("SoLd",smart.chopped(2))).filters.isEmpty());
    const auto identity=hex("3ff0000000000000")+QByteArray(16,0)+hex("3ff0000000000000")+QByteArray(16,0);
    const QByteArray engine="/StyleRun << /RunArray [ << /StyleSheetData << /FontSize 22 /Tracking 100 >> >> "
        "<< /StyleSheetData << /FontSize 28 /FauxBold true /FillColor << /Values [ 1 1 0 0 ] >> >> >> ] /RunLengthArray [ 1 2 ] >>";
    const auto text=descriptor+number(2)+number(0)+"Txt TEXT"+number(3)+hex("004800690000")+block("EngineData")+"tdta"+block(engine);
    auto warp=descriptor+number(2)+block("warpStyle")+"enum"+block("warpStyle")+block("warpArc")+block("warpValue")+"long"+number(50);
    row=read(tag("TySh",word(1)+identity+word(50)+text+word(1)+warp+QByteArray(16,0)));
    CHECK(row.spans.size()==2 && row.spans[0].text=="H" && row.spans[1].text=="i");
    CHECK(row.spans[0].size==22 && row.spans[0].letterSpacing==2.2 && row.spans[1].size==28);
    CHECK(row.spans[1].bold && row.spans[1].fill==Qt::red && row.bend==50);
}

void compression() {
    // Runs, literals, a no-op, and a wraparound prediction delta.
    const auto rle=word(1)+hex("0003 0003 0003 0004 0003 0003")+
                   hex("018060 0160ff 010102 800100ff 010012 0134ff");
    const auto predicted=hex("80e0609f 010100ff 001234cb");
    const auto zip=word(2)+qCompress(rgb).mid(4);
    const auto delta=word(3)+qCompress(predicted).mid(4);
    for (const auto &plane:{raw,rle,zip,delta}) {
        const auto file=accepted(doc(plane));
        CHECK(file.layers.isEmpty() && !file.layersError.isEmpty());
        CHECK(file.composite.format()==QImage::Format_ARGB32_Premultiplied);
        CHECK(file.composite.pixel(0,0)==qRgb(128,1,0));
        CHECK(file.composite.pixel(1,0)==qRgb(96,2,18));
        CHECK(file.composite.pixel(0,1)==qRgb(96,0,52));
        CHECK(file.composite.pixel(1,1)==qRgb(255,255,255));
    }
    const auto run=word(1)+word(2).repeated(6)+hex("ff80 ff01 ff02 ff03 ff04 ff05");
    CHECK(accepted(doc(run)).composite.pixel(1,1)==qRgb(1,3,5));

    // Layer channels have independent compression headers and byte lengths.
    const auto red=hex("ff000102");
    for (const auto &plane:{word(1)+hex("0003 0003 01ff00 010102"),
                           word(2)+qCompress(red).mid(4),word(3)+qCompress(hex("ff010101")).mid(4)}) {
        auto record=art();
        record.replace(32,4,number(plane.size())); // red channel length
        auto data=color;
        data.replace(12,6,plane);
        const auto file=accepted(doc({},word(1)+record+data));
        CHECK(file.layers.first().image.pixel(0,0)==qRgb(255,255,1));
        CHECK(file.layers.first().image.pixel(0,1)==qRgb(1,3,3));
    }
    auto overflow=run;
    overflow[14]=char(254);
    rejected(doc(overflow));
    rejected(doc(rle.chopped(1)));
    rejected(doc(zip.chopped(1)));
    rejected(doc(word(2)+qCompress(rgb+"x").mid(4)));
    rejected(doc(word(9)+rgb));
}

void nested() {
    const auto tags=tag("luni",number(3)+hex("9f8d d83c df31"))+tag("lspf",number(0x80000000));
    const auto layers=word(-5)+divider(3)+divider(3)+art(tags)+divider(1)+divider(2)+color;
    const auto white=word(0)+hex("ff7fff7f 7fff7f7f 7f7fff7f 80808080");
    const auto file=accepted(doc(white,layers,4));
    CHECK(file.layersError.isEmpty() && file.layers.size()==3);
    CHECK(file.warnings.isEmpty());
    CHECK(file.layers[0].stack.collapsed && file.layers[0].stack.blend==Blend::PassThrough);
    CHECK(file.layers[1].stack.depth==1 && file.layers[1].stack.group && !file.layers[1].stack.collapsed);
    const auto &layer=file.layers[2];
    CHECK(layer.name==QString::fromUtf8("龍🌱"));
    CHECK(layer.stack.depth==2 && layer.stack.clipped && layer.stack.blend==Blend::Multiply);
    CHECK(layer.locked && layer.alphaLocked && !layer.visible && layer.opacity==127./255);
    CHECK(layer.image.pixel(0,0)==qRgb(255,255,1));
    CHECK(layer.image.pixel(1,0)==qRgba(0,0,1,128));
    CHECK(layer.image.pixel(1,1)==0);
    CHECK(file.composite.pixel(0,0)==qRgba(128,0,0,128));
    CHECK(file.composite.pixel(1,0)==qRgba(0,128,0,128));
    // A positive layer count makes the fourth merged plane an extra channel.
    const auto spot=accepted(doc(white,word(1)+art()+color,4));
    CHECK(!spot.warnings.isEmpty() && spot.composite.pixel(0,0)==qRgb(255,127,127));
}

void masksAndWarnings() {
    const auto tags=tag("TySh",{})+tag("vmsk",{})+tag("lrFX",{})+tag("SoLd",{});
    const auto mask=rect(1,0,3,1)+hex("00000000");
    const auto layers=word(1)+art(tags,mask,rect(1,-1,3,1))+color+hex("000080ff");
    const auto file=accepted(doc(raw,layers,3,resource(1039,"icc")));
    CHECK(file.layers.size()==1 && file.layersError.isEmpty());
    const auto &layer=file.layers.first();
    CHECK(layer.offset==QPoint(-1,1) && layer.name=="A");
    CHECK(layer.image.pixel(0,0)==0 && qAlpha(layer.image.pixel(1,0))==64);
    const auto report=file.warnings.join(" ");
    for (const auto *term:{"outside","ICC","Text","Vector","effects","Smart","transparency"})
        CHECK(report.contains(term));

    const auto disabled=word(1)+art({},rect(0,0,2,1)+hex("00020000"))+color+hex("00000000");
    CHECK(accepted(doc(raw,disabled)).layers.first().image.pixel(0,0)==qRgb(255,255,1));
    const auto adjusted=accepted(doc(raw,word(1)+art(tag("levl",{}))+color));
    CHECK(adjusted.layers.first().image.isNull() && !adjusted.warnings.isEmpty());
}

void failures() {
    const auto valid=doc(raw);
    for (int i=0;i<valid.size();++i) rejected(valid.first(i));
    rejected(QByteArray(valid).replace(0,4,"xxxx"));
    rejected(QByteArray(valid).replace(4,2,word(2)));
    rejected(QByteArray(valid).replace(14,4,number(MaxDimension+1)));
    rejected(QByteArray(valid).replace(22,2,word(16)));
    rejected(QByteArray(valid).replace(24,2,word(4)));
    rejected(QByteArray(valid).replace(26,4,number(0xffffffff)));
    const auto good=word(1)+art()+color;
    const auto noPreview=accepted(doc(raw,good,3,resource(1057,number(1)+char(0))));
    CHECK(noPreview.composite.isNull() && noPreview.layers.size()==1 && !noPreview.warnings.isEmpty());
    CHECK(accepted(doc({},good)).layers.size()==1);

    for (const auto &bad:{word(-32768),word(1)+divider(3),word(1)+divider(2),
                         word(1)+art(tag("lyid",{}).repeated(4097))+color,
                         word(1)+art({}, {},rect(0,0,30000,30000)),
                         word(1)+art(tag("luni",number(0xffffffff)))+color,
                         word(1)+art()+color.chopped(1),word(2)+art()+art()+color}) {
        const auto fallback=accepted(doc(raw,bad));
        CHECK(!fallback.layersError.isEmpty() && fallback.layers.isEmpty() && !fallback.composite.isNull());
        rejected(doc({},bad));
    }
}
} // namespace

int main() {
    try {
        editableTags();
        advancedTags();
        compression();
        nested();
        masksAndWarnings();
        failures();
        std::cout<<"PSD channels, groups, locks, offsets, masks, warnings and fallback passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
