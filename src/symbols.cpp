#include "pen_text.h"
#include "instance_visit.h"
#include "symbols.h"
#include "pen_value.h"
#include "layer_ops.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
using symbolops::Result;

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

QString nameError(const Document &doc, const QString &name, const QString &except = {}) {
    if (name.trimmed().isEmpty()) return "Name the symbol first.";
    if (doc.excludedSources.contains(name,Qt::CaseInsensitive)) return "An enclosing symbol already uses that name.";
    for (const auto &source : doc.symbols)
        if (source.id!=except && source.scene.sceneName.compare(name,Qt::CaseInsensitive)==0)
            return "A symbol already has that name. Choose a different name.";
    return {};
}

QString availableName(const Document &doc, const QString &base) {
    auto name = base;
    for (int i=2; !nameError(doc,name).isEmpty(); ++i) name = base+" "+QString::number(i);
    return name;
}

Result failure(const QString &reason) { return {{},reason}; }

Result commit(Session &s, Document doc, const Selection &target, QString id) {
    QString error;
    if (!doc.valid()) return failure("The proposed symbol edit would create an invalid project.");
    if (!fitsStorage(doc,error)) return failure(error);
    if (!s.commit(std::move(doc),target)) return failure("Could not save this symbol edit.");
    return {id,{}};
}

Result insert(Session &s, Document doc, const QString &id) {
    const auto *source = doc.symbol(id);
    if (!source) return failure("Choose a source from the symbol library.");
    if (doc.layers.size()>=MaxLayers)
        return failure(QString("Remove a timeline layer first. This scene already has %1.").arg(MaxLayers));
    const auto &stack = s.row().stack;
    const bool inside = stack.group && !stack.collapsed;
    int row = s.target.row;
    if (stackLocked(doc.layers,inside ? row : stackParent(doc.layers,row)))
        return failure("Unlock the parent group first.");
    row = inside ? row+1 : stackInsertionPoint(doc.layers,row);
    Layer instance{doc.nextId++,source->scene.sceneName,true,false,{}};
    instance.stack.depth = stack.depth+int(inside);
    instance.instance.source = id;
    if (source->video) {
        instance.instance.mode=Playback::Once;
        instance.referenceOnly=true;
        instance.opacity=.45;
    }
    if (!s.atSource() && stack.depth>0) return failure(s.blocked());
    instance.instance.start = s.target.frame;
    doc.layers.insert(row,std::move(instance));
    return commit(s,std::move(doc),{row,s.target.frame,0},id);
}

QString conversionError(const Session &s) {
    const auto &doc = s.project.doc;
    const int row = s.target.row, end = stackEnd(doc.layers,row);
    if (stackLocked(doc.layers,row)) return "Unlock the timeline layer and its parent groups first.";
    if (doc.size.width()>MaxDimension || doc.size.height()>MaxDimension)
        return "This canvas is larger than the maximum symbol size. Create a blank symbol up to 4096 × 4096 px instead.";
    if (doc.symbols.size()+doc.excludedSources.size()>=MaxSymbols) return "Remove an unused symbol first. The library is full.";
    if (s.row().stack.group && end==row+1) return "Add a drawing layer to the group first.";
    for (int i=row; i<end; ++i) {
        if (doc.layers[i].camera || (i==row && doc.layers[i].special() && !doc.layers[i].graphic()))
            return "Choose a drawing or a group without a camera.";
    }
    for (int i=0;i<doc.layers.size();++i) {
        if (i==row) continue; // Outer placement keeps its own transform and ID.
        const int parent=transformParent(doc,i);
        const bool inside=i>row && i<end;
        if ((inside && (parent<row || parent>=end)) || (!inside && parent>row && parent<end))
            return "Detach links across the group boundary before converting this group to a symbol.";
    }
    return {};
}
}

