#pragma once
#include "motion_handles.h"
#include "preview_cache.h"
#include "onion.h"
#include "shape_adjust.h"
#include "figure.h"
#include <QTimer>
#include "color_picker.h"
#include "guides.h"
#include "symmetry.h"
#include "transform.h"
#include <QWidget>
#include <functional>

namespace cel {
class CanvasInspector;

enum class Tool { Pen, Eraser, Picker, Hand, Fill, Select, Figure };
enum class FigureStyle { Outline, Fill, Both };

struct Ghosts {
    QColor color;
    int count = 1;
    double opacity = .32;
};

class Canvas final : public QWidget {
    double brushDistance=0;
    quint32 brushSequence=0;
public:
    explicit Canvas(Session &session);
    Tool tool = Tool::Pen;
    // The Session owns a stable Document object, including across undo and
    // project switches. Always use its current drawing settings.
    DrawingGuide &guide;
    Symmetry &symmetry;
    bool commitTools(DrawingTools next);
    bool addRuler(RulerKind kind);
    bool removeRuler();
    void setRulerMode(bool editing);
    bool editingRulers() const {return rulerMode;}
    int activeRuler() const;
    void selectRuler(int index);
    bool cancelRulerDrag();
    bool showBones=false,restArtwork=false,bypassEffects=false;
    // The inspector owns the temporary document. The canvas takes a
    // copy-on-write snapshot so no repaint can outlive the gesture.
    struct EffectView {
        bool active=false,picking=false,draft=false;
        int index=-1,comparison=0; // Result, split, original
        double split=.5;
        std::optional<Document> preview;
    } fx;
    std::function<void(int,QPointF,bool,int,QPointF)> effectMoved;
    std::function<void(QColor)> effectPicked;
    std::function<void()> cancelEffect;
    void cancelEffectDrag();
    void endEffects();

    void setInspector(CanvasInspector *panel);
    void previewInspector(const Document *draft);
    void sampleForInspector(std::function<void(QColor)> receiver);
    bool cancelInspectorGesture();

