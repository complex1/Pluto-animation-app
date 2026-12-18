#include "title_editor.h"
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

void layout() {
    auto t=sample();
    const auto middle=bounds(render(t));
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
        store();
        edit();
        std::cout<<"Shaped text, reveal, project roundtrip, IME and placement passed.\n";
    } catch (const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
}
