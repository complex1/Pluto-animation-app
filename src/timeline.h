#pragma once

#include "key_edit.h"
#include "retime.h"
#include "session.h"
#include <QCache>
#include <QWidget>
#include <functional>

class QMenu;
class QLineEdit;
class QTimer;
class QScrollArea;

namespace cel {
enum class SoundCut;
class Timeline final : public QWidget {
public:
    explicit Timeline(Document &doc);
    std::function<void(int row, int frame)> select;
    std::function<void(int row)> toggleVisibility, toggleLock;
    std::function<void(Document next, int row, int frame)> commit;
    std::function<void(int percent)> zoomChanged;
    std::function<void(int)> propertySelected;
    std::function<void(int effectIndex,int paramIndex)> effectPropertySelected;
    std::function<void(int pin,int channel)> puppetPropertySelected;
    std::function<void()> editGraphic, editAudio, prepare, showPoses, editGroupPlayback;
    std::function<bool()> resolveTransform;
    std::function<void(const QString &)> notice;
    std::function<void(QString,int,int,int,std::function<void(int)>)> requestNumber;
    std::function<void(int,QPoint)> layerMenu;
    std::function<void()> findLayer,addLayer;
    std::function<void(int first,int last)> rangeChanged;
    std::function<void(int path,int point)> openSpacing; // -1 for the layer label
    std::function<void()> showMarkers;
    std::function<void(int)> editClip;
    std::function<void()> soundFocusChanged;
    bool soundSelected() const;
    void focusSound(int index);
    void splitSound();
    void removeSound();
    void splitClip();
    void setHold(int frames=0);
    void setClipField(bool duration);
    void retimeSelection(bool reverse);
    void setThumbnails(bool on) {showThumbnails=on;update();}
    std::function<void(int frame)> pinOnion;
    // Nearest reference first on each side. The editor owns the pin state.
    void setOnionFrames(QVector<int> before,QVector<int> after,QColor beforeColor,QColor afterColor,
                        bool priorPinned,bool nextPinned);
    void setSpacingFocus(int path,bool editing);
    void setPlaybackRange(int first,int last);
    double frameWidth() const {return unit();}
    int trackLabelWidth() const {return labelWidth;}
    void setTrackLabelWidth(int width);
    void renameLayer(int row);
    bool cancelInteraction();

