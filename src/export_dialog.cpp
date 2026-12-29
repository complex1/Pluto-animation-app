#include "export_dialog.h"
#include "pen_text.h"
#include "pen_value.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
class Preview : public QWidget {
public:
    QImage frame,source;
    int background=0;
    Preview() {
        setMinimumSize(290,168);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setObjectName("outputPreview");
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor(ui::well));
        if (frame.isNull()) return;
        const auto paint=[&](const QImage &image,QRect area) {
            QRect bounds(QPoint(),image.size().scaled(area.size(),Qt::KeepAspectRatio));
            bounds.moveCenter(area.center());
            p.save();
            p.setClipRect(bounds);
            if (background) p.fillRect(bounds,background==1?Qt::white:Qt::black);
            else {
                for (int y=0;y<bounds.height();y+=12)
                    for (int x=0;x<bounds.width();x+=12)
                        p.fillRect(bounds.x()+x,bounds.y()+y,12,12,QColor((x/12+y/12)%2?ui::control:ui::line));
            }
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(bounds,image);
            p.restore();
        };
        if (source.isNull()) paint(frame,rect());
        else {
            const int w=width()/2-3;
            for (int i=0;i<2;++i) {
                const int x=i?w+6:0;
                p.setPen(QColor(ui::text));
                p.drawText(QRect(x,0,w,20),Qt::AlignCenter,i?"GIF":"Source");
                paint(i?frame:source,{x,22,w,height()-22});
            }
        }
    }
};

QLabel *label(const QString &text,QString style={}) {
    auto *item=new QLabel;
    item->setTextFormat(Qt::PlainText);
    item->setText(text);
    if (!style.isEmpty()) item->setObjectName(style);
    return item;
}
QSpinBox *spin(QString name,int low,int high,QString suffix={}) {
    auto *box=new QSpinBox;
    box->setRange(low,high);
    box->setObjectName(name);
    box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    box->setProperty("penRate",name=="outputWidth" || name=="outputHeight" ? 1. : .125);
    penValue(box);
    return box;
}
QComboBox *combo(QString name,QStringList entries) {
    auto *control=new QComboBox;
    control->setObjectName(name);
    control->addItems(entries);
    return control;
}
QHBoxLayout *line(std::initializer_list<QWidget *> items) {
    auto *layout=new QHBoxLayout;
    layout->setContentsMargins(0,0,0,0);
    for (auto *item:items) layout->addWidget(item);
    return layout;
}
QPushButton *button(QString name,QString text) {
    auto *item=new QPushButton(text);
    item->setObjectName(name);
    item->setAutoDefault(false);
    return item;
}