namespace symbolops {
// Remove exactly those definitions that would create a cycle. A source
// may have parents in several branches, not just the open breadcrumbs.
Document workspace(const Document &parent,const Symbol &source) {
    auto child=symbolDocument(source);
    child.references=parent.references;
    child.assetFolders=parent.assetFolders;
    child.audioAssets=parent.audioAssets;
    child.excludedSources=parent.excludedSources;
    QSet<QString> blocked{source.id};
    bool changed;
    do {
        changed=false;
        for (const auto &clip : parent.symbols) {
            if (blocked.contains(clip.id)) continue;
            for (const auto &layer : clip.scene.layers) {
                bool blockedParent=false;
                visitInstances(layer,[&](const Instance &ref){blockedParent |= blocked.contains(ref.source);});
                if (!blockedParent) continue;
                blocked.insert(clip.id);
                changed=true;
                break;
            }
        }
    } while (changed);
    for (const auto &clip : parent.symbols) {
        if (blocked.contains(clip.id)) child.excludedSources.append(clip.scene.sceneName);
        else child.symbols.append(clip);
    }
    return child;
}

Document publish(Document parent,const QString &id,const Document &draft) {
    parent.references=draft.references;
    // Drafts carry the accessible subset of the library. Merge by ID,
    // retaining all other definitions and unrelated project assets.
    for (const auto &asset : draft.audioAssets)
        if (std::none_of(parent.audioAssets.cbegin(),parent.audioAssets.cend(),[&](const auto &a){return a.id==asset.id;}))
            parent.audioAssets.append(asset);
    for (const auto &clip : draft.symbols) {
        auto it=std::find_if(parent.symbols.begin(),parent.symbols.end(),
            [&](const Symbol &existing){return existing.id==clip.id;});
        if (it!=parent.symbols.end()) *it=clip;
        else parent.symbols.append(clip);
    }
    for (auto &clip : parent.symbols) if (clip.id==id) {
        clip.scene=draft;
        clip.tools=draft;
        clip.fps=draft.fps;
        clip.size=draft.size;
        if (draft.length>1) clip.image=false;
        if (clip.video && std::none_of(draft.layers.cbegin(),draft.layers.cend(),
                [](const Layer &row){return row.video.has_value();})) clip.video=false;
    }
    // A shortened descendant may be placed directly in several other
    // definitions or scenes. Keep each frozen offset in the new range.
    auto trim=[&](Scene &scene) {
        for (auto &row : scene.layers)
            visitInstances(row,[&](Instance &ref) {
                if (const auto *clip=parent.symbol(ref.source))
                    ref.offset=std::min(ref.offset,clip->scene.length-1);
            });
    };
    trim(parent);
    for (auto &scene : parent.otherScenes) trim(scene);
    for (auto &clip : parent.symbols) trim(clip.scene);
    return parent;
}

int uses(const Document &doc, const QString &id) {
    if (id.isEmpty()) return 0;
    int count=0;
    auto tally=[&](const Instance &ref) {count+=ref.source==id;};
    for (int i=0; i<doc.sceneCount(); ++i)
        for (const auto &layer : doc.sceneAt(i).layers) visitInstances(layer,tally);
    for (const auto &source : doc.symbols)
        for (const auto &layer : source.scene.layers) visitInstances(layer,tally);
    return count;
}

Result create(Session &s, QString name, QSize size, int fps, int frames) {
    auto doc = s.project.doc;
    name = name.trimmed();
    if (auto reason=nameError(doc,name); !reason.isEmpty()) return failure(reason);
    if (doc.symbols.size()+doc.excludedSources.size()>=MaxSymbols) return failure("Remove an unused symbol first. The library is full.");
    if (!Document::supports(size,fps) || frames<1 || frames>MaxFrames)
        return failure("Check the source dimensions, frame rate and length.");
    const auto id = newId();
    Symbol source{id,Document::create(false,size,fps,name,frames),size,fps};
    source.scene.sceneName = name;
    doc.symbols.append(std::move(source));
    return insert(s,std::move(doc),id);
}

Result convert(Session &s, QString name) {
    auto doc = s.project.doc;
    name = name.trimmed();
    if (auto reason=conversionError(s); !reason.isEmpty()) return failure(reason);
    if (auto reason=nameError(doc,name); !reason.isEmpty()) return failure(reason);
    const int row=s.target.row, count=stackEnd(doc.layers,row)-row;
    const auto id = newId();
    Symbol source{id,{},doc.size,doc.fps};
    source.scene.sceneName = name;
    source.scene.nextId = doc.nextId;
    source.scene.length = doc.length;
    source.scene.layers = doc.layers.mid(row,count);
    const int depth = s.row().stack.depth;
    for (auto &layer : source.scene.layers) layer.stack.depth -= depth;

    // The outer transform, visibility, mask and blend belong to this placement.
    // Reuse the artwork and all child animation in the shared source.
    auto &root = source.scene.layers.first();
    root.visible = true;
    root.opacity = 1;
    root.motion = Motion{};
    root.effects.clear(); // The placement owns grading, parallax and motion modifiers.
    root.parentId = 0;
    root.parentOffset.reset();
    root.stack.clipped = false;
    root.stack.collapsed = false;
    root.stack.mask = Mask::Show;
    if (root.stack.blend!=Blend::PassThrough) root.stack.blend = Blend::Normal;
    // A binding to the enclosing group remains on the placement. A
    // self-contained rig, including its bindings, travels into the source.
    if (!root.skeleton) root.binding={};
    doc.symbols.append(std::move(source));

    if (count>1) doc.layers.remove(row+1,count-1);
    auto &instance = doc.layers[row];
    instance.name = name;
    instance.drawings.clear();
    instance.title.reset();
    instance.clip.reset();
    instance.vectorArt.reset();
    instance.morph.clear();
    if (instance.skeleton) instance.binding={};
    instance.skeleton.reset();
    instance.mesh.reset();
    instance.reveal={};
    instance.playback.reset();
    instance.stack.group = instance.stack.collapsed = false;
    instance.alphaLocked = false;

    instance.instance.source = id;
    return commit(s,std::move(doc),{row,s.target.frame,0},id);
}

Result convertSelection(Session &s,QString name,QVector<int> rows,bool exposure) {
    if (rows.size()<=1 && !exposure) return convert(s,name);
    auto doc=s.project.doc;
    auto target=s.target;
    int begin=0,end=0;
    if (exposure) {
        const auto *drawing=s.drawing();
        if (!drawing || rows.size()>1 || stackLocked(doc.layers,target.row))
            return failure("Choose one unlocked drawing at its source frame.");
        auto copy=s.row();
        begin=drawing->begin;
        end=drawing->end;
        if (copy.drawings.size()>1) {
            const int above=previousPaint(doc.layers,target.row);
            if (copy.stack.clipped || copy.stack.mask!=Mask::Show || (above>=0 && doc.layers[above].stack.clipped))
                return failure("Separate the drawing from its clipping chain before converting one exposure.");
            if (doc.layers.size()>=MaxLayers) return failure("Make room for the new symbol row first.");
            doc.layers[target.row].drawings.removeAt(copy.indexAt(target.frame));
            copy.id=doc.nextId++;
            doc.layers.insert(target.row,copy);
        }
        auto isolated=*drawing;
        isolated.begin=0;isolated.end=end-begin;
        doc.layers[target.row].drawings={isolated};
    } else {
        std::sort(rows.begin(),rows.end());
        const layerops::Batch selection(doc.layers,rows,0,false,false);
        if (!selection.can(layerops::Edit::Group))
            return failure("Choose adjacent, unlocked layers in the same group. Leave space for a temporary group.");
        const int above=previousPaint(doc.layers,selection.roots.first());
        if (doc.layers[selection.roots.last()].stack.clipped || (above>=0 && doc.layers[above].stack.clipped))
            return failure("Include the whole clipping chain in your selection.");
        target.row=selection.restructure(layerops::Edit::Group,doc.layers,doc,{});
        target.art=0;
        doc.layers[target.row].name=name;
    }
    Session draft{Project{std::move(doc),{},0},target,{},{},{},{}};
    const auto result=convert(draft,name);
    if (!result) return result;
    auto &candidate=draft.project.doc;
    if (exposure) {
        candidate.symbols.last().scene.length=end-begin;
        auto &placement=candidate.layers[target.row].instance;
        placement.start=begin;
        placement.outFrame=end;
        placement.mode=Playback::Once;
    }
    return commit(s,std::move(candidate),draft.target,result.id);
}

Result place(Session &s, QString id) { return insert(s,s.project.doc,id); }

Result split(Session &s) {
    auto doc=s.project.doc;
    if (!s.atSource()) return failure(s.blocked());
    const int index=s.target.row, frame=s.target.frame;
    const auto &layer=s.row();
    if (layer.instance.source.isEmpty()) return failure("Select a symbol instance first.");
    if (stackLocked(doc.layers,index)) return failure("Unlock the symbol layer and its parent groups first.");
    if (frame<=layer.instance.first() || frame>=layer.instance.outFrame)
        return failure("Choose a frame inside the symbol after its first frame.");
    if (doc.layers.size()>=MaxLayers) return failure("Remove a layer to make room for the second half.");
    // Splitting a clip-chain base would redirect its dependents' alpha.
    if (layer.stack.mask!=Mask::Show || layer.stack.clipped || stackInsertionPoint(doc.layers,index)!=index)
        return failure("Remove this symbol from its clipping or mask chain before splitting.");
    auto right=layer;
    right.id=doc.nextId++;
    right.name+=" · "+QString::number(frame+1);
    right.instance.inFrame=frame;
    doc.layers[index].instance.outFrame=frame;
    doc.layers.insert(index+1,std::move(right));
    return commit(s,std::move(doc),{index+1,frame,0},layer.instance.source);
}

Result configure(Session &s, Instance value, std::optional<bool> muted, std::optional<bool> reference) {
    auto doc = s.project.doc;
    const auto *source = doc.symbol(value.source);
    if (!source || s.row().instance.source.isEmpty()) return failure("Select a symbol instance first.");
    if (stackLocked(doc.layers,s.target.row)) return failure("Unlock the symbol layer or parent group first.");
    if (value.start<0 || value.start>=doc.extent() || value.offset<0 || value.offset>=source->scene.length ||
        value.mode<Playback::Once || value.mode>Playback::Freeze)
        return failure("Check the scene start, source frame and playback mode.");
    if (value.first()>=value.outFrame || !validTime(value))
        return failure("Choose a start before the first Time key and the end of this segment.");
    auto &row=doc.layers[s.target.row];
    if (row.instance==value && muted.value_or(row.audioMuted)==row.audioMuted &&
        reference.value_or(row.referenceOnly)==row.referenceOnly) return {value.source,{}};
    row.instance=value;
    if (muted) row.audioMuted=*muted;
    if (reference) row.referenceOnly=*reference;
    return commit(s,std::move(doc),s.target,value.source);
}

Result independent(Session &s) {
    auto doc = s.project.doc;
    const bool child=s.childTarget();
    const auto *source=doc.symbol(child?s.artwork()->instance.source:s.row().instance.source);
    if (!source) return failure("Select a symbol instance first.");
    if (!s.atSource() || s.targetLocked()) return failure("Choose the original frame and unlock the symbol and its group first.");
    if (doc.symbols.size()+doc.excludedSources.size()>=MaxSymbols) return failure("Remove an unused symbol first. The library is full.");
    Symbol copy = *source;
    const auto id = copy.id = newId();
    copy.scene.sceneName = availableName(doc,copy.scene.sceneName+" copy");
    auto isolate=[&](auto &instance) {
        instance.instance.source = id;
        if (instance.name==source->scene.sceneName) instance.name = copy.scene.sceneName;
    };
    if (child) isolate(s.propertyArt(doc));
    else isolate(doc.layers[s.target.row]);
    doc.symbols.append(std::move(copy));
    return commit(s,std::move(doc),s.target,id);
}

Result rename(Session &s, QString id, QString name) {
    auto doc = s.project.doc;
    name = name.trimmed();
    if (auto reason=nameError(doc,name,id); !reason.isEmpty()) return failure(reason);
    for (auto &source : doc.symbols) {
        if (source.id!=id) continue;
        if (source.scene.sceneName==name) return {id,{}};
        source.scene.sceneName = name;
        return commit(s,std::move(doc),s.target,id);
    }
    return failure("Choose a source from the symbol library.");
}

Result remove(Session &s, QString id) {
    auto doc = s.project.doc;
    if (!doc.excludedSources.isEmpty()) return failure("Return to the scene to remove project assets.");
    if (uses(doc,id)>0) return failure("Remove instances of this symbol from scenes and other symbols first.");
    if (!doc.symbols.removeIf([&](const Symbol &source){return source.id==id;}))
        return failure("Choose a source from the symbol library.");
    return commit(s,std::move(doc),s.target,id);
}
} // namespace symbolops

