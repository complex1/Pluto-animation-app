#pragma once
#include "motion.h"
#include "spacing.h"
#include "references.h"
#include "drawing_tools.h"
#include "brush.h"
#include "effects.h"
#include "blend.h"
#include "skeleton.h"
#include "mesh.h"
#include "titles.h"
#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QMap>
#include <QPainter>
#include <QVector>
#include <QStringList>
#include <algorithm>
#include <optional>

namespace cel {
inline constexpr int Width = 1920, Height = 1080, Frames = 36, Rate = 12;
// Frames is the default shot size used by the older 36-frame examples.
// Scene length and project frame rate have independent limits.
inline constexpr int MaxVideoBytes=256*1024*1024, MaxVideoFrames=4320;
inline constexpr int MaxFps = 36;
inline constexpr int MaxFrames = 100000;
inline constexpr int MaxDimension = 4096, MaxLayers = 32, TileEdge = 256;
// Drawing space may span several camera widths. Bound the total area for
// editing operations that require a contiguous image (such as flood fill).
inline constexpr int MaxCanvasDimension=16384;
inline constexpr qint64 MaxCanvasPixels=32ll*1024*1024;
inline constexpr int MaxScenes = 32, SampleRate = 44100, MaxClipSamples = SampleRate * 120;
inline constexpr int MaxAudioAssets=64, MaxAssetFolders=64;
inline constexpr int MaxSymbols = 32, MaxMarkers = 256;
inline constexpr qint64 frameSample(int frame, int fps) {
    return qint64(frame) * SampleRate / fps;
}
inline const QRect Bounds(0, 0, Width, Height);
struct Sample {
    quint64 timeMs;
    QPointF position;
    double pressure = 1, tiltX = 0, tiltY = 0;
    std::optional<double> rotation;
};
struct Stroke {
    QVector<Sample> points;
    QColor color = Qt::black;
    double width = 12;
    bool erase = false;
    QString device = "mouse";
    bool linearBlend = false;
    double pressureExponent = 1.0;
    Brush brush{};
    QColor secondary{Qt::white};
    quint32 variant=0;
    QJsonObject toJson() const;
    static std::optional<Stroke> parse(const QJsonObject &object);
};
VectorShape vectorStroke(const Stroke &,bool pressure);
bool erasePaths(VectorArt &,const Stroke &);
bool fillPathAt(VectorArt &,QPointF point,QColor color);
struct Surface {
    int edge = TileEdge;
    QMap<int, QImage> tiles;
    QSize size{Width, Height};
    int tileCount() const;
    QRect tileRect(int key) const;
    void composite(QPainter &p) const;
    void importImage(const QImage &image);
    QRect paintSegment(const Stroke &s, qsizetype index,DabState *state=nullptr);
    void replay(const Stroke &stroke);
};
// Both scopes use display order. A group's contiguous descendants immediately
// follow its header. Depth, never a pointer or a cross-scene ID, defines ancestry.
enum class Mask { Show, Hide, Invert };
struct Stack {
    int depth = 0;
    bool group = false, collapsed = false, clipped = false;
    Blend blend = Blend::Normal;
    Mask mask = Mask::Show;
    bool operator==(const Stack &) const = default;
};
template<class Items> int stackEnd(const Items &items, int i) {
    int end = i + 1;
    while (end < items.size() && items[end].stack.depth > items[i].stack.depth) ++end;
    return end;
}
template<class Items> int stackParent(const Items &items, int i) {
    for (int j = i - 1; j >= 0; --j)
        if (items[j].stack.depth < items[i].stack.depth) return j;
    return -1;
}
template<class Items> bool stackVisible(const Items &items, int i) {
    for (; i >= 0; i = stackParent(items, i))
        if (!items[i].visible) return false;
    return true;
}
template<class Items> bool stackLocked(const Items &items, int i) {
    for (; i >= 0; i = stackParent(items, i))
        if (items[i].locked) return true;
    return false;
}
template<class Items> bool stackHidden(const Items &items, int i) {
    for (int parent = stackParent(items, i); parent >= 0; parent = stackParent(items, parent))
        if (items[parent].stack.collapsed) return true;
    return false;
}
// Camera and transform guides take up rows but have no alpha. Use
// drawable siblings for masks while preserving all rows in reorder tools.
template<class T> bool stackGuide(const T &row) {
    if constexpr (requires { row.transformOnly; }) return row.camera || row.transformOnly;
    else return false;
}
template<class T> int previousPaint(const QVector<T> &items, int index) {
    const int depth=items[index].stack.depth;
    for (int i=index-1;i>=0;--i) {
        if (items[i].stack.depth<depth) break;
        if (items[i].stack.depth==depth && !stackGuide(items[i])) return i;
    }
    return -1;
}
template<class T> int nextPaint(const QVector<T> &items, int index) {
    const int depth=items[index].stack.depth;
    for (int i=stackEnd(items,index);i<items.size() && items[i].stack.depth==depth;i=stackEnd(items,i))
        if (!stackGuide(items[i])) return i;
    return -1;
}
// Insert above the entire clip chain, so adding a blank layer does not
// unexpectedly replace a neighboring layer's alpha source.
template<class T> int stackInsertionPoint(const QVector<T> &items, int index) {
    while (index > 0) {
        const int prev=previousPaint(items,index);
        if (prev<0 || !items[prev].stack.clipped) break;
        index = prev;
    }
    return index;
}
struct Artwork {
    QString name = "Ink";
    Surface pixels;
    bool visible = true;
    bool locked = false;
    double opacity = 1;
    bool alphaLocked = false;
    Stack stack{};
};
struct Drawing {
    int id, begin, end;
    QVector<Artwork> artwork{Artwork{}};
    void composite(QPainter &p, double opacity = 1) const;
};
enum class Playback { Once, Loop, PingPong, Hold, Freeze };
// Source markers name half-open frame ranges. A placed action captures
// those frames so renaming or removing a preset never retimes a scene.
struct FrameMarker {
    QString name;
    int begin = 0, end = 1;
    bool loop = false;
    bool operator==(const FrameMarker &) const = default;
};
struct TimeKey {
    int begin = 0, end = 1, duration = 1;
    bool loop = false, endpoint = false;
    QString name{};
    bool operator==(const TimeKey &) const = default;
};
struct Instance {
    QString source;
    int start = 0, offset = 0;
    Playback mode = Playback::Loop;
    bool matchFrames = false;
    QMap<int,TimeKey> time{};
    // Visibility is independent of the original playback clock. Splitting a
    // mixed-rate clip must not reset a fractional phase or a playing action.
    int inFrame = 0, outFrame = MaxFrames;
    int first() const { return std::max(start,inFrame); }
    bool operator==(const Instance &) const = default;
};
bool placeTime(Instance &instance, const FrameMarker &marker, int frame, int sourceFps, int hostFps);
bool removeTime(Instance &instance, int frame);
bool moveTime(Instance &instance, int frame, int destination, int extent);
bool validTime(const Instance &instance);
bool validMarkers(const QVector<FrameMarker> &markers);
int actionFrame(const Instance &instance, int frame);
// Source and visibility intervals are half-open. Zero until means
// automatic duration (one source pass, or the remainder of the scene).
struct GroupPlayback {
    int begin=0, end=1, until=0;
    Playback mode=Playback::Loop;
    bool operator==(const GroupPlayback &) const = default;
};
int groupEnd(const GroupPlayback &playback, int length);
struct VideoTrack {
    QSize size;
    QVector<QByteArray> frames;
    QPoint offset{}; // stage placement, independent of the compressed source size
    QImage image(int frame) const;
};
enum class BindMode { Auto, Smooth, Local, Rigid, Off };
struct Binding {
    BindMode mode=BindMode::Auto;
    QVector<int> bones{};
    bool operator==(const Binding &) const = default;
};
struct Layer {
    int id;
    QString name;
    bool visible = true;
    bool locked = false;
    QVector<Drawing> drawings;
    double opacity = 1;
    bool alphaLocked = false;
    Stack stack{};
    Motion motion{};
    bool camera = false;
    Instance instance{};
    bool transformOnly = false;
    // 0 follows the enclosing stack group, -1 uses the stage and positive
    // IDs address timeline layers independent of their stacking order.
    int parentId = 0;
    QTransform parentOffset{};
    std::optional<GroupPlayback> playback{};
    std::optional<VideoTrack> video{};
    bool referenceOnly=false, audioMuted=false;
    std::optional<VectorArt> vectorArt{};
    std::optional<Title> title{};
    Reveal reveal{};
    Morph morph{};
    std::optional<Skeleton> skeleton{};
    std::optional<Mesh> mesh{};
    Binding binding{};
    Effects effects{};
    VectorArt vectorAt(int frame) const { return morphArt(*vectorArt,morph,frame); }
    bool graphic() const { return vectorArt || title; }
    QRectF graphicBounds(int frame) const {
        if (vectorArt) return vectorBounds(vectorAt(frame));
        return title ? title->box : QRectF{};
    }
    bool special() const { return graphic() || video || camera || transformOnly || !instance.source.isEmpty(); }
    int indexAt(int frame) const;
    const Drawing *at(int frame) const;
    bool insert(Drawing drawing);
    bool split(int frame, int newId);
    bool resize(int index, int first, int end);
};
struct AudioClip {
    QString name;
    QByteArray pcm; // Mono signed 16-bit little endian at SampleRate.
    qint64 start = 0;
    int offset = 0, count = 0;
    double gainDb = 0;
    bool muted = false;
    QMap<int,double> gainKeys{}; // Absolute dB at source sample positions, preserved across trims and splits.
    double gainAt(int sourceIndex) const;
    bool operator==(const AudioClip &) const = default;
};
struct Scene {
    QVector<Layer> layers;
    int nextId = 1;
    QColor background;
    QString sceneName = "Scene 1";
    int length = Frames;
    QVector<AudioClip> audio;
    QVector<FrameMarker> markers{};
    SpacingGuide spacing{};
    int extent() const;
    // Mono 16-bit PCM, padded with silence past the end. Both helpers
    // reject more than MaxClipSamples, so stream long scenes in windows.
    QByteArray mixRange(int fps, qint64 firstSample, qint64 sampleCount) const;
    QByteArray mix(int fps) const;
    bool validScene(QSize size) const;
    int cameraRow() const;
};
bool validSpacing(const SpacingGuide &guide);
// Local clock of the row after the enclosing groups have been sampled.
// A negative result means the group is outside its playback window.
int layerFrame(const Scene &scene, int row, int frame, bool forwardOnly=false);
QString frameEditWarning(const Scene &scene,int row,int frame);
int transformParent(const Scene &scene, int row);
struct Document;
QTransform parentSpace(const Document &scene, QSize size, int row, int frame);
bool validHierarchy(const Scene &scene);
struct Symbol {
    QString id;
    Scene scene;
    QSize size{Width,Height};
    int fps = Rate;
    QString folder{};
    bool image=false, video=false;
    DrawingTools tools{};
};
QByteArray mixSceneRange(const Scene &,const QVector<Symbol> &,int fps,qint64 first,qint64 count,bool includeReferences=false);
bool sceneHasSound(const Scene &,const QVector<Symbol> &,bool includeReferences=false);
struct AudioAsset {
    QString id,name,folder;
    QByteArray pcm;
    bool operator==(const AudioAsset &) const = default;
};
int symbolFrame(const Symbol &, const Instance &, int frame, int hostFps);
// Keep the active scene directly editable. Inactive scenes are stored in
// playback order with the active slot omitted, sharing undo and raster data.
struct Document : Scene, DrawingTools {
    bool storesSpacing() const;
    bool storesTools() const {
        return configured() || std::any_of(symbols.cbegin(),symbols.cend(),
            [](const Symbol &symbol){return symbol.tools.configured();});
    }
    QSize size{Width, Height}; // drawing space in all top-level scenes
    // Empty for legacy projects and unexpanded canvases. A camera row
    // animates this resting rectangle without resizing the video.
    QRect frameRect{};
    ReferenceBoards references{};
    QRect aperture() const {return frameRect==QRect{} ? QRect(QPoint(),size) : frameRect;}
    QSize outputSize() const {return aperture().size();}
    bool expanded() const {return outputSize()!=size;}
    static bool supportsCanvas(QSize stage) {
        return !stage.isEmpty() && stage.width()<=MaxCanvasDimension && stage.height()<=MaxCanvasDimension &&
               qint64(stage.width())*stage.height()<=MaxCanvasPixels;
    }
    bool validFraming() const {
        return supportsCanvas(size) && supports(outputSize(),fps) &&
               QRect(QPoint(),size).contains(aperture());
    }
    int fps = Rate;
    QString name = "Untitled";
    int activeScene = 0;
    QVector<Scene> otherScenes;
    QVector<Symbol> symbols;
    QVector<AudioAsset> audioAssets{};
    QStringList assetFolders{};
    // Only populated while editing a definition. Ancestors cannot be
    // inserted into their own descendants or consume a second slot.
    QStringList excludedSources{};
    QByteArray mixRange(int fps,qint64 first,qint64 count,bool includeReferences=false) const;
    QByteArray mix(int fps,bool includeReferences=false) const;
    bool hasSound(bool includeReferences=false) const;
    const Symbol *symbol(const QString &id) const;
    int sceneCount() const { return int(otherScenes.size()) + 1; }
    const Scene &sceneAt(int index) const;
    bool switchScene(int index);
    bool addScene(QString label, bool duplicate = false);
    bool moveScene(int index);
    bool removeScene();
    static bool supports(QSize size, int fps);
    Drawing blankDrawing(int begin, int end);
    bool valid() const;
    void render(QPainter &p, int frame,bool includeReferences=false) const;
    void renderStage(QPainter &p, int frame,bool includeReferences=false) const;
    QImage stageImage(int frame,bool includeReferences=false) const;
    QTransform cameraFrame(int frame) const;
    QImage image(int frame,bool includeReferences=false) const;
    QImage imageAtSize(int frame,QSize output,bool includeReferences=false) const;
    static Document create(bool demo, QSize size = {Width, Height}, int fps = Rate, QString name = {}, int length = Frames);
};
// Use the owning clock when sampling speed-based motion effects.
QTransform worldTransform(const Document &doc, QSize size, int row, int frame);
QRectF symbolBounds(const Document &doc, int row, int frame);
Document symbolDocument(const Symbol &source, const QVector<Symbol> &library = {});
struct TimelineHit {
    int layerId, drawingId, localFrame;
    bool operator==(const TimelineHit &) const = default;
};
QVector<TimelineHit> evaluate(const Document &doc, int frame);
} // namespace cel
