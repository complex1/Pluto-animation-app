#include "export_dialog.h"
#include "ui_theme.h"
#include <QtWidgets>

namespace cel {
namespace {
class Preview : public QWidget {
public:
    QImage frame;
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
        QRect bounds(QPoint(),frame.size().scaled(size(),Qt::KeepAspectRatio));
        bounds.moveCenter(rect().center());
        p.setClipRect(bounds);
        if (background) p.fillRect(bounds,background==1?Qt::white:Qt::black);
        else {
            for (int y=0;y<bounds.height();y+=12)
                for (int x=0;x<bounds.width();x+=12)
                    p.fillRect(bounds.x()+x,bounds.y()+y,12,12,QColor((x/12+y/12)%2?ui::control:ui::line));
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(bounds,frame);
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
    int initialFrame;
    bool updating=false;
    std::optional<QString> movError;
    QButtonGroup *formats=new QButtonGroup(this);
    QComboBox *scope=combo("outputScope",{"Current scene"});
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
    QComboBox *resample=combo("imageSampling",{"Standard","Nearest pixel"});
    QColor matte=Qt::white;
    QPushButton *matteButton=button("outputMatte","Matte");
    QFormLayout *form=new QFormLayout;
    QLineEdit *name=new QLineEdit,*folder=new QLineEdit;
    QLabel *suffix=label({},"muted"),*tips=label({},"muted"),*summary=label({},"stats");
    QLabel *caption=label({},"muted"),*notice=label({},"muted");
    Preview *preview=new Preview;
    QSlider *scrub=new QSlider(Qt::Horizontal);
    QPushButton *play=button("outputPlay","Play"),*save=button("accent","Export");
    QComboBox *backdrop=combo("previewMatte",{"Checkerboard","White","Black"});
    QTimer playback,redraw;
    QElapsedTimer timer;
    int initialIndex=0;
    double previewRate=1.;
    bool hideBackground[3]={false,true,false};
    int currentTab=0;
    ExportKind kind() const {return ExportKind(currentTab);}
    bool images() const {return kind()==ExportKind::Images;}
    bool gif() const {return kind()==ExportKind::Gif;}
    bool drawings() const {return images() && content->currentIndex()==1;}
    bool all() const {return scope->currentIndex()==1;}
    int frames() const {return last->value()-first->value()+1;}
    QSize dimensions() const {return {widthBox->value(),heightBox->value()};}
    QString directory() const {return QDir::fromNativeSeparators(folder->text().trimmed());}
    QString path() const {
        const auto ext=gif()?".gif":".mov";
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
        o.matte=matte;
        return o;
    }
    ImageOptions imageSettings() const {
        ImageOptions o;
        o.directory=directory();o.prefix=name->text().trimmed();
        o.first=first->value();o.last=last->value();o.size=dimensions();
        o.format=ImageFormat(format->currentIndex());o.allScenes=all();
        o.drawingsOnly=drawings();o.omitBackground=drawings() || omit->isChecked();
        o.nearest=resample->currentIndex()==1;o.step=step->value();
        o.start=start->value();o.padding=padding->value();o.quality=jpegQuality->value();o.matte=matte;
        return o;
    }
    MovieOptions movSettings() const {
        return {path(),all(),first->value(),last->value(),dimensions(),rate->value(),
                sound->isChecked(),true,omit->isChecked()};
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
    void stop() {playback.stop();play->setText("Play");}
    void render() {
        const auto box=preview->size()*preview->devicePixelRatioF();
        const auto size=dimensions().scaled(dimensions().boundedTo(box),Qt::KeepAspectRatio).expandedTo({1,1});
        const int index=scrub->value();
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
            if (omit->isChecked()) view.background=QColor();
            auto image=view.imageAtSize(frame,size);
            preview->frame=gif()?gifPreview(image,gifSettings()):std::move(image);
            text=QString("Frame %1    ·    %2").arg(frame+1).arg(view.sceneName);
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
    void reset() {
        updating=true;
        scope->setCurrentIndex(0);scopeChanged();
        widthBox->setValue(doc.outputSize().width());heightBox->setValue(doc.outputSize().height());lock->setChecked(true);
        rate->setValue(doc.fps);sound->setChecked(doc.hasSound());loop->setChecked(true);
        palette->setCurrentIndex(0);dither->setChecked(true);quality->setValue(90);
        cutoff->setValue(128);transparent->setChecked(true);
        format->setCurrentIndex(0);content->setCurrentIndex(0);step->setValue(1);
        start->setValue(-1);padding->setValue(4);jpegQuality->setValue(95);
        resample->setCurrentIndex(0);backdrop->setCurrentIndex(0);matte=Qt::white;
        hideBackground[0]=hideBackground[2]=false;hideBackground[1]=true;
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
        const auto type=ImageFormat(format->currentIndex());
        const bool opaque=seq?(type==ImageFormat::Jpeg || type==ImageFormat::Bmp):
                          (isGif && !transparent->isChecked());
        auto row=[&](QWidget *field,bool show){
            form->setRowVisible(field==matteButton?field:field->parentWidget(),show);
        };
        row(rate,!seq);row(palette,isGif);row(quality,isGif);row(transparent,isGif);
        row(content,seq);row(format,seq);row(start,seq);row(resample,seq);
        row(matteButton,opaque);
        sound->setVisible(mov);loop->setVisible(isGif);
        cutoff->setEnabled(transparent->isChecked());
        step->setEnabled(!drawings());
        jpegQuality->setVisible(seq && type==ImageFormat::Jpeg);
        omit->setEnabled(!drawings());
        form->setRowVisible(omit,!drawings());
        matteButton->setText(matte.name().toUpper());
        matteButton->setStyleSheet(QString("QPushButton{background:%1;color:%2;font-weight:600;}")
                                   .arg(matte.name(),matte.lightness()>135?ui::well:"white"));
        QString issue,description;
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
            if (!QFileInfo(directory()).isAbsolute() || !QFileInfo(directory()).isWritable())
                issue="Select a writable destination folder.";
            tips->setText(drawings()?"One file per visible drawing in range. Names include the layer and row.":
                          opaque?"Transparent areas use the matte color. Each image goes into a new folder.":
                                 "Keeps partial transparency. Choose a step of 2 to export every other frame.");
        } else {
            issue=fileError();
            description=QFileInfo(path()).fileName();
            const auto extension=isGif?".gif":".mov";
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
                if (!movError) movError=alphaMovieError();
                if (!movError->isEmpty()) issue=*movError;
                const int total=std::max(1,qRound(double(count)*rate->value()/doc.fps));
                summary->setText(stats(total,double(total)/rate->value(),rate->value()));
                tips->setText("ProRes 4444 keeps partial transparency. Hide painted background layers in your scene before exporting.");
            }
        }
        const bool ok=issue.isEmpty() && items>0;
        notice->setStyleSheet(ui::style(ok?"color:@muted":"color:@danger"));
        const auto message=ok?description:issue;
        notice->setToolTip(message.toHtmlEscaped());
        notice->setText(ok?notice->fontMetrics().elidedText(message,Qt::ElideMiddle,std::max(280,width()-294)):message);
        save->setEnabled(ok);
        save->setText(seq?"Export images":isGif?"Export GIF":"Export MOV");
        play->setEnabled(items>1);
        scrub->setEnabled(items>1);
        {
            QSignalBlocker block(scrub);
            scrub->setRange(0,std::max(0,items-1));
        }
        redraw.start(32);
    }
    void togglePlay() {
        if (playback.isActive()) return stop();
        initialIndex=scrub->value()==scrub->maximum()?0:scrub->value();
        scrub->setValue(initialIndex);
        play->setText("Pause");
        timer.restart();
        playback.start(std::max(10,qRound(500/previewRate)));
    }
    void setupForm() {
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
        form->setVerticalSpacing(10);
        form->setHorizontalSpacing(16);
        auto add=[&](const QString &title,std::initializer_list<QWidget *> fields) {
            auto *holder=new QWidget;
            holder->setLayout(line(fields));
            form->addRow(label(title,"muted"),holder);
        };
        form->addRow(label("Source","muted"),scope);
        add("Frames",{first,label("to","muted"),last});
        add("Size in px",{widthBox,label("×","muted"),heightBox,lock});
        add("Frame rate",{rate,loop,sound});
        add("Palette",{palette,dither});
        add("Quality",{quality});
        add("Alpha cutoff",{transparent,cutoff});
        add("Format",{format,jpegQuality});
        add("Content",{content,label("Step","muted"),step});
        add("Start at",{start,label("Digits","muted"),padding});
        add("Scaling",{resample});
        form->addRow(label("Matte","muted"),matteButton);
        form->addRow("",omit);
    }
    void setupLayout(const QString &projectName) {
        setWindowTitle("Export animation");
        setObjectName("exportDialog");
        resize(942,570);
        setStyleSheet(ui::style(R"(
          QDialog#exportDialog{background:@bg;color:@text;}
          QLabel#heading{font-size:19px;font-weight:600;color:@text;}
          QLabel#muted{color:@muted;}
          QLabel#stats{color:@accent;font-weight:600;font-size:14px;}
          QPushButton{padding:5px 12px;}
          QCheckBox{spacing:6px;}
          QSpinBox,QComboBox,QLineEdit{min-height:18px;padding:4px 6px;}
          QFrame#rule{border:0;background:@line;}
        )"));
        auto *root=new QVBoxLayout(this);
        root->setContentsMargins(22,18,22,18);root->setSpacing(14);
        auto *title=new QHBoxLayout;
        root->addLayout(title);
        title->addWidget(label("Export animation","heading"));title->addStretch();
        for (const QString &text:QStringList{"Animated GIF","Transparent MOV","Image sequence"}) {
            const int id=formats->buttons().size();
            auto *tab=button(QString("outputType%1").arg(id),text);
            tab->setCheckable(true);
            formats->addButton(tab,id);
            title->addWidget(tab);
        }
        auto *body=new QHBoxLayout;
        root->addLayout(body,1);
        body->setSpacing(22);
        auto *left=new QVBoxLayout,*right=new QVBoxLayout;
        body->addLayout(left,6);body->addLayout(right,5);
        left->addWidget(preview,1);
        scrub->setObjectName("outputScrub");
        left->addLayout(line({play,scrub}));
        auto *details=new QHBoxLayout;
        details->addWidget(caption);details->addStretch();details->addWidget(backdrop);
        backdrop->setToolTip("Preview background only. This color is never exported.");
        left->addLayout(details);
        left->addWidget(summary);
        tips->setWordWrap(true);tips->setMinimumHeight(38);
        left->addWidget(tips);
        setupForm();
        right->addLayout(form);right->addStretch();
        auto *rule=new QFrame;
        rule->setObjectName("rule");rule->setFixedHeight(1);
        root->addWidget(rule);
        name->setObjectName("outputName");name->setMaxLength(80);
        name->setText(projectName.trimmed());name->setPlaceholderText("File or folder name");
        folder->setObjectName("outputDirectory");
        auto initial=QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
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
        connect(&redraw,&QTimer::timeout,this,&OutputDialog::render);
        connect(play,&QPushButton::clicked,this,&OutputDialog::togglePlay);
        connect(&playback,&QTimer::timeout,this,[this] {
            const auto next=initialIndex+qint64(timer.elapsed()*previewRate/1000.);
            if (next>scrub->maximum() && gif() && !loop->isChecked()) {
                stop();scrub->setValue(scrub->maximum());
            } else scrub->setValue(int(next%(scrub->maximum()+1)));
        });
        connect(scrub,&QSlider::sliderPressed,this,&OutputDialog::stop);
        connect(scrub,&QSlider::valueChanged,this,[this] {redraw.start(0);});
        connect(backdrop,&QComboBox::currentIndexChanged,this,[this](int value){
            preview->background=value;
            preview->update();
        });
        connect(formats,&QButtonGroup::idClicked,this,[this](int id) {
            hideBackground[currentTab]=omit->isChecked();
            currentTab=id;
            QSignalBlocker block(omit);
            omit->setChecked(hideBackground[id]);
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
        for (auto *box:{dither,transparent,loop,omit,sound})
            connect(box,&QCheckBox::toggled,this,&OutputDialog::refresh);
        for (auto *field:{format,palette,content,resample})
            connect(field,&QComboBox::currentIndexChanged,this,&OutputDialog::refresh);
    }
public:
    OutputDialog(QWidget *parent,const Document &source,const QString &projectName,ExportKind type,int playhead)
        :QDialog(parent),doc(source),initialFrame(playhead),currentTab(int(type)) {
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
                                          ExportKind kind,int playhead) {
    OutputDialog dialog(parent,doc,name,kind,playhead);
    return dialog.choose();
}

void exportAnimation(QWidget *parent,const Document &doc,const QString &name,ExportKind kind,int playhead) {
    auto result=chooseOutput(parent,doc,name,kind,playhead);
    if (!result) return;
    if (auto *gif=std::get_if<GifOptions>(&*result)) {
        runExport(parent,"Animated GIF",gifFrames(*gif,doc.fps),[snapshot=doc,o=*gif](const auto &progress){
            return writeGif(snapshot,o,progress);
        });
    } else if (auto *mov=std::get_if<MovieOptions>(&*result)) {
        runExport(parent,"Transparent MOV",mov->last-mov->first+1,[snapshot=doc,o=*mov](const auto &progress){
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