namespace {
QLabel *caption(QString text) {
    auto *label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    label->setStyleSheet(ui::style("color:@muted;font-size:12px;"));
    return label;
}
QPushButton *button(QBoxLayout *row, QString title, bool accent=false) {
    auto *b = new QPushButton(title);
    b->setAutoDefault(false);
    b->setCursor(Qt::PointingHandCursor);
    if (accent) b->setObjectName("accent");
    row->addWidget(b);
    return b;
}
QSpinBox *number(QString name, int value, int maximum, QString suffix={}) {
    auto *box = new QSpinBox;
    box->setAccessibleName(name);
    box->setRange(1,maximum);
    box->setValue(value);
    box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    box->setFixedHeight(40);
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    box->setProperty("penRate",.125);
    penValue(box);
    return box;
}
QDialogButtonBox *acceptBar(QDialog &dialog, QVBoxLayout *column, QString label) {
    auto *bar = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto *ok = bar->button(QDialogButtonBox::Ok);
    ok->setText(label);
    ok->setObjectName("accent");
    QObject::connect(bar,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(bar,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    column->addWidget(bar);
    return bar;
}

QString report(QWidget *parent, const Result &result) {
    if (!result) QMessageBox::warning(parent,"Symbols",result.error);
    return result.id;
}

// Both dialogs use the same frame mapping as the compositor. Previewing a
// held pose or changing an offset never moves the editor's playhead.
class SymbolPreview final : public QWidget {
    std::optional<Symbol> source;
    Document doc;
    Instance instance;
    int fps = Rate;
    QLabel *picture, *frame;
    QSlider *playhead;
    QPushButton *play;
    QElapsedTimer clock;
    QTimer timer;
    int first = 0;

    void stop() {
        timer.stop();
        play->setText("Play");
    }
    void renderFrame() {
        constexpr int w=320, h=180;
        const int f = playhead->value();
        const int local = source ? symbolFrame(*source,instance,f,fps) : -1;
        QPixmap pix(w*2,h*2);
        pix.setDevicePixelRatio(2);
        pix.fill(QColor(ui::well));
        QPainter p(&pix);
        if (source && local>=0) {
            auto fit = QSizeF(doc.size).scaled(QSizeF(w,h),Qt::KeepAspectRatio);
            p.translate((w-fit.width())*.5,(h-fit.height())*.5);
            p.setClipRect(QRectF({},fit));
            p.fillRect(QRectF({},fit),QColor(ui::control));
            for (int y=0; y<h; y+=10)
                for (int x=(y%20)?0:10; x<w; x+=20)
                    p.fillRect(x,y,10,10,QColor(ui::line));
            p.scale(fit.width()/doc.size.width(),fit.height()/doc.size.height());
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            doc.render(p,local);
        } else {
            p.setPen(QColor(ui::muted));
            p.drawText(QRect(0,0,w,h),Qt::AlignCenter,
                       !source ? "Create a symbol to preview it here" :
                       f<instance.start ? "Before the instance starts" : "Playback finished");
        }
        p.end();
        picture->setPixmap(pix);
        if (!source) frame->setText({});
        else frame->setText(QString("Frame %1   ·   Source %2 / %3").arg(f+1)
                .arg(local<0 ? QString("—") : QString::number(local+1)).arg(doc.length));
    }
public:
    SymbolPreview() {
        auto *column = new QVBoxLayout(this);
        column->setContentsMargins(0,0,0,0);
        picture = new QLabel;
        picture->setFixedSize(320,180);
        column->addWidget(picture,0,Qt::AlignCenter);
        playhead = new QSlider(Qt::Horizontal);
        playhead->setAccessibleName("Preview frame");
        column->addWidget(playhead);
        auto *row = new QHBoxLayout;
        column->addLayout(row);
        play = button(row,"Play");
        play->setFixedWidth(64);
        row->addStretch();
        frame = caption({});
        row->addWidget(frame);
        connect(playhead,&QSlider::sliderPressed,this,[this] {stop();});
        connect(playhead,&QSlider::valueChanged,this,[this] {renderFrame();});
        connect(play,&QPushButton::clicked,this,[this] {
            if (timer.isActive()) {stop(); return;}
            first = playhead->value();
            clock.restart();
            timer.start(12);
            play->setText("Pause");
        });
        connect(&timer,&QTimer::timeout,this,[this] {
            playhead->setValue(int((first+clock.elapsed()*fps/1000)%(playhead->maximum()+1)));
        });
    }
    void showSource(const Symbol *clip, Instance settings, int rate, int length, int position,const QVector<Symbol> &library={}) {
        stop();
        source.reset();
        if (clip) {
            source = *clip;
            doc = symbolDocument(*clip,library);
        }
        instance = std::move(settings);
        fps = rate;
        const QSignalBlocker block(playhead);
        playhead->setRange(0,length-1);
        playhead->setValue(position);
        playhead->setEnabled(source.has_value());
        play->setEnabled(source.has_value());
        renderFrame();
    }
    int position() const {return playhead->value();}
};

QString convertDialog(QWidget *parent, Session &s,const QVector<int> &rows={}) {
    const bool multi=rows.size()>1;
    if (auto reason=conversionError(s); !multi && !reason.isEmpty()) return report(parent,failure(reason));
    QDialog dialog(parent);
    dialog.setWindowTitle("Convert to symbol");
    dialog.setMinimumWidth(385);
    auto *column = new QVBoxLayout(&dialog);
    column->addWidget(caption("Symbol name"));
    auto *name = new QLineEdit(availableName(s.project.doc,s.row().name));
    penText(name);
    name->selectAll();
    column->addWidget(name);
    auto *scope=new QComboBox;
    scope->setObjectName("symbolSelection");
    scope->addItem(multi?QString("Selected layers (%1)").arg(rows.size()):"Entire layer");
    if (!multi && s.drawing()) scope->addItem("Current exposure only");
    column->addWidget(scope);
    scope->setVisible(scope->count()>1 || multi);
    auto text = QString("The selected layer becomes a linked instance. Its motion stays in this scene. "
                        "Editing the source changes every instance.");
    if (multi) text="Adjacent layers become one shared source. Their order and individual animation are retained.";
    else if (s.row().stack.group)
        text = "The group and its child animation become one shared source. The group’s own motion stays in this scene. "
               "Pass through preserves child blending until a spatial filter isolates the symbol.";
    auto *hint = caption(text);
    hint->setWordWrap(true);
    column->addWidget(hint);
    auto *ok = acceptBar(dialog,column,"Convert")->button(QDialogButtonBox::Ok);
    QObject::connect(name,&QLineEdit::textChanged,&dialog,[ok](const QString &value){
        ok->setEnabled(!value.trimmed().isEmpty());
    });
    if (dialog.exec()!=QDialog::Accepted) return {};
    return report(parent,symbolops::convertSelection(s,name->text(),rows,scope->currentIndex()==1));
}

QString createDialog(QWidget *parent, Session &s) {
    QDialog dialog(parent);
    dialog.setWindowTitle("New symbol");
    dialog.setMinimumWidth(390);
    auto *column = new QVBoxLayout(&dialog);
    const auto &doc = s.project.doc;
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    column->addLayout(form);
    auto *name = new QLineEdit(availableName(doc,"Symbol"));
    penText(name);
    name->setAccessibleName("Symbol name");
    name->selectAll();
    form->addRow("Name",name);
    auto *width = number("Source width",doc.outputSize().width(),MaxDimension," px");
    auto *height = number("Source height",doc.outputSize().height(),MaxDimension," px");
    auto *length = number("Source length",doc.length,MaxFrames," frames");
    auto *fps = number("Source frame rate",doc.fps,MaxFps," fps");
    auto *size = new QHBoxLayout;
    size->addWidget(width,1);
    size->addWidget(caption("×"));
    size->addWidget(height,1);
    form->addRow("Canvas",size);
    form->addRow("Length",length);
    form->addRow("Frame rate",fps);
    auto *hint = caption(QString("Insert at frame %1 and open the source for drawing. "
                                 "The instance loops at the source frame rate.").arg(s.target.frame+1));
    hint->setWordWrap(true);
    column->addWidget(hint);
    auto *ok = acceptBar(dialog,column,"Create and edit")->button(QDialogButtonBox::Ok);
    QObject::connect(name,&QLineEdit::textChanged,&dialog,[ok](const QString &value){
        ok->setEnabled(!value.trimmed().isEmpty());
    });
    if (dialog.exec()!=QDialog::Accepted) return {};
    return report(parent,symbolops::create(s,name->text(),{width->value(),height->value()},fps->value(),length->value()));
}

void instanceDialog(QWidget *parent, Session &s) {
    const auto &doc = s.project.doc;
    Instance instance = s.row().instance;
    if (!doc.symbol(instance.source)) {report(parent,failure("Select a symbol instance first.")); return;}
    if (stackLocked(doc.layers,s.target.row)) {report(parent,failure("Unlock the symbol layer or parent group first.")); return;}
    QDialog dialog(parent);
    dialog.setWindowTitle("Symbol playback");
    auto *column = new QVBoxLayout(&dialog);
    auto *body = new QHBoxLayout;
    column->addLayout(body);
    body->setSpacing(18);
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    body->addLayout(form,1);
    auto *preview = new SymbolPreview;
    body->addWidget(preview);
    auto *source = new QComboBox;
    source->setAccessibleName("Source");
    source->setMinimumWidth(172);
    source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (const auto &item : doc.symbols) source->addItem(item.scene.sceneName,item.id);
    source->setCurrentIndex(source->findData(instance.source));
    auto *mode = new QComboBox;
    mode->setAccessibleName("Playback");
    mode->addItems({"Once","Loop","Ping-pong","Hold last frame","Freeze pose"});
    mode->setCurrentIndex(int(instance.mode));
    auto *start = number("Scene start",instance.start+1,std::min(doc.extent(),instance.outFrame));
    if (!instance.time.isEmpty()) start->setMaximum(instance.time.firstKey()+1);
    auto *offset = number("Source frame",instance.offset+1,MaxFrames);
    auto *match = new QComboBox;
    match->setAccessibleName("Timing");
    match->addItems({"Source rate","Frame for frame"});
    match->setCurrentIndex(int(instance.matchFrames));
    form->addRow("Source",source);
    auto *placements=caption({});
    placements->setObjectName("symbolLinkedUses");
    form->addRow(placements);
    form->addRow("Playback",mode);
    form->addRow("Playback origin",start);
    if (instance.preroll)
        form->addRow("Pre-roll",new QLabel(QString("%1 scene frames before origin").arg(instance.preroll)));
    if (instance.inFrame || instance.outFrame<MaxFrames)
        form->addRow("Visible segment",new QLabel(QString("%1–%2").arg(instance.inFrame+1)
            .arg(instance.outFrame==MaxFrames ? "end" : QString::number(instance.outFrame))));
    form->addRow("Source frame",offset);
    form->addRow("Timing",match);
    auto *mute=new QCheckBox("Mute layer audio");
    mute->setChecked(s.row().audioMuted);
    form->addRow("Sound",mute);
    auto *guide=new QCheckBox("Reference only");
    guide->setToolTip("Show in the editor and omit picture and sound from exports.");
    guide->setChecked(s.row().referenceOnly);
    form->addRow("Export",guide);
    auto *hint = caption({});
    hint->setWordWrap(true);
    form->addRow(hint);
    auto refresh = [&](int pos) {
        instance.source = source->currentData().toString();
        const auto *clip = doc.symbol(instance.source);
        if (!clip) return;
        const int count=symbolops::uses(doc,instance.source);
        placements->setText(count==1?"1 linked placement":QString("%1 linked placements").arg(count));
        const QSignalBlocker block(offset);
        offset->setMaximum(clip->scene.length);
        instance.start = start->value()-1;
        instance.offset = offset->value()-1;
        instance.mode = Playback(mode->currentIndex());
        instance.matchFrames = match->currentIndex()==1;
        match->setEnabled(instance.mode!=Playback::Freeze);
        hint->setText(QString("Source %1 fps   ·   Scene %2 fps\n%3").arg(clip->fps).arg(doc.fps)
            .arg(instance.mode==Playback::Freeze ? "The source frame stays fixed." :
                 instance.matchFrames ? "Advance one source frame per scene frame." : "Play at the source’s original speed."));
        if (!instance.time.isEmpty())
            hint->setText(hint->text()+"\nTime keys override playback from the first cue. Changing the source keeps their frame numbers.");
        if (sceneHasSound(clip->scene,doc.symbols,true) &&
            (instance.mode==Playback::Freeze || (instance.matchFrames && clip->fps!=doc.fps) || !instance.time.isEmpty()))
            hint->setText(hint->text()+"\nAudio is silent during frozen poses, Time cues and frame-rate remapping.");
        preview->showSource(clip,instance,doc.fps,std::max(doc.length,pos+1),pos,doc.symbols);
    };
    refresh(s.target.frame);
    for (auto *box : {source,mode,match})
        QObject::connect(box,&QComboBox::currentIndexChanged,&dialog,[&]{ refresh(preview->position()); });
    QObject::connect(start,&QSpinBox::valueChanged,&dialog,[&](int n){ refresh(n-1); });
    QObject::connect(offset,&QSpinBox::valueChanged,&dialog,[&]{ refresh(std::max(instance.start,preview->position())); });
    acceptBar(dialog,column,"Apply");
    if (dialog.exec()==QDialog::Accepted) report(parent,symbolops::configure(s,instance,mute->isChecked(),guide->isChecked()));
}

QString libraryDialog(QWidget *parent, Session &s, bool inserting) {
    const auto &doc = s.project.doc;
    QDialog dialog(parent);
    dialog.setWindowTitle(inserting ? "Insert symbol" : "Symbol library");
    dialog.resize(660,394);
    auto *column = new QVBoxLayout(&dialog);
    column->setContentsMargins(16,14,16,14);
    column->setSpacing(12);
    auto *top = new QHBoxLayout;
    column->addLayout(top);
    auto *title = caption({});
    top->addWidget(title);
    top->addStretch();
    auto *convert = button(top,"Convert layer…");
    auto *add = button(top,"New symbol…");
    auto *body = new QHBoxLayout;
    body->setSpacing(16);
    column->addLayout(body,1);
    auto *left = new QVBoxLayout;
    body->addLayout(left,1);
    auto *list = new QListWidget;
    list->setAccessibleName("Project symbols");
    list->setTextElideMode(Qt::ElideRight);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setStyleSheet(ui::style("QListWidget{background:@well;border:1px solid @line;border-radius:6px;}"
                                  "QListWidget::item{padding:7px 9px;}"
                                  "QListWidget::item:selected{color:@onSelected;background:@selected;}"
                                  "QListWidget::item:!selected:hover{background:@hover;}"));
    left->addWidget(list);
    auto *tools = new QHBoxLayout;
    left->addLayout(tools);
    auto *rename = button(tools,"Rename…");
    auto *remove = button(tools,"Remove");
    tools->addStretch();
    auto *right = new QVBoxLayout;
    body->addLayout(right);
    auto *preview = new SymbolPreview;
    right->addWidget(preview);
    auto *info = caption({});
    right->addWidget(info);
    auto *bottom = new QHBoxLayout;
    column->addLayout(bottom);
    auto *close = button(bottom,"Close");
    bottom->addStretch();
    auto *edit = button(bottom,"Edit source");
    auto *insert = button(bottom,QString("Insert at frame %1").arg(s.target.frame+1),true);
    auto id = [list] {
        return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString{};
    };
    auto update = [&] {
        const auto *clip = doc.symbol(id());
        const int count = clip ? symbolops::uses(doc,clip->id) : 0;
        edit->setEnabled(clip);
        insert->setEnabled(clip && doc.layers.size()<MaxLayers);
        rename->setEnabled(clip);
        remove->setEnabled(clip && !count && doc.excludedSources.isEmpty());
        remove->setToolTip(count ? "Remove all instances in the project before deleting their source." : QString{});
        if (clip) {
            info->setText(QString("%1 × %2 px   ·   %3 fps   ·   %4 s")
                          .arg(clip->size.width()).arg(clip->size.height()).arg(clip->fps)
                          .arg(double(clip->scene.length)/clip->fps,0,'f',2));
            preview->showSource(clip,Instance{clip->id},clip->fps,clip->scene.length,0,doc.symbols);
        } else {
            info->setText("Create a blank source or convert a timeline layer.");
            preview->showSource(nullptr,{},Rate,1,0);
        }
    };
    auto rebuild = [&](const QString &selected) {
        const QSignalBlocker block(list);
        list->clear();
        int row = 0;
        title->setText(QString("PROJECT SYMBOLS     %1 / %2").arg(doc.symbols.size()).arg(MaxSymbols));
        add->setEnabled(doc.symbols.size()+doc.excludedSources.size()<MaxSymbols && doc.layers.size()<MaxLayers);
        const auto disabled = conversionError(s);
        convert->setEnabled(disabled.isEmpty());
        convert->setToolTip(disabled);
        for (const auto &clip : doc.symbols) {
            const int count = symbolops::uses(doc,clip.id);
            const auto duration = clip.scene.length==1 ? QString("1 frame") : QString("%1 frames").arg(clip.scene.length);
            const auto usage = count==1 ? QString("1 instance") : QString("%1 instances").arg(count);
            auto *item = new QListWidgetItem(clip.scene.sceneName+"\n"+duration+"   ·   "+usage,list);
            item->setToolTip(clip.scene.sceneName);
            item->setData(Qt::UserRole,clip.id);
            if (selected==clip.id) row = list->count()-1;
        }
        list->setCurrentRow(row);
        update();
    };
    rebuild(s.row().instance.source);
    QString toEdit;
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,update);
    QObject::connect(rename,&QPushButton::clicked,&dialog,[&] {
        const auto current = id();
        const auto *clip = doc.symbol(current);
        if (!clip) return;
        bool ok=false;
        const auto name = penPrompt(&dialog,"Rename symbol","Source name",
                                                 QLineEdit::Normal,clip->scene.sceneName,&ok);
        if (ok && !report(&dialog,symbolops::rename(s,current,name)).isEmpty()) rebuild(current);
    });
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&] {
        if (QMessageBox::question(&dialog,"Remove symbol","Remove this unused source from the project?",
                                  QMessageBox::Yes | QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes &&
            !report(&dialog,symbolops::remove(s,id())).isEmpty()) rebuild({});
    });
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&] {toEdit=id(); dialog.accept();});
    QObject::connect(insert,&QPushButton::clicked,&dialog,[&] {
        if (!report(&dialog,symbolops::place(s,id())).isEmpty()) dialog.accept();
    });
    QObject::connect(add,&QPushButton::clicked,&dialog,[&] {
        toEdit = createDialog(&dialog,s);
        if (!toEdit.isEmpty()) dialog.accept();
    });
    QObject::connect(convert,&QPushButton::clicked,&dialog,[&] {
        if (!convertDialog(&dialog,s).isEmpty()) dialog.accept();
    });
    QObject::connect(list,&QListWidget::itemActivated,&dialog,[=] { (inserting ? insert : edit)->click(); });
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
    dialog.exec();
    return toEdit;
}
}

QString symbolDialog(QWidget *parent, Session &s, SymbolAction action,const QVector<int> &rows) {
    switch (action) {
    case SymbolAction::Library:
    case SymbolAction::Insert: return libraryDialog(parent,s,action==SymbolAction::Insert);
    case SymbolAction::Edit: return s.row().instance.source;
    case SymbolAction::New: return createDialog(parent,s);
    case SymbolAction::Convert: convertDialog(parent,s,rows); break;
    case SymbolAction::Settings: instanceDialog(parent,s); break;
    case SymbolAction::Unlink: report(parent,symbolops::independent(s)); break;
    }
    return {};
}
} // namespace cel
