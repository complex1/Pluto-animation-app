#include "artwork_space.h"
#include "canvas.h"
#include "figure_paint.h"
#include "brush_tip.h"
#include "canvas_inspector.h"
#include "composite.h"
#include "spacing_paint.h"
#include "rig.h"
#include "effect_preview.h"
#include "path_erase.h"
#include "vector_fill.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
static Document unposed(Document doc,bool keepPuppet=false);
namespace {
QSpinBox *integerField(QFormLayout &form, const QString &label, int value, int maximum) {
    auto *box = new QSpinBox;
    box->setRange(0, maximum);
    if (maximum != 255) box->setSuffix(" px");
    box->setValue(value);
    form.addRow(label, box);
    return box;
}

bool acceptSettings(QDialog &dialog, QFormLayout &form, const QString &hint) {
    auto *label = new QLabel(hint);
    label->setWordWrap(true);
    form.addRow(label);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form.addRow(buttons);
    dialog.setMinimumWidth(380);
    return dialog.exec() == QDialog::Accepted;
}
}

Canvas::Canvas(Session &session) : guide(session.project.doc.guide),symmetry(session.project.doc.symmetry),s(session) {
    shapeTimer.setSingleShot(true);
    shapeTimer.setTimerType(Qt::PreciseTimer);
    connect(&shapeTimer,&QTimer::timeout,this,[this]{recognizeNow();});
    figureTexture.setSingleShot(true);
    connect(&figureTexture,&QTimer::timeout,this,[this]{
        if (currentFigure()) previewFigure();
        else cancelFigure();
    });
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMinimumSize(320, 220);
    setAcceptDrops(true);
    setFocusPolicy(Qt::ClickFocus);
    setCursor(Qt::CrossCursor);
}

void Canvas::setMotionMode(bool enabled) {
    if (enabled == motion) return;
    finish();
    motion = enabled;
    if (motion) {
        rulerMode=false;
        if (!fx.active) selection = {};
        traceImage = {};
    }
    setMouseTracking(motion);
    updateCursor();
    update();
}

bool Canvas::cancelMotion() {
    if (!handles.dragging()) return false;
    handles.cancel();
    if (previewChanged) previewChanged();
    updateCursor();
    update();
    return true;
}

bool Canvas::canRetryFill() const {
    if (!lastFill || tool!=Tool::Fill || filling || playing || cameraPreview || motionInput() ||
        !traceImage.isNull() || s.before.isEmpty() || !s.after.isEmpty() || !s.dirty()) return false;
    const auto &f=*lastFill;
    return s.version==f.revision && s.sequence==f.revision && s.before.constLast().version==f.previous &&
        f.project==s.project.id && f.scene==s.project.doc.activeScene &&
        f.target.row==s.target.row && f.target.art==s.target.art && f.target.frame==s.target.frame &&
        f.mask==selection.mask.cacheKey() && s.blocked().isEmpty();
}

QPoint Canvas::lastFillPoint() const {
    return lastFill ? artworkTransform().map(lastFill->seed) : QPoint{};
}

bool Canvas::previewFillRetry(const FillOptions &options) {
    if (!canRetryFill()) {cancelFillRetry();return false;}
    // Sample the pre-fill drawing even when the fill itself added a new cel.
    // Each preview replaces the last one without stacking paint or history.
    const auto &f=*lastFill;
    auto original=s;
    original.project.doc=s.before.constLast().doc;
    auto sampling=original;
    if (bypassEffects) sampling.project.doc=withoutEffects(sampling.project.doc);
    if (restArtwork) sampling.project.doc=unposed(sampling.project.doc);
    retryOptions=options;
    fillPreview=previewFill(original,fillReference(sampling,options),f.seed,options,f.paint,selection.mask,f.linear);
    update();
    if (previewChanged) previewChanged();
    return fillPreview.has_value();
}

bool Canvas::applyFillRetry() {
    if (!canRetryFill() || !retryOptions || !fillPreview) return false;
    const bool ok=s.commit(std::move(*fillPreview),s.target,{},lastFill->revision);
    if (ok) {
        fillOptions=*retryOptions;
        lastFill->revision=s.version;
    }
    cancelFillRetry();
    if (changed) changed();
    return ok;
}

bool Canvas::cancelFillRetry() {
    if (!retryOptions) return false;
    retryOptions.reset();
    fillPreview.reset();
    update();
    if (previewChanged) previewChanged();
    return true;
}

bool Canvas::configureFill() {
    finish();
    QDialog dialog(this);
    dialog.setWindowTitle("Fill settings");
    QFormLayout form(&dialog);
    auto *source = new QComboBox;
    source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    source->setMinimumContentsLength(25);
    using Ref = FillOptions::Reference;
    QVector<FillOptions> choices;
    auto add = [&](const QString &title, Ref type, int rowId = 0, int artIndex = 0, QString name = {}) {
        source->addItem(title);
        choices.append({type, rowId, artIndex, name});
        if (fillOptions.reference == type && fillOptions.rowId == rowId &&
            fillOptions.artIndex == artIndex && fillOptions.artName == name)
            source->setCurrentIndex(source->count() - 1);
    };
    add("Selected artwork", Ref::Selected);
    add("All visible layers", Ref::Visible);
    const auto &rows = s.project.doc.layers;
    for (int index = 0; index < rows.size(); ++index) {
        const auto &row = rows.at(index);
        if (row.stack.group || row.transformOnly || row.camera || !stackVisible(rows, index)) continue;
        const QString label = QString("Row %1 · %2").arg(index + 1).arg(row.name);
        add(label, Ref::Row, row.id);
        const auto *drawing = row.at(s.target.frame);
        if (!drawing) continue;
        for (int i = 0; i < drawing->artwork.size(); ++i) {
            if (drawing->artwork[i].stack.group || !stackVisible(drawing->artwork, i)) continue;
            const auto &name = drawing->artwork[i].name;
            add(QString("    %1 / %2 · %3").arg(label).arg(i + 1).arg(name), Ref::Artwork, row.id, i, name);
        }
    }
    form.addRow("Boundaries", source);
    auto *mode = new QComboBox;
    mode->addItems({"Paint over", "Paint behind", "Erase", "Automatic"});
    mode->setCurrentIndex(int(fillOptions.mode));
    form.addRow("Apply", mode);
    auto *smart=new QCheckBox("Smart recolor");
    auto *smooth=new QCheckBox("Anti-alias edges");
    smart->setChecked(fillOptions.smartRecolor);
    smooth->setChecked(fillOptions.antialias);
    form.addRow(smart);form.addRow(smooth);
    connect(mode,&QComboBox::currentIndexChanged,smart,[smart](int i){
        smart->setEnabled(i==int(PaintMode::Front) || i==int(PaintMode::Automatic));
    });
    smart->setEnabled(fillOptions.mode==PaintMode::Front || fillOptions.mode==PaintMode::Automatic);
    auto *threshold = integerField(form, "Threshold", fillOptions.threshold, 255);
    threshold->setObjectName("fillSettingsThreshold");
    auto *gap = integerField(form, "Close gaps up to", fillOptions.closeGap, 16);
    auto *expand = integerField(form, "Expand", fillOptions.expand, 32);
    auto *feather = integerField(form, "Soften edges", fillOptions.feather, 16);
    if (!acceptSettings(dialog, form, "Hold to preview. Drag right to include more shades or left for fewer. "
                        "Release to fill the active artwork. Esc cancels.")) return false;
    fillOptions = choices.at(source->currentIndex());
    fillOptions.mode = FillOptions::Mode(mode->currentIndex());
    fillOptions.smartRecolor=smart->isChecked();
    fillOptions.antialias=smooth->isChecked();
    fillOptions.threshold = threshold->value();
    fillOptions.closeGap = gap->value();
    fillOptions.expand = expand->value();
    fillOptions.feather = feather->value();
    return true;
}

bool Canvas::configureSelection() {
    finish();
    QDialog dialog(this);
    dialog.setWindowTitle("Selection settings");
    QFormLayout form(&dialog);
    auto *shape = new QComboBox;
    shape->addItems({"Rectangle", "Ellipse", "Freehand lasso", "Polygonal lasso", "Magic wand"});
    shape->setCurrentIndex(int(selectionOptions.shape));
    form.addRow("Shape", shape);
    auto *combine = new QComboBox;
    combine->addItems({"Replace", "Add", "Subtract", "Intersect"});
    combine->setCurrentIndex(int(selectionOptions.operation));
    form.addRow("Combine", combine);
    auto *feather = integerField(form, "Soften edges", selectionOptions.feather, 32);
    auto *wand = new QWidget;
    auto *fields = new QFormLayout(wand);
    fields->setContentsMargins(0,0,0,0);
    auto *tolerance=integerField(*fields,"Tolerance",wandOptions.tolerance,255);
    auto *connected=new QCheckBox("Contiguous pixels only");
    auto *visible=new QCheckBox("Sample all visible layers");
    connected->setChecked(wandOptions.contiguous);
    visible->setChecked(wandOptions.visible);
    fields->addRow(connected);
    fields->addRow(visible);
    form.addRow(wand);
    auto sync=[=]{wand->setVisible(shape->currentIndex()==int(SelectionOptions::Shape::Wand));};
    connect(shape,&QComboBox::currentIndexChanged,wand,sync);
    sync();
    if (!acceptSettings(dialog,form,"Shift adds, Option / Alt subtracts and both intersect. "
                        "Double-click to close a polygon. Drag the wand sideways to change tolerance.")) return false;
    wandOptions.tolerance=tolerance->value();
    wandOptions.contiguous=connected->isChecked();
    wandOptions.visible=visible->isChecked();
    selectionOptions = {SelectionOptions::Shape(shape->currentIndex()),
                        SelectionOptions::Operation(combine->currentIndex()), feather->value()};
    return true;
}

void Canvas::clearSelection() {
    finish();
    lastRegion.reset();
    selection = {};
    update();
}

void Canvas::invertSelection() {
    finish();
    lastRegion.reset();
    selection.invert(s.project.doc.size);
    update();
}

bool Canvas::copyPixels(bool cut) {
    finish();
    if (cut && (!s.blocked().isEmpty() || !canEditPixels(rect().center()))) return false;
    auto lift = PixelLift::from(s, selection);
    if (!lift) {
        QToolTip::showText(mapToGlobal(rect().center()), "No artwork pixels to copy.", this);
        return false;
    }
    if (cut) {
        auto next = s.project.doc;
        auto &row = next.layers[s.target.row];
        row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].pixels = std::move(lift->remainder);
        if (!s.commit(std::move(next), s.target)) return false;
    }
    pixelClipboard = std::move(lift->clip);
    return true;
}

bool Canvas::clearSelectedPixels() {
    if (!hasSelection() || selectingPixels() || cameraPreview || playing || motion) return false;
    if (s.graphicRow().vectorArt) return editVectorSelection({},true);
    // Reuse Cut's exact fractional coverage and history semantics without
    // replacing an existing clipboard item.
    const QScopedValueRollback<std::optional<PixelClip>> preserve(pixelClipboard);
    return copyPixels(true);
}

bool Canvas::pastePixels(bool merge) {
    finish();
    if (!pixelClipboard || !canEditPixels(rect().center())) return false;
    if (pasteClip(s, selection, *pixelClipboard, merge)) return true;
    if (s.blocked().isEmpty())
        QToolTip::showText(mapToGlobal(rect().center()),
                           "Cannot paste here. Check the layer limit or paste into another drawing.", this);
    return false;
}

bool Canvas::commitPixelTransform(Document next, PixelSelection mapped, std::optional<Selection> destination) {
    if (!s.commit(std::move(next),destination.value_or(s.target),selection)) return false;
    selection=std::move(mapped);
    return true;
}

static double fitInViewport(QSize viewport,QSizeF content) {
    if (content.isEmpty()) return 1.;
    return std::min(std::max(1,viewport.width()-48)/content.width(),
                    std::max(1,viewport.height()-44)/content.height());
}

double Canvas::stageFitScale() const {
    const auto bounds=QTransform().rotate(angle).mapRect(QRectF({},s.project.doc.size));
    return fitInViewport(size(),bounds.size());
}

QSize Canvas::navigationSize() const {
    return fitOutput() ? s.project.doc.outputSize() : s.project.doc.size;
}

double Canvas::fitScale() const {
    return fitOutput() ? fitInViewport(size(),s.project.doc.outputSize()) : stageFitScale();
}

// Leave 100% reachable even on oversized stages and tiny symbols.
std::pair<double,double> Canvas::scaleRange() const {
    const double fit=fitScale();
    return {std::min(1.,.1*fit),std::max(1.,32.*fit)};
}

double Canvas::viewScale() const {
    if (manualScale && !fitOutput()) return *manualScale;
    return fitScale();
}

double Canvas::magnification() const {
    return manualScale && !fitOutput() ? *manualScale/stageFitScale() : 1.;
}

QTransform Canvas::sceneTransform() const {
    // The camera renders into output-local coordinates. Frame the entire
    // shot, without changing the artist's working view on the larger stage.
    const bool output=fitOutput();
    const QSizeF page=navigationSize();
    const auto center=QRectF(rect()).center()+(output ? QPointF{} : pan);
    const auto scale=viewScale();
    QTransform transform;
    transform.translate(center.x(),center.y());
    if (!output) transform.rotate(angle);
    transform.scale(!output && mirrorX ? -scale : scale,!output && mirrorY ? -scale : scale);
    transform.translate(-page.width()*.5,-page.height()*.5);
    return transform;
}

QTransform Canvas::artworkTransform() const {
    return artworkTransform(s.project.doc,s.target);
}

QTransform Canvas::artworkTransform(const Document &doc,Selection destination) const {
    const auto [row,frame,art]=destination;
    if (row<0 || row>=doc.layers.size()) return sceneTransform();
    if (doc.layers.at(row).camera) return doc.cameraFrame(frame)*sceneTransform();
    auto view=worldTransform(bypassEffects ? withoutEffects(doc) : doc,doc.size,row,frame)*sceneTransform();
    const auto *d=layerFrame(doc,row,frame)==frame ? doc.layers.at(row).at(frame) : nullptr;
    if (d && art>=0 && art<d->artwork.size()) {
        if (bypassEffects) {
            QTransform local;
            for (int i=art;i>=0;i=stackParent(d->artwork,i))
                local*=d->artwork[i].motion.matrix(doc.size,frame);
            view=local*view;
        } else view=artworkSpace(doc,row,*d,art,frame,frame)*view;
    }
    return view;
}

