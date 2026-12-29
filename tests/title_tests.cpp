#include "title_editor.h"
#include "live_title.h"
#include "store.h"
#include <QtWidgets>
#include <future>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

Title sample() {
    Title t;
    t.text="Evening train";
    t.box={15,10,548,200};
    t.family=QFontInfo(QFont()).family();
    t.size=47;
    t.fill=QColor("#fff6bb");
    t.stroke=QColor("#c4171933");
    t.width=1.75;
    return t;
}
QImage render(const Title &t,double progress=1.) {
    QImage out(580,240,QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    drawTitle(p,t,progress);
    p.end();
    return out;
}
QRect bounds(const QImage &img) {
    QRect result;
    for (int y=0;y<img.height();++y)
        for (int x=0;x<img.width();++x)
            if (qAlpha(img.pixel(x,y))) result|=QRect(x,y,1,1);
    return result;
}

void live() {
    Session s;
    auto doc=Document::create(false,{580,240},24,"Cinema",36);
    Layer row{doc.nextId++,"Title",true,false,{}};
    row.title=sample();
    row.clip=ClipSpan{4,12};
    row.reveal={0,16,false,true};
    doc.layers.prepend(row);
    s.project.doc=doc;
    s.select({0,8,0});
    LiveTitle ui(s);
    ui.commit=[&](Document next){return s.commit(std::move(next),s.target);};
    ui.open();
    auto *input=ui.findChild<QPlainTextEdit *>("titleText");
    auto carets=titleCarets(*row.title);
    CHECK(ui.press(carets[8].center(),{},{}));
    ui.move(carets.last().center(),{},{},true);
    CHECK(input->textCursor().selectedText()=="train");
    input->insertPlainText("plane");
    CHECK(s.row().title->text=="Evening plane" && s.row().title->box==row.title->box);
    ui.open(true);
    auto *fit=ui.findChild<QPushButton *>("fitReveal");
    CHECK(fit && !fit->isHidden());
    fit->click();
    CHECK(s.row().reveal.start==4 && s.row().reveal.duration==8 && s.row().clip==row.clip);
    CHECK(s.history(true) && s.row().reveal==row.reveal);
}

void penTitle() {
    Session s;
    auto doc=Document::create(false,{580,240},24,"Bilingual",36);
    Layer row{doc.nextId++,"Caption",true,false,{}};
    row.title=sample();
    row.clip=ClipSpan{4,22};
    row.reveal={0,16,false,true};
    doc.layers.prepend(row);
    s.project.doc=doc;
    s.select({0,8,0});
    LiveTitle ui(s);
    std::optional<Document> preview;
    ui.preview=[&](const Document *d){if (d) preview=*d;else preview.reset();};
    ui.commit=[&](Document next){return s.commit(std::move(next),s.target);};
    ui.resize(280,640);
    ui.open(false,true);
    ui.show();
    QApplication::processEvents();
    auto tap=[&](QString name){
        auto *b=ui.findChild<QPushButton *>(name);
        CHECK(b && b->isVisible() && b->isEnabled());
        b->click();
        QApplication::processEvents();
    };
    tap("penKeyboard");
    auto *pad=QApplication::activePopupWidget();
    CHECK(pad && pad->objectName()=="penTextPad");
    auto key=[&](QString name) {
        auto *b=pad->findChild<QPushButton *>("penText"+name);
        CHECK(b && b->isEnabled() && b->isVisible());
        b->click();
    };
    auto type=[&](QString word) {
        for (const auto c:word) {
            bool found=false;
            for (auto *b:pad->findChildren<QPushButton *>()) {
                if (b->isVisible() && b->property("insert").toString()==QString(c)) {
                    b->click();found=true;break;
                }
            }
            CHECK(found);
        }
    };
    key("Select");type("hi");key("Space");key("Language");
    type("नमस्त");key("Shift");type("े");
    CHECK(s.before.isEmpty());
    key("Apply");
    CHECK(s.row().title->text=="hi नमस्ते" && s.before.size()==1);
    CHECK(!ui.findChild<QSpinBox *>("inlineRed")->isVisible());
    CHECK(ui.findChild<QPushButton *>("titleSwatchFFFFFF")->iconSize()==QSize(10,10));
    tap("titleSwatchFFFFFF");
    CHECK(s.row().title->fill==Qt::white);
    tap("titleStroke");tap("titleSwatch57BFBC");
    CHECK(s.row().title->stroke==QColor("#57BFBC") && s.row().title->fill==Qt::white);
    tap("titleChannels");
    CHECK(ui.findChild<QSpinBox *>("inlineRed")->isVisible());
    tap("titleChannels");
    tap("titleAxisX");
    QImage surface(doc.size,QImage::Format_ARGB32_Premultiplied);
    {QPainter p(&surface);ui.overlay(p,{});}
    const auto handle=ui.moveGrip().center();
    CHECK(ui.press(handle,{},{}));
    ui.move(handle+QPointF(22,13),{},{},false);
    CHECK(preview && s.row().title->box==row.title->box);
    ui.move(handle+QPointF(22,13),{},{},true);
    CHECK(!preview && s.row().title->box==row.title->box.translated(22,0));
    tap("titleReveal");
    auto *range=ui.findChild<QWidget *>("revealRange");
    CHECK(range && range->isVisible() && !ui.findChild<QSpinBox *>("revealStart")->isVisible());
    auto drag=[&](QEvent::Type type,int x) {
        const QPointF p(x,49);
        QMouseEvent e(type,p,p,p,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(range,&e);
    };
    const auto n=s.before.size();
    drag(QEvent::MouseButtonPress,14);
    drag(QEvent::MouseMove,54);
    CHECK(preview && s.row().reveal==row.reveal && ui.cancel());
    drag(QEvent::MouseButtonRelease,54);
    CHECK(!preview && s.before.size()==n);
    drag(QEvent::MouseButtonPress,14);
    drag(QEvent::MouseMove,44);
    drag(QEvent::MouseButtonRelease,54);
    const auto r=s.row().reveal;
    CHECK(r.start>0 && r.start+r.duration==16 && s.row().clip==row.clip && s.before.size()==n+1);
    CHECK(s.history(true) && s.row().reveal==row.reveal);
    ui.sync();
    tap("revealDetails");
    CHECK(ui.findChild<QSpinBox *>("revealStart")->isVisible());
}

void layout() {
    auto t=sample();
    const auto middle=bounds(render(t));
    {
        auto trimmed=t;
        trimmed.trimStart.keys={{0,Key{50}},{8,Key{100}}};
        CHECK(decodeTitle(encodeTitle(trimmed))==trimmed);
        CHECK(bounds(render(trimmed)).left()>middle.left());
        trimmed.trimEnd.base=25;
        CHECK(bounds(render(trimmed)).isEmpty());
    }
    CHECK(!middle.isEmpty() && !titleClipped(t));
    t.alignment=Qt::AlignLeft;
    const auto left=bounds(render(t));
    t.alignment=Qt::AlignRight;
    const auto right=bounds(render(t));
    CHECK(left.left()<middle.left() && right.left()>middle.left());
    CHECK(t.box.contains(left) && t.box.contains(right));
    t.alignment=Qt::AlignHCenter;
    t.text="A\nB";
    auto carets=titleCarets(t);
    CHECK(carets.size()==4 && carets[0].y1()<carets[2].y1());
    CHECK(carets[0].x1()<carets[1].x1() && carets[2].x1()<carets[3].x1());
    const auto full=render(t);
    const auto part=render(t,.5);
    CHECK(bounds(part).height()<bounds(full).height());
    t.lineSpacing=1.4;
    CHECK(bounds(render(t)).height()>bounds(full).height());
    t.text="Words wrap across a small box";
    t.box={40,40,189,450};
    carets=titleCarets(t);
    CHECK(carets.size()==t.text.size()+1 && carets.last().y1()>carets.first().y1());
    t.box={40,40,189,63};
    CHECK(titleClipped(t) && t.box.contains(bounds(render(t))));
    t.text="A\u0308B";
    t.box={5,5,540,200};
    carets=titleCarets(t);
    CHECK(!carets[0].isNull() && carets[1].isNull() && !carets[2].isNull());
    CHECK(bounds(render(t,.49)).isEmpty());
    CHECK(!bounds(render(t,.5)).isEmpty() && render(t,.5)==render(t,.99));
    CHECK(bounds(render(t,.5)).left()==bounds(render(t,1.)).left());
    t.text="👩‍💻A";
    CHECK(bounds(render(t,.49)).isEmpty() && !bounds(render(t,.5)).isEmpty());
    CHECK(render(t,.5)==render(t,.99));
    t.text="नमस्ते · مرحبا · Hello";
    const auto bilingual=render(t);
    CHECK(!bounds(bilingual).isEmpty());
    auto thread=std::async(std::launch::async,[t]{return render(t);});
    CHECK(thread.get()==bilingual);
}

void store() {
    auto t=sample();
    t.family="Cel Studio missing font fixture";
    t.letterSpacing=1.5;
    t.bold=t.italic=true;
    t.fill=QColor::fromRgba64(48000,16360,51111,61039);
    CHECK(decodeTitle(encodeTitle(t))==t);
    auto invalid=encodeTitle(t);
    invalid["box"]=QJsonArray{2,3,4,0};
    CHECK(!decodeTitle(invalid));
    invalid=encodeTitle(t);
    invalid["letterSpacing"]=QString("2");
    CHECK(!decodeTitle(invalid));
    invalid=encodeTitle(t);
    invalid["fill"]="#xxxxyyyy";
    CHECK(!decodeTitle(invalid));
    invalid=encodeTitle(t);
    invalid["alignment"]=int(Qt::AlignJustify);
    CHECK(!decodeTitle(invalid));
    auto doc=Document::create(false,{580,240},24,"Cinema",36);
    Layer row{doc.nextId++,"Title",true,false,{}};
    row.title=t;
    row.reveal={3,12,false,true};
    doc.layers.prepend(row);
    CHECK(doc.valid() && bounds(doc.image(3)).isEmpty());
    CHECK(!bounds(doc.image(10)).isEmpty() && doc.image(10)!=doc.image(14));
    CHECK(doc.image(14)==doc.image(35) && bounds(doc.image(14))==bounds(render(t)));
    QTemporaryDir dir;
    QString error;
    Project p{doc,{},0};
    CHECK(dir.isValid() && save(dir.path(),p,error));
    auto restored=load(dir.path(),error);
    CHECK(restored && restored->doc.layers[0].title==t);
    for (int i=0;i<20;++i) CHECK(doc.image(i)==restored->doc.image(i));
    doc.layers[0].title->text=QString(MaxTitleLength+1,'s');
    CHECK(!doc.valid());
}

void edit() {
    Title t=sample();
    const auto original=t;
    auto open=[&](bool accept) {
        bool changed=false;
        QTimer::singleShot(0,[&] {
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto *content=dialog->findChild<QPlainTextEdit *>("titleText");
            auto *apply=dialog->findChild<QPushButton *>("accent");
            auto *track=dialog->findChild<QDoubleSpinBox *>("letterSpacing");
            auto *preview=dialog->findChild<QWidget *>("titlePreview");
            auto *reveal=dialog->findChild<QSlider *>("previewReveal");
            if (!content || !apply || !track || !preview || !reveal) return dialog->reject();
            content->clear();
            if (apply->isEnabled()) return dialog->reject();
            QInputMethodEvent preedit("नमस्ते",{});
            QApplication::sendEvent(content,&preedit);
            if (apply->isEnabled()) return dialog->reject();
            QInputMethodEvent commit;
            commit.setCommitString("नमस्ते · Hello");
            QApplication::sendEvent(content,&commit);
            track->setValue(2.5);
            reveal->setValue(45);
            const auto center=QRectF(preview->rect()).center();
            auto send=[&](QEvent::Type type,QPointF pt,Qt::MouseButton key,Qt::MouseButtons held) {
                QMouseEvent event(type,pt,preview->mapToGlobal(pt),key,held,Qt::NoModifier);
                QApplication::sendEvent(preview,&event);
            };
            send(QEvent::MouseButtonPress,center,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,center+QPointF(20,-10),Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,center+QPointF(20,-10),Qt::LeftButton,Qt::NoButton);
            changed=apply->isEnabled();
            if (accept && changed) apply->click();
            else dialog->reject();
        });
        CHECK(editTitle(nullptr,t,{580,240},{})==accept);
        CHECK(changed);
    };
    open(false);
    CHECK(t==original);
    open(true);
    CHECK(t.text=="नमस्ते · Hello" && t.letterSpacing==2.5);
    CHECK(t.box.x()>original.box.x() && t.box.y()<original.box.y());
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        layout();
        live();
        penTitle();
        store();
        edit();
        std::cout<<"Shaped text, reveal, project roundtrip, IME and placement passed.\n";
    } catch (const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
}
