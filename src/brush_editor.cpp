#include "pen_text.h"
#include "brush_editor.h"
#include "pressure_curve.h"
#include "brush_tip.h"
#include "ui_theme.h"
#include "model.h"
#include "brush_library.h"
#include "brush_list.h"
#include "brush_exchange.h"
#include "pen_value.h"
#include <QtWidgets>
#include <cmath>

namespace cel {
namespace {
constexpr int maxFile=2*1024*1024;
// The preview and test page render through the regular tiled raster engine.
// Sketch marks are isolated from the document and retain their original brush.
class Page final : public QWidget {
    const bool preview;
    Surface paper;
    struct Snapshot {Surface ink;quint32 serial;};
    QVector<Snapshot> history;
    Stroke live;
    DabState state;
    const bool linear;
    const double exponent;
    // The preview and sketchpad have a much smaller working area than
    // the canvas. Keep large samples legible without changing the preset.
    int sampleDivisor() const {
        int divisor=1;
        while (preset.width/divisor>std::max(128,width()/3)) divisor*=2;
        return divisor;
    }
    Stroke startStroke(quint32 serial) const {
        auto stroke=brushpreview::pen(preset,primary,secondary,serial);
        stroke.width/=sampleDivisor();
        stroke.linearBlend=linear;
        stroke.pressureExponent=exponent;
        return stroke;
    }
    void checkpoint() {
        if (history.size()>=16) history.removeFirst();
        history.append(Snapshot{paper,serial});
        // Keep tile keys stable when the user resizes the window.
        paper.size={MaxDimension,MaxDimension};
    }
    quint32 serial=0;
    double distance=0;
    bool dirty=true,drawing=false,tablet=false;
    void renderPreview() {
        dirty=false;
        paper.size=size();
        paper.tiles.clear();
        auto clearance=[](const StampDynamics &d,double diameter) {
            return d.scatter ? diameter*(d.scatter+d.size.maximum*.5+6.)*.01 : 0.;
        };
        const auto &b=preset.brush;
        auto stroke=startStroke(0);
        double margin=clearance(b.dynamics,stroke.width);
        if (b.dual.enabled)
            margin=std::max(margin,clearance(b.dual.secondary.dynamics,stroke.width*b.dual.size*.01));
        // The original curve already leaves 4% on either side. Inset
        // the path only when a scatter cloud needs more breathing room.
        const double pad=std::clamp((margin-width()*.04)/.92,0.,width()*.32);
        const double w=width()-2*pad,h=height();
        QPainterPath path(QPointF(.04*w,.59*h));
        path.cubicTo(.20*w,.09*h,.47*w,.06*h,.32*w,.52*h);
        path.cubicTo(.16*w,1.03*h,.52*w,.71*h,.68*w,.32*h);
        path.cubicTo(.82*w,.04*h,.60*w,.89*h,.96*w,.57*h);
        if (pad) path.translate(pad,0);
        if (paintBehind) brushpreview::swatches(paper,size(),secondary);
        brushpreview::trail(paper,stroke,path,180);
    }
    void add(QPointF point,quint64 time,double pressure,bool start,bool stop,bool penInput,
             double tiltX=0,double tiltY=0,std::optional<double> rotation={}) {
        if (preview) return;
        if (start) {
            if (drawing) return;
            checkpoint();
            live=startStroke(serial++);
            if (!penInput) live.device="mouse";
            state=DabState{};
            distance=0;
            drawing=true;tablet=penInput;
            changed();
        }
        if (!drawing || tablet!=penInput) return;
        if (live.points.isEmpty() || live.points.last().position!=point) {
            if (!live.points.isEmpty()) time=std::max(time,live.points.last().timeMs);
            live.points.append(Sample{time,point,std::clamp(pressure,0.,1.),tiltX,tiltY,rotation});
            const auto index=live.points.size()-1;
            if (live.brush.active()) {
                paintDabs(paper,live,index,{},false,distance,{},&state);
                if (index) distance+=QLineF(live.points[index-1].position,point).length();
            } else paper.paintSegment(live,index);
            update();
        }
        if (stop || live.points.size()>=10000) {drawing=false;live={};state=DabState{};changed();}
    }
    void tabletEvent(QTabletEvent *ev) override {
        if (preview) {ev->ignore();return;}
        std::optional<double> rotation;
        if (ev->pointingDevice()->hasCapability(QInputDevice::Capability::Rotation)) rotation=ev->rotation();
        add(ev->position(),ev->timestamp(),ev->pressure(),ev->type()==QEvent::TabletPress,
            ev->type()==QEvent::TabletRelease,true,ev->xTilt(),ev->yTilt(),rotation);
        ev->accept();
    }
    void mousePressEvent(QMouseEvent *ev) override {
        if (ev->button()==Qt::LeftButton) add(ev->position(),ev->timestamp(),1,true,false,false);
    }
    void mouseMoveEvent(QMouseEvent *ev) override {
        if (ev->buttons()&Qt::LeftButton) add(ev->position(),ev->timestamp(),1,false,false,false);
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        if (ev->button()==Qt::LeftButton) add(ev->position(),ev->timestamp(),1,false,true,false);
    }
    void paintEvent(QPaintEvent *) override {
        if (preview && (dirty || size()!=paper.size)) renderPreview();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;
        shape.addRoundedRect(rect(),7,7);
        p.setClipPath(shape);
        p.fillRect(rect(),background==0 ? QColor("#fff8e9") : QColor(ui::panel));
        if (background==2) {
            const int pitch=13;
            for (int y=0;y<height();y+=pitch)
                for (int x=(y/pitch%2)*pitch;x<width();x+=2*pitch)
                    p.fillRect(x,y,pitch,pitch,QColor(ui::control));
        }
        if (!preview && paper.tiles.isEmpty()) {
            p.setPen(background==0 ? QColor("#9a8978") : QColor(ui::muted));
            p.drawText(rect(),Qt::AlignCenter,preset.brush.wetActive()
                       ? "Use Add paint, then draw across the colors" : "Draw here to try your brush");
        }
        paper.composite(p);
        if (const int divisor=sampleDivisor();divisor>1) {
            const QString ratio=QString("1:%1").arg(divisor);
            QRect badge(0,0,p.fontMetrics().horizontalAdvance(ratio)+14,p.fontMetrics().height()+5);
            badge.moveBottomRight(rect().bottomRight()-QPoint(6,6));
            p.setPen(Qt::NoPen);
            p.setBrush(ui::alpha(QColor(ui::well),218));
            p.drawRoundedRect(badge,4,4);
            p.setPen(QColor(ui::text));
            p.drawText(badge,Qt::AlignCenter,ratio);
        }
    }
public:
    std::function<void()> changed=[]{};
    Preset preset;
    QColor primary,secondary;
    int background=0;
    bool paintBehind=false;
    Page(bool preview,bool linear,double exponent):preview(preview),linear(linear),exponent(exponent) {
        setObjectName(preview ? "brushPreview" : "brushSketch");
        setAccessibleName(preview ? "Pressure preview" : "Brush test page");
        setMinimumSize(250,preview ? 140 : 130);
        if (!preview) setCursor(Qt::CrossCursor);
    }
    bool canUndo() const {return !history.isEmpty() && !drawing;}
    bool canClear() const {return !paper.tiles.isEmpty() && !drawing;}
    QImage sketchTexture() const {
        // Only the ink contributes to coverage. Paper and preview colors
        // stay out of the texture, even for white or translucent strokes.
        QRect bounds;
        for (auto it=paper.tiles.cbegin();it!=paper.tiles.cend();++it)
            bounds|=paper.tileRect(it.key());
        QImage mask(bounds.size(),QImage::Format_Grayscale8);
        if (mask.isNull()) return {};
        mask.fill(0);
        QRect ink;
        for (auto it=paper.tiles.cbegin();it!=paper.tiles.cend();++it) {
            const auto offset=paper.tileRect(it.key()).topLeft()-bounds.topLeft();
            for (int y=0;y<it->height();++y) {
                const auto *src=reinterpret_cast<const QRgb *>(it->constScanLine(y));
                auto *dst=mask.scanLine(offset.y()+y)+offset.x();
                for (int x=0;x<it->width();++x) {
                    dst[x]=qAlpha(src[x]);
                    if (dst[x]) ink|=QRect(offset.x()+x,offset.y()+y,1,1);
                }
            }
        }
        if (ink.isEmpty()) return {};
        auto cropped=mask.copy(ink);
        if (ink.width()<=MaxTexture && ink.height()<=MaxTexture) return cropped;
        const auto fit=ink.size().scaled(MaxTexture,MaxTexture,Qt::KeepAspectRatio).expandedTo({1,1});
        return cropped.scaled(fit,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    }
    void addPaint() {
        if (drawing) return;
        checkpoint();
        brushpreview::swatches(paper,size().boundedTo(paper.size),secondary);
        update();changed();
    }
    void clear() {
        if (!canClear()) return;
        checkpoint();
        paper.tiles.clear();serial=0;
        update();changed();
    }
    void undo() {
        if (!canUndo()) return;
        auto page=history.takeLast();
        paper=std::move(page.ink);
        serial=page.serial;
        update();changed();
    }
    void configure(Preset value,QColor a,QColor b,int bg) {
        preset=std::move(value);primary=a;secondary=b;background=bg;
        dirty=true;
        update();
    }
};

QHBoxLayout *line(QVBoxLayout *box) {
    auto *row=new QHBoxLayout;row->setSpacing(6);box->addLayout(row);return row;
}
QLabel *heading(QBoxLayout *row,QString title) {
    auto *label=new QLabel(title);label->setProperty("subhead",true);
    row->addWidget(label);return label;
}
QPushButton *button(QBoxLayout *row,QString name,QString text,QString hint={}) {
    auto *b=new QPushButton(text);
    b->setAutoDefault(false);b->setObjectName(name);b->setToolTip(hint);
    b->setCursor(Qt::PointingHandCursor);row->addWidget(b);
    return b;
}
QFrame *panel(QBoxLayout *row,int width) {
    auto *f=new QFrame;f->setObjectName("brushPanel");f->setFixedWidth(width);
    row->addWidget(f);return f;
}
QLabel *help(QVBoxLayout *box,QString text) {
    auto *info=new QLabel(text);
    info->setStyleSheet(ui::style("color:@muted;"));info->setWordWrap(true);
    box->addWidget(info);return info;
}
QVBoxLayout *stackBox(QStackedLayout *stack) {
    auto *widget=new QWidget;
    auto *box=new QVBoxLayout(widget);
    box->setContentsMargins(0,0,0,0);box->setSpacing(7);
    stack->addWidget(widget);
    return box;
}
int dynamicsLanding(const StampDynamics &settings) {
    if (settings.count>1 || settings.scatter) return 0;
    if (settings.compression || settings.stretch || settings.shift || settings.rotationRoll) return 4;
    if (settings.flow!=BrushResponse{}) return 3;
    if (settings.opacity!=BrushResponse{}) return 2;
    if (settings.size!=StampDynamics{}.size) return 1;
    if (settings.gradation || settings.bleed) return 4;
    return 0;
}

class Studio final : public QDialog {
    const Preset initial;
    const double globalExponent;
    QColor primary,secondary;
    QVector<Preset> stock;
    BrushLibrary catalog,prior;
    int activeIndex=-1;
    bool syncing=false,readOnly=false;
    QVector<std::function<void()>> fields;
    BrushList *library;
    QLineEdit *search;
    QComboBox *category;
    QPushButton *manage,*organize,*packButton;
    QLineEdit *name;
    QComboBox *paper;
    QCheckBox *showPaint;
    QComboBox *mixingTool=nullptr;
    QLabel *previewHeading;
    QLabel *saveScope=nullptr,*conversion=nullptr,*mixHint=nullptr;
    QCheckBox *mixBoth=nullptr;
    QSpinBox *mixAmount=nullptr;
    QWidget *linkedMix=nullptr;
    Page *preview,*sketch;
    QLabel *info,*title;
    QPushButton *create,*save,*remove,*copy,*addPaint,*apply;
    QVector<QPushButton *> sketchButtons;
    QTimer thumbnailTimer;
    QTabWidget *tabs;
    QComboBox *secondaryPreset;
    QComboBox *stampTarget;
    QComboBox *dynamicsSection;
    void syncSecondaryPreset() {
        const QSignalBlocker hold(secondaryPreset);
        const auto &stamp=current.brush.dual.secondary;
        int match=-1;
        for (int i=0;i<catalog.entries.size();++i) {
            if (stamp==static_cast<const BrushStamp &>(at(i).brush)) {match=i;break;}
        }
        secondaryPreset->setCurrentIndex(match);
    }
    void status(QString message,bool warn=false) {
        syncScope();
        info->setStyleSheet(ui::style(warn ? "color:@danger;" : "color:@muted;"));
        info->setText(message);
        info->setToolTip(message.toHtmlEscaped());
    }
    void syncScope() {
        if (!saveScope) return;
        const bool modified=current.draft || current!=(activeIndex<0 ? initial : at(activeIndex));
        const bool staged=catalog!=prior;
        QStringList parts;
        if (modified) parts<<(current.draft ? "New preset" : "Preset edited");
        if (staged) parts<<"Library staged";
        saveScope->setText(parts.join("  ·  "));
        saveScope->setVisible(modified || staged);
        saveScope->setToolTip("Apply uses the current settings and saves staged library changes. Save copy or Update stages a preset.");
        const auto note=activeIndex>=0 ? catalog.entries.at(activeIndex).conversionWarning : QString{};
        conversion->setVisible(!note.isEmpty());
        conversion->setText(note);
    }
    void showSample(Preset sample) {
        const bool smudge=mixingTool && mixingTool->currentIndex()==1;
        if (smudge) sample.brush=sample.brush.smudger();
        preview->configure(sample,smudge ? QColor(Qt::white) : primary,secondary,paper->currentIndex());
    }
    // Preview only on the sample. A draft must never clamp another control
    // or change which brush a sketchpad stroke uses before the gesture ends.
    template<class T> void previewNumber(QAbstractSpinBox *spin,T &property,BrushResponse *range=nullptr) {
        penPreview(spin,[this,&property,range](double value){
            Preset sample;
            {
                QScopedValueRollback<T> draft(property,static_cast<T>(qRound(value)));
                if (range) {
                    QScopedValueRollback<BrushResponse> hold(*range);
                    range->minimum=std::min(value,range->minimum);
                    range->maximum=std::max(value,range->maximum);
                    range->base=std::clamp(range->base,range->minimum,range->maximum);
                    sample=current;
                } else sample=current;
            }
            showSample(sample);
        },[this]{showSample(current);});
    }
    void updatePages() {
        syncScope();
        const bool smudge=mixingTool && mixingTool->currentIndex()==1;
        previewHeading->setText(smudge ? "SMUDGE PREVIEW" : "STROKE PREVIEW");
        const bool linked=!smudge && (tabs->currentIndex()==3 || tabs->currentIndex()==4);
        const bool mixing=smudge || current.brush.wetActive() || linked;
        if (linkedMix) {
            linkedMix->setVisible(linked);
            const auto &b=current.brush;
            const QSignalBlocker block(mixAmount);
            mixAmount->setValue(qRound(b.wet.wetness));
            mixBoth->setChecked(b.wetWithDual);
            mixBoth->setEnabled(b.dual.enabled && b.wet.wetness>0);
            mixHint->setText(!b.dual.enabled ? "One tip · Enable Dual Brush for two tips" :
                !b.wet.wetness ? "Two tips · Raise Wetness to pick up paint" :
                b.wetWithDual ? "Two tips · Both pick up paint" : "Two tips · Dry until Mix both tips is on");
        }
        showPaint->setVisible(mixing);
        addPaint->setVisible(mixing);
        preview->paintBehind=mixing && showPaint->isChecked();
        if (current.brush.dual.enabled) syncSecondaryPreset();
        if (activeIndex>=0) thumbnailTimer.start(75);
        auto sample=current;
        if (smudge) sample.brush=current.brush.smudger();
        for (auto *board : {preview,sketch})
            board->configure(sample,smudge ? QColor(Qt::white) : primary,secondary,paper->currentIndex());
    }
    bool user() const {return activeIndex>=0 && !catalog.entries.at(activeIndex).builtIn;}
    const Preset &at(int index) const {return catalog.entries.at(index).preset;}
    QString uniqueName(QString desired,int skip=-1) const {return catalog.uniqueName(desired,skip);}
    QString folder() const {return category->currentData().toString();}
    enum Scope { All, Favorites, Recent, BuiltIn, Custom, Unfiled, Warnings, FirstFolder };
    void headingAndActions() {
        syncScope();
        const QString text=name->text().trimmed();
        title->setText(title->fontMetrics().elidedText(text.isEmpty() ? "Untitled" : text,Qt::ElideRight,title->width()));
        const bool room=catalog.customCount()<MaxLibraryBrushes;
        create->setEnabled(!readOnly && room);
        create->setToolTip(readOnly ? "The brush library could not be read." :
                           room ? "Start with a clean round brush" : "Remove a custom preset to make room for a new brush.");
        const bool drafts=std::any_of(catalog.entries.cbegin(),catalog.entries.cend(),[](const auto &e){return e.preset.draft;});
        apply->setText(drafts || catalog!=prior ? "Save and apply" : "Apply");
        apply->setToolTip(drafts ? "Save all new brushes and use the selected brush" : "Use the selected brush and keep library changes");
        remove->setText(current.draft ? "Discard brush" : "Remove preset");
        save->setVisible(!current.draft && user());
        save->setEnabled(!readOnly && !text.isEmpty() && user());
        remove->setEnabled(!readOnly && user());
        copy->setEnabled(!readOnly && room);
        organize->setEnabled(!readOnly && activeIndex>=0);
        const auto destination=activeIndex>=0 ? catalog.entries.at(activeIndex).folder : QString();
        organize->setToolTip(destination.isEmpty() ? "Move this brush to a folder" : "Folder · "+destination);
    }
    void refresh(bool reloadName=false) {
        QScopedValueRollback<bool> block(syncing,true);
        for (const auto &show : std::as_const(fields)) show();
        if (reloadName || !current.draft) name->setText(current.brush.name);
        headingAndActions();
        updatePages();
    }
    void scopes(const QString &selected={}) {
        const QSignalBlocker block(category);
        category->clear();
        category->addItems({"All brushes","Favorites","Recent","Built-in","My brushes","Unfiled","Conversion warnings"});
        for (const auto &label:std::as_const(catalog.folders)) category->addItem("▸  "+label,label);
        if (!selected.isEmpty()) category->setCurrentIndex(category->findData(selected));
        manage->setEnabled(!readOnly && !selected.isEmpty());
    }
    void filterList() {
        const QSignalBlocker block(library);
        const auto query=search->text().trimmed();
        const int scope=category->currentIndex();
        library->clear();
        QVector<int> matched;
        for (int i=0;i<catalog.entries.size();++i) {
            const auto &entry=catalog.entries.at(i);
            if ((scope==Favorites && !entry.favorite) || (scope==Recent && !entry.recent) ||
                (scope==Warnings && entry.conversionWarning.isEmpty()) ||
                (scope==BuiltIn && !entry.builtIn) || (scope==Custom && entry.builtIn) ||
                (scope==Unfiled && !entry.folder.isEmpty()) || (scope>=FirstFolder && entry.folder!=folder())) continue;
            const auto &brush=entry.preset.brush;
            QString tags=entry.folder+" "+brush.name;
            if (brush.dual.enabled) tags+=" dual";
            if (brush.wetActive()) tags+=" wet";
            if (!brush.grain.isNull()) tags+=" grain";
            if (!brush.tip.isNull()) tags+=" texture";
            if (!tags.contains(query,Qt::CaseInsensitive)) continue;
            matched.append(i);
        }
        if (scope==Recent) std::sort(matched.begin(),matched.end(),[this](int a,int b){
            return catalog.entries.at(a).recent<catalog.entries.at(b).recent;
        });
        library->reorderable=scope!=Recent;
        library->emptyMessage=!query.isEmpty() ? "No matching brushes" :
            scope==Favorites ? "Click the star beside a brush to add it here." :
            scope==Recent ? "Brushes appear here after you apply them." :
            "Create a brush here or move one from All brushes.";
        for (int i:std::as_const(matched)) {
            const auto &entry=catalog.entries.at(i);
            const auto &p=i==activeIndex && current.draft ? current : entry.preset;
            auto *item=new QListWidgetItem((entry.conversionWarning.isEmpty()?QString():QString("⚠  "))+p.brush.name,library);
            item->setData(BrushList::Index,i);
            item->setData(BrushList::Star,entry.favorite);
            item->setData(BrushList::Custom,!entry.builtIn);
            item->setData(BrushList::Width,i==activeIndex ? current.width : p.width);
            item->setToolTip((entry.folder.isEmpty() ? (entry.builtIn ? QString("Built-in") : QString("My brushes")) :
                              entry.folder)+"   ·   "+p.brush.name.toHtmlEscaped()+"\n"+
                              (entry.conversionWarning.isEmpty() ? QString("Drag the sample to scroll · Tap the star to favorite")+
                               (library->reorderable ? QString(" · Drag the dots to reorder") : QString()) : entry.conversionWarning));
            if (i==activeIndex) library->setCurrentItem(item);
        }
        if (auto *item=library->currentItem()) library->scrollToItem(item);
        manage->setEnabled(!readOnly && scope>=FirstFolder);
        packButton->setEnabled(!matched.isEmpty() && matched.size()<=MaxPackPresets);
        packButton->setToolTip(matched.size()>MaxPackPresets ? "Filter the list to 128 brushes or fewer" :
            QString("Export the %1 visible brushes as a pack, in this order").arg(matched.size()));
        library->viewport()->update();
    }
    void rebuildPickers() {
        const QSignalBlocker hold(secondaryPreset);
        secondaryPreset->clear();
        for (const auto &item:std::as_const(catalog.entries)) secondaryPreset->addItem(item.preset.brush.name);
        syncSecondaryPreset();
        library->previews.clear();
        filterList();
    }
    void showLibrary(int index,bool reveal=false) {
        activeIndex=index;
        if (reveal) {
            const QSignalBlocker hold(search);
            search->clear();
            scopes(index<0 ? QString() : catalog.entries.at(index).folder);
        }
        rebuildPickers();
        refresh(true);
    }
    void changeFavorite(int index) {
        if (readOnly || index<0) return;
        auto &e=catalog.entries[index];
        e.favorite=!e.favorite;
        if (category->currentIndex()==Favorites) filterList();
        else for (int i=0;i<library->count();++i) {
            auto *item=library->item(i);
            if (item->data(BrushList::Index).toInt()==index) item->setData(BrushList::Star,e.favorite);
        }
        status(e.favorite ? "Added to Favorites. Apply keeps library changes." : "Removed from Favorites.");
    }
    void moveEntry(int from,int before) {
        if (readOnly || from<0 || from>=catalog.entries.size() || before<0 || before>catalog.entries.size()) return;
        const int to=before>from ? before-1 : before;
        if (from==to) return;
        catalog.entries.move(from,to);
        if (activeIndex==from) activeIndex=to;
        else if (activeIndex>from && activeIndex<=to) --activeIndex;
        else if (activeIndex<from && activeIndex>=to) ++activeIndex;
        rebuildPickers();
        status("Brush order changed. Apply keeps the new order.");
    }
    void newFolder(int index=-1) {
        if (readOnly) return;
        if (catalog.folders.size()>=MaxFolders) return status("The library already has 128 folders.",true);
        bool ok=false;
        auto label=penPrompt(this,"New brush folder","Folder name",QLineEdit::Normal,
                                         catalog.uniqueFolder("New folder"),&ok).trimmed();
        if (!ok || label.isEmpty()) return;
        label=catalog.uniqueFolder(label);
        catalog.folders.append(label);
        if (index>=0) catalog.entries[index].folder=label;
        scopes(label);
        search->clear();
        filterList();
        headingAndActions();
        status("Folder created. Choose All brushes to move more brushes here.");
    }
    void manageFolder() {
        const auto old=folder();
        if (readOnly || old.isEmpty()) return;
        QMenu menu(this);
        auto *rename=menu.addAction("Rename folder…");
        auto *erase=menu.addAction("Remove folder and keep brushes");
        auto *choice=menu.exec(manage->mapToGlobal(QPoint(0,manage->height())));
        if (!choice) return;
        QString next;
        if (choice==rename) {
            bool ok=false;
            next=penPrompt(this,"Rename brush folder","Folder name",QLineEdit::Normal,old,&ok).trimmed();
            if (!ok || next.isEmpty()) return;
        } else if (choice!=erase) return;
        if (!catalog.renameFolder(old,next)) return status("Choose a different folder name, up to 80 characters.",true);
        scopes(next);
        filterList();
        headingAndActions();
        status(next.isEmpty() ? "Folder removed. Its brushes are now unfiled." : "Folder renamed.");
    }
    void organizeMenu(int index,QPoint position) {
        if (readOnly || index<0) return;
        const auto &entry=catalog.entries.at(index);
        QMenu menu(this);
        auto *favorite=menu.addAction(entry.favorite ? "Remove from Favorites" : "Add to Favorites");
        menu.addSeparator();
        auto *add=menu.addAction("Move to new folder…");
        auto *unfiled=menu.addAction("Unfiled");
        unfiled->setCheckable(true);unfiled->setChecked(entry.folder.isEmpty());
        for (const auto &label:std::as_const(catalog.folders)) {
            auto *action=menu.addAction(QString(label).replace("&","&&"));
            action->setData(label);
            action->setCheckable(true);
            action->setChecked(entry.folder==label);
        }
        auto *choice=menu.exec(position);
        if (!choice) return;
        if (choice==favorite) return changeFavorite(index);
        if (choice==add) return newFolder(index);
        catalog.entries[index].folder=choice->data().toString();
        filterList();
        headingAndActions();
        status(choice==unfiled ? "Brush moved to Unfiled." : "Brush moved to "+choice->data().toString()+".");
    }
    // Drafts follow edits immediately. Existing presets require Update.
    void stageDraft() {
        if (!current.draft || !user()) return;
        current.brush.name=uniqueName(name->text(),activeIndex);
        catalog.entries[activeIndex].preset=current;
        if (auto *item=library->currentItem();item && item->data(BrushList::Index).toInt()==activeIndex)
            item->setText(current.brush.name);
        library->invalidate(activeIndex);
        secondaryPreset->setItemText(activeIndex,current.brush.name);
    }
    void newBrush() {
        if (readOnly || catalog.customCount()>=MaxLibraryBrushes) return status(create->toolTip(),true);
        stageDraft();
        current=Preset{};
        current.draft=true;
        current.brush.name=uniqueName("My brush");
        catalog.entries.append({current,false,folder()});
        stampTarget->setCurrentIndex(0);
        dynamicsSection->setCurrentIndex(0);
        tabs->setCurrentIndex(0);
        showLibrary(catalog.entries.size()-1,true);
        name->setFocus();
        name->selectAll();
        status("Name your brush and try it on the sketchpad. Save and apply keeps all new brushes.");
    }
    void storePreset(bool duplicate) {
        const bool replace=user() && !duplicate;
        if (readOnly || (!replace && catalog.customCount()>=MaxLibraryBrushes)) return;
        stageDraft();
        current.brush.name=uniqueName(name->text(),replace ? activeIndex : -1);
        if (replace) catalog.entries[activeIndex].preset=current;
        else catalog.entries.append({current,false,folder()});
        showLibrary(replace ? activeIndex : catalog.entries.size()-1,true);
        status("Apply your changes to keep this preset for all projects.");
        if (duplicate) {name->setFocus();name->selectAll();}
    }
    void importFile(const QString &path,bool review=true) {
        if (path.isEmpty()) return;
        const auto ext=QFileInfo(path).suffix().toLower();
        if (ext=="celbrushes" || ext=="abr") {
            if (readOnly) return status("The library could not be read. No brushes were imported.",true);
            QString error;
            QStringList notes;
            const auto pack=importBrushPack(this,path,MaxLibraryBrushes-catalog.customCount(),brushpreview::thumbnail,error,review,&notes);
            if (!pack) {
                if (!error.isEmpty()) status(error,true);
                return;
            }
            stageDraft();
            const auto first=catalog.appendPack(*pack,error);
            if (first<0) return status(error,true);
            for (int i=0;i<notes.size();++i) catalog.entries[first+i].conversionWarning=notes.at(i);
            current=at(first);
            stampTarget->setCurrentIndex(0);
            dynamicsSection->setCurrentIndex(dynamicsLanding(current.brush.dynamics));
            tabs->setCurrentIndex(0);
            showLibrary(first,true);
            status(QString("%1 brushes in %2. Apply keeps the folder and activates the selected brush.")
                .arg(pack->presets.size()).arg(folder()));
            return;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size()>maxFile)
            return status("Choose a readable brush file under 2 MiB.",true);
        const auto data=QJsonDocument::fromJson(file.read(maxFile+1)).object();
        auto value=decodePreset(data);
        if (!value && !data.contains("format")) {
            if (auto brush=decodeBrush(data))
                value=Preset{*brush,std::clamp<double>(current.width,brush->minSize,brush->maxSize),current.strength};
        }
        if (!value) return status("This file does not contain a supported brush.",true);
        stageDraft();
        current=*value;
        current.brush.name=uniqueName(current.brush.name);
        showLibrary(-1);
        status("Imported. Choose Save as new to add this brush to the library.");
    }
    void exportPreset(bool collection) {
        QString error;
        QString stem=current.brush.name;
        QByteArray data;
        if (collection) {
            stageDraft();
            stem=folder().isEmpty() ? category->currentText() : folder();
            BrushPack pack{stem,{}};
            for (int i=0;i<library->count();++i) {
                const int index=library->item(i)->data(BrushList::Index).toInt();
                pack.presets.append(index==activeIndex ? current : at(index));
            }
            data=encodePack(pack,error);
            if (!error.isEmpty()) return status(error,true);
        } else data=QJsonDocument(encodePreset(current)).toJson(QJsonDocument::Compact);
        if (exportBrushFile(this,stem,collection,data,error))
            status(collection ? QString("Exported %1 brushes with their textures.").arg(library->count()) :
                   "Brush exported with its textures.");
        else if (!error.isEmpty()) status(error,true);
    }
    void libraryPanel(QBoxLayout *main) {
        auto *box=new QVBoxLayout(panel(main,268));
        box->setSpacing(7);
        auto *top=line(box);
        heading(top,"BRUSH LIBRARY");
        top->addStretch();
        create=button(top,"brushNew","+ New brush");
        connect(create,&QPushButton::clicked,this,[this]{newBrush();});
        search=new QLineEdit;
        penText(search);
        search->setObjectName("brushSearch");
        search->setAccessibleName("Search brushes");
        search->setPlaceholderText("Search brushes");
        search->setClearButtonEnabled(true);
        box->addWidget(search);
        auto *scope=line(box);
        category=new QComboBox;
        category->setObjectName("brushCategory");
        category->setAccessibleName("Brush collection");
        category->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        scope->addWidget(category,1);
        auto *newGroup=button(scope,"brushNewFolder","+","New brush folder");
        newGroup->setAccessibleName("New brush folder");
        newGroup->setEnabled(!readOnly);
        manage=button(scope,"brushManageFolder","•••","Rename or remove this folder");
        manage->setAccessibleName("Manage brush folder");
        for (auto *b:{newGroup,manage}) b->setFixedWidth(33);
        scopes();
        connect(newGroup,&QPushButton::clicked,this,[this]{newFolder();});
        connect(manage,&QPushButton::clicked,this,[this]{manageFolder();});
        connect(search,&QLineEdit::textChanged,this,[this]{filterList();});
        connect(category,&QComboBox::currentIndexChanged,this,[this]{filterList();});
        library=new BrushList;
        library->editable=!readOnly;
        library->render=[this](int i){return brushpreview::thumbnail(i==activeIndex ? current : at(i));};
        library->favorite=[this](int i){changeFavorite(i);};
        library->reorder=[this](int from,int before){moveEntry(from,before);};
        library->importFile=[this](const QString &path){importFile(path);};
        library->menu=[this](int i,QPoint point){organizeMenu(i,point);};
        thumbnailTimer.setSingleShot(true);
        connect(&thumbnailTimer,&QTimer::timeout,this,[this]{
            if (activeIndex<0) return;
            if (auto *item=library->currentItem()) item->setData(BrushList::Width,current.width);
            library->invalidate(activeIndex);
        });
        box->addWidget(library,1);
        conversion=help(box,{});
        conversion->setObjectName("brushConversion");
        conversion->setStyleSheet(ui::style("color:@playhead;font-size:11px;"));
        conversion->hide();
        name=new QLineEdit;name->setObjectName("brushName");name->setMaxLength(80);
        penText(name);
        name->setAccessibleName("Preset name");
        name->setPlaceholderText("Preset name");
        box->addWidget(name);
        auto *actions=line(box);
        save=button(actions,"brushSave","Update","Stage changes to this custom preset until Apply");
        auto *more=line(box);
        organize=button(more,"brushOrganize","Move to…");
        remove=button(more,"brushDelete","Remove preset","Built-in brushes cannot be removed");
        connect(organize,&QPushButton::clicked,this,[this]{
            organizeMenu(activeIndex,organize->mapToGlobal(QPoint(0,organize->height())));
        });
        auto *exchange=line(box);
        auto *load=button(exchange,"brushImport","Import…","Import a brush, pack or Photoshop ABR");
        auto *write=button(exchange,"brushExport","Export…","Export this brush");
        packButton=button(exchange,"brushExportPack","Export pack…");
        packButton->setAccessibleName("Export visible brushes as a pack");
        connect(load,&QPushButton::clicked,this,[this]{
            importFile(QFileDialog::getOpenFileName(this,"Import brushes",{},
                "Brushes (*.celbrush *.celbrushes *.abr *.ABR *.json);;Pluto pack (*.celbrushes);;Photoshop brushes (*.abr *.ABR);;Pluto brush (*.celbrush *.json)"));
        });
        connect(write,&QPushButton::clicked,this,[this]{exportPreset(false);});
        connect(packButton,&QPushButton::clicked,this,[this]{exportPreset(true);});
        connect(library,&QListWidget::currentItemChanged,this,[this](QListWidgetItem *next,QListWidgetItem *previous){
            if (syncing || !next) return;
            const int i=next->data(BrushList::Index).toInt();
            if (i==activeIndex) return;
            stageDraft();
            if (previous && activeIndex>=0) {
                previous->setData(BrushList::Width,at(activeIndex).width);
                previous->setText((catalog.entries.at(activeIndex).conversionWarning.isEmpty()?QString():QString("⚠  "))+at(activeIndex).brush.name);
            }
            library->invalidate(activeIndex);
            activeIndex=i;
            stampTarget->setCurrentIndex(0);
            current=at(i);
            dynamicsSection->setCurrentIndex(dynamicsLanding(current.brush.dynamics));
            if (current.brush.dual.enabled) tabs->setCurrentIndex(4);
            else if (current.brush.wetActive()) tabs->setCurrentIndex(3);
            else if (current.brush.dynamics!=StampDynamics{}) tabs->setCurrentIndex(5);
            refresh(true);
            status(current.draft ? "Save and apply keeps all new brushes." :
                user() ? "Use Update to save changes to this preset." :
                "Choose Save copy to keep an edited copy of this brush.");
        });
        connect(name,&QLineEdit::textChanged,this,[this](const QString &value){
            if (syncing) return;
            if (!value.trimmed().isEmpty()) current.brush.name=value.trimmed();
            if (current.draft && library->currentItem())
                library->currentItem()->setText(value.trimmed().isEmpty() ? "Untitled" : value.trimmed());
            headingAndActions();
        });
        connect(save,&QPushButton::clicked,this,[this]{storePreset(false);});
        connect(remove,&QPushButton::clicked,this,[this]{
            if (!user() || readOnly) return;
            catalog.entries.removeAt(activeIndex);
            if (current.draft) current=initial;
            showLibrary(-1);
            status("Removed from the list. Discard cancels all library changes.");
        });
    }
    void number(QVBoxLayout *box,QString id,QString label,double &n,int low,int high,QString units="%",BrushResponse *range=nullptr) {
        auto *slider=new QSlider(Qt::Horizontal);
        slider->setRange(low,high);slider->setAccessibleName(label);slider->setObjectName(id+"Slider");
        auto *spin=new QDoubleSpinBox;spin->setObjectName(id);spin->setAccessibleName(label);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setRange(low,high);spin->setDecimals(0);spin->setSuffix(units);
        spin->setKeyboardTracking(false);
        box->addWidget(penRow(label,spin,slider,&n==&current.width));
        previewNumber(spin,n,range);
        connect(slider,&QSlider::valueChanged,this,[this,spin](int v){if (!syncing) spin->setValue(v);});
        connect(spin,&QDoubleSpinBox::valueChanged,this,[this,slider,&n,range](double v){
            if (syncing) return;
            n=v;
            QSignalBlocker hold(slider);slider->setValue(qRound(v));
            if (range) {
                // Honor the edited value and move the other handles only
                // when necessary to keep minimum <= base <= maximum.
                range->minimum=std::min(v,range->minimum);
                range->maximum=std::max(v,range->maximum);
                range->base=std::clamp(range->base,range->minimum,range->maximum);
                refresh();
                return;
            }
            const auto &dual=current.brush.dual.secondary;
            if (&n==&current.brush.light || &n==&current.brush.medium || &n==&current.brush.firm ||
                &n==&current.brush.brightness || &n==&current.brush.contrast ||
                &n==&dual.brightness || &n==&dual.contrast) refresh();
            else updatePages();
        });
        fields.append([this,&n,slider,spin]{
            if (&n==&current.width) {
                slider->setRange(current.brush.minSize,current.brush.maxSize);
                spin->setRange(current.brush.minSize,current.brush.maxSize);
            }
            spin->setValue(n);
            slider->setValue(qRound(n));
        });
    }
    void sizeLimits(QVBoxLayout *box) {
        auto *toggle=button(box,"brushSizeLimits",{},"Edit the brush size range in pixels. Pressure is set in Dynamics.");
        toggle->setAccessibleName("Brush size limits");
        toggle->setCheckable(true);
        toggle->setMinimumHeight(36);
        auto *limits=new QWidget;
        auto *rows=new QVBoxLayout(limits);
        rows->setContentsMargins(0,0,0,0);
        limits->hide();
        box->addWidget(limits);
        auto caption=[this,toggle]{
            toggle->setText(QString("%1  Size limits    %2 – %3 px").arg(toggle->isChecked() ? "▾" : "▸")
                .arg(current.brush.minSize).arg(current.brush.maxSize));
        };
        fields.append(caption);
        connect(toggle,&QPushButton::toggled,this,[limits,caption](bool open){limits->setVisible(open);caption();});
        auto limit=[&](bool lower) {
            auto *spin=new QSpinBox;
            spin->setObjectName(lower ? "brushMinSize" : "brushMaxSize");
            spin->setAccessibleName(lower ? "Minimum brush size" : "Maximum brush size");
            spin->setToolTip(QString("Set a limit from 1 to %1 px. Pressure is set in Dynamics.").arg(MaxBrushSize));
            spin->setRange(1,MaxBrushSize);
            spin->setSuffix(" px");
            spin->setKeyboardTracking(false);
            rows->addWidget(penRow(lower ? "Minimum size" : "Maximum size",spin,nullptr,true));
            auto setLimit=[lower](Preset &preset,int value) {
                auto &b=preset.brush;
                // Preserve the limit the artist just edited, even when it
                // crosses the opposite handle. Equal limits pin the width.
                b.minSize=lower ? value : std::min(value,b.minSize);
                b.maxSize=lower ? std::max(value,b.maxSize) : value;
                preset.width=std::clamp<double>(preset.width,b.minSize,b.maxSize);
            };
            penPreview(spin,[this,setLimit](double value){
                auto sample=current;
                setLimit(sample,qRound(value));
                showSample(sample);
            },[this]{showSample(current);});
            connect(spin,&QSpinBox::valueChanged,this,[this,setLimit](int value) {
                if (syncing) return;
                setLimit(current,value);
                refresh();
            });
            fields.append([this,spin,lower] {
                spin->setValue(lower ? current.brush.minSize : current.brush.maxSize);
            });
        };
        limit(true);
        limit(false);
    }
    QCheckBox *toggle(QBoxLayout *row,QString id,QString label,bool &value) {
        auto *box=new QCheckBox(label);
        box->setObjectName(id);row->addWidget(box);
        connect(box,&QCheckBox::clicked,this,[this,&value](bool on){
            if (syncing) return;
            value=on;refresh();
        });
        fields.append([&value,box]{box->setChecked(value);});
        return box;
    }
    QVBoxLayout *page(QString label) {
        auto *widget=new QWidget;
        auto *box=new QVBoxLayout(widget);
        // Leave the right edge clear of macOS overlay scroll bars.
        box->setContentsMargins(5,12,13,6);box->setSpacing(7);
        auto *scroll=new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidgetResizable(true);scroll->setWidget(widget);
        tabs->addTab(scroll,label);
        return box;
    }
    QComboBox *texture(QVBoxLayout *box,BrushStamp &b,bool isTip,QString id) {
        auto &image=isTip ? b.tip : b.grain;
        auto *row=line(box);
        auto *tile=new QLabel;
        tile->setObjectName(id+"Thumbnail");tile->setFixedSize(100,90);
        tile->setAlignment(Qt::AlignCenter);
        tile->setStyleSheet(ui::style("border:1px solid @line;border-radius:5px;background:@well;"));
        row->addWidget(tile);
        auto *source=new QVBoxLayout;row->addLayout(source,1);
        heading(source,isTip ? "BRUSH TIP" : "GRAIN SOURCE");
        auto *select=new QComboBox;
        select->setObjectName(id+"Texture");
        select->setAccessibleName(isTip ? "Tip texture" : "Grain texture");
        select->addItem(isTip ? "Round" : "None",QVariant::fromValue(QImage{}));
        const int rectangle=isTip ? select->count() : -1;
        if (isTip) select->addItem("Rectangle",rectangleTip());
        for (const auto &p : std::as_const(stock)) {
            const auto &map=isTip ? p.brush.tip : p.brush.grain;
            if (!map.isNull() && select->findData(map)<0) select->addItem(p.brush.name,map);
        }
        source->addWidget(select);
        auto *import=button(source,id+"Import","Load image…","White paints. Black leaves the paper visible.");
        auto *capture=button(source,id+"Sketch",isTip ? "Use sketch as tip" : "Use sketch as grain",
                             "Draw on the sketchpad first. The opacity of your marks becomes the texture.");
        sketchButtons.append(capture);
        capture->setEnabled(sketch->canClear());
        connect(capture,&QPushButton::clicked,this,[this,&image,&b,isTip]{
            auto mask=sketch->sketchTexture();
            if (mask.isNull()) return status("Draw a visible mark on the sketchpad first.",true);
            image=std::move(mask);
            if (isTip) b.invertTip=b.flipTipX=b.flipTipY=false;
            else b.invertGrain=b.flipGrainX=b.flipGrainY=false;
            refresh();
            status(QString("Captured a %1 × %2 px %3. Clear the sketchpad to test it.")
                .arg(image.width()).arg(image.height()).arg(isTip ? "tip" : "grain"));
        });
        auto *flags=line(box);
        auto *invert=toggle(flags,id+"Invert","Invert",isTip ? b.invertTip : b.invertGrain);
        auto *flipX=toggle(flags,id+"FlipX","Flip X",isTip ? b.flipTipX : b.flipGrainX);
        auto *flipY=toggle(flags,id+"FlipY","Flip Y",isTip ? b.flipTipY : b.flipGrainY);
        const int stockCount=select->count();
        fields.append([&b,select,tile,isTip,&image,stockCount,invert,flipX,flipY,rectangle]{
            int index=select->findData(image);
            if (index<0) {
                if (select->count()>stockCount) select->removeItem(stockCount);
                index=select->count();select->addItem("Custom",image);
            }
            select->setCurrentIndex(index);
            // Flipping a solid tip does nothing and inverting it paints nothing.
            for (auto *flag : {invert,flipX,flipY})
                flag->setEnabled(!image.isNull() && (index!=rectangle || flag->isChecked()));
            QPixmap map(90,80);map.fill(QColor(ui::well));
            QPainter p(&map);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setRenderHint(QPainter::Antialiasing);
            if (image.isNull()) {
                if (isTip) {
                    p.setPen(Qt::NoPen);p.setBrush(Qt::white);p.drawEllipse(QPointF(45,40),34,34);
                } else {
                    p.setPen(QColor(ui::muted));p.drawText(map.rect(),Qt::AlignCenter,"No grain");
                }
            } else {
                const auto processed=brushTexture(b,isTip);
                const auto size=processed.size().scaled(map.size(),Qt::KeepAspectRatio);
                p.drawImage(QRect({(map.width()-size.width())/2,(map.height()-size.height())/2},size),processed);
            }
            p.end();
            tile->setPixmap(map);
        });
        connect(select,&QComboBox::currentIndexChanged,this,[this,select,&image,&b,rectangle](int index){
            if (syncing || index<0) return;
            if (index==rectangle) b.invertTip=b.flipTipX=b.flipTipY=false;
            image=select->itemData(index).value<QImage>();refresh();
        });
        connect(import,&QPushButton::clicked,this,[this,&image,isTip]{
            const auto path=QFileDialog::getOpenFileName(this,isTip ? "Load tip" : "Load grain",{},
                "Images (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp);;All files (*)");
            if (path.isEmpty()) return;
            QString error;
            auto loaded=loadTexture(path,error);
            if (loaded.isNull()) return status(error,true);
            image=loaded;refresh();
            status(QString("Loaded a %1 × %2 px grayscale texture. White paints and black leaves gaps.").arg(image.width()).arg(image.height()));
        });
        return select;
    }
    void stampControls(QStackedLayout *tipStack,QStackedLayout *grainStack,QStackedLayout *dynamicsStack,BrushStamp &b,bool second) {
        const auto id=[second](QString name){
            if (!second) return name;
            name[0]=name.at(0).toUpper();
            return "dual"+name;
        };
        auto *tip=stackBox(tipStack);
        auto *tipSource=texture(tip,b,true,id("tip"));
        tip->addSpacing(6);
        heading(tip,"STAMP PLACEMENT");
        number(tip,id("brushSpacing"),"Spacing",b.spacing,1,200);
        number(tip,id("brushAngle"),"Angle",b.angle,-180,180,"°");
        number(tip,id("angleJitter"),"Angle jitter",b.rotationJitter,0,180,"°");
        toggle(tip,id("followStroke"),"Follow stroke direction",b.follow);
        tip->addSpacing(6);
        help(tip,"Draw on the sketchpad, then choose Use sketch as tip. Increase spacing for separate stamps.");
        tip->addStretch();

        auto *grain=stackBox(grainStack);
        texture(grain,b,false,id("grain"));
        auto *mode=new QComboBox;
        mode->setObjectName(id("grainMode"));mode->setAccessibleName("Grain movement");
        mode->addItems({"Paper   ·   Fixed to canvas","Stroke   ·   Moves with brush","Stamp   ·   Inside each tip"});
        grain->addWidget(mode);
        connect(mode,&QComboBox::currentIndexChanged,this,[this,&b](int n){
            if (!syncing && n>=0) { b.mode=GrainMode(n);refresh(); }
        });
        auto *movement=new QWidget;
        auto *range=new QVBoxLayout(movement);range->setContentsMargins(0,0,0,0);
        grain->addWidget(movement);
        number(range,id("grainMovement"),"Movement",b.movement,0,100);
        number(grain,id("grainScale"),"Scale",b.scale,5,500);
        number(grain,id("grainDepth"),"Depth",b.depth,0,100);
        number(grain,id("grainBrightness"),"Brightness",b.brightness,-100,100);
        number(grain,id("depthPressure"),"Pressure",b.depthPressure,-100,100);
        number(grain,id("depthTilt"),"Tilt",b.depthTilt,-100,100);
        number(grain,id("depthSpeed"),"Speed",b.depthSpeed,-100,100);
        number(grain,id("depthJitter"),"Depth jitter",b.depthJitter,0,100);
        number(grain,id("grainContrast"),"Contrast",b.contrast,-100,100);
        auto *note=help(grain,"");
        fields.append([&b,mode,movement,note]{
            const auto &value=b;
            mode->setCurrentIndex(int(value.mode));
            movement->setVisible(value.mode==GrainMode::Stroke);
            note->setText(value.grain.isNull() ? "Choose a grain texture to see these settings on your brush." :
                "Depth controls the texture’s influence. Set it to zero for a solid impression.");
        });
        grain->addStretch();

        auto &d=b.dynamics;
        auto *scatter=stackBox(dynamicsStack);
        heading(scatter,"STAMPS PER STEP");
        auto *steps=new QSlider(Qt::Horizontal);
        steps->setObjectName(id("stampCountSlider"));steps->setAccessibleName("Stamp count");
        steps->setRange(1,8);
        auto *count=new QSpinBox;
        count->setObjectName(id("stampCount"));count->setAccessibleName("Stamp count");
        count->setRange(1,8);count->setKeyboardTracking(false);
        count->setButtonSymbols(QAbstractSpinBox::NoButtons);
        scatter->addWidget(penRow("Count",count,steps));
        previewNumber(count,d.count);
        connect(steps,&QSlider::valueChanged,count,&QSpinBox::setValue);
        connect(count,&QSpinBox::valueChanged,steps,&QSlider::setValue);
        connect(count,&QSpinBox::valueChanged,this,[this,&d](int n) {
            if (!syncing) { d.count=n;updatePages(); }
        });
        number(scatter,id("countJitter"),"Count jitter",d.countJitter,0,100);
        help(scatter,"Jitter randomly reduces the count. Use Spacing on the Tip tab to move the steps farther apart.");
        scatter->addSpacing(5);
        heading(scatter,"SCATTER DIRECTION");
        auto *direction=new QComboBox;
        direction->setObjectName(id("scatterDirection"));direction->setAccessibleName("Scatter direction");
        direction->addItems({"Radial","Across stroke","Along stroke","Fixed angle"});
        scatter->addWidget(direction);
        number(scatter,id("scatter"),"Spread",d.scatter,0,300);
        auto *angle=new QWidget;
        auto *angleRow=new QVBoxLayout(angle);angleRow->setContentsMargins(0,0,0,0);
        number(angleRow,id("scatterAngle"),"Angle",d.scatterAngle,-180,180,"°");
        scatter->addWidget(angle);
        number(scatter,id("scatterPressure"),"Pressure",d.scatterPressure,-100,100);
        number(scatter,id("scatterTilt"),"Tilt",d.scatterTilt,-100,100);
        help(scatter,"Spread is a percentage of brush size. Positive values widen the scatter as pressure or tilt increases.");
        scatter->addStretch();
        fields.append([count,direction,angle,&d]{
            count->setValue(d.count);
            direction->setCurrentIndex(int(d.direction));
            angle->setVisible(d.direction==ScatterMode::Fixed);
        });
        connect(direction,&QComboBox::currentIndexChanged,this,[this,&d](int n) {
            if (!syncing && n>=0) {d.direction=ScatterMode(n);refresh();}
        });

        auto response=[&](BrushResponse &r,QString prefix,QString description) {
            auto *box=stackBox(dynamicsStack);
            heading(box,prefix.toUpper()+" RANGE");
            number(box,id(prefix+"Base"),"Base",r.base,0,100,"%",&r);
            number(box,id(prefix+"Minimum"),"Minimum",r.minimum,0,100,"%",&r);
            number(box,id(prefix+"Maximum"),"Maximum",r.maximum,0,100,"%",&r);
            number(box,id(prefix+"Jitter"),"Jitter",r.jitter,0,100);
            help(box,description);
            box->addSpacing(5);
            heading(box,"INPUT RESPONSE");
            number(box,id(prefix+"Pressure"),"Pressure",r.pressure,-100,100);
            number(box,id(prefix+"Tilt"),"Tilt",r.tilt,-100,100);
            number(box,id(prefix+"Speed"),"Speed",r.speed,-100,100);
            number(box,id(prefix+"Roll"),"Barrel roll",r.roll,-100,100);
            help(box,"Positive pressure tapers light strokes. Negative pressure tapers firm strokes. Tilt and roll need a compatible pen.");
            box->addStretch();
        };
        response(d.size,"size","Each stamp scales from the brush size above. Jitter varies its diameter within these limits.");
        response(d.opacity,"opacity","Opacity limits how much paint can build up in one stroke. Lift and draw again to layer more color.");
        response(d.flow,"flow","Flow sets the paint deposited by each stamp. Lower it for a gradual buildup where stamps overlap.");

        auto *shape=stackBox(dynamicsStack);
        heading(shape,"TIP GEOMETRY");
        auto *tipShape=new QComboBox;
        tipShape->setObjectName(id("tipShape"));
        tipShape->setAccessibleName("Tip shape");
        tipShape->setModel(tipSource->model());
        shape->addWidget(tipShape);
        connect(tipShape,&QComboBox::currentIndexChanged,this,[this,tipSource](int index){
            if (!syncing && index>=0) tipSource->setCurrentIndex(index);
        });
        fields.append([tipSource,tipShape]{tipShape->setCurrentIndex(tipSource->currentIndex());});
        number(shape,id("compression"),"Compression",d.compression,0,95);
        number(shape,id("stretch"),"Stretch",d.stretch,0,100);
        number(shape,id("shift"),"Shift",d.shift,-100,100);
        number(shape,id("rotationRoll"),"Barrel roll",d.rotationRoll,-100,100);
        help(shape,"Compression flattens the tip. Shift offsets its center across the narrow axis. Barrel roll turns the tip with the pen.");
        shape->addSpacing(5);
        heading(shape,"EDGES");
        number(shape,id("gradation"),"Gradation",d.gradation,0,100);
        number(shape,id("bleed"),"Bleed",d.bleed,0,100);
        help(shape,"Increase gradation for a softer edge. Bleed spreads ink beyond the tip.");
        shape->addStretch();
    }
    void dynamicsControls(QStackedLayout *stack) {
        auto *box=page("Dynamics");
        auto *row=line(box);
        dynamicsSection=new QComboBox;
        dynamicsSection->setObjectName("dynamicsSection");
        dynamicsSection->setAccessibleName("Dynamics section");
        dynamicsSection->addItems({"Scatter","Size","Opacity","Flow","Shape","Pressure curve"});
        auto *curve=stackBox(stack);
        auto *graph=new PressureCurve(current.brush);
        heading(curve,"THIS BRUSH");
        auto *compare=new QCheckBox(QString("Compare  ·  All brushes exponent %1").arg(globalExponent));
        compare->setObjectName("pressureCompare");
        compare->setToolTip("The dashed line includes the global pressure response. The solid line is this preset.");
        compare->setStyleSheet(ui::style("color:@playhead;"));
        curve->addWidget(compare);
        connect(compare,&QCheckBox::toggled,this,[this,graph](bool on){graph->compareWithGlobal(on,globalExponent);});
        curve->addWidget(graph);
        auto field=[&](QString id,QString caption) {
            auto *spin=new QDoubleSpinBox;
            spin->setObjectName(id);
            spin->setAccessibleName(caption);
            spin->setKeyboardTracking(false);
            spin->setDecimals(1);
            spin->setRange(0,100);
            spin->setSuffix("%");
            spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
            curve->addWidget(penRow(caption,spin));
            return spin;
        };
        auto *input=field("pressureInput","Pressure input");
        auto *output=field("pressureOutput","Pressure output");
        auto *drop=button(curve,"pressureDelete","Remove point","Remove selected pressure point");
        drop->setAccessibleName("Remove pressure point");
        auto *hint=help(curve,{});
        curve->addStretch();
        graph->selection=[=](QPointF p,bool interior,int count) {
            const QSignalBlocker a(input),b(output);
            input->setValue(100*p.x());input->setEnabled(interior);
            output->setValue(100*p.y());drop->setEnabled(interior);
            hint->setText(QString("%1 / %2 points · Click to add, drag to adjust. Both stamps share this response.")
                .arg(count).arg(Brush::MaxPressurePoints));
        };
        graph->changed=[this]{updatePages();};
        auto move=[=]{graph->movePoint({input->value()*.01,output->value()*.01});};
        connect(input,&QDoubleSpinBox::valueChanged,this,move);
        connect(output,&QDoubleSpinBox::valueChanged,this,move);
        connect(drop,&QPushButton::clicked,graph,&PressureCurve::removePoint);
        fields.append([graph]{graph->sync();});
        row->addWidget(dynamicsSection,1);
        auto *reset=button(row,"dynamicsReset","Reset section","Restore the defaults for this section of the selected stamp");
        box->addSpacing(4);
        box->addLayout(stack,1);
        auto switchPage=[this,stack]{
            const int section=dynamicsSection->currentIndex();
            stack->setCurrentIndex(section==5 ? 10 : stampTarget->currentIndex()*5+section);
            auto *scroll=qobject_cast<QScrollArea *>(tabs->widget(5));
            scroll->verticalScrollBar()->setValue(0);
        };
        connect(dynamicsSection,&QComboBox::currentIndexChanged,this,switchPage);
        connect(stampTarget,&QComboBox::currentIndexChanged,this,switchPage);
        connect(reset,&QPushButton::clicked,this,[this,graph]{
            if (dynamicsSection->currentIndex()==5) {graph->reset();return;}
            auto &d=stampTarget->currentIndex()==1 ? current.brush.dual.secondary.dynamics : current.brush.dynamics;
            switch (dynamicsSection->currentIndex()) {
            case 0:
                d.count=1;d.countJitter=d.scatter=d.scatterAngle=d.scatterPressure=d.scatterTilt=0;
                d.direction=ScatterMode::Radial;
                break;
            case 1: d.size=StampDynamics{}.size;break;
            case 2: d.opacity={};break;
            case 3: d.flow={};break;
            case 4: d.compression=d.stretch=d.shift=d.rotationRoll=d.gradation=d.bleed=0;break;
            }
            refresh();
        });
    }
    void wetControls() {
        auto *wet=page("Wet Mix");
        mixingTool=new QComboBox;
        mixingTool->setObjectName("mixingTool");
        mixingTool->setAccessibleName("Brush preview tool");
        mixingTool->addItems({"Paint","Smudge"});
        wet->addWidget(mixingTool);
        auto *stack=new QStackedLayout;
        wet->addLayout(stack);
        auto *mix=stackBox(stack);
        auto &settings=current.brush.wet;
        heading(mix,"PAINT MIX");
        number(mix,"wetness","Wetness",settings.wetness,0,100);
        number(mix,"wetAttack","Attack",settings.attack,0,100);
        number(mix,"wetLoad","Load",settings.load,0,100);
        help(mix,"Wetness carries paint from the canvas. Attack feeds in fresh color. Load sets the starting amount.");
        mix->addSpacing(4);
        heading(mix,"WETNESS RESPONSE");
        number(mix,"wetnessPressure","Pressure",settings.wetnessPressure,-100,100);
        number(mix,"wetnessJitter","Jitter",settings.wetnessJitter,0,100);
        mix->addSpacing(4);
        heading(mix,"ATTACK RESPONSE");
        number(mix,"attackPressure","Pressure",settings.attackPressure,-100,100);
        number(mix,"attackTilt","Tilt",settings.attackTilt,0,100);
        number(mix,"attackRotation","Rotation",settings.attackRotation,0,100);
        number(mix,"attackJitter","Jitter",settings.attackJitter,0,100);
        help(mix,"Negative pressure reverses the response. Turn wetness to 0% for a dry stroke.");
        mix->addStretch();
        auto *smear=stackBox(stack);
        auto &settingsSmudge=current.brush.smudge;
        heading(smear,"SMUDGE");
        number(smear,"smudgeWetness","Carry",settingsSmudge.wetness,1,100);
        number(smear,"smudgePressure","Pressure",settingsSmudge.pressure,-100,100);
        number(smear,"smudgeJitter","Jitter",settingsSmudge.jitter,0,100);
        heading(smear,"SMUDGE BLEND");
        auto *blend=new QComboBox;
        blend->setObjectName("smudgeBlend");
        blend->setAccessibleName("Smudge blend mode");
        blend->addItem("Use stroke blend",-1);
        for (int n=0;n<int(Blend::Count);++n)
            if (Blend(n)!=Blend::PassThrough) blend->addItem(blendName(Blend(n)),n);
        smear->addWidget(blend);
        fields.append([blend,&settingsSmudge]{
            blend->setCurrentIndex(blend->findData(settingsSmudge.blend ? int(*settingsSmudge.blend) : -1));
        });
        connect(blend,&QComboBox::currentIndexChanged,this,[this,&settingsSmudge,blend](int index){
            if (syncing || index<0) return;
            const int value=blend->itemData(index).toInt();
            settingsSmudge.blend=value<0 ? std::nullopt : std::optional<Blend>{Blend(value)};
            updatePages();
        });
        help(smear,"Use Add paint, then drag through the swatches. Smudge uses the brush tips, spacing, grain and dynamics. Carry controls how far pigment travels.");
        smear->addStretch();
        connect(mixingTool,&QComboBox::currentIndexChanged,this,[this,stack](int i){
            stack->setCurrentIndex(i);
            updatePages();
        });
        wet->addStretch();
    }
    void dualControls() {
        auto *pageBox=page("Dual Brush");
        auto &dual=current.brush.dual;
        toggle(pageBox,"dualEnabled","Enable dual brush",dual.enabled);
        help(pageBox,"Combine two stamp masks. Set Wetness in Wet Mix to pick up paint with both tips.");
        auto *body=new QWidget;
        auto *box=new QVBoxLayout(body);
        box->setContentsMargins(0,4,0,0);box->setSpacing(7);
        pageBox->addWidget(body);

        heading(box,"COMBINE MODE");
        auto *mode=new QComboBox;
        mode->setObjectName("dualMode");mode->setAccessibleName("Combine mode");
        mode->addItems(dualModeNames());box->addWidget(mode);
        connect(mode,&QComboBox::currentIndexChanged,this,[this,&dual](int index){
            if (!syncing && index>=0) {dual.mode=DualMode(index);updatePages();}
        });
        auto *cards=line(box);
        for (int i:{0,1}) {
            auto *column=new QVBoxLayout;
            cards->addLayout(column,1);
            const bool second=i==1;
            auto *label=heading(column,second ? "SECONDARY" : "PRIMARY");
            label->setAlignment(Qt::AlignCenter);
            auto *edit=button(column,second ? "editSecondary" : "editPrimary",{},"Edit this stamp’s tip and grain");
            edit->setIconSize({125,52});
            edit->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            edit->setAccessibleName(second ? "Edit secondary stamp" : "Edit primary stamp");
            auto *buttons=line(column);
            auto *tip=button(buttons,second ? "secondaryTip" : "primaryTip","Edit tip");
            auto *grain=button(buttons,second ? "secondaryGrain" : "primaryGrain","Edit grain");
            const auto jump=[this,i](int tab){
                stampTarget->setCurrentIndex(i);
                tabs->setCurrentIndex(tab);
            };
            for (auto *btn : {tip,edit}) connect(btn,&QPushButton::clicked,this,[jump]{jump(0);});
            connect(grain,&QPushButton::clicked,this,[jump]{jump(1);});
            fields.append([this,edit,second]{
                const BrushStamp &stamp=second ? current.brush.dual.secondary : static_cast<const BrushStamp &>(current.brush);
                QPixmap image(250,104);image.fill(Qt::transparent);
                QPainter p(&image);
                p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
                p.setPen(Qt::NoPen);p.setBrush(QColor(ui::well));
                p.drawRoundedRect(image.rect(),10,10);
                p.setBrush(QColor(ui::text));
                const auto source=brushTexture(stamp,true);
                if (source.isNull()) p.drawEllipse(QPointF(125,52),44,44);
                else {
                    const auto size=source.size().scaled(QSize(226,88),Qt::KeepAspectRatio);
                    p.drawImage(QRect({(image.width()-size.width())/2,(image.height()-size.height())/2},size),source);
                }
                p.end();
                edit->setIcon(QIcon(image));
            });
        }
        box->addSpacing(4);
        heading(box,"SECONDARY STAMP");
        secondaryPreset=new QComboBox;
        secondaryPreset->setObjectName("dualPreset");
        secondaryPreset->setAccessibleName("Copy a secondary stamp from the brush library");
        secondaryPreset->setPlaceholderText("Custom");
        secondaryPreset->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        box->addWidget(secondaryPreset);
        connect(secondaryPreset,&QComboBox::currentIndexChanged,this,[this,&dual](int i){
            if (syncing || i<0) return;
            dual.secondary=static_cast<const BrushStamp &>(at(i).brush);
            refresh();
        });
        number(box,"dualSize","Relative size",dual.size,10,200);
        auto *row=line(box);
        auto *seed=new QSpinBox;
        seed->setObjectName("dualSeed");seed->setAccessibleName("Secondary variation seed");
        seed->setButtonSymbols(QAbstractSpinBox::NoButtons);
        seed->setRange(0,999999);seed->setKeyboardTracking(false);
        row->addWidget(penRow("Seed",seed),1);
        previewNumber(seed,dual.secondary.seed);
        connect(seed,&QSpinBox::valueChanged,this,[this,&dual](int n){
            if (!syncing) {dual.secondary.seed=n;updatePages();}
        });
        auto *shuffle=button(row,"dualShuffle","Shuffle");
        connect(shuffle,&QPushButton::clicked,this,[seed]{
            seed->setValue((seed->value()+QRandomGenerator::global()->bounded(1,1000000))%1000000);
        });
        help(box,"Copy a brush’s tip, grain and dynamics. Relative size uses the primary diameter.");
        fields.append([body,mode,seed,&dual]{
            body->setEnabled(dual.enabled);
            mode->setCurrentIndex(int(dual.mode));
            seed->setValue(dual.secondary.seed);
        });
        pageBox->addStretch();
    }
    void settings(QBoxLayout *main) {
        auto *controls=new QVBoxLayout(panel(main,390));
        auto *bar=line(controls);
        heading(bar,"BRUSH SETTINGS");bar->addStretch();
        auto *reset=button(bar,"brushReset","Reset","Restore the selected preset");
        connect(reset,&QPushButton::clicked,this,[this]{
            const int row=activeIndex;
            if (current.draft) {
                current=Preset{Brush{},16,100,true};
                current.brush.name=uniqueName(name->text(),row);
                stampTarget->setCurrentIndex(0);
                dynamicsSection->setCurrentIndex(0);
                tabs->setCurrentIndex(0);
            } else current=row<0 ? initial : at(row);
            refresh(true);status("Settings restored.");
        });
        number(controls,"brushWidth","Size",current.width,1,MaxBrushSize," px");
        number(controls,"brushStrength","Strength",current.strength,1,100);
        sizeLimits(controls);
        stampTarget=new QComboBox;
        stampTarget->setObjectName("dualTarget");
        stampTarget->setAccessibleName("Edit brush stamp");
        stampTarget->addItems({"Editing primary stamp","Editing secondary stamp"});
        controls->addWidget(stampTarget);
        tabs=new QTabWidget;
        tabs->setObjectName("brushTabs");
        tabs->setDocumentMode(true);tabs->tabBar()->setExpanding(true);
        controls->addWidget(tabs,1);
        auto &b=current.brush;
        auto *tip=page("Tip"),*grain=page("Grain");
        auto *target=new QComboBox;
        target->setObjectName("inkTarget");
        target->setAccessibleName("Drawing mode");
        target->addItems({"Follow layer","Pixel","Vector shape","Vector stroke"});
        tip->addWidget(target);
        fields.append([target,&b]{target->setCurrentIndex(int(b.target));});
        connect(target,&QComboBox::currentIndexChanged,this,[this,&b](int n){
            if (!syncing && n>=0) {b.target=InkTarget(n);refresh();}
        });
        auto *tipStack=new QStackedLayout,*grainStack=new QStackedLayout,*dynamicsStack=new QStackedLayout;
        tip->addLayout(tipStack);
        grain->addLayout(grainStack);
        stampControls(tipStack,grainStack,dynamicsStack,b,false);
        stampControls(tipStack,grainStack,dynamicsStack,b.dual.secondary,true);
        connect(stampTarget,&QComboBox::currentIndexChanged,this,[this,tipStack,grainStack](int n) {
            tipStack->setCurrentIndex(n);grainStack->setCurrentIndex(n);
            for (int i=0;i<2;++i)
                if (auto *scroll=qobject_cast<QScrollArea *>(tabs->widget(i)))
                    scroll->verticalScrollBar()->setValue(0);
        });
        auto targetVisibility=[this] {
            stampTarget->setVisible(current.brush.dual.enabled && (tabs->currentIndex()<2 || tabs->currentIndex()==5));
        };
        fields.append([this,targetVisibility]{
            if (!current.brush.dual.enabled) stampTarget->setCurrentIndex(0);
            targetVisibility();
        });
        connect(tabs,&QTabWidget::currentChanged,this,targetVisibility);

        auto *color=page("Color");
        heading(color,"COLOR DYNAMICS");
        auto *mix=new QLabel;
        mix->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        mix->setFixedHeight(28);mix->setObjectName("brushMixStrip");mix->setScaledContents(true);
        QPixmap strip(512,34);
        strip.fill(Qt::transparent);
        {
            QPainter p(&strip);
            QLinearGradient gradient(0,0,strip.width(),0);
            gradient.setColorAt(0,primary);gradient.setColorAt(1,secondary);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(gradient);p.setPen(Qt::NoPen);p.drawRoundedRect(strip.rect(),6,6);
        }
        mix->setPixmap(strip);color->addWidget(mix);
        auto *labels=line(color);
        heading(labels,"PRIMARY");labels->addStretch();heading(labels,"SECONDARY");
        number(color,"brushMix","Mix",b.mix,0,100);
        number(color,"mixJitter","Mix jitter",b.mixJitter,0,100);
        auto *frequency=new QComboBox;
        frequency->setObjectName("brushFrequency");frequency->setAccessibleName("Color variation frequency");
        frequency->addItems({"Vary once per stroke","Vary on each dab"});
        color->addWidget(frequency);
        fields.append([frequency,&b]{frequency->setCurrentIndex(int(b.perDab));});
        connect(frequency,&QComboBox::currentIndexChanged,this,[this](int n){
            if (!syncing) { current.brush.perDab=n==1;updatePages(); }
        });
        number(color,"brushHue","Hue jitter",b.hue,0,180,"°");
        number(color,"brushSaturation","Saturation",b.saturation,0,100);
        number(color,"brushBrightness","Brightness",b.brightnessJitter,0,100);
        auto *random=line(color);
        auto *seed=new QSpinBox;
        seed->setObjectName("brushSeed");
        seed->setAccessibleName("Variation seed");
        seed->setButtonSymbols(QAbstractSpinBox::NoButtons);
        seed->setRange(0,999999);seed->setKeyboardTracking(false);
        random->addWidget(penRow("Seed",seed),1);
        previewNumber(seed,b.seed);
        auto *shuffle=button(random,"brushShuffle","Shuffle");
        fields.append([seed,&b]{seed->setValue(b.seed);});
        connect(seed,&QSpinBox::valueChanged,this,[this](int n){
            if (!syncing) { current.brush.seed=n;updatePages(); }
        });
        connect(shuffle,&QPushButton::clicked,this,[seed]{
            seed->setValue((seed->value()+QRandomGenerator::global()->bounded(1,1000000))%1000000);
        });
        help(color,"Mix at 0% uses the primary color. The seed controls color variation, scatter and jitter.");
        heading(color,"STROKE");
        auto *blend=new QComboBox;
        blend->setObjectName("strokeBlend");
        blend->setAccessibleName("Stroke blend mode");
        for (int n=0;n<int(Blend::Count);++n)
            if (Blend(n)!=Blend::PassThrough) blend->addItem(blendName(Blend(n)),n);
        color->addWidget(blend);
        fields.append([blend,&b]{
            blend->setCurrentIndex(blend->findData(int(b.blend)));
            blend->setEnabled(!b.behind);
        });
        connect(blend,&QComboBox::currentIndexChanged,this,[this,&b,blend](int n) {
            if (!syncing && n>=0) {b.blend=Blend(blend->itemData(n).toInt());refresh();}
        });
        toggle(color,"drawBehind","Draw behind",b.behind);
        auto *aa=toggle(color,"strokeAA","Anti-aliasing",b.antialias);
        toggle(color,"pixelPerfect","Pixel Perfect",b.pixelPerfect);
        fields.append([aa,&b]{aa->setEnabled(!b.pixelPerfect);});
        toggle(color,"strokeFill","Fill closed strokes",b.autoFill);
        number(color,"strokeFalloff","Falloff",b.falloff,0,100);
        auto *pressure=button(color,"pressureEdit","Edit pressure curve…","Drag control points in Dynamics");
        connect(pressure,&QPushButton::clicked,this,[this]{
            tabs->setCurrentIndex(5);
            dynamicsSection->setCurrentIndex(5);
        });
        heading(color,"SMOOTHING");
        number(color,"strokeGap","Max lag",b.gap,0,500," px");
        number(color,"strokeCatch","Catch-up",b.catchUp,0,100);
        help(color,"Max lag limits the gap behind the pointer. Zero allows any gap. Catch-up reduces smoothing on faster strokes.");
        color->addStretch();
        wetControls();
        dualControls();
        dynamicsControls(dynamicsStack);
    }

public:
    Preset current;
    Studio(QWidget *parent,Preset value,QColor a,QColor b,bool linear,double exponent,int initialTab,bool createNew,const QString &packPath,bool smudging):
        QDialog(parent),initial(value),globalExponent(exponent),primary(a),secondary(b),current(value) {
        setWindowTitle("Brush studio");setObjectName("brushStudio");
        setStyleSheet(ui::style(R"(
          QDialog#brushStudio {background:@bg;color:@text;}
          QFrame#brushPanel {background:@panel;border:1px solid @line;border-radius:8px;}
          QDialog#brushStudio QLabel, QDialog#brushStudio QCheckBox,
          QDialog#brushStudio QScrollArea, QDialog#brushStudio QScrollArea QWidget {background:transparent;}
          QDialog#brushStudio QCheckBox::indicator:unchecked {background:@well;border:1px solid @dim;border-radius:3px;}
          QDialog#brushStudio QCheckBox::indicator:unchecked:hover {border-color:@accent;}
          QDialog#brushStudio QCheckBox::indicator:unchecked:disabled {border-color:@line;}
          QLabel[subhead="true"] {color:@muted;font-size:11px;font-weight:600;letter-spacing:.7px;}
          QDialog#brushStudio QPushButton {padding:4px 7px;}
          QDialog#brushStudio QPushButton#brushNew:enabled {background:@selected;border:1px solid @edge;color:@onSelected;font-weight:600;padding:6px;}
          QDialog#brushStudio QPushButton#brushNew:hover:enabled {border-color:@accent;}
          QDialog#brushStudio QTabWidget::pane {border:0;}
          QDialog#brushStudio QTabBar::tab {font-size:12px;padding:6px 5px;background:@bg;color:@muted;}
          QDialog#brushStudio QTabBar::tab:selected {background:@selected;color:@onSelected;border-bottom:2px solid @accent;}
          QDialog#brushStudio QScrollBar:vertical {width:12px;background:@well;}
          QDialog#brushStudio QScrollBar::handle:vertical {background:@dim;border-radius:4px;}
          QDialog#brushStudio QScrollBar::handle:vertical:hover {background:@muted;}
          QDialog#brushStudio QScrollArea QSpinBox, QDialog#brushStudio QScrollArea QDoubleSpinBox,
          QDialog#brushStudio QScrollArea QComboBox {background:@well;}
          QDialog#brushStudio QScrollArea QPushButton {background:@control;}
          QListWidget#brushPresets {background:@well;border:1px solid @line;border-radius:5px;outline:none;}
          QDialog#brushStudio QLineEdit#brushSearch,QDialog#brushStudio QLineEdit#brushName,
          QDialog#brushStudio QComboBox#brushCategory {background:@well;color:@text;padding:5px 7px;
              border:1px solid @line;border-radius:5px;}
          QDialog#brushStudio QLineEdit#brushSearch:focus,QDialog#brushStudio QLineEdit#brushName:focus,
          QDialog#brushStudio QComboBox#brushCategory:focus {border-color:@accent;}
          QListWidget#brushPresets::item:selected {background:@selected;color:@onSelected;}
        )"));
        catalog=BrushLibrary::defaults();
        for (const auto &item:std::as_const(catalog.entries)) stock.append(item.preset);
        if (!BrushList::isolatedRun()) {
            if (auto loaded=loadBrushLibrary()) catalog=std::move(*loaded);
            else readOnly=true;
        }
        prior=catalog;
        auto *layout=new QVBoxLayout(this);layout->setSpacing(10);
        auto *bar=line(layout);
        heading(bar,"BRUSH STUDIO");
        bar->addSpacing(10);
        title=new QLabel;title->setFixedWidth(260);title->setTextFormat(Qt::PlainText);
        title->setStyleSheet(ui::style("font-size:14px;font-weight:600;color:@text;"));
        bar->addWidget(title);bar->addStretch();
        for (const auto &[label,color] : {qMakePair(QString("Primary"),primary),qMakePair(QString("Secondary"),secondary)}) {
            auto *dot=new QLabel;dot->setFixedSize(18,18);
            dot->setStyleSheet(ui::style("border-radius:9px;border:1px solid @dim;background:"+color.name()+";"));
            dot->setToolTip(color.name(QColor::HexArgb).toUpper());
            bar->addWidget(dot);bar->addWidget(new QLabel(label));bar->addSpacing(8);
        }
        auto *main=line(layout);main->setSpacing(12);
        layout->setStretch(1,1);
        libraryPanel(main);
        auto *boards=new QVBoxLayout;boards->setSpacing(9);
        main->addLayout(boards,1);
        auto *top=line(boards);
        previewHeading=heading(top,"STROKE PREVIEW");
        previewHeading->setToolTip("Choose Paint or Smudge in Wet Mix to test both tips with simulated stylus input.");
        top->addStretch();
        showPaint=new QCheckBox("Paint swatches");
        showPaint->setChecked(true);
        showPaint->setObjectName("brushShowPaint");
        showPaint->setToolTip("Preview the same stroke crossing two patches of existing paint");
        top->addWidget(showPaint);
        paper=new QComboBox;
        paper->addItems({"Warm paper","Dark paper","Transparency"});
        if (qGray(a.rgb())>150) paper->setCurrentIndex(1);
        paper->setObjectName("brushPaper");paper->setAccessibleName("Preview background");
        top->addWidget(paper);
        preview=new Page(true,linear,exponent);boards->addWidget(preview,4);
        linkedMix=new QWidget;
        auto *mixBox=new QVBoxLayout(linkedMix);
        mixBox->setContentsMargins(0,0,0,0);
        mixBox->setSpacing(2);
        auto *mixRow=line(mixBox);
        mixAmount=new QSpinBox;
        mixAmount->setObjectName("linkedWetness");
        mixAmount->setAccessibleName("Preview wetness");
        mixAmount->setRange(0,100);
        mixAmount->setSuffix("%");
        mixRow->addWidget(penRow("Wetness",mixAmount),1);
        previewNumber(mixAmount,current.brush.wet.wetness);
        mixBoth=toggle(mixRow,"wetWithDual","Mix both tips",current.brush.wetWithDual);
        mixBoth->setToolTip("Each tip carries pigment from its own footprint.");
        mixHint=help(mixBox,{});
        mixHint->setObjectName("linkedMixHint");
        connect(mixAmount,&QSpinBox::valueChanged,this,[this](int n){
            current.brush.wet.wetness=n;
            refresh();
        });
        boards->addWidget(linkedMix);
        auto *tools=line(boards);heading(tools,"SKETCHPAD");tools->addStretch();
        addPaint=button(tools,"brushAddPaint","Add paint","Lay down two paint swatches to blend in the sketchpad");
        connect(addPaint,&QPushButton::clicked,this,[this]{sketch->addPaint();});
        auto *undo=button(tools,"brushUndo","Undo","Undo the last sketchpad stroke or clear");
        auto *clear=button(tools,"brushClear","Clear","Clear the sketchpad");
        connect(clear,&QPushButton::clicked,this,[this]{sketch->clear();});
        connect(undo,&QPushButton::clicked,this,[this]{sketch->undo();});
        sketch=new Page(false,linear,exponent);boards->addWidget(sketch,5);
        sketch->changed=[this,undo,clear]{
            undo->setEnabled(sketch->canUndo());clear->setEnabled(sketch->canClear());
            for (auto *capture : std::as_const(sketchButtons)) capture->setEnabled(sketch->canClear());
        };
        sketch->changed();
        connect(paper,&QComboBox::currentIndexChanged,this,[this]{updatePages();});
        settings(main);
        connect(showPaint,&QCheckBox::toggled,this,[this]{updatePages();});
        connect(tabs,&QTabWidget::currentChanged,this,[this]{updatePages();});
        auto *footer=line(layout);
        info=new QLabel;
        info->setTextFormat(Qt::PlainText);
        info->setObjectName("brushStatus");
        info->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        footer->addWidget(info,1);
        if (readOnly) status("The brush library could not be read. Export your brush to keep a copy.",true);
        else status("Test strokes stay on this page. Apply keeps the current brush and any library changes.");
        saveScope=new QLabel;
        saveScope->setObjectName("brushSaveScope");
        saveScope->setStyleSheet(ui::style("color:@playhead;font-size:11px;"));
        footer->addWidget(saveScope);
        copy=button(footer,"brushDuplicate","Save copy","Stage a new copy for the library. Apply to save it.");
        connect(copy,&QPushButton::clicked,this,[this]{storePreset(true);});
        auto *cancel=button(footer,"brushCancel","Discard","Discard all pending changes to this preset and library");
        apply=button(footer,"accent","Apply");
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        connect(apply,&QPushButton::clicked,this,[this]{
            if (name->text().trimmed().isEmpty()) return status("Enter a name for this brush.",true);
            if (!validBrush(current.brush) || !current.brush.allowsSize(current.width))
                return status("Check the texture and brush settings.",true);
            stageDraft();
            catalog.used(activeIndex);
            QString error;
            if (!readOnly && !BrushList::isolatedRun() && catalog!=prior && !saveBrushLibrary(catalog,error))
                return status(error,true);
            accept();
        });
        int active=-1;
        for (int i=0;i<catalog.entries.size();++i)
            if (current.brush==at(i).brush) {active=i;break;}
        showLibrary(active);
        dynamicsSection->setCurrentIndex(dynamicsLanding(current.brush.dynamics));
        tabs->setCurrentIndex(std::clamp(initialTab,0,tabs->count()-1));
        if (smudging) mixingTool->setCurrentIndex(1);
        if (createNew) newBrush();
        if (!packPath.isEmpty()) importFile(packPath,false);
        resize(QSize(1200,780).boundedTo(screen()->availableGeometry().size()-QSize(36,62)));
        // Wait for the library viewport to settle before centering the
        // active brush so neighboring presets are easy to compare.
        QTimer::singleShot(0,this,[this]{
            if (library->currentItem())
                library->scrollToItem(library->currentItem(),QAbstractItemView::PositionAtCenter);
        });
    }
};
}

bool editBrush(QWidget *parent,Brush &brush,double &width,double &strength,QColor a,QColor b,QString &error,
               bool linear,double pressureExponent,int initialTab,bool createNew,const QString &packPath,bool smudging) {
    error.clear();
    if (!validBrush(brush) || !brush.allowsSize(width) || !(strength>=1 && strength<=100)
        || !(pressureExponent>=.25 && pressureExponent<=4) || !a.isValid() || !b.isValid()) {
        error="Check the brush size, strength and colors.";
        return false;
    }
    Studio dialog(parent,{brush,width,strength},a,b,linear,pressureExponent,initialTab,createNew,packPath,smudging);
    if (dialog.exec()!=QDialog::Accepted) return false;
    brush=dialog.current.brush;width=dialog.current.width;strength=dialog.current.strength;
    return true;
}
}