static double timelineOpacity(const Document &doc, int row, int frame) {
    double opacity = 1.;
    for (int i = row; i >= 0; i = stackParent(doc.layers, i)) {
        const auto &layer = doc.layers[i];
        const int local=layerFrame(doc,i,frame);
        if (local<0) return 0;
        opacity *= layer.opacity * (layer.effects.isEmpty() ? layer.motion.value(Opacity,local) :
            modifiedMotion(layer.motion,layer.effects,local,doc.fps).value(Opacity,local)) / 100.;
    }
    return opacity;
}

namespace {
bool visibleArtwork(const Drawing &drawing,int art,int frame) {
    const auto &stack=drawing.artwork;
    if (stack.at(art).stack.group || !stackVisible(stack,art)) return false;
    for (int i=art;i>=0;i=stackParent(stack,i)) {
        const auto &part=stack.at(i);
        if (part.opacity<=0 || part.motion.value(Opacity,frame)<=0) return false;
    }
    return true;
}
}

// Collect targets only on a magnet-enabled move press. Keep ordinary
// translated paint on MotionHandles' cached, sparse tile path. If a stack
// changes the silhouette, sample it through the same compositor as playback.
QVector<QRectF> Canvas::alignmentTargets() const {
    const auto doc=bypassEffects ? withoutEffects(s.project.doc) : s.project.doc;
    QVector<QRectF> targets{QRectF({},doc.size)};
    if (doc.expanded()) targets.append(doc.aperture());
    const int frame=s.target.frame,selected=s.target.row;
    const auto &rows=doc.layers;
    const auto append=[&](QRectF bounds) {
        if (!bounds.isEmpty()) targets.append(bounds);
    };
    const auto filtered=[](const Layer &row) {
        return row.stack.clipped || row.mesh || row.skeleton || !row.effects.isEmpty();
    };
    for (int i=0;i<rows.size();++i) {
        const auto &row=rows.at(i);
        const int end=stackEnd(rows,i);
        if ((i==selected && row.stack.group) || row.stack.mask!=Mask::Show ||
            !stackVisible(rows,i) || timelineOpacity(doc,i,frame)<=0) {
            i=end-1;
            continue;
        }
        if (row.camera || row.transformOnly) continue;
        if (row.stack.group) {
            // Filters and masks on a group can create or remove edges across
            // several children. Do not retain their original, invisible edges.
            if (!(i<selected && selected<end) && (filtered(row) || row.stack.collapsed)) {
                append(renderedLayerBounds(doc,i,frame));
                i=end-1;
            }
            continue;
        }
        const auto local=layerFrame(doc,i,frame);
        if (local<0) continue;
        const auto world=worldTransform(doc,doc.size,i,frame);
        if (!world.isInvertible()) continue;
        bool render=world.type()>QTransform::TxTranslate || std::floor(world.dx())!=world.dx() ||
            std::floor(world.dy())!=world.dy() || rigOwner(doc,i)>=0;
        for (int a=i;a>=0;a=stackParent(rows,a)) render|=filtered(rows.at(a));
        const auto *drawing=row.at(local);
        if (!drawing || (render && i!=selected)) {
            if (i!=selected) append(renderedLayerBounds(doc,i,frame));
            continue;
        }
        const auto &art=drawing->artwork;
        for (int j=0;j<art.size();++j) {
            const auto &part=art.at(j);
            const int artEnd=stackEnd(art,j);
            if ((i==selected && j==s.target.art) || part.stack.mask!=Mask::Show || !stackVisible(art,j)) {
                j=artEnd-1;
                continue;
            }
            const bool selectedInside=i==selected && j<s.target.art && s.target.art<artEnd;
            if (part.stack.group && !selectedInside && (part.stack.collapsed || part.animated() || part.stack.clipped)) {
                append(renderedLayerBounds(doc,i,frame,j));
                j=artEnd-1;
                continue;
            }
            if (!visibleArtwork(*drawing,j,local)) continue;
            bool sample=render || part.special() || part.puppet.has_value();
            for (int a=j;a>=0;a=stackParent(art,a))
                sample|=art.at(a).animated() || art.at(a).stack.clipped;
            if (sample) append(renderedLayerBounds(doc,i,frame,j));
            else append(world.mapRect(QRectF(handles.ink(part.pixels))).intersected(QRectF({},doc.size)));
        }
    }
    return targets;
}

// Use the actual alpha under the cursor so holes in a large foreground
// drawing still expose a smaller sibling below it. A nested group needs
// one more double-click to descend into the group's children.
int Canvas::motionChildAt(QPointF screen) const {
    if (!s.row().stack.group || !sceneTransform().isInvertible()) return -1;
    const auto doc=bypassEffects ? withoutEffects(s.project.doc) : s.project.doc;
    const int parent=s.target.row,frame=s.target.frame;
    const auto &rows=doc.layers;
    const auto stage=sceneTransform().inverted().map(screen);
    for (int i=parent+1,end=stackEnd(rows,parent);i<end;++i) {
        const auto &row=rows.at(i);
        if (row.stack.group || row.camera || row.transformOnly || !stackVisible(rows,i) ||
            timelineOpacity(doc,i,frame)<=0) continue;
        const int local=layerFrame(doc,i,frame);
        if (local<0 || (row.clip && !row.clip->contains(local))) continue;
        if (const auto *source=doc.symbol(row.instance.source);
            source && source->video && symbolFrame(*source,row.instance,local,doc.fps)<0) continue;
        const auto world=worldTransform(doc,doc.size,i,frame);
        if (!world.isInvertible()) continue;
        const auto at=world.inverted().map(stage);
        bool hit=false;
        if (const auto *drawing=row.at(local)) {
            for (int j=0;j<drawing->artwork.size();++j) {
                if (!visibleArtwork(*drawing,j,local)) continue;
                const auto &art=drawing->artwork.at(j);
                const auto transform=art.transform(doc.size,local,doc.fps);
                if (!transform.isInvertible()) continue;
                const auto p=transform.inverted().map(at);
                const auto &surface=art.pixels;
                if (!QRectF({},surface.size).contains(p) || surface.edge<=0) continue;
                const QPoint pixel(qFloor(p.x()),qFloor(p.y()));
                const int key=pixel.x()/surface.edge+pixel.y()/surface.edge*
                    ((surface.size.width()+surface.edge-1)/surface.edge);
                const auto tile=surface.tiles.constFind(key);
                if (tile==surface.tiles.cend()) continue;
                const auto offset=pixel-surface.tileRect(key).topLeft();
                if (tile->rect().contains(offset) && qAlpha(tile->pixel(offset))) {hit=true;break;}
            }
        } else if (row.graphic()) {
            QImage sample(1,1,QImage::Format_ARGB32_Premultiplied);
            sample.fill(0);
            QPainter p(&sample);p.translate(.5-at.x(),.5-at.y());
            if (row.vectorArt) drawVector(p,row.vectorAt(local),row.reveal.at(local),local);
            else drawTitle(p,*row.title,row.reveal.at(local),local);
            p.end();
            hit=qAlpha(sample.pixel(0,0))>0;
        } else if (!row.instance.source.isEmpty()) hit=symbolBounds(doc,i,frame).contains(at);
        if (hit) {
            int child=i;
            while (child>parent && rows.at(child).stack.depth>rows.at(parent).stack.depth+1) --child;
            return child>parent ? child : -1;
        }
    }
    return -1;
}

bool Canvas::canEditPixels(QPointF point,bool editingPuppet) const {
    if (readOnlyPreview()) return false;
    if (!editingPuppet && !restArtwork && s.artwork() && s.artwork()->puppet) {
        QToolTip::showText(mapToGlobal(point.toPoint()),
                           "Use Puppet Warp to pose the pins or Rig → Edit rest artwork to paint the source.");
        return false;
    }
    if (!restArtwork && (s.row().mesh ||
        (s.row().binding.mode!=BindMode::Off && rigOwner(s.project.doc,s.target.row)>=0))) {
        QToolTip::showText(mapToGlobal(point.toPoint()),
                           "Choose Rig → Edit rest artwork before drawing on this layer.");
        return false;
    }
    if (artworkTransform().isInvertible() && timelineOpacity(bypassEffects ? withoutEffects(s.project.doc) : s.project.doc, s.target.row, s.target.frame) > 0)
        return true;
    QToolTip::showText(mapToGlobal(point.toPoint()),
                       "Increase the layer or group scale and opacity before editing pixels.");
    return false;
}

Canvas::View Canvas::viewState() const {
    const double fit=stageFitScale();
    return {pan,manualScale ? *manualScale/fit : 1.,angle,mirrorX,mirrorY,cameraPreview,
            selection,fillOptions,context,contextToStage,autoFit(),fit};
}

void Canvas::restoreView(const View &view) {
    pan=view.pan;
    angle=view.angle;
    mirrorX=view.mirrorX;
    mirrorY=view.mirrorY;
    cameraPreview=view.throughCamera;
    // Symbols can change the available editor area. Use the saved fit
    // basis so returning to a parent preserves its absolute manual scale.
    manualScale.reset();
    if (!view.autoFit || view.zoom!=1. || !pan.isNull())
        manualScale=view.zoom*(view.stageFit>0 ? view.stageFit : stageFitScale());
    selection=view.selection;
    fillOptions=view.fill;
    context=view.context;
    contextToStage=view.contextToStage;
    notifyView();
}

void Canvas::notifyView() {
    if (adjustment) positionShapeBar();
    if (editingSelection() || polygonActive()) positionSelectionBar();
    updateCursor();
    update();
    if (viewChanged) viewChanged();
}

void Canvas::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    notifyView();
}

bool Canvas::acceptsNavigation() const {
    return !playing && !cameraPreview && onions.flipFrame<0 && traceImage.isNull() &&
           (!selectionEdit || selectionEdit->handle<0) &&
           !panning && !pendingStroke && !figureActive() && !selecting && !filling && !picker.active() &&
           !inspecting && !effectDrag && !rulerDrag && !handles.dragging() &&
           (adjustment ? !adjustment->dragging() : !tracing);
}

void Canvas::resetView() {
    pan = {};
    manualScale.reset();
    angle = 0;
    mirrorX = mirrorY = false;
    notifyView();
}

void Canvas::fitStage() {
    if (!acceptsNavigation()) return;
    pan={};
    manualScale=stageFitScale();
    notifyView();
}

void Canvas::setAutoFit(bool enabled) {
    if (!acceptsNavigation() || enabled==autoFit()) return;
    if (enabled) {
        pan={};
        manualScale.reset();
    } else manualScale=stageFitScale();
    notifyView();
}

void Canvas::centerOnStage(QPointF point) {
    if (!acceptsNavigation() || !std::isfinite(point.x()) || !std::isfinite(point.y())) return;
    manualScale=viewScale();
    pan+=QRectF(rect()).center()-sceneTransform().map(point);
    notifyView();
}

void Canvas::focusArtwork() {
    if (!acceptsNavigation() || (!motion && !s.artwork())) return;
    const QRectF bounds = motion ? handles.bounds(s.project.doc, s.target.row, s.target.frame) :
                                   QRectF(handles.ink(s.artwork()->pixels));
    if (bounds.isEmpty()) return;
    manualScale=viewScale();
    pan += QPointF(rect().center()) - artworkTransform().map(bounds.center());
    notifyView();
}

void Canvas::orient(int rotation, bool horizontal, bool vertical) {
    if (!acceptsNavigation()) return;
    const auto center=QRectF(rect()).center();
    const auto point=sceneTransform().inverted().map(center);
    angle=rotation;
    mirrorX=horizontal;
    mirrorY=vertical;
    if (manualScale) pan+=center-sceneTransform().map(point);
    notifyView();
}

void Canvas::rotate(int degrees) {
    orient((angle + degrees%360) % 360, mirrorX, mirrorY);
}

void Canvas::flip(bool horizontal) {
    orient(angle,horizontal ? !mirrorX : mirrorX,horizontal ? mirrorY : !mirrorY);
}

void Canvas::setViewScale(double scale) {
    zoomAt(scale,QRectF(rect()).center());
}

void Canvas::zoomBy(double factor, QPointF anchor) {
    zoomAt(viewScale()*factor,anchor);
}

void Canvas::zoomAt(double scale, QPointF anchor) {
    if (!acceptsNavigation() || !std::isfinite(scale) || scale<=0) return;
    if (polygonActive()) polygonHover=anchor;
    const auto point=sceneTransform().inverted().map(anchor);
    const auto [low,high]=scaleRange();
    manualScale=std::clamp(scale,low,high);
    pan+=anchor-sceneTransform().map(point);
    notifyView();
}

void Canvas::wheelEvent(QWheelEvent *event) {
    const double delta = event->pixelDelta().isNull() ? event->angleDelta().y() / 120. : event->pixelDelta().y() / 70.;
    zoomBy(std::pow(1.15, delta), event->position());
    event->accept();
}