class OutputDialog final : public QDialog {
    const Document &doc;
    int initialFrame,editorFirst,editorLast;
    bool updating=false;
    std::optional<QString> movError;
    QButtonGroup *formats=new QButtonGroup(this);
    QComboBox *scope=combo("outputScope",{"Current scene"});
    QComboBox *preset=combo("outputSizePreset",{"Custom"});
    QSpinBox *first=spin("outputFirst",1,MaxFrames),*last=spin("outputLast",1,MaxFrames);
    QSpinBox *widthBox=spin("outputWidth",1,MaxDimension),*heightBox=spin("outputHeight",1,MaxDimension);
    QCheckBox *lock=new QCheckBox("Lock ratio"),*omit=new QCheckBox("Omit scene background");
    QSpinBox *rate=spin("outputRate",1,MaxFps," fps");
    QCheckBox *sound=new QCheckBox("Include sound"),*loop=new QCheckBox("Loop forever");
    QCheckBox *dither=new QCheckBox("Dither"),*transparent=new QCheckBox("Transparency");
    QComboBox *palette=combo("gifPalette",{});
    QSpinBox *quality=spin("outputQuality",1,100,"%"),*cutoff=spin("gifCutoff",1,255);
    QComboBox *format=combo("imageFormat",{"PNG","JPEG","TIFF","BMP","TGA"});
    QComboBox *content=combo("imageContent",{"Timeline frames","Individual drawings"});
    QSpinBox *step=spin("imageStep",1,MaxFrames),*start=spin("imageStart",-1,999999999);
    QSpinBox *padding=spin("imagePadding",1,12),*jpegQuality=spin("jpegQuality",1,100,"%");
    QComboBox *codec=combo("movieCodec",{"ProRes 4444 · MOV","HEVC with alpha · MOV","VP9 with alpha · WebM"});
    QComboBox *resample=combo("imageSampling",{"Standard","Nearest pixel","Nearest + sharp vectors","2× AA · up to 2048 px"});
    QColor matte=Qt::white;
    QPushButton *matteButton=button("outputMatte","Matte");
    QFormLayout *form=new QFormLayout;
    QLineEdit *name=new QLineEdit,*folder=new QLineEdit;
    QLabel *suffix=label({},"muted"),*tips=label({},"muted"),*summary=label({},"stats");
    QLabel *caption=label({},"muted"),*notice=label({},"muted");
    Preview *preview=new Preview;
    QSlider *scrub=new QSlider(Qt::Horizontal);
    QPushButton *play=button("outputPlay","Play"),*save=button("accent","Export");
    QPushButton *markIn=button("outputIn","Set In"),*markOut=button("outputOut","Set Out"),
                *previous=button("outputPrevious","‹"),*next=button("outputNext","›");
    QComboBox *backdrop=combo("previewMatte",{"Checkerboard","White","Black"});
    QTimer playback,redraw;
    QElapsedTimer timer;
    int initialIndex=0;
    double previewRate=1.;
    bool hideBackground[4]={false,true,false,false};
    QLabel *coverage=label({},"outputCoverage"),*examples=label({},"outputNames"),*alpha=label({},"outputAlpha");
    QPushButton *compare=button("gifCompare","Compare"),*drift=button("gifDrift","Timing"),
                *backgrounds=button("alphaSources","Visible backgrounds"),*even=button("movieEven","Round to even");
    QMenu *layers=new QMenu(backgrounds);
    int loopFirst=0,loopEnd=0,compareAnchor=0;
    QString changed;
    int currentTab=0;
    ExportKind kind() const {return ExportKind(currentTab);}
    bool images() const {return kind()==ExportKind::Images;}
    bool gif() const {return kind()==ExportKind::Gif;}
    bool drawings() const {return images() && content->currentIndex()==1;}
    bool all() const {return scope->currentIndex()==1;}
    int frames() const {return last->value()-first->value()+1;}
    QSize dimensions() const {return {widthBox->value(),heightBox->value()};}
    QString directory() const {return QDir::fromNativeSeparators(folder->text().trimmed());}
    bool review() const {return kind()==ExportKind::ReviewMovie;}
    bool webm() const {return kind()==ExportKind::AlphaMovie && codec->currentIndex()==2;}
    QString extension() const {return gif()?".gif":review()?".mp4":webm()?".webm":".mov";}
    QString path() const {
        const auto ext=extension();
        auto stem=name->text().trimmed();
        if (!stem.endsWith(ext,Qt::CaseInsensitive)) stem+=ext;
        return QDir(directory()).absoluteFilePath(stem);
    }
    GifOptions gifSettings() const {
        GifOptions o;
        o.path=path();o.allScenes=all();o.first=first->value();o.last=last->value();
        o.size=dimensions();o.fps=rate->value();o.depth=8-palette->currentIndex();
        o.dither=dither->isChecked();o.loop=loop->isChecked();o.quality=quality->value();
        o.omitBackground=omit->isChecked();o.cutoff=transparent->isChecked()?cutoff->value():0;
        o.matte=matte;o.sampling=resample->currentIndex();
        return o;
    }
    ImageOptions imageSettings() const {
        ImageOptions o;
        o.directory=directory();o.prefix=name->text().trimmed();
        o.first=first->value();o.last=last->value();o.size=dimensions();
        o.format=ImageFormat(format->currentIndex());o.allScenes=all();
        o.drawingsOnly=drawings();o.omitBackground=drawings() || omit->isChecked();
        o.sampling=resample->currentIndex();o.nearest=o.sampling==1;o.step=step->value();
        o.start=start->value();o.padding=padding->value();o.quality=jpegQuality->value();o.matte=matte;
        return o;
    }
    MovieOptions movSettings() const {
        return {path(),all(),first->value(),last->value(),dimensions(),rate->value(),
                sound->isChecked(),!review() && !webm(),!review() && omit->isChecked(),
                !review() && codec->currentIndex()==1,resample->currentIndex(),webm()};
    }
    void match(bool byWidth) {
        if (!lock->isChecked()) return;
        auto *changed=byWidth?widthBox:heightBox;
        auto *other=byWidth?heightBox:widthBox;
        QSignalBlocker a(changed),b(other);
        const double ratio=byWidth?double(doc.outputSize().height())/doc.outputSize().width():double(doc.outputSize().width())/doc.outputSize().height();
        changed->setValue(std::min(changed->value(),int(MaxDimension/ratio)));
        other->setValue(qRound(changed->value()*ratio));
    }
    void stop() {
        playback.stop();
        play->setText(gif() && compare->isChecked()?QString("Play %1").arg(std::min(scrub->maximum()+1,7)):"Play");
    }
    void inspectAlpha(const Document &view,int frame) {
        const auto image=preview->frame.convertToFormat(QImage::Format_ARGB32);
        bool opaque=!image.isNull();
        for (int y=0;opaque && y<image.height();++y) {
            const auto *row=reinterpret_cast<const QRgb *>(image.constScanLine(y));
            opaque=std::all_of(row,row+image.width(),[](QRgb pixel){return qAlpha(pixel)==255;});
        }
        alpha->setText(image.isNull()?QString():QString(opaque?"Fully opaque preview · F%1":"Transparency visible · F%1").arg(frame+1));
        alpha->setStyleSheet(ui::style(opaque?"color:@playhead;":"color:@muted;"));
        backgrounds->setVisible(opaque);
        if (!opaque || layers->isVisible()) return;
        layers->clear();
        layers->addSection("Visible sources · bottom to top");
        if (view.background.isValid() && view.background.alpha())
            layers->addAction("Scene background  "+view.background.name())->setEnabled(false);
        for (int i=view.layers.size()-1;i>=0;--i) {
            const auto &item=view.layers[i];
            const int local=layerFrame(view,i,frame);
            if (local<0 || item.camera || item.referenceOnly || item.transformOnly || item.stack.group ||
                !stackVisible(view.layers,i) || (!item.special() && !item.at(local))) continue;
            layers->addAction(item.name)->setEnabled(false);
            if (const auto *d=item.at(local);d && d->artwork.size()>1) {
                for (int j=d->artwork.size()-1;j>=0;--j)
                    if (stackVisible(d->artwork,j)) layers->addAction("     "+d->artwork[j].name)->setEnabled(false);
            }
        }
        layers->addSection("Change visibility in Layers before exporting");
    }
    // Report per-frame duration error against the exact resampled clock.
    // Both the loop and the writer round cumulative 10 ms boundaries.
    void timing(int index) {
        const auto o=gifSettings();
        const int n=gifFrames(o,doc.fps);
        const int count=std::min(7,n);
        const int begin=std::clamp((compare->isChecked()?compareAnchor:index)-3,0,n-count);
        const double ideal=1000.*frames()/(double(n)*doc.fps);
        QStringList worst;
        double peak=-1;
        int jump=begin;
        for (int i=begin;i<begin+count;++i) {
            const auto delay=(gifBoundary(o,doc.fps,i+1)-gifBoundary(o,doc.fps,i))*10;
            const auto error=std::abs(delay-ideal);
            if (error>peak+.00001) {peak=error;worst.clear();jump=i;}
            if (std::abs(error-peak)<.00001) worst<<QString("F%1").arg(gifSourceFrame(o,doc.fps,i));
        }
        worst.removeDuplicates();
        const auto list=worst.size()==count?QString("all"):worst.join(", ");
        const auto hint=QString("Peak ±%1 ms · %2").arg(peak,0,'f',2).arg(list);
        drift->setText(peak<.00001?"Exact timing":hint);
        drift->setToolTip(QString("Largest duration error across %1 nearby output frames. Jump to the first marked source frame.").arg(count));
        drift->setProperty("jump",jump);
    }
    void render() {
        const auto box=preview->size()*preview->devicePixelRatioF();
        const auto size=dimensions().scaled(dimensions().boundedTo(box),Qt::KeepAspectRatio).expandedTo({1,1});
        const int index=scrub->value();
        preview->source={};
        QString text;
        if (images()) {
            auto settings=imageSettings();
            QString fileName;
            preview->frame=sequencePreview(doc,settings,index,size,&fileName);
            text=QString("Image %1 / %2").arg(index+1).arg(scrub->maximum()+1);
            if (drawings()) text+="    ·    "+fileName;
            else text+=QString("    ·    Frame %1").arg(settings.first+index*settings.step);
        } else {
            int frame=gif()?gifSourceFrame(gifSettings(),doc.fps,index)-1:first->value()-1+index;
            Document view=doc;
            if (all()) {
                int scene=0;
                while (scene<doc.sceneCount()-1 && frame>=doc.sceneAt(scene).length)
                    frame-=doc.sceneAt(scene++).length;
                if (scene!=doc.activeScene) view.switchScene(scene);
            }
            if (!review() && omit->isChecked()) view.background=QColor();
            const bool comparing=gif() && compare->isChecked();
            auto image=exportFrame(view,frame,comparing?dimensions():size,resample->currentIndex());
            if (comparing) preview->source=image;
            preview->frame=gif()?gifPreview(image,gifSettings()):std::move(image);
            if (review() && !preview->frame.isNull()) {
                QPainter p(&preview->frame);
                p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
                p.fillRect(preview->frame.rect(),Qt::white);
            }
            if (kind()==ExportKind::AlphaMovie) inspectAlpha(view,frame);
            if (gif()) timing(index);
            text=QString("Frame %1    ·    %2").arg(frame+1).arg(view.sceneName);
            if (gif()) {
                const auto o=gifSettings();
                text=QString("F%1 · %2 ms · %3").arg(frame+1)
                    .arg(10*(gifBoundary(o,doc.fps,index+1)-gifBoundary(o,doc.fps,index))).arg(view.sceneName);
            }
        }
        if (preview->frame.isNull()) text="No frame to preview";
        caption->setToolTip(text.toHtmlEscaped());
        caption->setText(caption->fontMetrics().elidedText(text,Qt::ElideRight,std::max(100,preview->width()-150)));
        preview->update();
    }
    void scopeChanged() {
        const QSignalBlocker a(first),b(last);
        int length=doc.length;
        if (all()) {
            length=0;
            for (int i=0;i<doc.sceneCount();++i) length+=doc.sceneAt(i).length;
        }
        first->setRange(1,length);first->setValue(1);
        last->setRange(1,length);last->setValue(length);
    }
    void chooseRange(bool useLoop) {
        updating=true;
        if (useLoop) scope->setCurrentIndex(0);
        scopeChanged();
        if (useLoop) {
            first->setValue(editorFirst+1);
            last->setMinimum(first->value());
            last->setValue(editorLast+1);
        }
        updating=false;
        scrub->setValue(0);
        refresh();
    }
    void mark(QSpinBox *endpoint) {
        stop();
        // Map the current sample immediately, even when a preview repaint is pending.
        const int index=scrub->value();
        const int frame=images()?sequenceSourceFrame(doc,imageSettings(),index):
                        gif()?gifSourceFrame(gifSettings(),doc.fps,index):first->value()+index;
        if (frame>=first->value() && frame<=last->value()) endpoint->setValue(frame);
    }
    void updateArrows() {
        previous->setEnabled(scrub->value()>0);
        next->setEnabled(scrub->value()<scrub->maximum());
    }
    void reset() {
        updating=true;
        changed.clear();
        compare->setChecked(false);
        scope->setCurrentIndex(0);scopeChanged();
        widthBox->setValue(doc.outputSize().width());heightBox->setValue(doc.outputSize().height());lock->setChecked(true);
        rate->setValue(doc.fps);sound->setChecked(doc.hasSound());loop->setChecked(true);
        palette->setCurrentIndex(0);dither->setChecked(true);quality->setValue(90);
        cutoff->setValue(128);transparent->setChecked(true);
        format->setCurrentIndex(0);content->setCurrentIndex(0);step->setValue(1);
        start->setValue(-1);padding->setValue(4);jpegQuality->setValue(95);
        resample->setCurrentIndex(0);codec->setCurrentIndex(0);backdrop->setCurrentIndex(0);matte=Qt::white;
        hideBackground[0]=hideBackground[2]=hideBackground[3]=false;hideBackground[1]=true;
        omit->setChecked(hideBackground[currentTab]);
        updating=false;
        refresh();
        scrub->setValue(initialFrame);
    }
    QString fileError() const {
        static const QRegularExpression invalid(R"([\\/:*?"<>|\x00-\x1f])");
        static const QRegularExpression device(R"(^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$))",
                                                QRegularExpression::CaseInsensitiveOption);
        const auto stem=name->text().trimmed();
        if (stem.isEmpty() || stem.endsWith('.') || stem.contains(invalid) || stem.contains(device))
            return "Enter a file name without path separators.";
        const QFileInfo dir(directory());
        if (!dir.isAbsolute() || !dir.isDir() || !dir.isWritable()) return "Select a writable destination folder.";
        const QFileInfo out(path());
        if (out.exists() || out.isSymLink()) return "That file exists. Choose a new name or folder.";
        return {};
    }
    void refresh() {
        if (updating) return;
        stop();
        const bool seq=images(),isGif=gif(),mov=!seq && !isGif;
        const bool alphaMovie=kind()==ExportKind::AlphaMovie;
        const auto type=ImageFormat(format->currentIndex());
        const bool opaque=seq?(type==ImageFormat::Jpeg || type==ImageFormat::Bmp):
                          (isGif && !transparent->isChecked());
        auto row=[&](QWidget *field,bool show){
            form->setRowVisible(field==matteButton?field:field->parentWidget(),show);
        };
        row(rate,!seq);row(palette,isGif);row(quality,isGif);row(transparent,isGif);
        row(content,seq);row(step,seq);row(format,seq);row(start,seq);row(resample,true);row(codec,alphaMovie);
        {
            QSignalBlocker block(preset);
            preset->setCurrentIndex(std::max(0,preset->findData(dimensions())));
        }
        compare->setVisible(isGif);drift->setVisible(isGif);
        examples->setVisible(seq);alpha->setVisible(alphaMovie);
        if (!alphaMovie) backgrounds->hide();
        backdrop->setVisible(!review());
        const bool uneven=review() && ((widthBox->value()%2) || (heightBox->value()%2));
        even->setVisible(uneven);
        row(matteButton,opaque);
        sound->setVisible(mov);loop->setVisible(isGif);
        cutoff->setEnabled(transparent->isChecked());
        step->parentWidget()->setEnabled(!drawings());
        jpegQuality->setVisible(seq && type==ImageFormat::Jpeg);
        omit->setEnabled(!drawings());
        form->setRowVisible(omit,!drawings() && !review());
        matteButton->setText(matte.name().toUpper());
        matteButton->setStyleSheet(QString("QPushButton{background:%1;color:%2;font-weight:600;}")
                                   .arg(matte.name(),matte.lightness()>135?ui::well:"white"));
        QString issue,description;
        QStringList scenes;
        int offset=0;
        for (int i=all()?0:doc.activeScene;i<(all()?doc.sceneCount():doc.activeScene+1);++i) {
            const auto &scene=doc.sceneAt(i);
            if (last->value()>offset && first->value()<=offset+scene.length)
                scenes<<scene.sceneName;
            offset+=scene.length;
        }
        const auto info=QString("%1  ·  %2  ·  %3")
            .arg(scenes.size()==1?scenes.first():QString("%1 scenes").arg(scenes.size()),
                 !mov?"No audio":sound->isChecked()?"Audio on":"Audio off",
                 review() || opaque?"Opaque":isGif?"Binary alpha":"Full alpha");
        const auto note=alphaMovie?(omit->isChecked()?QString("Scene color omitted · Painted layers kept"):
                           QString("Scene background included")):changed;
        coverage->setText(info+(note.isEmpty()?QString():"\n"+note));
        coverage->setToolTip(scenes.join("\n").toHtmlEscaped());
        const int count=frames();
        int items=count;
        previewRate=doc.fps;
        const auto stats=[&](int total,double seconds,double fps){
            return QString("%1 %2    ·    %3 s    ·    %4 fps").arg(total).arg(total==1?"frame":"frames")
                .arg(seconds,0,'f',2).arg(fps,0,'f',2);
        };
        if (seq) {
            const auto o=imageSettings();
            const auto plan=imagePlan(doc,o);
            items=plan.count;
            previewRate=double(doc.fps)/(drawings()?1:o.step);
            summary->setText(QString("%1 %2 %3    ·    %4 × %5 px").arg(items)
                .arg(format->currentText(),items==1?"image":"images").arg(o.size.width()).arg(o.size.height()));
            suffix->setText("folder");
            description=plan.firstName;
            if (items>1) description+="  …  "+plan.lastName;
            issue=plan.error;
            QStringList names;
            for (const auto &sample:plan.examples) {
                auto location=QString("F%1").arg(sample.source);
                if (all()) location+=QString(" (S%1 · F%2)").arg(sample.scene+1).arg(sample.local);
                if (sample.held) location+=QString(" · skip %1 held").arg(sample.held);
                names<<location+"  →  "+sample.name;
            }
            examples->setToolTip(names.join("\n").toHtmlEscaped());
            for (auto &entry:names) entry=examples->fontMetrics().elidedText(entry,Qt::ElideMiddle,std::max(285,preview->width()-4));
            examples->setText(names.join("\n"));
            if (!QFileInfo(directory()).isAbsolute() || !QFileInfo(directory()).isWritable())
                issue="Select a writable destination folder.";
            tips->setText((drawings()?QString("One file per drawing. Repeated holds and Step are skipped."):
                         o.step==1?QString("Every frame, including holds."):
                         QString("Every %1 frames, including holds. Skips %2 frames.").arg(o.step).arg(count-items))+
                         (opaque?" Alpha uses the matte color.":""));
        } else {
            issue=fileError();
            description=QFileInfo(path()).fileName();
            const auto extension=this->extension();
            suffix->setText(name->text().trimmed().endsWith(extension,Qt::CaseInsensitive)?"":extension);
            if (isGif) {
                const auto o=gifSettings();
                items=gifFrames(o,doc.fps);
                const double seconds=gifCentiseconds(o,doc.fps)/100.;
                previewRate=items/seconds;
                summary->setText(stats(items,seconds,previewRate));
                tips->setText(opaque?"GIF flattens transparency onto the matte color. Timing uses 10 ms steps. No sound.":
                    QString("Alpha below %1 becomes transparent. Other pixels become opaque. Timing uses 10 ms steps. No sound.").arg(o.cutoff));
            } else {
                if (!movError) movError=review()?reviewMovieError(sound->isChecked()):
                    webm()?webmAlphaError(sound->isChecked()):alphaMovieError(codec->currentIndex()==1);
                if (!movError->isEmpty()) issue=*movError;
                if (uneven) issue="H.264 requires an even width and height.";
                const int total=std::max(1,qRound(double(count)*rate->value()/doc.fps));
                summary->setText(stats(total,double(total)/rate->value(),rate->value()));
                tips->setText(review()?"H.264 review copy. Transparent areas use white.":
                    webm() ? "VP9 supports alpha. Choose an alpha-aware player. Sound uses Opus.":
                    "Alpha MOV supports partial transparency. Painted backgrounds stay visible.");
            }
        }
        const bool ok=issue.isEmpty() && items>0;
        notice->setStyleSheet(ui::style(ok?"color:@muted":"color:@danger"));
        const auto message=ok?description:issue;
        notice->setToolTip(message.toHtmlEscaped());
        notice->setText(ok?notice->fontMetrics().elidedText(message,Qt::ElideMiddle,std::max(280,width()-294)):message);
        save->setEnabled(ok);
        save->setText(seq?"Export images":isGif?"Export GIF":review()?"Export MP4":webm()?"Export WebM":"Export MOV");
        play->setText(isGif && compare->isChecked()?QString("Play %1").arg(std::min(items,7)):"Play");
        play->setEnabled(items>1);
        scrub->setEnabled(items>1);
        markIn->setEnabled(items>0);
        markOut->setEnabled(items>0);
        {
            QSignalBlocker block(scrub);
            scrub->setRange(0,std::max(0,items-1));
        }
        updateArrows();
        redraw.start(32);
    }
    void togglePlay() {
        if (playback.isActive()) return stop();
        initialIndex=scrub->value()==scrub->maximum()?0:scrub->value();
        loopFirst=0;loopEnd=scrub->maximum()+1;
        if (gif() && compare->isChecked()) {
            const int n=std::min(7,loopEnd);
            loopFirst=std::clamp(compareAnchor-3,0,loopEnd-n);
            loopEnd=loopFirst+n;
            initialIndex=loopFirst;
        }
        play->setText("Pause");
        timer.restart();
        playback.start(gif()?8:std::max(10,qRound(500/previewRate)));
        scrub->setValue(initialIndex);
    }
    void setupForm() {
        const auto native=doc.outputSize();
        const auto sizeChoice=[&](QString title,QSize size) {
            if (size.isEmpty() || size.width()>MaxDimension || size.height()>MaxDimension ||
                preset->findData(size)>=0) return;
            preset->addItem(QString("%1 · %2 × %3").arg(title).arg(size.width()).arg(size.height()),size);
        };
        sizeChoice("Camera",native);
        sizeChoice("Half",native/2.);
        sizeChoice("Double",native*2.);
        for (int h:{720,1080,2160}) {
            QSize bounds(h*16/9,h);
            if (native.height()>native.width()) bounds.transpose();
            sizeChoice(QString("Fit %1p").arg(h),native.scaled(bounds,Qt::KeepAspectRatio));
        }
        connect(preset,&QComboBox::currentIndexChanged,this,[this](int index) {
            if (updating || index<=0) return;
            const auto size=preset->itemData(index).toSize();
            updating=true;
            widthBox->setValue(size.width());heightBox->setValue(size.height());
            updating=false;
            refresh();
        });
        first->setAccessibleName("In frame");
        last->setAccessibleName("Out frame");
        widthBox->setAccessibleName("Width");
        heightBox->setAccessibleName("Height");
        rate->setAccessibleName("Frame rate");
        quality->setAccessibleName("GIF quality");
        cutoff->setAccessibleName("Alpha cutoff");
        jpegQuality->setAccessibleName("JPEG quality");
        start->setAccessibleName("First file number");
        padding->setAccessibleName("Number of digits");
        step->setAccessibleName("Frame step");
        if (doc.sceneCount()>1) scope->addItem(QString("All scenes (%1)").arg(doc.sceneCount()));
        for (int i=8;i>=2;--i) palette->addItem(QString("%1 colors   ·   %2 bit").arg(1<<i).arg(i));
        start->setSpecialValueText("Source frame");
        start->setToolTip("Choose Source frame to keep timeline numbers, or 0 and above to renumber the exported files.");
        omit->setObjectName("omitBackground");lock->setObjectName("outputLock");
        transparent->setObjectName("gifTransparency");dither->setObjectName("gifDither");
        loop->setObjectName("gifLoop");sound->setObjectName("outputSound");
        omit->setToolTip("Clears the scene color. Painted layers are kept.");
        cutoff->setToolTip("Below this alpha level the GIF is transparent. Range 1 to 255.");
        quality->setToolTip("Higher quality spends more time refining each frame’s palette.");
        jpegQuality->setToolTip("JPEG quality");
        padding->setToolTip("Minimum number of digits in each output file number.");
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        form->setVerticalSpacing(5);
        form->setHorizontalSpacing(16);
        auto add=[&](const QString &title,std::initializer_list<QWidget *> fields) {
            auto *holder=new QWidget;
            holder->setLayout(line(fields));
            form->addRow(label(title,"muted"),holder);
        };
        form->addRow(label("Source","muted"),scope);
        add("Frames",{first,label("to","muted"),last});
        form->addRow(label("Preset","muted"),preset);
        add("Size in px",{widthBox,label("×","muted"),heightBox,lock});
        add("Frame rate",{rate,loop,sound});
        add("Palette",{palette,dither});
        add("Quality",{quality});
        add("Alpha cutoff",{transparent,cutoff});
        add("Format",{format,jpegQuality});
        add("Content",{content});
        const auto every=[this](int n) {
            auto *pick=button(QString("imageEvery%1").arg(n),QString::number(n));
            pick->setAccessibleName(n==1?"Every frame":QString("Every %1 frames").arg(n));
            connect(pick,&QPushButton::clicked,this,[this,n]{step->setValue(n);});
            return pick;
        };
        add("Frame step",{every(1),every(2),every(3),step});
        add("Start at",{start,label("Digits","muted"),padding});
        add("Codec",{codec});
        add("Scaling",{resample});
        form->addRow(label("Matte","muted"),matteButton);
        form->addRow("",omit);
    }
    void setupLayout(const QString &projectName) {
        setWindowTitle("Export animation");
        setObjectName("exportDialog");
        resize(984,668);
        setStyleSheet(ui::style(R"(
          QDialog#exportDialog{background:@bg;color:@text;}
          QLabel#heading{font-size:19px;font-weight:600;color:@text;}
          QLabel#muted{color:@muted;}
          QLabel#stats{color:@accent;font-weight:600;font-size:14px;}
          QPushButton{min-height:24px;padding:5px 12px;}
          QCheckBox{spacing:6px;min-height:32px;}
          QSpinBox,QComboBox,QLineEdit{min-height:27px;padding:4px 6px;}
          QFrame#rule{border:0;background:@line;}
        )"));
        auto *root=new QVBoxLayout(this);
        root->setContentsMargins(22,14,22,14);root->setSpacing(9);
        auto *title=new QHBoxLayout;
        root->addLayout(title);
        title->addWidget(label("Export animation","heading"));title->addStretch();
        for (const QString &text:QStringList{"Animated GIF","Transparent video","Image sequence","Review MP4"}) {
            const int id=formats->buttons().size();
            auto *tab=button(QString("outputType%1").arg(id),text);
            tab->setCheckable(true);
            formats->addButton(tab,id);
            if (id==3) title->insertWidget(2,tab);
            else title->addWidget(tab);
        }
        auto *body=new QHBoxLayout;
        root->addLayout(body,1);
        body->setSpacing(22);
        auto *left=new QVBoxLayout,*right=new QVBoxLayout;
        body->addLayout(left,6);body->addLayout(right,5);
        left->addWidget(preview,1);
        scrub->setObjectName("outputScrub");
        scrub->setMinimumHeight(36);
        previous->setAccessibleName("Previous preview sample");
        next->setAccessibleName("Next preview sample");
        for (auto *arrow:{previous,next}) {
            arrow->setFixedWidth(40);
            arrow->setAutoRepeat(true);
        }
        left->addLayout(line({play,previous,scrub,next}));
        auto *full=button("outputFull","Full range"),*useLoop=button("outputLoopRange","Loop range");
        useLoop->setEnabled(editorFirst>=0 && editorLast>=editorFirst && editorLast<doc.length);
        if (useLoop->isEnabled())
            useLoop->setText(QString("Loop %1–%2").arg(editorFirst+1).arg(editorLast+1));
        useLoop->setToolTip("Use the current scene’s playback range");
        left->addLayout(line({markIn,markOut,full,useLoop}));
        connect(full,&QPushButton::clicked,this,[this]{chooseRange(false);});
        connect(useLoop,&QPushButton::clicked,this,[this]{chooseRange(true);});
        connect(markIn,&QPushButton::clicked,this,[this]{mark(first);});
        connect(markOut,&QPushButton::clicked,this,[this]{mark(last);});
        connect(previous,&QPushButton::clicked,this,[this]{stop();scrub->setValue(scrub->value()-1);});
        connect(next,&QPushButton::clicked,this,[this]{stop();scrub->setValue(scrub->value()+1);});
        auto *details=new QHBoxLayout;
        details->addWidget(caption);details->addStretch();details->addWidget(backdrop);
        backdrop->setToolTip("Preview background only. This color is never exported.");
        left->addLayout(details);
        compare->setCheckable(true);
        compare->setToolTip("Compare source and encoded GIF at output resolution. Play checks up to seven nearby frames.");
        drift->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        auto *comparison=line({compare,drift});
        comparison->setStretch(1,1);
        left->addLayout(comparison);
        backgrounds->setMenu(layers);
        connect(layers,&QMenu::aboutToShow,this,&OutputDialog::stop);
        backgrounds->setToolTip("Inspect visible sources without changing any layers");
        left->addLayout(line({alpha,backgrounds}));
        examples->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        examples->setTextInteractionFlags(Qt::TextSelectableByMouse);
        left->addWidget(examples);
        left->addWidget(summary);
        coverage->setWordWrap(true);
        left->addWidget(coverage);
        tips->setWordWrap(true);tips->setMinimumHeight(38);
        left->addWidget(tips);
        setupForm();
        right->addLayout(form);right->addWidget(even);right->addStretch();
        auto *rule=new QFrame;
        rule->setObjectName("rule");rule->setFixedHeight(1);
        root->addWidget(rule);
        name->setObjectName("outputName");name->setMaxLength(80);
        name->setText(projectName.trimmed());name->setPlaceholderText("File or folder name");
        folder->setObjectName("outputDirectory");
        name->setAccessibleName("Export name");
        folder->setAccessibleName("Destination folder");
        penText(name);
        penText(folder);
        auto initial=QStandardPaths::writableLocation(review()?QStandardPaths::MoviesLocation:QStandardPaths::PicturesLocation);
        if (initial.isEmpty() || !QDir(initial).exists()) initial=QDir::homePath();
        folder->setText(QDir::toNativeSeparators(initial));
        auto *browse=button("outputBrowse","Browse…");
        auto *paths=line({label("Name","muted"),name,suffix,label("Save in","muted"),folder,browse});
        paths->setStretch(1,3);paths->setStretch(4,5);
        root->addLayout(paths);
        auto *cancel=button("outputCancel","Cancel"),*resetButton=button("outputReset","Reset");
        notice->setWordWrap(true);
        notice->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        auto *bar=line({resetButton,notice,cancel,save});
        bar->setStretch(1,1);
        root->addLayout(bar);
        save->setDefault(true);
        connect(resetButton,&QPushButton::clicked,this,&OutputDialog::reset);
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        connect(save,&QPushButton::clicked,this,&QDialog::accept);
        connect(browse,&QPushButton::clicked,this,[this]{
            stop();
            const auto dir=QFileDialog::getExistingDirectory(this,"Save export in",directory());
            if (!dir.isEmpty()) folder->setText(QDir::toNativeSeparators(dir));
        });
    }
    void setupEvents() {
        redraw.setSingleShot(true);
        playback.setTimerType(Qt::PreciseTimer);
        backgrounds->hide();
        connect(compare,&QPushButton::clicked,this,[this]{
            compareAnchor=scrub->value();
            refresh();
        });
        connect(drift,&QPushButton::clicked,this,[this]{
            stop();
            scrub->setValue(drift->property("jump").toInt());
        });
        connect(even,&QPushButton::clicked,this,[this]{
            updating=true;
            for (auto *spin:{widthBox,heightBox}) spin->setValue(spin->value()+spin->value()%2);
            updating=false;
            changed="Rounded dimensions to even pixels for H.264";
            refresh();
        });
        connect(&redraw,&QTimer::timeout,this,&OutputDialog::render);
        connect(play,&QPushButton::clicked,this,&OutputDialog::togglePlay);
        connect(&playback,&QTimer::timeout,this,[this] {
            if (gif()) {
                const auto o=gifSettings();
                auto at=[&](int i){return 10LL*gifBoundary(o,doc.fps,i);};
                const auto begin=at(loopFirst),span=at(loopEnd)-begin;
                if (span<=0) return stop();
                const auto elapsed=timer.elapsed()+at(initialIndex)-begin;
                if (elapsed>=span && !loop->isChecked()) {
                    stop();scrub->setValue(loopEnd-1);return;
                }
                const auto clock=begin+elapsed%span;
                int low=loopFirst,high=loopEnd;
                while (high-low>1) {
                    const int mid=low+(high-low)/2;
                    if (at(mid)<=clock) low=mid;
                    else high=mid;
                }
                scrub->setValue(low);
                playback.setInterval(int(std::max<qint64>(1,at(low+1)-clock)));
                return;
            }
            const auto next=initialIndex+qint64(timer.elapsed()*previewRate/1000.);
            scrub->setValue(int(next%(scrub->maximum()+1)));
        });
        connect(scrub,&QSlider::sliderPressed,this,&OutputDialog::stop);
        connect(scrub,&QSlider::valueChanged,this,[this] {
            updateArrows();
            if (!playback.isActive()) compareAnchor=scrub->value();
            redraw.start(0);
        });
        connect(backdrop,&QComboBox::currentIndexChanged,this,[this](int value){
            preview->background=value;
            preview->update();
        });
        connect(formats,&QButtonGroup::idClicked,this,[this](int id) {
            if (id==currentTab) return;
            const auto previous=extension();
            const bool file=!images();
            hideBackground[currentTab]=omit->isChecked();
            currentTab=id;
            movError.reset();
            compare->setChecked(false);
            changed=review()?"Alpha flattened on white · H.264":
                gif()?"Audio unavailable · GIF uses 10 ms timing":
                images()?"Audio unavailable · Step controls frame sampling":
                QString();
            QSignalBlocker block(omit);
            omit->setChecked(hideBackground[id]);
            if (file && name->text().endsWith(previous,Qt::CaseInsensitive)) {
                QSignalBlocker hold(name);
                name->setText(name->text().chopped(previous.size()));
            }
            refresh();
        });
        connect(matteButton,&QPushButton::clicked,this,[this] {
            stop();
            const auto color=QColorDialog::getColor(matte,this,"Matte color");
            if (color.isValid()) {matte=color;refresh();}
        });
        connect(scope,&QComboBox::currentIndexChanged,this,[this]{
            if (updating) return;
            scopeChanged();
            scrub->setValue(0);
            refresh();
        });
        connect(first,&QSpinBox::valueChanged,this,[this] {
            if (updating) return;
            QSignalBlocker block(last);
            last->setMinimum(first->value());
            scrub->setValue(0);
            refresh();
        });
        for (auto *size:{widthBox,heightBox})
            connect(size,&QSpinBox::valueChanged,this,[this,size] {
                if (!updating) { match(size==widthBox);refresh(); }
            });
        connect(lock,&QCheckBox::toggled,this,[this]{if (!updating) {match(true);refresh();}});
        for (auto *box:{rate,last,quality,cutoff,step,start,padding,jpegQuality})
            connect(box,&QSpinBox::valueChanged,this,&OutputDialog::refresh);
        for (auto *field:{name,folder}) connect(field,&QLineEdit::textChanged,this,&OutputDialog::refresh);
        for (auto *box:{dither,transparent,loop,omit})
            connect(box,&QCheckBox::toggled,this,&OutputDialog::refresh);
        connect(codec,&QComboBox::currentIndexChanged,this,[this]{movError.reset();refresh();});
        connect(sound,&QCheckBox::toggled,this,[this]{movError.reset();refresh();});
        for (auto *field:{format,palette,content,resample})
            connect(field,&QComboBox::currentIndexChanged,this,&OutputDialog::refresh);
    }
public:
    OutputDialog(QWidget *parent,const Document &source,const QString &projectName,ExportKind type,int playhead,
                 int begin,int end)
        :QDialog(parent),doc(source),initialFrame(playhead),editorFirst(begin),editorLast(end),currentTab(int(type)) {
        setupLayout(projectName);
        formats->button(currentTab)->setChecked(true);
        setupEvents();
        reset();
    }
    std::optional<OutputSettings> choose() {
        if (exec()!=Accepted || !save->isEnabled()) return {};
        if (gif()) return gifSettings();
        if (images()) return imageSettings();
        return movSettings();
    }
};
}