    QMenu *editMenu();
    QMenu *keyMenu();
    void setMotionMode(bool on);
    bool motionMode() const { return motion; }
    void setPenSelect(bool on);
    bool penSelect() const { return penSelecting; }
    int penSelectCount() const { return int(motion ? selectedKeys.size() : marked.size()); }
    std::function<void(int)> penSelectChanged;
    void setProperty(int channel);
    // -1 leaves FX mode. -2 shows the layer without a selected effect.
    // A parameter of -1 refers to the effect's color and alpha.
    void setEffectFocus(int effectIndex,int paramIndex);
    void setEffectPreview(const Document *draft);
    void setArtworkFocus(int art);
    void setRevealEditing(bool enabled) {
        if (editReveal!=enabled) {editReveal=enabled;update();}
    }
    int focusedArt=-1;
    const Artwork *keyArtwork() const;
    bool canKeyArt(int frame) const;
    // A negative drawing ID exits the pin lanes. Pin -1 has no active property.
    void setPuppetFocus(int drawingId,int art,int pin,int channel);
    bool effectAnchorFirst = true;
    bool manualFirst=false;
    void setKeyFilters(bool all,bool keyed,bool alwaysSummary,bool focusEffectOnly);
    std::function<void(bool all,bool keyed)> keyFiltersChanged;
    void revealFocusedProperty() { revealProperty(); }
    bool hasSelectedKeys() const {return !selectedKeys.isEmpty();}
    void deleteSelectedKeys();
    void copySelectedKeys();
    void pasteKeys(bool preview=false);
    std::function<void()> editKeyCurve;
    std::function<void(int end,int previous,QVector<int> channels)> editKeyLoop;
    bool editSelected(ExposureEdit action);
    QSet<int> selectedDrawings() const { return motion ? QSet<int>{} : selection(); }
    void sync(int row, int frame);
    void revealPlayhead(bool centerIfOutside = true);
    void revealSelectedRow();
    void cancelDrag();
    void resetSelection(bool preserveAudio=false);
    void resetThumbnails() {thumbnails.clear();}
    void setAudioRevision(quint64 revision,bool pixelsOnly=false) {
        if ((!pixelsOnly && revision!=audioRevision) || doc.activeScene!=audioScene) peaks.clear();
        if (!pixelsOnly) artworkRevision=revision;
        audioRevision=revision;
        audioScene=doc.activeScene;
    }
    void setZoom(int percent);
    int zoom() const { return magnification; }

protected:
    bool event(QEvent *) override;
    void showEvent(QShowEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void paintEvent(QPaintEvent *) override;

private:
    static constexpr int ruler = 28, rowHeight = 30, margin = 12;
    int labelWidth=156;
    int loopFirst=0,loopLast=-1;
    QLineEdit *nameEditor=nullptr;
    int renameId=-1,renameScene=-1;
    QTimer *autoScroll=nullptr;
    enum class Handle { Idle, Divider, Row, Range, Spacing };
    struct SpacingDrag {
        int point=-1;
        SpacingPath original,preview;
    };
    struct TrackDrag {
        Handle handle=Handle::Idle;
        QPointF start,pos;
        int initialWidth=0,source=-1,layerId=-1,scene=-1;
        int first=0,last=0,anchor=0,gripFrame=-1;
        int checkedTarget=-1,checkedEdge=0;
        bool moved=false,allowed=false;
        SpacingDrag spacing;
    } track;
    struct RowDrop { int target,edge,y; };
    void initTrackControls();
    bool onDivider(QPointF local) const {
        // Keep the first frame and its loop grip reachable at every zoom.
        return local.x()>=labelWidth-6 && (local.x()<labelWidth ||
            (local.x()<=labelWidth+2 && local.y()<ruler-10));
    }
    bool trackPress(QPointF,Qt::KeyboardModifiers);
    bool trackMove(QPointF);
    bool trackRelease(QPointF);
    int labelRow(QPointF) const;
    bool trackTip(QPoint pos,QPoint global);
    void finishRename(bool accept);
    void positionName();
    void resetTrackDrag(bool restore=true);
    std::optional<RowDrop> rowDrop() const;
    int moveTrack(Document &,RowDrop) const;
    void paintTrackOverlay(QPainter &) const;
    void paintTrackTools(QPainter &,int top) const;
    void drawLoop(QPainter &,int top) const;
    struct OnionTicks {
        QVector<int> frames;
        QColor color;
        bool pinned=false;
        bool operator==(const OnionTicks &) const = default;
    } onionBefore,onionAfter;
    bool onionPress(QPointF pos,Qt::KeyboardModifiers mods);
    void paintOnionTicks(QPainter &,int top) const;
    int spacingFocus=0;
    bool editingSpacing=false;
    int spacingIndex() const;
    bool onSpacing(double localY) const {return localY>=ruler && localY<soundTop();}
    int spacingHit(double x) const;
    void pressSpacing(QPointF pos,Qt::KeyboardModifiers);
    void activateSpacing(QPointF pos);
    bool validSpacingDrag() const;
    void moveSpacing(QPointF pos);
    void releaseSpacing(QPointF pos);
    QString spacingTip(QPoint pos) const;
    void paintSpacing(QPainter &,int y) const;
    void paintSpacingLabel(QPainter &,int y) const;
    enum class Action { None, Scrub, Move, Start, End, Box, KeyMove, KeyBox, TimeMove, Sound, Clip, RevealEdge };
    bool editReveal=false;
    Reveal originalReveal,previewReveal;
    int revealEdge(int row,QPointF point) const;
    void dragReveal(double x);
    struct Drag {
        Action action = Action::None;
        QPointF anchor, cursor;
        int row = 0, frame = 0, drawingId = 0;
        QSet<int> original;
        bool extend = false;
        bool penSweep = false;
    };
    struct ClipDrag {
        int scene=-1;
        ClipEdit edit=ClipEdit::Move;
        TimelineClip initial{};
        ClipSpan preview{};
    } clipDrag;
    ClipEdit clipHit(ClipSpan span,double x) const;
    void dragClip(double x);
    void releaseClip(double x);
    QRectF clipField(int row,ClipSpan span,bool duration) const;
    void clipMenu(int row,int frame,QPoint global);
    struct Drop {
        TimingResult change;
        QRectF target;
        int guide = -1;
        int keys = 0;
    };

    static constexpr int laneHeight = 24, timeLane = -2, effectHeading = -3;
    bool timeFocus = false;
    std::optional<Instance> timePreview;
    bool canEditFrame(int row, int frame, bool warn = true) const;
    bool canMoveTime(int row, int frame, int delta, bool warn) const;
    int timeRowAt(QPointF pos) const;
    void pressTime(int row, QPointF pos);
    void dragTime(QPointF pos);
    void releaseTime(QPointF pos);
    void deleteTime();
    void openPoseMenu(int row, int frame, QPoint global);
    void paintTime(QPainter &p, int row, int y, int height) const;
    void paintMarkers(QPainter &p, int y) const;
    bool poseTip(QPoint pos, QPoint global);
    struct Lane {
        int row, channel; // -1 is a layer summary or an effect color.
        int effect = -1;
        bool operator==(const Lane &) const = default;
    };
    bool motion = false, routingKeys = false;
    int property = PositionX;
    int focusEffect = -1, focusParam = 0;
    int puppetDrawing=-1,puppetArt=-1,puppetPin=-1,puppetChannel=PositionX;
    std::optional<PuppetPinTrack> lanePin;
    KeyClip puppetClipboard;
    bool editingPuppet() const {return puppetDrawing>=0;}
    const Drawing *pinDrawing() const;
    const PuppetPinTrack *focusedPin() const;
    bool canKeyPin(int frame) const;
    Document pinKeySource() const;
    KeyResult editTimelineKeys(KeyEdit edit) const;
    int activeChannel() const {return editingPuppet()?puppetChannel:property;}
    bool editingEffects() const { return focusEffect!=-1; }
    Lane focusedLane() const {
        return {currentRow,editingEffects() ? focusParam : activeChannel(),focusEffect};
    }
    QHash<int,Effects> laneStacks;
    std::optional<Effects> effectDraft;
    const Effects &displayEffects(const Scene &scene,int row) const;
    void paintEffectLane(QPainter &, Lane, int y, const Scene &, const KeySet &,bool moving) const;
    void paintEffectLabel(QPainter &, Lane, int y) const;
    void setEffectEase(Ease);
    QMenu *keyContext;
    QAction *allLayers, *keyedOnly;
    bool summaryAlways=true,selectedEffectOnly=false;
    bool visibleEffect(int row,int effect) const {
        return !selectedEffectOnly || row!=currentRow || focusEffect<0 || effect==focusEffect;
    }
    QSet<int> folded; // Layer IDs. A summary remains visible when folded.
    QVector<Lane> lanes;
    KeySet selectedKeys, originalKeys;
    KeySet pasteGhosts,pasteConflicts;
    void previewKeyPaste(const KeyClip &,bool preview);
    struct LoopSpan {int last,previous; QVector<int> channels;};
    std::optional<LoopSpan> loopSpan() const;
    void editSpan(std::function<void(Motion &,int)> change);
    QRectF spanButton(int first,int last,int y) const;
    KeyClip keyClipboard;
    int keyDelta = 0;
    std::optional<KeyResult> keyPreview;

    void createKeyMenu();
    void buildLanes();
    int laneAt(double y) const;
    void revealProperty();
    KeySet keysAt(Lane lane, int frame) const;
    void chooseLane(Lane lane, int frame);
    void addKeys(Lane lane, int frame);
    void applyKeys(KeyResult result, int row, int frame);
    void runKeys(KeyEdit command);
    void keyPressAt(QPointF pos, Qt::KeyboardModifiers mods);
    void keyDragAt(QPointF pos);
    void keyReleaseAt(QPointF pos);
    void openKeyMenu(QContextMenuEvent *);
    void paintKeys(QPainter &p) const;
    void paintKeyLabels(QPainter &p, int top) const;
    void paintDrawings(QPainter &p);
    void paintDrawingLabels(QPainter &p, int top) const;

    Document &doc;
    QScrollArea *area = nullptr;
    int extent = Frames;
    int currentRow = 0, currentFrame = 0, magnification = 100;
    QVector<int> viewRows;
    struct MorphIndex {
        Morph source;
        QVector<int> frames;
    };
    QVector<MorphIndex> morphIndices;
    QMenu *context;
    QAction *magnet, *moveKeys;
    QSet<int> marked;
    bool penSelecting=false;
    void notifyPenSelect();
    DrawingBlock clipboard;
    Drag drag;
    std::optional<Drop> preview;
    QVector<AudioClip> audioSource;
    quint64 audioRevision=0,artworkRevision=0;
    int audioScene=-1;
    int mixedRate = 0, mixedLength = 0, mixedPixels = 0;
    QCache<qint64,QVector<int>> peaks{256};
    bool showThumbnails=true;
    QCache<quint64,QImage> thumbnails{256};
    void paintThumbnail(QPainter &,const Drawing &,QRectF);
    int soundFirst=0,soundCount=0,soundRows=0;
    int soundFocus=-1,soundScene=-1;
    AudioClip focusedClip;
    bool showGain=false;
    enum class GainDrag { None, Point, FadeIn, FadeOut };
    struct SoundDrag {
        int index=-1,scene=-1,edge=0;
        AudioClip original,preview;
        GainDrag gain=GainDrag::None;
        int sample=0;
    } sound;
    struct RestorePreview {
        int index=-1;
        AudioClip proposed;
        QVector<QPair<qint64,qint64>> overlaps;
    } restoring;
    int soundAt(double y) const;
    bool gainButton(double x) const {return x>=labelWidth-84 && x<labelWidth-58;}
    int fadeHit(int i,QPointF pos) const;
    void gainMove(QPointF pos);
    void paintGain(QPainter &,const AudioClip &,int y) const;
    bool soundScissors(double localX) const {return localX>=labelWidth-58 && localX<labelWidth-30;}
    void cutFocusedSound(SoundCut how,int frame);
    void soundMenu(int index,int frame,QPoint global);
    int soundEdge(int index,double x) const;
    void soundMove(double x);
    void soundPage(int delta);
    void soundEdit(int index);
    int soundTop() const { return ruler + (doc.spacing.paths.isEmpty() ? 0 : laneHeight); }
    int markerTop() const { return soundTop() + 36*soundRows; }
    int trackTop() const { return markerTop() + (doc.markers.isEmpty() ? 0 : laneHeight); }
    void paintSound(QPainter &p, int top);

    QSet<int> selection() const;
    QSet<int> boxed(int row, int frame, int toRow, int toFrame) const;
    void updateBox(QPointF pos);
    void apply(TimingResult result);
    void run(TimingEdit edit);
    void updateSize();
    void zoomAt(int percent, double x);
    double unit() const;
    int frameAt(double x) const;
    int rowAt(double y) const;
    QPoint origin() const;
    QRect viewportRect() const;
    int firstVisible() const { return frameAt(origin().x() + labelWidth); }
    int lastVisible() const { return frameAt(viewportRect().right()); }
    QRectF exposure(int row, int begin, int end) const;
    Action hit(const Drawing &drawing, double x) const;
    std::optional<Drop> candidate(QPointF position) const;
    void paintLabels(QPainter &p, QPoint offset) const;
    void paintRuler(QPainter &p, int top) const;
};
} // namespace cel