    bool shapeAssist=true;
    int shapeHoldMs=500;
    bool editingShape() const {return adjustment.has_value();}
    std::optional<AssistKind> detectedShape() const {
        if (adjustment) return adjustment->kind();
        return {};
    }
    bool recognizeNow();
    void applyShape();
    void restoreFreehand();
    FigureKind figureKind=FigureKind::Rectangle;
    FigureStyle figureStyle=FigureStyle::Outline;
    int figureSides=6;
    bool figureActive() const { return figure.has_value(); }
    bool bendingArc() const { return figure && figure->placingBend; }
    void cancelFigure();
    bool pressureShape=false,wholePathEraser=false;
    int penSize = 16, eraserSize = 35, strength = 100, smoothing = 0;
    double pressureExponent = 1;
    bool linearBlend = false;
    QColor color{"#26243c"},secondary{"#fdf8ed"};
    Brush brush{};
    FillOptions fillOptions;
    SelectionOptions selectionOptions;
    WandOptions wandOptions;
    bool pickerVisible = true, pickerSecondary = false;
    int pickerRadius = 0;
    bool polygonActive() const { return !polygon.isEmpty(); }
    int polygonCorners() const { return int(polygon.size()); }
    void closePolygon();
    void removeCorner();
    bool selectingPixels() const { return selecting || polygonActive() || picker.active(); }
    bool autoKey = true, anchorFirst = true, cameraPreview = false;
    std::function<void(int)> propertySelected;
    void setMotionMode(bool enabled);
    bool canFlip() const {
        return !tracing && !panning && !pendingStroke && !filling && !playing && !cameraPreview &&
               !editingShape() && !figureActive() && !selectingPixels();
    }
    bool motionMode() const { return motion; }
    // A pinned layer editor can stay visible while the brush owns input.
    bool drawingWithDrawer = false;
    void cancelMotion();
    bool configureFill();
    std::optional<int> pendingFillThreshold() const {
        if (filling) return previewThreshold;
        return {};
    }
    bool configureSelection();
    bool canEditPixels(QPointF point) const;
    const PixelSelection &pixelSelection() const {return selection;}
    bool hasSelection() const { return !selection.mask.isNull(); }
    const QImage &selectionMask() const { return selection.mask; }
    bool hasPixelClipboard() const { return pixelClipboard.has_value(); }
    bool history(bool back) { return s.history(back, &selection); }
    bool commitPixelTransform(Document next, PixelSelection mapped);
    bool copyPixels(bool cut = false);
    bool clearSelectedPixels();
    bool pastePixels(bool merge = false);
    void clearSelection();
    void invertSelection();
    bool tracing = false, onion = false, frameMode = false, playing = false;
    Ghosts previous{QColor("#e76156")}, next{QColor("#398fde")};
    OnionState onions;
    int onionRow() const;
    // Scene frames, nearest first. Also used by Quick Flip when skins are off.
    QVector<int> onionFrames(int direction) const;
    std::function<void()> prepare, changed, monitor;
    // Existing flat raster cel. The sample already scheduled its own damage.
    std::function<void()> pixelsChanged;
    // Keep navigation independent of artwork updates and edit history.
    std::function<void()> viewChanged, previewChanged;
    std::function<void(QColor)> picked, pickedSecondary;
    std::function<void(const QString &)> importImage;
    int brushSize() const { return tool == Tool::Eraser ? eraserSize : penSize; }
    void finish();
    void replay(bool enabled);
    void setReplayTrace(const Stroke &);
    struct View {
        QPointF pan;
        double zoom;
        int angle;
        bool mirrorX,mirrorY,throughCamera;
        PixelSelection selection;
        FillOptions fill;
        QImage context;
        QTransform contextToStage;
        bool autoFit=true;
        double stageFit=0;
    };
    View viewState() const;
    void restoreView(const View &view);
    // The enclosing shot is an editor overlay. It is never rendered
    // into the symbol, sampled by the brush or included in an export.
    QImage context;
    QTransform contextToStage;
    bool showContext=true;
    void resetView();
    void focusArtwork();
    void rotate(int degrees);
    void flip(bool horizontal);
    void zoomBy(double factor, QPointF anchor);
    double magnification() const;
    bool fitOutput() const { return (playing || cameraPreview) && s.project.doc.expanded() && traceImage.isNull(); }
    std::pair<double,double> scaleRange() const;
    double viewScale() const;
    double fitScale() const;
    void setViewScale(double scale);
    void centerOnStage(QPointF point);
    void fitStage();
    void setAutoFit(bool enabled);
    bool autoFit() const { return !manualScale; }
    bool acceptsNavigation() const;
    bool acceptsExternalEdit() const {
        return acceptsNavigation() && !editingShape() && !polygonActive() && !activePreview() && !sampleReceiver;
    }
    QSize navigationSize() const;
    QImage navigatorPreview(QSize pixels) const;
    void releasePreviews(bool seeking=false);
    qint64 previewBytes() const {return previews.bytes();}
    void updateCursor();
    QTransform sceneTransform() const;
    QTransform artworkTransform() const;

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    bool event(QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void tabletEvent(QTabletEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void focusOutEvent(QFocusEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;

private:
    Session &s;
    bool motion = false;
    bool motionInput() const {return motion && !drawingWithDrawer;}
    bool effectInput() const {return fx.active && (!drawingWithDrawer || fx.picking);}
    MotionHandles handles;
    struct EffectDrag {
        int handle=-1, linked=-1;
        bool pen=false,divider=false;
        QPointF start,original,second;
    };
    std::optional<EffectDrag> effectDrag;
    QVector<QPointF> effectPoints() const;
    void effectEvent(bool start,bool stop,bool pen,QPointF point);
    void paintEffectView(QPainter &p,const Document &doc,bool through) const;
    void paintEffectHandles(QPainter &p) const;

    QImage traceImage;
    bool readOnlyPreview() const {
        if (onions.flipFrame>=0) return true;
        return fx.active ? playing : cameraPreview || (playing && (s.project.doc.expanded() || s.project.doc.cameraRow()>=0));
    }
    bool tablet = false, panning = false;
    int guideAxis=-1;
    bool rulerMode=false;
    int selectedRuler=0;
    struct RulerDrag {
        int index,handle;
        bool tablet;
        QPointF start;
        Ruler current;
    };
    std::optional<RulerDrag> rulerDrag;
    std::optional<Ruler> strokeRuler;
    QPointF snapOrigin;
    void rulerEvent(bool start,bool stop,bool pen,QPointF point,Qt::KeyboardModifiers modifiers);
    void paintRulers(QPainter &p) const;
    bool curvedGuideStroke() const;
    bool vectorDrawing=false;
    QVector<QTransform> drawingCopies() const;
    struct FigureDraft {
        Selection target;
        quint64 revision;
        bool pen,placingBend=false,pressed=true,constrain=false;
        QPointF start,end;
        std::optional<QPointF> bend;
        VectorShape shape;
        Stroke ink;
        QVector<QTransform> transforms;
        std::optional<Document> preview;
        QString error;
    };
    std::optional<FigureDraft> figure;
    QTimer figureTexture;
    bool currentFigure() const;
    void figureEvent(bool start,bool stop,bool pen,QPointF point,Qt::KeyboardModifiers modifiers);
    void paintFigureGuides(QPainter &) const;
    void previewFigure(bool moving=false);
    void commitFigure();
    QVector<QTransform> copies;
    QVector<DabState> dabStates;
    std::optional<Surface> wetUnderlay;
    void finishVector(const QPainterPath &exact={});
    QTimer shapeTimer;
    QPointF holdOrigin,holdPointer;
    std::optional<ShapeAdjust> adjustment;
    std::optional<Surface> priorInk;
    std::optional<Document> shapePreview;
    Stroke fitted;
    bool shapeTablet=false;
    QWidget *shapeBar=nullptr;
    void armShape(QPointF screen,bool start,bool stop);
    void updateShape();
    void showShapeBar();
    void positionShapeBar();
    bool shapePointer(bool start,bool stop,bool pen,QPointF point,Qt::KeyboardModifiers modifiers,
                      quint64 time,double pressure,double tx=0,double ty=0,std::optional<double> rotation={});
    void endShape(bool apply);
    void shapeKey(int key);
    bool pendingStroke = false, selecting = false, filling = false;
    PixelSelection selection;
    std::optional<PixelClip> pixelClipboard;
    SelectionOptions::Operation operation{};
    QPainterPath dragPath;
    QPolygonF polygon;
    QPointF polygonHover;
    PixelSelection wandPreview;
    ColorPicker picker;
    CanvasInspector *inspector=nullptr;
    std::optional<Document> inspectorDraft;
    std::function<void(QColor)> sampleReceiver;
    bool inspecting=false,inspectorPen=false;
    bool inspectPointer(bool start,bool end,bool pen,QPointF point,Qt::KeyboardModifiers mods,double pressure=1.);
    QPointF dragStart;
    QImage reference;
    QPoint seed;
    int previewThreshold = -1;
    std::optional<Document> fillPreview;
    QPointF pan, panStart;
    // Logical pixels per stage pixel, held across resizes and rotations.
    std::optional<double> manualScale;
    int angle = 0;
    bool mirrorX = false, mirrorY = false;
    double stageFitScale() const;
    void notifyView();
    void zoomAt(double scale, QPointF anchor);
    void panEvent(bool start, bool stop, bool pen, QPointF point);
    void orient(int rotation, bool horizontal, bool vertical);
    mutable PreviewCache previews;
    void renderScene(QPainter &,const Document &,bool through,bool references) const;
    const Document *activePreview() const;
    Document previewDocument(const Document *preview) const;
    void paintVectorDraft(QPainter &p,const Document &doc) const;
    void motionEvent(bool start, bool stop, bool pen, QPointF point, Qt::KeyboardModifiers modifiers);
    void paintGhosts(QPainter &painter, const Document &doc, int row, int direction) const;
    void sample(bool start, bool stop, bool pen, quint64 time, QPointF pt, double pressure,
                double tx = 0, double ty = 0, std::optional<double> rotation = {}, bool eraser = false);
    QImage sampleLayer(const FillOptions &options) const;
    void beginPick(QPointF point, bool pen, Qt::KeyboardModifiers modifiers);
    void movePick(QPointF point, bool pen, bool release);
    void polygonPoint(QPointF point, bool last, Qt::KeyboardModifiers modifiers);
    void paintPolygon(QPainter &painter) const;
    void selectGesture(bool start, bool stop, QPointF point, Qt::KeyboardModifiers modifiers);
    void cancelSelectionGesture();
    bool gesture(bool start, bool stop, bool pen, QPointF point, Qt::KeyboardModifiers modifiers);
};
}