std::optional<OutputSettings> chooseOutput(QWidget *parent,const Document &doc,const QString &name,
                                          ExportKind kind,int playhead,int loopFirst,int loopLast) {
    OutputDialog dialog(parent,doc,name,kind,playhead,loopFirst,loopLast);
    return dialog.choose();
}

void exportAnimation(QWidget *parent,const Document &doc,const QString &name,ExportKind kind,int playhead,
                     int loopFirst,int loopLast) {
    auto result=chooseOutput(parent,doc,name,kind,playhead,loopFirst,loopLast);
    if (!result) return;
    if (auto *gif=std::get_if<GifOptions>(&*result)) {
        runExport(parent,"Animated GIF",gifFrames(*gif,doc.fps),[snapshot=doc,o=*gif](const auto &progress){
            return writeGif(snapshot,o,progress);
        });
    } else if (auto *mov=std::get_if<MovieOptions>(&*result)) {
        runExport(parent,mov->webmAlpha?"Transparent WebM":mov->proResAlpha?"Transparent MOV":"Review MP4",mov->last-mov->first+1,[snapshot=doc,o=*mov](const auto &progress){
            return writeMovie(snapshot,o,progress);
        });
    } else {
        const auto &images=std::get<ImageOptions>(*result);
        runExport(parent,"Image sequence",imagePlan(doc,images).count,[snapshot=doc,o=images](const auto &progress){
            return writeImageSequence(snapshot,o,progress);
        });
    }
}
}