void Canvas::updateCursor() {
    if (readOnlyPreview()) {setCursor(Qt::ArrowCursor);return;}
    if (navigationHand) {setCursor(panning?Qt::ClosedHandCursor:Qt::OpenHandCursor);return;}
    if (sampleReceiver && !panning) {setCursor(Qt::CrossCursor);return;}
    if (!drawingWithDrawer && inspector && !inspector->allowsDrawing() && !panning) {
        setCursor(inspector->cursorAt(mapFromGlobal(QCursor::pos()),sceneTransform()));
        return;
    }
    if (rulerMode && !panning) {setCursor(rulerDrag ? Qt::ClosedHandCursor : Qt::CrossCursor);return;}
    if (editingShape()) {setCursor(Qt::CrossCursor);return;}
    if (effectInput() && !panning) {
        setCursor(fx.picking ? Qt::CrossCursor : fx.comparison==1 ? Qt::SplitHCursor : Qt::ArrowCursor);
        return;
    }
    if (motionInput() && !panning) {
        setCursor(Qt::SizeAllCursor);
        return;
    }
    if (panning || tool == Tool::Hand) {
        setCursor(panning ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
        return;
    }
    if (tool == Tool::Picker || tool == Tool::Fill || tool == Tool::Select || tool == Tool::Figure) {
        setCursor(Qt::CrossCursor);
        return;
    }
    const auto map = artworkTransform();
    const QTransform linear(map.m11(),map.m12(),map.m21(),map.m22(),0.,0.);
    QPainterPath tip;
    const bool flat=brush.tip==rectangleTip() && !s.project.doc.layers.isEmpty() && !s.graphicRow().vectorArt;
    if (flat) {
        const auto extent=tipExtent(brushSize(),double(brush.tip.width())/brush.tip.height(),brush.dynamics);
        tip.addRect(-extent.width()/2.,-extent.height()/2.,extent.width(),extent.height());
        tip=QTransform().rotate(brush.angle).map(tip);
    } else tip.addEllipse(QPointF(),brushSize()/2.,brushSize()/2.);
    const auto outline=linear.map(tip);
    const auto bounds=outline.boundingRect();
    const double span=std::max(bounds.width(),bounds.height());
    if (span < 5 || span > (flat ? 160 : 100)) {
        setCursor(Qt::CrossCursor);
        return;
    }
    const int diameter = qCeil(span);
    QPixmap cursor(diameter + 6, diameter + 6);
    cursor.fill(Qt::transparent);
    QPainter p(&cursor);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(cursor.width() / 2., cursor.height() / 2.);
    for (const auto &pen : {QPen(Qt::white, 2.5), QPen(Qt::black, 1)}) {
        p.setPen(pen);
        p.drawPath(outline);
    }
    p.end();
    setCursor(QCursor(cursor));
}

// Conjugate each stage transform into the layer's coordinate system once
// per stroke. Zoom, viewport flips and parent transforms stay out of the trace.
QVector<QTransform> Canvas::drawingCopies() const {
    const auto doc=bypassEffects ? withoutEffects(s.project.doc) : s.project.doc;
    if (symmetryPaused) return {QTransform{}};
    auto copies=symmetryTransforms(symmetry,doc.size);
    if (copies.size()>1) {
        auto world=worldTransform(doc,doc.size,s.target.row,s.target.frame);
        if (const auto *drawing=doc.layers.at(s.target.row).at(s.target.frame))
            world=artworkSpace(doc,s.target.row,*drawing,s.target.art,s.target.frame,s.target.frame)*world;
        bool ok=false;
        const auto local=world.inverted(&ok);
        if (!ok) return {QTransform{}};
        for (int i=1;i<copies.size();++i) copies[i]=world*copies.at(i)*local;
    }
    return copies;
}
static Stroke mappedStroke(Stroke stroke,const QTransform &t) {
    if (!t.isIdentity()) for (auto &sample : stroke.points) sample.position=t.map(sample.position);
    return stroke;
}
QRect stampCopies(Surface &surface,const Stroke &stroke,const QVector<QTransform> &copies,
                  const QImage &mask,bool locked,double prior,QVector<DabState> &states) {
    const auto index=stroke.points.size()-1;
    const bool textured=stroke.brush.active();
    QRect dirty=textured ? paintDabs(surface,stroke,index,mask,locked,prior,{},&states[0]) :
                           paintSegment(surface,stroke,mask,locked);
    if (copies.size()<2) return dirty;
    Stroke tail=stroke;
    tail.points=stroke.points.sliced(std::max<qsizetype>(0,stroke.points.size()-2));
    QVector<QLineF> seen{{tail.points.first().position,tail.points.last().position}};
    for (int i=1;i<copies.size();++i) {
        auto copy=mappedStroke(tail,copies[i]);
        const QLineF segment(copy.points.first().position,copy.points.last().position);
        if (std::any_of(seen.cbegin(),seen.cend(),[&](const QLineF &line){
            return QLineF(segment.p1(),line.p1()).length()<1.e-6 &&
                   QLineF(segment.p2(),line.p2()).length()<1.e-6;
        })) continue;
        seen.append(segment);
        dirty |= textured ? paintDabs(surface,stroke,index,mask,locked,prior,copies[i],
                                                    &states[states.size()==1 ? 0 : i]) :
                            paintSegment(surface,copy,mask,locked);
    }
    return dirty;
}
namespace {
EraseResult eraseLayer(Layer &layer,const Stroke &stroke,bool whole,int frame,QString &error) {
    if (layer.morph.isEmpty() && std::none_of(layer.vectorArt->shapes.cbegin(),layer.vectorArt->shapes.cend(),
        [](const VectorShape &s){return !s.hiddenSegments.isEmpty();})) return erasePaths(*layer.vectorArt,stroke,whole);
    // Work on the displayed pose for hit testing. A cut on a static path
    // may renumber its neighbors, so carry their tracks to the new indices.
    const auto posed=layer.vectorAt(frame);
    VectorArt output;
    Morph keys;
    bool changed=false;
    for (int i=0;i<posed.shapes.size();++i) {
        auto it=layer.morph.lowerBound({i,0});
        const bool animated=it!=layer.morph.end() && it.key().first==i;
        auto original=layer.vectorArt->shapes.at(i);
        const bool masked=!whole && (animated || !original.hiddenSegments.isEmpty()) &&
            original.width>0 && (original.strokeGradient || original.stroke.alpha());
        if (masked) {
            const auto result=cutAnimatedStroke(original,posed.shapes.at(i).path,stroke);
            if (result==EraseResult::TooComplex) return result;
            changed|=result==EraseResult::Changed;
            for (;it!=layer.morph.end() && it.key().first==i;++it)
                keys.insert({int(output.shapes.size()),it.key().second},it.value());
            output.shapes.append(std::move(original));
            continue;
        }
        VectorArt single{{posed.shapes[i]}};
        const auto result=erasePaths(single,stroke,whole);
        if (result==EraseResult::TooComplex) return result;
        if (result==EraseResult::Changed) {
            if (animated && !whole) {
                error="This animated fill has no outline. Choose a stroked path to make a reversible cut.";
                return EraseResult::Unchanged;
            }
            output.shapes+=single.shapes;
            changed=true;
        } else {
            for (;it!=layer.morph.end() && it.key().first==i;++it)
                keys.insert({int(output.shapes.size()),it.key().second},it.value());
            output.shapes.append(layer.vectorArt->shapes.at(i));
        }
        if (output.shapes.size()>MaxVectorShapes) return EraseResult::TooComplex;
    }
    if (!changed) return EraseResult::Unchanged;
    layer.vectorArt=std::move(output);
    layer.morph=std::move(keys);
    return EraseResult::Changed;
}
}

static VectorShape assistedVector(const Stroke &stroke,bool pressure,const QTransform &matrix,const QPainterPath &path) {
    if (path.isEmpty() || pressure) return vectorStroke(mappedStroke(stroke,matrix),pressure);
    VectorShape shape;
    shape.path=matrix.map(path);
    shape.stroke=stroke.color;
    shape.width=stroke.width;
    return shape;
}

bool Canvas::vectorPressure() const {
    return s.trace.brush.target==InkTarget::VectorShape ||
        (s.trace.brush.target==InkTarget::Automatic && pressureShape && tablet);
}
// A live preview must keep the owning drawing intact so that sibling
// artwork, group effects and masks still render while a path is moving.
template<class Edit>
static bool editDraftPaths(const Session &s,Document &draft,Edit edit) {
    if (!s.graphicChild()) return edit(draft.layers[s.target.row]);
    auto &art=s.propertyArt(draft);
    auto projected=artworkLayer(art);
    if (!edit(projected)) return false;
    setGraphic(art,projected);
    return true;
}

static bool movePaths(const Session &s,Document &draft,const QPainterPath &outline,QPointF delta,bool pointsOnly,bool remove) {
    return editDraftPaths(s,draft,[&](Layer &row){
        if (row.morph.isEmpty()) return shiftRegion(*row.vectorArt,outline,delta,pointsOnly,remove);
        return pointsOnly && !remove && moveAnimatedPoints(row,outline,delta,s.sourceFrame(),s.graphicChild()?s.drawing()->begin:0);
    });
}

void Canvas::previewPush(const Stroke &stroke,bool reset) {
    if (reset || !shapePreview) shapePreview=s.project.doc;
    Stroke segment=stroke;
    if (!reset && segment.points.size()>2) segment.points=stroke.points.last(2);
    editDraftPaths(s,*shapePreview,[&](Layer &row){
        bool moved=false;
        for (const auto &matrix:std::as_const(copies))
            moved|=pushAnimatedPoints(row,mappedStroke(segment,matrix),s.sourceFrame(),
                                      s.graphicChild()?s.drawing()->begin:0,selection.mask);
        return moved;
    });
}

bool Canvas::restoreVectorCuts(int index) {
    if (!acceptsExternalEdit() || !s.graphicRow().vectorArt || !s.atSource() ||
        s.targetLocked() || !s.graphicVisible() || !canEditPixels(rect().center())) return false;
    auto draft=s.project.doc;
    if (!editDraftPaths(s,draft,[&](Layer &layer){
            auto &shapes=layer.vectorArt->shapes;
            if (index<0 || index>=shapes.size() || shapes.at(index).hiddenSegments.isEmpty()) return false;
            shapes[index].hiddenSegments.clear();
            return true;
        }) || !s.commit(std::move(draft),s.target)) return false;
    update();
    if (changed) changed();
    return true;
}

bool Canvas::previewVectorCut() {
    if (!s.graphicRow().vectorArt || !s.graphicRow().morph.isEmpty() || selection.outline.isEmpty() ||
        !s.atSource() || s.targetLocked() || !s.graphicVisible()) return false;
    auto doc=s.project.doc;
    if (!movePaths(s,doc,selection.outline,{},false,true)) return false;
    previewInspector(&doc);
    return true;
}

bool Canvas::editVectorSelection(QPointF delta,bool remove) {
    if (!s.graphicRow().vectorArt || selection.outline.isEmpty() || !s.atSource() ||
        s.targetLocked() || !s.graphicVisible() || !canEditPixels(rect().center())) return false;
    auto doc=s.project.doc;
    if (!movePaths(s,doc,selection.outline,delta,selectVectorPoints,remove)) return false;
    QString error;
    if (!fitsStorage(doc,error)) {QToolTip::showText(mapToGlobal(rect().center()),error,this);return false;}
    PixelSelection mapped;
    if (!remove) mapped.apply(doc.size,selection.outline.translated(delta),SelectionOptions::Operation::Replace,0);
    return commitPixelTransform(std::move(doc),std::move(mapped));
}

void Canvas::finishVector(const QPainterPath &exact) {
    if (!vectorDrawing) return;
    vectorDrawing=tracing=false;
    auto next=s.graphicDraft();
    auto &row=next.layers[s.target.row];
    if (!row.vectorArt || s.trace.points.isEmpty()) return;
    QString error;
    bool edited=false;
    if (tool==Tool::Smudge && !s.trace.erase) {
        if (!shapePreview) previewPush(s.trace,true);
        const auto &preview=s.graphicChild()?artworkLayer(s.propertyArt(*shapePreview)):shapePreview->layers.at(s.target.row);
        if (preview.vectorArt && (preview.vectorArt!=row.vectorArt || preview.morph!=row.morph) &&
            validVector(*preview.vectorArt) && validMorph(*preview.vectorArt,preview.morph)) {
            if (fitsStorage(*shapePreview,error)) s.commit(std::move(*shapePreview),s.target);
        }
        shapePreview.reset();
        if (!error.isEmpty()) QToolTip::showText(mapToGlobal(rect().center()),error,this);
        update();changed();return;
    }
    const int before=row.vectorArt->shapes.size();
    for (const auto &matrix : std::as_const(copies)) {
        const auto stroke=mappedStroke(s.trace,matrix);
        if (s.trace.erase) {
            // Keep the original segment indices for Restore cuts, even if
            // the artist has not added the first morph key yet.
            const auto result=trimEraser ? trimAnimatedPaths(row,stroke,s.sourceFrame()) :
                eraseLayer(row,stroke,wholePathEraser,s.sourceFrame(),error);
            if (result==EraseResult::TooComplex) error="The cut would create too many points. Try a shorter stroke.";
            if (!error.isEmpty()) break;
            edited |= result==EraseResult::Changed;
        } else {
            auto path=assistedVector(s.trace,vectorPressure(),matrix,exact);
            if (brush.autoFill && path.width>0 && !path.path.isEmpty() &&
                QLineF(path.path.elementAt(0),path.path.currentPosition()).length()<=std::max(2.,path.width)) {
                path.path.closeSubpath();
                path.fill=stroke.color;
            }
            auto &shapes=row.vectorArt->shapes;
            if (std::find(shapes.cbegin()+before,shapes.cend(),path)==shapes.cend())
                shapes.append(std::move(path));
            edited=true;
        }
    }
    if (edited && !s.trace.erase && s.trace.brush.behind && before>0 && row.morph.isEmpty()) {
        auto &shapes=row.vectorArt->shapes;
        std::rotate(shapes.begin(),shapes.begin()+before,shapes.end());
    }
    if (!edited && error.isEmpty()) {update();return;}
    if (!row.vectorArt->shapes.isEmpty() && !validVector(*row.vectorArt)) {
        error="This stroke exceeds the path limit. Draw a shorter stroke or add another layer.";
    }
    if (error.isEmpty()) {
        auto doc=s.restoreGraphic(std::move(next));
        if (fitsStorage(doc,error) && !s.commit(std::move(doc),s.target)) error="Cannot apply this stroke.";
    }
    if (!error.isEmpty()) QToolTip::showText(mapToGlobal(rect().center()),error,this);
    update();
    changed();
}

void Canvas::armShape(QPointF screen,bool start,bool stop) {
    if (stop || !shapeAssist || strokeRuler || curvedGuideStroke()) {
        shapeTimer.stop();
        priorInk.reset();
        return;
    }
    holdPointer=screen;
    if (start) {holdOrigin=screen;shapeTimer.stop();return;}
    // Tiny movements on a stationary tablet must not restart the hold.
    if (QLineF(holdOrigin,screen).length()>3.) {
        holdOrigin=screen;
        shapeTimer.start(std::max(1,shapeHoldMs));
    }
}
bool Canvas::recognizeNow() {
    shapeTimer.stop();
    if (!shapeAssist || strokeRuler || curvedGuideStroke() || !tracing || adjustment ||
        (tool!=Tool::Pen && tool!=Tool::Eraser && tool!=Tool::Smudge) ||
        (!vectorDrawing && !priorInk) || s.trace.points.size()<2) return false;
    QPolygonF input;
    input.reserve(s.trace.points.size());
    for (const auto &sample:std::as_const(s.trace.points)) input.append(sample.position);
    const auto view=artworkTransform();
    const auto bounds=view.map(input).boundingRect();
    if (std::max(bounds.width(),bounds.height())<14.) return false;
    const auto detected=recognizeShape(input,3.);
    if (!detected) return false;
    adjustment.emplace(input,*detected,view.inverted().map(holdPointer));
    shapeTablet=tablet;
    updateShape();
    showShapeBar();
    updateCursor();
    if (changed) changed();
    return true;
}
void Canvas::updateShape() {
    fitted=adjustment->trace(s.trace);
    shapePreview.reset();
    if (vectorDrawing && tool==Tool::Smudge && !s.trace.erase) previewPush(fitted,true);
    if (!vectorDrawing) {
        // The original stroke and its checkpoint stay untouched throughout
        // the adjustment. Rebuild from the pre-stroke ink, with the same
        // dab seed, selection, symmetry transforms and wet pickup source.
        Surface surface=*priorInk;
        const bool locked=s.row().alphaLocked || s.artwork()->alphaLocked;
        QVector<DabState> states;
        if (fitted.brush.active()) {
            states.resize(fitted.brush.wetActive() ? copies.size() : 1);
            if (fitted.brush.wetActive()) for (auto &state:states) state.pickup=priorInk->tiles;
        }
        Stroke stroke=fitted;
        stroke.points.clear();
        stroke.points.reserve(fitted.points.size());
        double distance=0;
        for (const auto &point:std::as_const(fitted.points)) {
            stroke.points.append(point);
            stampCopies(surface,stroke,copies,selection.mask,locked,distance,states);
            if (stroke.points.size()>1)
                distance+=QLineF(stroke.points.at(stroke.points.size()-2).position,point.position).length();
        }
        if (stroke.brush.autoFill && !stroke.erase && stroke.points.size()>=4 &&
            QLineF(stroke.points.first().position,stroke.points.last().position).length()<=std::max(2.,stroke.width)) {
            VectorShape shape;
            shape.path=adjustment->path();shape.path.closeSubpath();shape.fill=stroke.color;shape.width=0;
            paintFigure(surface,shape,stroke,copies,selection.mask,locked);
        }
        shapePreview=s.project.doc;
        auto &row=shapePreview->layers[s.target.row];
        auto &drawing=row.drawings[row.indexAt(s.target.frame)];
        drawing.artwork[s.target.art].pixels=std::move(surface);
    }
    if (previewChanged) previewChanged();
    update();
}
bool Canvas::shapePointer(bool start,bool stop,bool pen,QPointF point,Qt::KeyboardModifiers mods,
                          quint64 time,double pressure,double tx,double ty,std::optional<double> rotation) {
    const auto view=artworkTransform();
    if (start) {
        if (adjustment->dragging()) return true;
        if (!adjustment->press(point,view)) {
            // A new stroke outside the handles accepts the previous shape.
            applyShape();
            return false;
        }
        shapeTablet=pen;
        setCursor(Qt::ClosedHandCursor);
        return true;
    }
    if (shapeTablet!=pen || !adjustment->dragging()) return true;
    if (adjustment->move(point,view,mods.testFlag(Qt::ShiftModifier))) updateShape();
    if (stop) {
        if (adjustment->holding()) {
            // Pen-up belongs to the freehand fallback. Movement after the
            // hold adjusted the shape, so do not append that drag as ink.
            const auto last=s.trace.points.constLast();
            auto pos=last.position;
            if (QLineF(point,holdPointer).length()<3. && !guide.assist) pos=view.inverted().map(point);
            s.trace.points.append({std::max(last.timeMs,time),pos,std::clamp(pressure,0.,1.),tx,ty,rotation});
            if (!vectorDrawing) {
                const bool locked=s.row().alphaLocked || s.artwork()->alphaLocked;
                stampCopies(s.pixels(),s.trace,copies,selection.mask,locked,brushDistance,dabStates);
            }
            dabStates.clear();
        }
        adjustment->release();
        positionShapeBar();
        updateCursor();
        update();
    }
    return true;
}
void Canvas::applyShape() {endShape(true);}
void Canvas::restoreFreehand() {endShape(false);}
void Canvas::endShape(bool apply) {
    if (!adjustment) return;
    auto exact=apply ? adjustment->path() : QPainterPath{};
    if (apply && shapePreview && !vectorDrawing) {
        const auto &row=shapePreview->layers.at(s.target.row);
        const auto &surface=row.at(s.target.frame)->artwork.at(s.target.art).pixels;
        // An adjustment entirely outside a selection must not erase a
        // visible freehand stroke or create an empty history entry.
        if (surface.tiles==priorInk->tiles) {
            apply=false;
            QToolTip::showText(mapToGlobal(rect().center()),"No editable pixels here. Kept the freehand stroke.",this);
        } else s.pixels()=surface;
    }
    if (apply) s.trace=std::move(fitted);
    fitted={};
    shapeTimer.stop();
    adjustment.reset();
    shapePreview.reset();
    priorInk.reset();
    dabStates.clear();
    if (shapeBar) shapeBar->hide();
    updateCursor();
    if (vectorDrawing) finishVector(exact);
    else {
        tracing=false;
        update();
        if (changed) changed();
    }
}

void Canvas::setInspector(CanvasInspector *panel) {
    if (panel==inspector) return;
    cancelInspectorGesture();
    if (inspectorDraft) previewInspector(nullptr);
    inspector=panel;
    setMouseTracking(motion || rulerMode || inspector);
    updateCursor();
    update();
}

void Canvas::previewInspector(const Document *draft) {
    if (draft) inspectorDraft=*draft;
    else inspectorDraft.reset();
    if (previewChanged) previewChanged();
    update();
}

void Canvas::sampleForInspector(std::function<void(QColor)> receiver) {
    finish();
    setFocus();
    sampleReceiver=std::move(receiver);
    updateCursor();
}

bool Canvas::cancelInspectorGesture() {
    const bool active=inspecting || inspectorDraft || sampleReceiver;
    inspecting=false;
    if (sampleReceiver) {
        picker.cancel();
        auto receiver=std::exchange(sampleReceiver,{});
        receiver({});
    }
    const bool handled=inspector && inspector->cancel();
    // Transform keeps a pending pose between drags. Cancelling one drag
    // restores that pose and publishes its preview again.
    if (inspector && inspector->transformsPixels()) {
        updateCursor();
        return handled;
    }
    if (!active && !handled) return false;
    previewInspector(nullptr);
    updateCursor();
    return true;
}

bool Canvas::inspectPointer(bool start,bool end,bool pen,QPointF point,Qt::KeyboardModifiers mods,double pressure) {
    if (sampleReceiver) {
        if (start) beginPick(point,pen,mods);
        else if (picker.active()) movePick(point,pen,end);
        return true;
    }
    if (drawingWithDrawer || !inspector || panning || picker.active() || tracing || pendingStroke || filling || selecting) return false;
    const auto view=sceneTransform();
    if (inspecting && (pen!=inspectorPen || start)) return true;
    inspector->pointer(point,pressure);
    if (inspecting) {
        if (end) inspecting=false;
        inspector->move(point,view,mods,end);
        update();
        return true;
    }
    if (start && inspector->press(point,view,mods)) {
        inspecting=true;
        inspectorPen=pen;
        update();
        return true;
    }
    if (inspector->allowsDrawing()) return false;
    setCursor(inspector->cursorAt(point,view));
    return true;
}

void Canvas::finish() {
    if (visiblePickOffer) visiblePickOffer->hide();
    cancelFillRetry();
    cancelFigure();
    if (inspecting || sampleReceiver) cancelInspectorGesture();
    cancelEffectDrag();
    cancelRulerDrag();
    strokeRuler.reset();
    freeStroke=false;
    shapeTimer.stop();
    if (adjustment) applyShape();
    priorInk.reset();
    if (vectorDrawing) finishVector();
    if (panning) {
        panning=false;
        notifyView();
    }
    cancelMotion();
    pendingStroke = false;
    dabStates.clear();
    cancelSelectionGesture();
    if (filling) {
        filling = false;
        reference = {};
        fillPreview.reset();
        if (previewChanged) previewChanged();
        update();
    }
    if (!tracing) return;
    tracing = false;
    changed();
}

bool Canvas::gesture(bool start, bool stop, bool pen, QPointF point, Qt::KeyboardModifiers modifiers) {
    if (editingSelection()) {
        regionGesture(start,stop,pen,point,modifiers);
        return true;
    }
    if (tool==Tool::Figure) {
        figureEvent(start,stop,pen,point,modifiers);
        return true;
    }
    if (tool != Tool::Select && tool != Tool::Fill) return false;
    if (start && !canEditPixels(point)) return true;
    if (tool==Tool::Select) {
        if (start && s.graphicRow().vectorArt && hasSelection() && !polygonActive() && !modifiers &&
            selection.outline.contains(artworkTransform().inverted().map(point))) {
            prepare();
            if (!selectVectorPoints && !s.graphicRow().morph.isEmpty()) {
                QToolTip::showText(mapToGlobal(point.toPoint()),"Choose Lasso vector points to move this pose and keep the animation.",this);
                return true;
            }
            if (!s.atSource() || s.targetLocked() || !s.graphicVisible()) {
                QToolTip::showText(mapToGlobal(point.toPoint()),"Choose a visible, unlocked vector source.",this);
                return true;
            }
            tablet=pen;
            movingVectors=selecting=true;
            dragStart=artworkTransform().inverted().map(point);
            return true;
        }
        if (movingVectors && tablet==pen) {
            const auto delta=artworkTransform().inverted().map(point)-dragStart;
            if (stop) {
                cancelSelectionGesture();
                editVectorSelection(delta);
                changed();
            } else {
                shapePreview=s.project.doc;
                movePaths(s,*shapePreview,selection.outline,delta,selectVectorPoints,false);
            }
            update();
            return true;
        }
        if (selectionOptions.shape==SelectionOptions::Shape::Polygon) {
            if (start) polygonPoint(point,false,modifiers);
            else if (polygonActive()) {polygonHover=point; update();}
        } else if (start || (selecting && tablet==pen)) {
            if (start) tablet=pen;
            selectGesture(start,stop,point,modifiers);
        }
        return true;
    }
    if (s.graphicRow().vectorArt) {
        if (!start || !s.atSource() || s.targetLocked() ||
            !s.graphicVisible() || s.graphicRow().reveal.at(s.sourceFrame())<=0) return true;
        prepare();
        auto next=s.graphicDraft();
        auto &layer=next.layers[s.target.row];
        auto art=layer.vectorAt(s.sourceFrame());
        auto fill=color;
        fill.setAlphaF(fill.alphaF()*strength/100.);
        const auto at=artworkTransform().inverted().map(point);
        vectorGaps.clear();
        ++vectorGapGeneration;
        update();
        const bool connected=layer.morph.isEmpty() && recolorConnected && cel::recolorConnected(art,at,fill);
        // A line on another layer can divide a closed shape on this one.
        // In multi-layer mode prefer that smaller face over the entire path.
        const bool regions=!connected && layer.morph.isEmpty() && vectorRegions;
        const auto network=[&] {
            return fillVectorNetwork(s,art,at,fill,mergeRegions,vectorAllLayers,vectorCloseGap,vectorGaps);
        };
        const bool closed=!connected && !(regions && vectorAllLayers) && fillPathAt(art,at,fill);
        if (connected || closed || (regions && network())) {
            if (!layer.morph.isEmpty()) {
                // Keep base geometry and keys when recoloring a posed path.
                for (int i=0;i<art.shapes.size();++i) {
                    auto &shape=layer.vectorArt->shapes[i];
                    shape.fill=art.shapes.at(i).fill;
                    shape.gradient=art.shapes.at(i).gradient;
                }
            } else layer.vectorArt=std::move(art);
            QString error;
            auto doc=s.restoreGraphic(std::move(next));
            if (fitsStorage(doc,error) && s.commit(std::move(doc),s.target)) changed();
            else if (!error.isEmpty()) QToolTip::showText(mapToGlobal(point.toPoint()),error,this);
        } else if (!vectorGaps.isEmpty()) {
            setProperty("openPathFrame",s.target.frame+1);
            setProperty("openPathLayer",s.row().id);
            setProperty("openPathGraphic",s.graphicRow().id);
            QTimer::singleShot(2500,this,[this,generation=vectorGapGeneration]{
                if (generation==vectorGapGeneration) {vectorGaps.clear();update();}
            });
            update();
        }
        return true;
    }
    const auto scene = artworkTransform().inverted().map(point);
    if (start) {
        if (filling) return true;
        cancelFillRetry();
        lastFill.reset();
        const QRectF paper({}, s.project.doc.size);
        if (!paper.contains(scene) || !paper.contains(sceneTransform().inverted().map(point))) return true;
        seed = {qFloor(scene.x()), qFloor(scene.y())};
        const bool replaying = !traceImage.isNull();
        prepare();
        if (replaying || !s.blocked().isEmpty()) { changed(); return true; }
        tablet = pen;
        reference=sampleLayer(fillOptions);
        if (reference.isNull()) {
            QToolTip::showText(mapToGlobal(point.toPoint()), "Reference unavailable on this frame. "
                               "Choose another boundary in Fill settings.", this);
            return true;
        }
        filling = true;
        dragStart = point;
        previewThreshold = -1;
    }
    if (pen != tablet) return true;
    if (filling) {
        const int threshold = std::clamp(fillOptions.threshold + qRound(point.x() - dragStart.x()), 0, 255);
        if (threshold != previewThreshold) {
            auto options = fillOptions;
            options.threshold = previewThreshold = threshold;
            auto paint = color;
            paint.setAlphaF(paint.alphaF()*strength / 100.);
            fillPreview.reset();
            fillPreview = previewFill(s, reference, seed, options, paint, selection.mask, linearBlend);
            if (!start && !stop && previewChanged) previewChanged();
        }
        if (stop) {
            fillOptions.threshold = previewThreshold;
            const auto prior=s.version;
            auto paint=color;
            paint.setAlphaF(paint.alphaF()*strength/100.);
            if (fillPreview && s.commit(std::move(*fillPreview), s.target))
                lastFill=FillStamp{s.project.id,s.project.doc.activeScene,s.target,s.version,prior,
                                   selection.mask.cacheKey(),seed,paint,linearBlend};
        }
    } else return true;
    if (stop) finish();
    else update();
    if (start || stop) changed();
    return true;
}

// A plain ink layer over independently filtered raster layers still
// changes only the stamped pixels. Keep the conservative redraw path for
// transformed artwork, masks, groups, animated parents and effects on ink.
static bool filteredBackdrop(const Document &doc,int ink) {
    bool found=false;
    for (int i=0;i<doc.layers.size();++i) {
        const auto &row=doc.layers.at(i);
        if (row.special() || row.stack!=Stack{} || row.parentId || row.skeleton || row.mesh ||
            row.playback || !row.motion.empty() || !row.parentOffset.isIdentity()) return false;
        if (row.effects.isEmpty()) continue;
        if (i<=ink) return false;
        for (const auto &fx:row.effects)
            if (fx.enabled && spatialEffect(fx.type)) found=true;
    }
    return found;
}

void Canvas::releasePreviews(bool seeking) {
    if (seeking && !motion && !fx.active && !inspector && !activePreview() &&
        filteredBackdrop(s.project.doc,s.target.row))
        previews.seekBackdrop(s.project.doc,s.target.frame,s.version,s.target.row);
    else previews.clear();
}

void Canvas::sample(bool start, bool stop, bool pen, quint64 time, QPointF pt, double pressure,
                    double tx, double ty, std::optional<double> rotation, bool eraser) {
    if (start && !canEditPixels(pt)) return;
    const bool wasPlaying=playing;
    const auto previousVersion=s.version;
    // A masked or textured stroke can create its cel on the first move
    // that leaves a mark, later than the initial press.
    const bool existing=(!start && !pendingStroke) || s.drawing();
    const auto transform = artworkTransform();
    auto pos = transform.inverted().map(pt);
    if (start) {
        const QRectF paper({}, s.project.doc.size);
        if (tracing || pendingStroke || !paper.contains(pos) ||
            !paper.contains(sceneTransform().inverted().map(pt))) return;
        if (!traceImage.isNull()) {
            prepare();
            changed();
            return;
        }
        prepare();
        const bool erase = tool == Tool::Eraser || eraser;
        const bool locked = s.row().alphaLocked || (s.artwork() && s.artwork()->alphaLocked);
        // A constrained stroke may start outside the selection and enter it
        // later. Delay its checkpoint until the first actual pixel change.
        guideAxis=-1;
        vectorDrawing=s.graphicRow().vectorArt.has_value();
        if (vectorDrawing && (!s.atSource() || s.targetLocked() ||
            !s.graphicVisible() || s.graphicRow().reveal.at(s.sourceFrame())<=0)) {
            vectorDrawing=false;
            QToolTip::showText(mapToGlobal(pt.toPoint()),"Choose a visible, unlocked source frame to draw paths.",this);
            return;
        }
        const bool smearing=tool==Tool::Smudge && !erase;
        const bool overrideOutput=tool==Tool::Pen && !erase && nextStroke.has_value();
        const auto &output=overrideOutput ? *nextStroke : brush;
        if (tool==Tool::Pen && !erase && output.target!=InkTarget::Automatic &&
            (output.target==InkTarget::Pixel)==vectorDrawing) {
            vectorDrawing=false;
            QToolTip::showText(mapToGlobal(pt.toPoint()),output.target==InkTarget::Pixel ?
                "Choose pixel artwork for this brush." : "Choose a vector layer for this brush.",this);
            return;
        }
        pendingStroke = !vectorDrawing && (smearing || hasSelection() || output.active() || (locked && !erase));
        if (!vectorDrawing && (!s.blocked().isEmpty() || (!pendingStroke && !s.startStroke()))) {
            pendingStroke = false;
            changed();
            return;
        }
        const auto view=sceneTransform();
        snapOrigin=view.inverted().map(pt);
        const double tolerance=12./std::max(.00001,std::hypot(view.m11(),view.m12()));
        const auto &rulers=s.project.doc.rulers;
        freeStroke=std::exchange(freehandOnce,false);
        if (!freeStroke && curvedGuideStroke() && lensLock>=0 && lensLock<3) {
            const auto size=s.project.doc.size;
            const auto center=QPointF(guide.origin.x()*size.width(),guide.origin.y()*size.height());
            if (lensLock!=2 || QLineF(center,snapOrigin).length()>.001) guideAxis=lensLock;
        }
        const int snap=freeStroke?-1:snapRuler(rulers,snapOrigin,tolerance);
        strokeRuler.reset();
        if (snap>=0) strokeRuler=rulers.at(snap);
        priorInk.reset();
        if (shapeAssist && !strokeRuler && !curvedGuideStroke() && !vectorDrawing)
            priorInk=s.artwork() ? s.artwork()->pixels : Surface{TileEdge,{},s.project.doc.size};
        copies=drawingCopies();
        tracing = !pendingStroke;
        tablet = pen;
        QColor paint = smearing ? QColor(Qt::white) : color;
        paint.setAlphaF(paint.alphaF()*strength / 100.);
        s.trace = Stroke{{}, paint, double(erase ? eraserSize : penSize), erase,
                         pen ? (eraser ? "eraser" : "pen") : "mouse"};
        brushDistance=0;
        wetUnderlay.reset();
        dabStates.clear();
        if (vectorDrawing) s.trace.brush=output;
        if (!vectorDrawing && (output.active() || smearing)) {
            auto &active=s.trace.brush;
            active=smearing ? output.smudger() : output;
            // Mirrored wet trails carry independent pigment from the same
            // original layer. Dry and dual stamps share stroke coverage
            // across symmetry arms, including where the copies overlap.
            dabStates.resize(active.wetActive() && !erase ? std::max<qsizetype>(1,copies.size()) : 1);
            if (active.wetActive() && !erase && s.artwork()) {
                wetUnderlay=s.artwork()->pixels;
                for (auto &state:dabStates) state.pickup=wetUnderlay->tiles;
            }
            s.trace.secondary=secondary;
            s.trace.secondary.setAlphaF(secondary.alphaF()*strength/100.);
            s.trace.variant=brushSequence++;
        }
        if (overrideOutput) nextStroke.reset();
        s.trace.linearBlend = linearBlend;
        s.trace.pressureExponent = pen ? pressureExponent : 1;
    }
    if ((!tracing && !pendingStroke) || tablet != pen) return;
    auto &points = s.trace.points;
    if (!points.isEmpty()) {
        time = std::max(time, points.constLast().timeMs);
        if (!stop && smoothing > 0) {
            // Reduce smoothing on fast moves and always meet the pen-up position.
            const double ms = std::max(1., double(time - points.constLast().timeMs));
            const double speed = QLineF(pos, points.constLast().position).length() / ms;
            double factor = (smoothing / 100.) / (1 + brush.catchUp*.01 * speed);
            if (brush.gap>0 && speed>0) factor=std::min(factor,brush.gap/(ms*speed));
            pos = pos * (1 - factor) + points.constLast().position * factor;
        }
    }
    const bool constrained=!freeStroke && (strokeRuler || (guide.assist && !points.isEmpty()));
    const auto stage=constrained?transform*sceneTransform().inverted():QTransform{};
    auto project=[&](QPointF local) {
        const auto raw=stage.map(local);
        const auto projected=strokeRuler ? rulerPoint(*strokeRuler,snapOrigin,raw) :
            guidePoint(guide,s.project.doc.size,snapOrigin,raw,guideAxis);
        return stage.inverted().map(projected);
    };
    if (constrained) pos=project(pos);
    if (constraintCue && (strokeRuler || guide.assist || freeStroke) && points.size()<16 && !stop)
        constraintCue(pt);
    pos.setX(std::clamp(pos.x(), -3. * MaxCanvasDimension, 3. * MaxCanvasDimension));
    pos.setY(std::clamp(pos.y(), -3. * MaxCanvasDimension, 3. * MaxCanvasDimension));
    const Sample last{time,pos,std::clamp(pressure,0.,1.),tx,ty,rotation};
    const bool curved=strokeRuler ? strokeRuler->kind==RulerKind::Rectangle || strokeRuler->kind==RulerKind::Ellipse || strokeRuler->kind==RulerKind::Curve :
        curvedGuideStroke() && (guideAxis==0 || guideAxis==1);
    // Sparse events must still paint an arc on both raster and vector rows.
    // Subdivide only where a chord would deviate visibly from the guide.
    const int limit=vectorDrawing ? 10000 : 100000;
    QVector<Sample> between;
    if (curved && !points.isEmpty() && points.size()+1<limit) {
        auto arc=[&](auto &&self,const Sample &a,const Sample &b,int depth)->void {
            if (!depth || points.size()+between.size()+1>=limit ||
                QLineF(a.position,b.position).length()<1.) return;
            const auto chord=(a.position+b.position)*.5;
            const auto middle=project(chord);
            if (QLineF(chord,middle).length()<.20 ||
                QLineF(a.position,middle).length()<.01 || QLineF(b.position,middle).length()<.01) return;
            Sample mid{a.timeMs+(b.timeMs-a.timeMs)/2,middle,(a.pressure+b.pressure)*.5,
                       (a.tiltX+b.tiltX)*.5,(a.tiltY+b.tiltY)*.5,a.rotation};
            self(self,a,mid,depth-1);
            if (points.size()+between.size()+1>=limit) return;
            between.append(mid);
            self(self,mid,b,depth-1);
        };
        arc(arc,points.constLast(),last,6);
    }
    if (vectorDrawing) {
        for (const auto &sample:std::as_const(between)) {
            points.append(sample);
            if (tool==Tool::Smudge && !s.trace.erase) previewPush(s.trace,false);
        }
        points.append(last);
        if (tool==Tool::Smudge && !s.trace.erase) previewPush(s.trace,start);
        armShape(pt,start,stop || points.size()>=limit);
        if (stop || points.size()>=limit) finishVector();
        else {update();monitor();}
        return;
    }
    const bool locked = s.row().alphaLocked || (s.artwork() && s.artwork()->alphaLocked);
    QRect dirty;
    auto paintSample=[&](const Sample &sample) {
        points.append(sample);
        if (pendingStroke) {
            Surface preview = s.artwork() ? s.artwork()->pixels : Surface{TileEdge, {}, s.project.doc.size};
            const auto area = stampCopies(preview,s.trace,copies,selection.mask,locked,brushDistance,dabStates);
            if (!area.isEmpty() && s.startStroke()) {
                dirty|=area;
                s.pixels() = std::move(preview);
                pendingStroke = false;
                tracing = true;
                start = true;
            }
        } else dirty |= stampCopies(s.pixels(),s.trace,copies,selection.mask,locked,brushDistance,dabStates);
        if (points.size()>1 && s.trace.brush.active())
            brushDistance+=QLineF(points.at(points.size()-2).position,points.last().position).length();
    };
    for (const auto &sample:std::as_const(between)) paintSample(sample);
    paintSample(last);
    armShape(pt,start,stop || points.size()>=limit);
    if ((stop || points.size()>=100000) && tracing && s.trace.brush.autoFill && !s.trace.erase &&
        points.size()>=4 && QLineF(points.first().position,points.last().position).length()<=std::max(2.,s.trace.width)) {
        auto shape=vectorStroke(s.trace,false);
        shape.path.closeSubpath();
        shape.width=0;
        shape.fill=s.trace.color;
        if (paintFigure(s.pixels(),shape,s.trace,copies,selection.mask,locked)) dirty=QRect({},s.project.doc.size);
    }
    if (stop || points.size() >= 100000) {
        tracing = pendingStroke = false;
        dabStates.clear();
    }
    if (!dirty.isEmpty()) {
        const auto area = transform.mapRect(QRectF(dirty).adjusted(-1, -1, 1, 1));
        update(area.intersected(QRectF(rect())).toAlignedRect().adjusted(-2, -2, 2, 2));
    }
    if (start || (!tracing && !pendingStroke)) {
        // A shifted copy of the current held drawing can be visible elsewhere.
        // Filters, rigs and tool overlays can also affect pixels outside the dab.
        const bool shifted=onion && (!onions.before.registration.isIdentity() ||
                                     !onions.after.registration.isIdentity());
        if (pixelsChanged && existing && !wasPlaying && !shifted && !fx.active &&
            !motion && !inspector && !shapePreview && !adjustment && !restArtwork &&
            (!needsTimeline(s.project.doc.layers,s.target.frame) || filteredBackdrop(s.project.doc,s.target.row))) {
            if (previousVersion!=s.version) previews.advanceStroke(previousVersion,s.version,s.target.row);
            pixelsChanged();
        } else changed();
    } else monitor();
}

QImage Canvas::sampleLayer(const FillOptions &options) const {
    if (!bypassEffects && !restArtwork) return fillReference(s,options);
    auto visible=s;
    if (bypassEffects) visible.project.doc=withoutEffects(visible.project.doc);
    if (restArtwork) visible.project.doc=unposed(visible.project.doc);
    return fillReference(visible,options);
}

void Canvas::beginPick(QPointF point, bool pen, Qt::KeyboardModifiers modifiers) {
    if (visiblePickOffer) visiblePickOffer->hide();
    if (tracing || pendingStroke || selecting || filling || picker.active()) return;
    const bool replaying=!traceImage.isNull();
    prepare();
    if (replaying) {changed();return;}
    const bool second=pickerSecondary || modifiers.testFlag(Qt::ShiftModifier);
    QImage image;
    QTransform map;
    if (pickerVisible || sampleReceiver) {
        auto doc=bypassEffects ? withoutEffects(s.project.doc) : s.project.doc;
        if (restArtwork) doc=unposed(doc);
        image=doc.stageImage(s.target.frame,true);
        map=sceneTransform();
    } else {
        if (!s.artwork() || s.artwork()->stack.group) {
            QToolTip::showText(mapToGlobal(point.toPoint()),"Select pixel artwork or sample all visible layers.",this);
            return;
        }
        image=sampleLayer(FillOptions{});
        map=artworkTransform();
    }
    if (picker.begin(std::move(image),map,point,second ? secondary : color,second,pickerRadius)) {
        tablet=pen;
        update();
    }
}

void Canvas::movePick(QPointF point, bool pen, bool release) {
    if (tablet!=pen) return;
    picker.move(point);
    if (release) {
        const auto sampled=picker.value();
        const bool second=picker.secondary();
        const bool transparent=!pickerVisible && !sampleReceiver && picker.inside() && !sampled.isValid();
        picker.cancel();
        if (sampleReceiver) {
            auto receiver=std::exchange(sampleReceiver,{});
            receiver(sampled);
            updateCursor();
        } else if (sampled.isValid()) {
            auto &callback=second ? pickedSecondary : picked;
            if (callback) callback(sampled);
            else (second ? secondary : color)=sampled;
        } else if (transparent) {
            if (visiblePickOffer) visiblePickOffer->deleteLater();
            auto *offer=new QPushButton("Transparent  ·  Switch to visible",this);
            visiblePickOffer=offer;
            offer->setObjectName("pickerUseVisible");
            offer->setFocusPolicy(Qt::NoFocus);
            offer->setCursor(Qt::PointingHandCursor);
            offer->adjustSize();
            offer->move(std::clamp(qRound(point.x())-offer->width()/2,4,std::max(4,width()-offer->width()-4)),
                        std::clamp(qRound(point.y())+18,4,std::max(4,height()-offer->height()-4)));
            const auto local=sceneTransform().inverted().map(point);
            connect(offer,&QPushButton::clicked,this,[this,offer,local,second,target=s.target,revision=s.version]{
                offer->hide();
                if (revision!=s.version || s.target.frame!=target.frame || s.target.row!=target.row ||
                    s.target.art!=target.art) return;
                ColorPicker retry;
                pickerVisible=true;
                if (retry.begin(s.project.doc.stageImage(s.target.frame,true),{},local,{},second,pickerRadius) &&
                    retry.value().isValid()) {
                    auto &callback=second ? pickedSecondary : picked;
                    if (callback) callback(retry.value());
                    else (second ? secondary : color)=retry.value();
                }
                update();
                if (changed) changed();
            });
            offer->show();
            offer->raise();
            QTimer::singleShot(5500,offer,&QWidget::hide);
        }
    }
    update();
}

void Canvas::motionEvent(bool start, bool stop, bool pen, QPointF point, Qt::KeyboardModifiers modifiers) {
    if (start) {
        if (handles.dragging()) return;
        if (prepare) prepare();
        if (!handles.begin(s, sceneTransform(), point)) {
            QToolTip::showText(mapToGlobal(point.toPoint()),
                               "Unlock and show this row and its groups. Check the parent scale.", this);
            return;
        }
        tablet = pen;
        setCursor(handles.cursor(s, sceneTransform(), point));
    } else if (!handles.dragging()) {
        setCursor(handles.cursor(s, sceneTransform(), point));
    } else if (tablet == pen) {
        handles.move(s,point,motionSnap || modifiers.testFlag(Qt::ShiftModifier),autoKey,anchorFirst,motionAxis);
        if (stop) {
            const int property = handles.channel();
            QString error;
            if (handles.commit(s, error) && propertySelected) propertySelected(property);
            if (!error.isEmpty()) QToolTip::showText(mapToGlobal(point.toPoint()), error, this);
            if (changed) changed();
            updateCursor();
        } else if (previewChanged) previewChanged();
        update();
    }
}

void Canvas::panEvent(bool start, bool stop, bool pen, QPointF point) {
    if (start) {
        if (!acceptsNavigation()) return;
        tablet=pen;
        panning=true;
        panStart=point-pan;
    } else {
        if (!panning || tablet!=pen) return;
        const auto next=point-panStart;
        if (next!=pan) {
            manualScale=viewScale();
            pan=next;
        }
        if (stop) panning=false;
    }
    notifyView();
}

void Canvas::mousePressEvent(QMouseEvent *event) {
    if (readOnlyPreview()) { event->accept(); return; }
    if (event->source()!=Qt::MouseEventNotSynthesized || panning) return;
    if (event->button()==Qt::MiddleButton || (navigationHand && event->button()==Qt::LeftButton)) {
        panEvent(true,false,false,event->position());
        return;
    }
    if (adjustment && event->button()==Qt::LeftButton &&
        shapePointer(true,false,false,event->position(),event->modifiers(),event->timestamp(),1)) return;
    if (tracing || pendingStroke || selecting || filling) return;
    if (handles.dragging() || picker.active()) return;
    if (figureActive() && event->button()==Qt::RightButton) {cancelFigure();return;}
    if (polygonActive() && event->button()==Qt::RightButton) {removeCorner();return;}
    if (event->button()==Qt::LeftButton && inspectPointer(true,false,false,event->position(),event->modifiers())) return;
    if (effectInput() && event->button()==Qt::LeftButton) {
        effectEvent(true,false,false,event->position());
    } else if (rulerMode && event->button()==Qt::LeftButton) {
        rulerEvent(true,false,false,event->position(),event->modifiers());
    } else if (motionInput() && event->button() == Qt::LeftButton) {
        motionEvent(true, false, false, event->position(), event->modifiers());
    } else if (event->button() == Qt::LeftButton && tool == Tool::Hand) {
        panEvent(true,false,false,event->position());
    } else if (event->button() == Qt::LeftButton) {
        if (tool == Tool::Picker || (!figureActive() && tool != Tool::Select && event->modifiers().testFlag(Qt::AltModifier)))
            beginPick(event->position(),false,event->modifiers());
        else if (!gesture(true, false, false, event->position(), event->modifiers()))
            sample(true, false, false, event->timestamp(), event->position(), 1);
    }
}

void Canvas::mouseMoveEvent(QMouseEvent *event) {
    if (readOnlyPreview()) { event->accept(); return; }
    if (event->source() != Qt::MouseEventNotSynthesized) return;
    if (panning) return panEvent(false,false,false,event->position());
    if (navigationHand) return;
    if (adjustment && shapePointer(false,false,false,event->position(),event->modifiers(),event->timestamp(),1)) return;
    if (inspectPointer(false,false,false,event->position(),event->modifiers())) return;
    if (picker.active()) {
        movePick(event->position(),false,false);
    } else if (effectInput()) {
        effectEvent(false,false,false,event->position());
    } else if (rulerMode) {
        rulerEvent(false,false,false,event->position(),event->modifiers());
    } else if (motionInput()) {
        motionEvent(false, false, false, event->position(), event->modifiers());
    } else if (polygonActive()) {
        polygonHover=event->position();
        update();
    } else if (bendingArc() || (event->buttons() & Qt::LeftButton)) {
        if (!gesture(false, false, false, event->position(), event->modifiers()))
            sample(false, false, false, event->timestamp(), event->position(), 1);
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent *event) {
    if (readOnlyPreview()) { event->accept(); return; }
    if (event->source() != Qt::MouseEventNotSynthesized) return;
    if (panning) return panEvent(false,true,false,event->position());
    if (navigationHand) return;
    if (adjustment && event->button()==Qt::LeftButton &&
        shapePointer(false,true,false,event->position(),event->modifiers(),event->timestamp(),1)) return;
    if (event->button() == Qt::LeftButton) {
        if (inspectPointer(false,true,false,event->position(),event->modifiers())) return;
        if (effectInput()) effectEvent(false,true,false,event->position());
        else if (rulerMode) rulerEvent(false,true,false,event->position(),event->modifiers());
        else if (picker.active()) movePick(event->position(),false,true);
        else if (motionInput()) motionEvent(false, true, false, event->position(), event->modifiers());
        else if (!gesture(false, true, false, event->position(), event->modifiers()))
            sample(false, true, false, event->timestamp(), event->position(), 1);
    }
}

void Canvas::tabletEvent(QTabletEvent *event) {
    if (readOnlyPreview()) { event->accept(); return; }
    event->accept();
    const bool start = event->type() == QEvent::TabletPress;
    const bool stop = event->type() == QEvent::TabletRelease;
    if (panning || navigationHand) return panEvent(start,stop,true,event->position());
    std::optional<double> rotation;
    if (event->pointingDevice()->hasCapability(QInputDevice::Capability::Rotation)) rotation = event->rotation();
    if (adjustment && shapePointer(start,stop,true,event->position(),event->modifiers(),event->timestamp(),
                                  event->pressure(),event->xTilt(),event->yTilt(),rotation)) return;
    if (inspectPointer(start,stop,true,event->position(),event->modifiers(),event->pressure())) return;
    if (effectInput()) {
        effectEvent(start,stop,true,event->position());
        return;
    }
    if (rulerMode) {
        rulerEvent(start,stop,true,event->position(),event->modifiers());
        return;
    }
    if (motionInput()) {
        motionEvent(start, stop, true, event->position(), event->modifiers());
        return;
    }
    if (tool == Tool::Hand) return panEvent(start,stop,true,event->position());
    if (picker.active()) {
        movePick(event->position(),true,stop);
        return;
    }
    if (start && (tool == Tool::Picker || (!figureActive() && tool != Tool::Select && event->modifiers().testFlag(Qt::AltModifier)))) {
        beginPick(event->position(),true,event->modifiers());
        return;
    }
    if (gesture(start, stop, true, event->position(), event->modifiers())) return;
    sample(start, stop, true, event->timestamp(), event->position(), event->pressure(),
           event->xTilt(), event->yTilt(), rotation,
           event->pointerType() == QPointingDevice::PointerType::Eraser);
}

void Canvas::focusOutEvent(QFocusEvent *event) {
    if (retryingFill() && event->reason()==Qt::PopupFocusReason) return;
    const bool interrupted=selectingPixels() || filling;
    finish();
    if (interrupted && changed) changed();
}

void Canvas::keyPressEvent(QKeyEvent *event) {
    if (editingSelection()) {
        if (event->key()==Qt::Key_Escape || event->matches(QKeySequence::Undo)) {
            if (selectionEdit->handle>=0) {
                selectionEdit->source.bounds=selectionEdit->initial;
                selectionEdit->handle=-1;
                positionSelectionBar();
                update();
            } else {
                cancelSelectionGesture();
                if (changed) changed();
            }
            return;
        }
        if (event->key()==Qt::Key_Enter || event->key()==Qt::Key_Return) {acceptRegion();return;}
    }
    if (figureActive()) {
        if (event->key()==Qt::Key_Escape || event->key()==Qt::Key_Backspace ||
            event->key()==Qt::Key_Delete || event->matches(QKeySequence::Undo)) {
            cancelFigure();
            return;
        }
        if (event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) {
            if (bendingArc()) commitFigure();
            return;
        }
    }
    if (event->key()==Qt::Key_Escape && cancelInspectorGesture()) return;
    if (!drawingWithDrawer && inspector && !inspector->allowsDrawing()) {
        if (!readOnlyPreview() && inspector->keyPress(event->key(),event->modifiers())) return;
        // The last pixel selection can still exist beneath an inspector.
        if (event->key()==Qt::Key_Backspace || event->key()==Qt::Key_Delete) return;
    }
    if (rulerMode && !readOnlyPreview()) {
        if (event->key()==Qt::Key_Backspace || event->key()==Qt::Key_Delete) {
            if (!event->isAutoRepeat()) removeRuler();
            return;
        }
        if (event->key()==Qt::Key_Escape || event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) {
            if (event->key()==Qt::Key_Escape && cancelRulerDrag()) return;
            setRulerMode(false);
            if (changed) changed();
            return;
        }
    }
    if (editingShape() && (event->key()==Qt::Key_Escape || event->key()==Qt::Key_Return ||
        event->key()==Qt::Key_Enter || (event->key()>=Qt::Key_1 && event->key()<=Qt::Key_6))) {
        shapeKey(event->key());
        return;
    }
    if (selectingPixels() && event->key()==Qt::Key_Escape) {
        cancelSelectionGesture();
        if (changed) changed();
        return;
    }
    if (polygonActive()) {
        if (event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) {closePolygon();return;}
        if (event->key()==Qt::Key_Backspace || event->key()==Qt::Key_Delete ||
            event->matches(QKeySequence::Undo)) {removeCorner();return;}
    }
    if ((hasSelection() || selectingPixels()) && (event->key()==Qt::Key_Backspace || event->key()==Qt::Key_Delete)) {
        if (!event->isAutoRepeat() && !selectingPixels() && !tracing && !pendingStroke && !filling) {
            prepare();
            if (clearSelectedPixels()) {update();changed();}
        }
        return;
    }
    if (vectorDrawing && event->key()==Qt::Key_Escape) {
        vectorDrawing=tracing=false;
        shapePreview.reset();
        update();
        changed();
    } else if (handles.dragging() && event->key() == Qt::Key_Escape) cancelMotion();
    else QWidget::keyPressEvent(event);
}

static QString droppedImage(const QMimeData *data) {
    const auto urls = data->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile()) return {};
    const auto path = urls.first().toLocalFile();
    static const QStringList formats{"png", "jpg", "jpeg", "tiff", "tif", "heif", "heic", "webp", "bmp", "gif", "mp4", "mov", "m4v", "svg", "psd"};
    return formats.contains(QFileInfo(path).suffix().toLower()) ? path : QString{};
}
void Canvas::dragEnterEvent(QDragEnterEvent *event) {
    if (!droppedImage(event->mimeData()).isEmpty()) event->acceptProposedAction();
}
void Canvas::dropEvent(QDropEvent *event) {
    const auto path = droppedImage(event->mimeData());
    if (path.isEmpty()) return;
    event->setDropAction(Qt::CopyAction);
    event->accept();
    importImage(path);
}

void Canvas::setReplayTrace(const Stroke &trace) {
    s.trace=trace;
    wetUnderlay.reset();
    if (trace.brush.wetActive() && !trace.erase && s.artwork()) wetUnderlay=s.artwork()->pixels;
}

void Canvas::replay(bool enabled) {
    if (!enabled && traceImage.isNull()) return;
    traceImage = {};
    if (enabled && !s.trace.points.isEmpty()) {
        Surface surface;
        surface.size = s.project.doc.size;
        auto path = s.trace;
        if (!path.erase && path.brush.wetActive() && wetUnderlay && wetUnderlay->size==surface.size)
            surface=*wetUnderlay;
        if (path.erase) {
            path.erase = false;
            path.color = QColor("#ff816e");
            path.brush.wet.wetness=0;
            path.brush.mix=path.brush.mixJitter=path.brush.hue=0;
            path.brush.brightnessJitter=path.brush.saturation=0;
        }
        surface.replay(path);
        traceImage = QImage(surface.size, QImage::Format_ARGB32_Premultiplied);
        traceImage.fill(QColor("#f9f6ef"));
        QPainter p(&traceImage);
        surface.composite(p);
    }
    if (previewChanged) previewChanged();
    notifyView();
}

namespace {
struct GhostTrack {
    const Motion *motion;
    int channel;
    int loopEnd=-1;
    bool constant=false;
};

QVector<GhostTrack> ghostTracks(const Document &doc, int row) {
    // Follow spatial parents for motion and enclosing groups for opacity.
    // Resolve the two chains once, even when many samples are identical.
    QVector<GhostTrack> tracks;
    for (int r=row; r>=0; r=transformParent(doc,r)) {
        const auto &motion=doc.layers[r].motion;
        for (int c=0; c<Opacity; ++c)
            if (motion.tracks[c].keys.size()>1) tracks.append({&motion,c});
    }
    for (int r=row; r>=0; r=stackParent(doc.layers,r)) {
        const auto &motion=doc.layers[r].motion;
        if (motion.tracks[Opacity].keys.size()>1) tracks.append({&motion,Opacity});
    }
    return tracks;
}

bool flatSegment(const Key &left,const Key &right) {
    return left.ease==Ease::Hold || (left.value==right.value &&
           left.outgoing.value_or(0)==0 && right.incoming.value_or(0)==0);
}

// Aligning properties often creates a loop on a stationary axis. Include
// earlier loops in the range and check spatial handles as well as key values.
bool constantLoop(QMap<int,Key>::const_iterator right) {
    int count=right->loop;
    while (count>0) {
        const auto left=std::prev(right);
        if (left->value!=right->value || (!left->loop && !flatSegment(*left,*right))) return false;
        count=std::max(count-1,left->loop);
        right=left;
    }
    return true;
}

// First frame on the other side of a gap, a drawing edge, or a potential
// change in an animated transform. This lets sparse onion skins skip long
// holds without checking every frame back to the previous drawing.
int nextGhostFrame(const Layer &layer, QVector<GhostTrack> &tracks, int frame, int direction) {
    const auto *pose=layer.at(frame);
    const bool forward=direction>0;
    if (!pose) {
        const auto &drawings=layer.drawings;
        const auto next=std::upper_bound(drawings.cbegin(),drawings.cend(),frame,
            [](int f,const Drawing &d){return f<d.begin;});
        if (forward) return next==drawings.cend() ? MaxFrames : next->begin;
        return next==drawings.cbegin() ? -1 : std::prev(next)->end-1;
    }
    int boundary=forward ? pose->end : pose->begin-1;
    for (auto &track : tracks) {
        const auto &motion=*track.motion;
        const auto channel=track.channel;
        const auto &keys=motion.tracks[channel].keys;
        // A pivot on an unscaled, unrotated axis cannot move the ink.
        // Scale and rotation tracks still contribute their own boundaries.
        if ((channel==PivotX || channel==PivotY) && motion.value(Rotation,frame)==0 &&
            motion.value(channel==PivotX ? ScaleX : ScaleY,frame)==100) continue;
        const auto right=keys.upperBound(frame);
        int candidate;
        if (right==keys.cbegin()) {
            if (!forward) continue;
            candidate=right.key();
        } else {
            const auto left=std::prev(right);
            if (left->loop && (forward || frame>left.key())) {
                if (track.loopEnd!=left.key()) {
                    track.loopEnd=left.key();
                    track.constant=constantLoop(left);
                }
                if (!track.constant) return frame+direction;
            }
            if (right==keys.cend()) {
                if (forward) continue;
                candidate=left.key()-1;
            } else if (left->loop || flatSegment(*left,*right)) {
                candidate=forward ? right.key() : left.key()-1;
            } else {
                const int step=left->step;
                const int sample=frame-(frame-left.key())%step;
                candidate=forward ? std::min(right.key(),sample+step) : sample-1;
            }
        }
        boundary=forward ? std::min(boundary,candidate) : std::max(boundary,candidate);
        if (boundary==frame+direction) return boundary;
    }
    return boundary;
}

struct Reference {
    int frame,local;
    QTransform matrix;
    double opacity;
};

// The canvas, timeline, flip and registration tools must agree on which
// drawing is nearest. A pin replaces that side's first sample, then any
// additional references continue away from it.
QVector<Reference> references(const Document &doc,int row,int playhead,int direction,
                              int count,bool frameMode,int pin,const OnionState &view) {
    QVector<Reference> result;
    count=std::min(count,8);
    if (count<=0 || row<0 || (direction!=1 && direction!=-1)) return result;
    const auto &layer=doc.layers.at(row);
    if (layer.drawings.isEmpty()) return result;
    const int extent=doc.extent();
    const bool wrap=view.cycles(playhead,doc.length);
    const int low=wrap ? view.first : 0,high=wrap ? view.end(doc.length) : extent-1;
    const bool pinned=pin>=0 && pin<extent && view.validSide(pin,playhead,doc.length,direction);
    const Drawing *last=layer.at(layerFrame(doc,row,playhead));
    auto previousMatrix=worldTransform(doc,doc.size,row,playhead);
    double previousOpacity=timelineOpacity(doc,row,playhead);
    const GroupPlayback *cycle=nullptr;
    int cycleCount=0;
    for (int i=stackParent(doc.layers,row);i>=0;i=stackParent(doc.layers,i)) {
        if (!doc.layers[i].playback) continue;
        cycle=&*doc.layers[i].playback;
        ++cycleCount;
    }
    auto tracks=frameMode ? QVector<GhostTrack>{} : ghostTracks(doc,row);
    const auto advance=[&](int f) {
        if (frameMode) return f+direction;
        if (!cycle) return nextGhostFrame(layer,tracks,f,direction);
        // Enter a cycle from outside its playback range in one step.
        const int stop=groupEnd(*cycle,doc.length);
        if (f<cycle->begin) return direction>0 ? cycle->begin : -1;
        if (f>=stop) return direction<0 ? stop-1 : extent;
        const int local=layerFrame(doc,row,f);
        if (local!=f) return f+direction;
        int edge=nextGhostFrame(layer,tracks,f,direction);
        for (int i=stackParent(doc.layers,row);i>=0;i=stackParent(doc.layers,i)) {
            if (!doc.layers[i].playback) continue;
            const auto &g=*doc.layers[i].playback;
            edge=direction>0 ? std::min(edge,g.end) : std::max(edge,g.begin-1);
        }
        return edge;
    };
    const int start=pinned ? pin : advance(playhead);
    int sampled=0;
    bool wrapped=pinned && (start-playhead)*direction<0;
    for (int f=start;sampled<count;f=advance(f)) {
        if (f<low || f>high) {
            if (!wrap || wrapped) break;
            wrapped=true;
            f=direction<0 ? high : low;
        }
        // Never wrap twice or ghost the current frame on short loops.
        if (wrapped && (f-playhead)*direction>=0) break;
        if (frameMode) ++sampled; // A gap still consumes a neighboring frame.
        const int local=layerFrame(doc,row,f);
        const auto *pose=layer.at(local);
        if (!pose) continue;
        const auto matrix=worldTransform(doc,doc.size,row,f);
        const double opacity=timelineOpacity(doc,row,f);
        if (!frameMode && !(pinned && f==pin) && pose==last && matrix==previousMatrix &&
            opacity==previousOpacity) {
            // A static hold filling an entire loop cannot supply another pose.
            if (cycleCount==1 && tracks.isEmpty() && pose->begin<=cycle->begin && pose->end>=cycle->end)
                break;
            continue;
        }
        if (!matrix.isInvertible() || opacity<=0) continue;
        last=pose;
        previousMatrix=matrix;
        previousOpacity=opacity;
        if (!frameMode) ++sampled;
        result.append({f,local,matrix,opacity});
    }
    return result;
}
}

int Canvas::onionRow() const {
    const auto &rows=s.project.doc.layers;
    int row=s.target.row;
    if (onions.layerId>=0) {
        const auto match=std::find_if(rows.cbegin(),rows.cend(),[&](const Layer &l){return l.id==onions.layerId;});
        if (match==rows.cend()) return -1;
        row=int(match-rows.cbegin());
    }
    if (row<0 || row>=rows.size() || rows[row].stack.group || rows[row].special() || !stackVisible(rows,row))
        return -1;
    return row;
}

QVector<int> Canvas::onionFrames(int direction) const {
    const auto doc=bypassEffects ? withoutEffects(s.project.doc) : s.project.doc;
    const auto &settings=direction<0?previous:next;
    const auto refs=references(doc,onionRow(),s.target.frame,direction,settings.count,
                               frameMode,onions.side(direction).pinned,onions);
    QVector<int> frames;
    for (const auto &ref:refs) frames.append(ref.frame);
    return frames;
}

void Canvas::paintGhosts(QPainter &painter,const Document &doc,int row,int direction) const {
    const auto &settings=direction<0?previous:next;
    if (settings.opacity<=0) return;
    const auto &side=onions.side(direction);
    const bool primary=row==onionRow();
    const auto refs=references(doc,row,s.target.frame,direction,settings.count,frameMode,primary ? side.pinned : -1,onions);
    if (refs.isEmpty()) return;
    // Isolate the selected track. Its parents move the ink but their own
    // pixels must never be included in the reference.
    auto isolated=doc;
    isolated.background=QColor();
    isolated.layers={doc.layers.at(row)};
    auto &ghostLayer=isolated.layers.first();
    ghostLayer.stack={};
    ghostLayer.motion={};
    ghostLayer.effects.removeIf([](const Effect &fx){return !spatialEffect(fx.type);});
    ghostLayer.parentId=0;
    // A pen move can damage only a few pixels of a full-stage drawing.
    // Limit the scratch image and tint to that area, keeping a sampling
    // border for smooth scaling. Filters still evaluate in stage space.
    const auto damage=compositorBounds(painter,doc.size);
    if (damage.isEmpty()) return;
    const QRect visible=painter.transform().inverted().mapRect(QRectF(rect()))
        .intersected(QRectF({},doc.size)).toAlignedRect()
        .intersected(damage.adjusted(-2,-2,2,2));
    if (visible.isEmpty()) return;
    painter.save();
    // Farthest first ensures the nearest guide stays legible on overlaps.
    for (int i=int(refs.size())-1;i>=0;--i) {
        const auto &ref=refs.at(i);
        const auto matrix=i==0 && primary ? ref.matrix*side.registration : ref.matrix;
        if (!matrix.isInvertible()) continue;
        QRect region=visible;
        if (ghostLayer.effects.isEmpty() && !ghostLayer.mesh && !needsArtworkSampling(ghostLayer.at(ref.local))) {
            // Work only on occupied tiles inside the viewport. A small
            // stroke on an expanded stage needs no stage-sized scratch pad.
            QRect ink;
            for (const auto &art:ghostLayer.at(ref.local)->artwork)
                for (auto it=art.pixels.tiles.cbegin();it!=art.pixels.tiles.cend();++it)
                    ink|=art.pixels.tileRect(it.key());
            if (ink.isEmpty()) continue;
            region=matrix.mapRect(QRectF(ink)).adjusted(-2,-2,2,2).intersected(region).toAlignedRect();
        }
        if (region.isEmpty()) continue;
        QImage ghost(region.size(),QImage::Format_ARGB32_Premultiplied);
        if (ghost.isNull()) continue;
        ghost.fill(Qt::transparent);
        QPainter tint(&ghost);
        tint.translate(-region.topLeft());
        tint.setClipRect(region);
        ghostLayer.parentOffset=matrix;
        ghostLayer.opacity=ref.opacity;
        isolated.renderStage(tint,ref.local);
        if (!onions.original) {
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(region,settings.color);
        }
        tint.end();
        painter.setOpacity(settings.opacity/(onions.fade ? i+1 : 1));
        painter.drawImage(region.topLeft(),ghost);
    }
    painter.restore();
}

static Document unposed(Document doc,bool keepPuppet) {
    for (auto &row : doc.layers) {
        row.skeleton.reset();row.mesh.reset();row.binding={};
        if (!keepPuppet) for (auto &drawing:row.drawings) {
            if (needsArtworkSampling(&drawing)) for (auto &art:drawing.artwork) art.puppet.reset();
        }
    }
    return doc;
}
static void showSkeleton(QPainter &p,const Document &doc,int row,int frame,bool setup) {
    const int owner=rigOwner(doc,row);
    if (owner<0 || !stackVisible(doc.layers,owner)) return;
    const auto &sk=*doc.layers[owner].skeleton;
    const auto local=rigFrame(doc,owner,frame);
    if (local<0) return;
    Pose pose;
    if (setup) for (const auto &b : sk.bones) pose.append({b.id,b.head,b.tail,{}});
    else pose=solve(sk,local);
    p.save();
    const auto screen=worldTransform(doc,doc.size,owner,frame)*p.transform();
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    const auto &ids=doc.layers[row].binding.bones;
    for (const auto &bone : pose) {
        const auto a=screen.map(bone.head),b=screen.map(bone.tail);
        const auto n=QPointF(a.y()-b.y(),b.x()-a.x())*std::min(.13,5./std::max(1.,QLineF(a,b).length()));
        const auto h=a+.22*(b-a);
        const QColor color(ids.contains(bone.id) ? "#ffd079" : "#6ff5dd");
        const QPolygonF body{a,h+n,b,h-n};
        p.setPen(QPen(QColor(21,30,49,190),3));p.setBrush(QColor(20,63,91,170));p.drawPolygon(body);
        p.setPen(QPen(color,1.5));p.drawPolygon(body);
        p.setBrush(color);p.setPen(QColor("#222439"));p.drawEllipse(a,3.6,3.6);p.drawEllipse(b,2.8,2.8);
    }
    if (!setup) for (const auto &ik : sk.chains) {
        const auto target=screen.map(ik.keys.isEmpty() ? ik.target : pointAt(ik.keys,local));
        p.setBrush(QColor(48,22,56,102));p.setPen(QPen(QColor("#ff8f9f"),2));
        p.drawEllipse(target,9.,9.);
        p.drawLine(target-QPointF(0,5),target+QPointF(0,5));
        p.drawLine(target-QPointF(5,0),target+QPointF(5,0));
    }
    p.restore();
}

const Document *Canvas::activePreview() const {
    if (inspectorDraft) return &*inspectorDraft;
    if (fx.active && fx.preview) return &*fx.preview;
    return handles.preview(s);
}

Document Canvas::previewDocument(const Document *preview) const {
    const auto &base = preview ? *preview : figure && figure->preview ? *figure->preview :
                       shapePreview ? *shapePreview : fillPreview && (!retryOptions || canRetryFill()) ?
                       *fillPreview : s.project.doc;
    auto doc=bypassEffects ? withoutEffects(base) : base;
    if (inspector && !playing && !cameraPreview) {
        const int rig=inspector->restRig();
        if (rig>=0 && rig<doc.layers.size()) {
            // Only the rig being set up is at rest. Binding edits and
            // animation playback always use the actual document.
            for (int i=0;i<doc.layers.size();++i)
                if (rigOwner(doc,i)==rig) doc.layers[i].binding={};
            doc.layers[rig].skeleton.reset();
        }
    }
    return doc;
}

void Canvas::paintVectorDraft(QPainter &p,const Document &doc) const {
    // Never write the warning into the rendered document or its navigator.
    // Evaluate in the displayed pose and include reflected strokes.
    const bool previewPen=vectorDrawing && s.trace.erase && !s.trace.points.isEmpty();
    const bool hovering=eraseHover && tool==Tool::Eraser && acceptsExternalEdit();
    if (wholePathEraser && !trimEraser && (previewPen || hovering) && s.graphicRow().vectorArt &&
        s.atSource() && !s.targetLocked() && s.graphicVisible()) {
        Stroke sweep;
        if (previewPen) sweep=adjustment ? fitted : s.trace;
        else {
            sweep.width=eraserSize;
            sweep.points.append(Sample{0,artworkTransform().inverted().map(*eraseHover),1,0,0,{}});
        }
        const auto transforms=previewPen ? copies : drawingCopies();
        const auto pose=s.graphicRow().vectorAt(s.sourceFrame());
        QSet<int> marked;
        p.save();
        p.setTransform(artworkTransform());
        const QColor tint(255,92,76,207);
        for (const auto &matrix:transforms) {
            const auto mask=wholePathSweep(mappedStroke(sweep,matrix));
            for (int i=0;i<pose.shapes.size();++i) {
                const auto &path=pose.shapes.at(i);
                if (marked.contains(i) || !wholePathHit(mask,path)) continue;
                marked.insert(i);
                if (path.fill.alpha() || path.gradient)
                    p.fillPath(path.path,QColor(255,92,76,125));
                if (path.width && (path.stroke.alpha() || path.strokeGradient))
                    p.strokePath(visibleStroke(path),QPen(tint,path.width,Qt::SolidLine,path.cap,path.join));
                QPen border(QColor(122,31,23),1,Qt::DashLine);
                border.setCosmetic(true);
                p.strokePath(path.path,border);
            }
        }
        p.restore();
    }
    if (vectorDrawing && !s.trace.points.isEmpty() && (tool!=Tool::Smudge || s.trace.erase)) {
        p.save();
        auto world=worldTransform(doc,doc.size,s.target.row,s.target.frame);
        if (s.graphicChild()) {
            const auto *drawing=doc.layers.at(s.target.row).at(s.target.frame);
            if (drawing) world=artworkSpace(doc,s.target.row,*drawing,s.target.art,s.target.frame,s.target.frame)*world;
        }
        p.setTransform(world,true);
        for (const auto &matrix : std::as_const(copies)) {
            auto shape=assistedVector(adjustment ? fitted : s.trace,vectorPressure() && !s.trace.erase,
                                        matrix,adjustment ? adjustment->path() : QPainterPath{});
            if (s.trace.erase) {
                shape.stroke=QColor(251,115,112,170);
                if (shape.width==0) shape.fill=shape.stroke;
            }
            drawVector(p,VectorArt{{shape}});
        }
        p.restore();
    }
}

void Canvas::renderDraft(QPainter &p,const Document &doc,bool through,bool references,int divisor) const {
    const QSize size=through ? doc.outputSize() : doc.size;
    const QSize reduced(std::max(1,size.width()/divisor),std::max(1,size.height()/divisor));
    const auto scale=QTransform::fromScale(double(reduced.width())/size.width(),double(reduced.height())/size.height());
    const auto view=through ? doc.cameraFrame(s.target.frame).inverted()*scale : scale;
    p.save();
    p.setTransform(scale.inverted(),true);
    compositeTimeline(p,doc,s.target.frame,view,references,reduced,through);
    p.restore();
}

void Canvas::renderScene(QPainter &p,const Document &doc,bool through,bool references) const {
    if (effectDivisor>1 && !bypassEffects && !fx.picking) {
        for (const auto &row:doc.layers) {
            if (!row.visible) continue;
            const auto *drawing=row.at(s.target.frame);
            if (!row.effects.isEmpty() || (drawing && std::any_of(drawing->artwork.cbegin(),drawing->artwork.cend(),
                  [](const Artwork &a){return !a.effects.isEmpty();}))) {
                renderDraft(p,doc,through,references,effectDivisor);
                return;
            }
        }
    }
    // Draft documents and transient tool states may change many times inside
    // one undo step. Never let their pixels become a reusable scene frame.
    // Prime the lower filters on the first view. Use the same partial
    // cache for idle canvas, Navigator, pen-down and release. Ordinary
    // non-pixel editor refreshes still explicitly release the cache.
    const bool backdrop=!playing && !tracing && !through && pixelsChanged && !motion &&
                        !fx.active && filteredBackdrop(doc,s.target.row);
    if ((!playing && !tracing && !manualScale && !backdrop) ||
        bypassEffects || restArtwork || (inspector && !playing && !cameraPreview) || activePreview() ||
        figureActive() || shapePreview || fillPreview || adjustment || pendingStroke || vectorDrawing) {
        if (previews.bytes()) previews.clear();
        if (through) doc.render(p,s.target.frame,references);
        else doc.renderStage(p,s.target.frame,references);
        return;
    }
    previews.render(p,doc,s.target.frame,s.version,through,references,playing,
                    tracing || backdrop ? s.target.row : -1);
}

// Render directly into the thumbnail in stage coordinates. The workspace
// transform and all overlays (including the camera matte) stay on the canvas.
QImage Canvas::framingPreview(QSize box) const {
    if (!s.row().camera || box.isEmpty()) return {};
    const auto doc=previewDocument(activePreview());
    const auto full=doc.outputSize();
    const auto size=full.scaled(box,Qt::KeepAspectRatio).expandedTo({1,1});
    QImage frame(size,QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::white);
    QPainter p(&frame);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(double(size.width())/full.width(),double(size.height())/full.height());
    doc.render(p,s.target.frame,true);
    p.end();
    return frame;
}

QImage Canvas::navigatorPreview(QSize pixels) const {
    const auto &scene=s.project.doc;
    const bool through=(playing || cameraPreview) && traceImage.isNull();
    const auto page=navigationSize();
    if (pixels.isEmpty() || page.isEmpty()) return {};
    QImage image(pixels,QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) return {};
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(double(pixels.width())/page.width(),double(pixels.height())/page.height());
    if (onions.flipFrame>=0 && onions.flipFrame<scene.extent() && !playing && !cameraPreview) {
        scene.renderStage(p,onions.flipFrame);
    } else if (!traceImage.isNull()) {
        p.drawImage(0,0,traceImage);
    } else {
        auto doc=previewDocument(activePreview());
        if (through) renderScene(p,doc,true,false);
        else if (inspector && inspectorDraft && inspector->previewFrame()>=0)
            doc.renderStage(p,inspector->previewFrame());
        else {
            if (restArtwork && !(fx.active && !bypassEffects)) doc=unposed(std::move(doc),inspector && inspector->editsPuppet());
            renderScene(p,doc,false,false);
            if (!s.trace.erase) paintVectorDraft(p,doc);
        }
    }
    p.end();
    return image;
}

void Canvas::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), lightSurround ? QColor("#BCC1C8") : QColor("#121418"));
    p.setTransform(sceneTransform());
    const QRect paper({},navigationSize());
    p.setClipRect(paper);
    if (previewBackdrop==0) {
        // Anchor checks in viewport coordinates at all zoom levels. This
        // matte never enters the document, eyedropper or exported images.
        static const QBrush checker=[]{
            QPixmap cells(20,20);
            cells.fill(QColor("#dadce0"));
            QPainter pattern(&cells);
            pattern.fillRect(0,0,10,10,QColor("#a8abb2"));
            pattern.fillRect(10,10,10,10,QColor("#a8abb2"));
            pattern.end();
            return QBrush(cells);
        }();
        p.save();
        p.resetTransform();
        p.fillRect(rect(),checker);
        p.restore();
    } else p.fillRect(paper,previewBackdrop==2 ? Qt::black : Qt::white);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (onions.flipFrame>=0 && onions.flipFrame<s.project.doc.extent() && !playing && !cameraPreview) {
        s.project.doc.renderStage(p,onions.flipFrame,true);
        return;
    }
    if (!traceImage.isNull()) {
        p.drawImage(0, 0, traceImage);
        return;
    }
    const auto *preview=activePreview();
    const auto doc=previewDocument(preview);
    if (inspector && !playing && !cameraPreview && inspectorDraft && inspector->previewFrame()>=0) {
        const int f=inspector->previewFrame();
        doc.renderStage(p,f,true);
        paintSpacing(p,doc.spacing,f,sceneTransform());
        return;
    }
    const int camera = doc.cameraRow();
    if (playing || cameraPreview) {
        if (fx.active && !bypassEffects) {
            paintEffectView(p,doc,true);
            if (!playing) paintEffectHandles(p);
        } else renderScene(p,doc,true,true);
        if (!doc.spacing.paths.isEmpty())
            paintSpacing(p,doc.spacing,s.target.frame,doc.cameraFrame(s.target.frame).inverted()*sceneTransform());
        return;
    }
    if (showContext && !context.isNull()) {
        p.save();
        p.setClipping(false);
        p.setOpacity(contextOpacity/100.);
        p.setTransform(contextToStage,true);
        p.drawImage(0,0,context);
        p.restore();
    }
    // A transform draft may change a held drawing or the motion of an entire
    // track. Keep the neighboring poses fixed until the edit is committed.
    const bool showOnions=onion && (!preview || preview==handles.preview(s) ||
                                    (inspectorDraft && inspector && inspector->transformsPixels()));
    const auto drawReferences=[&](const Document &source) {
        const int primary=onionRow();
        for (int row=int(source.layers.size())-1;row>=0;--row) {
            const auto &layer=source.layers.at(row);
            if (row!=primary && (!onions.extraLayers.contains(layer.id) || layer.stack.group ||
                                  layer.special() || !stackVisible(source.layers,row))) continue;
            paintGhosts(p,source,row,-1);
            paintGhosts(p,source,row,1);
        }
    };
    const auto drawOnions=[&] {
        if (preview && bypassEffects) drawReferences(withoutEffects(s.project.doc));
        else drawReferences(preview ? s.project.doc : doc);
    };
    const bool behind=showOnions && onions.behind;
    auto foreground=doc;
    if (behind) {
        if (doc.background.isValid()) p.fillRect(paper,doc.background);
        drawOnions();
        foreground.background=QColor{};
    }
    if (fx.active && !bypassEffects) paintEffectView(p,foreground,false);
    else if (restArtwork) unposed(foreground,inspector && inspector->editsPuppet()).renderStage(p,s.target.frame,true);
    else if (behind) foreground.renderStage(p,s.target.frame,true);
    else renderScene(p,doc,false,true);
    if (showBones && !motion && (!inspector || !inspector->drawsSkeleton())) showSkeleton(p,doc,s.target.row,s.target.frame,restArtwork);
    if (doc.guide.visible) drawGuide(p,doc.guide,doc.size);
    if (!motion) drawSymmetry(p,doc.symmetry,doc.size);
    paintVectorDraft(p,doc);
    if (showOnions && !behind) drawOnions();
    const bool guideVisible = camera<0 ? doc.expanded() : doc.layers[camera].visible;
    const bool cameraHandles = motion && camera>=0 && s.target.row==camera && !doc.layers[camera].locked;
    if (guideVisible && !cameraHandles) {
        QPainterPath window;
        window.addRect(paper);
        QPainterPath aperture;
        aperture.addRect(QRectF({},doc.outputSize()));
        aperture=doc.cameraFrame(s.target.frame).map(aperture);
        p.save();
        if (alwaysShade && cameraDarkness>0)
            p.fillPath(window.subtracted(aperture),QColor(10,12,25,qRound(cameraDarkness*2.55)));
        p.setBrush(Qt::NoBrush);
        if (doc.expanded()) {
            // Keep the frame legible where an animated shot crosses a stage edge.
            p.setClipping(false);
            QPen edge(QColor(10,12,25,180),2.);
            edge.setCosmetic(true);
            p.setPen(edge);
            p.drawPath(aperture);
        }
        p.setPen(QPen(QColor("#82e7d4"),0,Qt::DashLine));
        p.drawPath(aperture);
        p.restore();
    }
    if (!inspector || !inspector->drawsSpacing())
        paintSpacing(p,doc.spacing,s.target.frame,sceneTransform());
    if (effectInput()) {
        if (!bypassEffects) paintEffectHandles(p);
        return;
    }
    if (motionInput()) {
        handles.paint(p, s, sceneTransform());
        return;
    }
    paintRulers(p);
    if (inspector && !sampleReceiver && !drawingWithDrawer) {
        p.save();
        p.resetTransform();
        p.setClipping(false);
        inspector->overlay(p,sceneTransform());
        p.restore();
    }
    p.setTransform(artworkTransform());
    if (tool==Tool::Fill && s.graphicRow().vectorArt && property("openPathFrame").toInt()==s.target.frame+1 &&
        property("openPathLayer").toInt()==s.row().id && property("openPathGraphic").toInt()==s.graphicRow().id) {
        const auto view=artworkTransform();
        p.save();
        p.resetTransform();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#ea944f"),2));
        for (const auto &gap:std::as_const(vectorGaps)) {
            const auto line=view.map(gap);
            p.setPen(QPen(QColor("#382a1e"),5,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(line);
            p.setPen(QPen(QColor("#ffae57"),2,Qt::DashLine,Qt::RoundCap));
            p.drawLine(line);
            p.setPen(QPen(QColor("#ffae57"),2));
            for (auto pt:{line.p1(),line.p2()}) p.drawEllipse(pt,4.,4.);
        }
        p.restore();
    }
    auto boundary = [&](const QPainterPath &path, QColor color) {
        p.setPen(QPen(Qt::white, 0));
        p.drawPath(path);
        p.setPen(QPen(color, 0, Qt::DashLine));
        p.drawPath(path);
    };
    const bool wand=selecting && selectionOptions.shape==SelectionOptions::Shape::Wand;
    if (editingSelection()) paintRegion(p);
    else if (wand) wandPreview.paintOverlay(p,QColor("#1269b9"));
    else if (hasSelection() && !(inspector && inspector->transformsPixels())) selection.paintOverlay(p);
    if (adjustment) adjustment->paint(p,artworkTransform());
    if (figureActive()) paintFigureGuides(p);
    if (polygonActive()) paintPolygon(p);
    if (selecting && !wand) {
        const auto hint = operation == SelectionOptions::Operation::Subtract ?
            QColor("#cc4250") : QColor("#1269b9");
        p.fillPath(dragPath, QColor(hint.red(), hint.green(), hint.blue(), 45));
        boundary(dragPath, hint);
    }
    if (picker.active()) {
        p.resetTransform();
        p.setClipping(false);
        picker.paint(p,size(),pickerVisible || bool(sampleReceiver));
    }
    if (filling || wand) {
        p.resetTransform();
        p.setClipping(false);
        auto text = QString(wand ? "Tolerance %1 / 255" : "Threshold %1 / 255").arg(previewThreshold);
        if (!wand) {
            using Ref=FillOptions::Reference;
            QString boundary=fillOptions.reference==Ref::Selected?"Artwork":"All visible";
            if (fillOptions.reference==Ref::Artwork) boundary=fillOptions.artName;
            if (fillOptions.reference==Ref::Row)
                for (const auto &row:doc.layers) if (row.id==fillOptions.rowId) boundary=row.name;
            text=QString("Threshold %1  ·  Gap %2 px  ·  %3").arg(previewThreshold).arg(fillOptions.closeGap).arg(boundary);
            text=p.fontMetrics().elidedText(text,Qt::ElideRight,width()-48);
        }
        QRect badge(12, 12, p.fontMetrics().horizontalAdvance(text) + 24, p.fontMetrics().height() + 14);
        p.fillRect(badge, QColor("#303236"));
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, text);
    }
}
}
