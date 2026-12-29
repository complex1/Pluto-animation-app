#include "artwork_space.h"
#include "model.h"
#include "key_intent.h"
#include <QEasingCurve>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
struct Property {
    const char *label;
    double minimum, maximum, initial;
};
constexpr std::array<Property, ChannelCount> properties{{
    {"Position X", -65536, 65536, 0}, {"Position Y", -65536, 65536, 0},
    {"Rotation", -36000, 36000, 0},
    {"Scale X", -2000, 2000, 100}, {"Scale Y", -2000, 2000, 100},
    {"Pivot X", -65536, 65536, 0}, {"Pivot Y", -65536, 65536, 0},
    {"Opacity", 0, 100, 100}
}};
struct Curve {
    const char *label;
    QEasingCurve::Type shape;
};
constexpr std::array<Curve,int(Ease::Count)> curves{{
    {"Linear", QEasingCurve::Linear}, {"Hold", QEasingCurve::Linear},
    {"Ease in", QEasingCurve::InQuad}, {"Ease out", QEasingCurve::OutQuad},
    {"Ease in/out", QEasingCurve::InOutQuad}, {"Sine", QEasingCurve::InOutSine},
    {"Back", QEasingCurve::OutBack}, {"Bounce", QEasingCurve::OutBounce},
    {"Elastic", QEasingCurve::OutElastic}, {"Circular", QEasingCurve::InOutCirc},
    {"Exponential", QEasingCurve::InOutExpo}, {"Custom", QEasingCurve::Linear}
}};
bool inBounds(int channel, int frame) {
    return channel >= 0 && channel < ChannelCount && frame >= 0 && frame < MaxFrames;
}
bool allowed(int channel, double v) {
    return v >= properties[channel].minimum && v <= properties[channel].maximum;
}
}
double keyProgress(const Key &key, int elapsed, int span) {
    if (elapsed<=0) return 0;
    if (elapsed>=span) return 1;
    if (key.ease == Ease::Hold) return 0;
    const int step = std::max(1,key.step);
    const double t = double(elapsed / step * step) / span;
    if (key.ease == Ease::Custom) return key.curve.value(t);
    const auto shape = curves.at(int(key.ease)).shape;
    const auto &c=key.curve;
    if (shape==QEasingCurve::Linear || c.strength==0.) return t;
    QEasingCurve preset(shape);
    if (!c.tuned()) return preset.valueForProgress(t);
    if (!c.valid()) return t;
    if (key.ease==Ease::Back) preset.setOvershoot(preset.overshoot()*c.amplitude);
    if (key.ease==Ease::Bounce) preset.setAmplitude(c.amplitude);
    if (key.ease==Ease::Elastic) {
        preset.setPeriod(c.period);
        preset.setAmplitude(std::max(1.,c.amplitude));
    }
    double eased=preset.valueForProgress(t);
    // Qt clamps elastic amplitudes below one. Fade the spring toward the
    // underlying exponential settling curve for subtler motion.
    if (key.ease==Ease::Elastic && c.amplitude<1.)
        eased=std::lerp(QEasingCurve(QEasingCurve::OutExpo).valueForProgress(t),eased,c.amplitude);
    return std::lerp(t,eased,c.strength);
}
namespace {
int earlierKey(const QMap<int,Key> &keys, int frame, int count) {
    if (count<=0 || count>keys.size()) return -1;
    auto it=keys.lowerBound(frame);
    for (int i=0; i<count; ++i) {
        if (it==keys.cbegin()) return -1;
        --it;
    }
    return it.key();
}
double handle(double v) { return std::clamp(v,-HandleLimit,HandleLimit); }
bool position(int channel) { return channel == PositionX || channel == PositionY; }

// Subdivide the original control polygon when adding a position key inside
// a curve. Both halves still meet at the old evaluated point. With linear
// time the whole trajectory is unchanged.
void splitCubic(Track &track, int frame, Key &key) {
    auto right = track.keys.lowerBound(frame);
    if (right == track.keys.begin() || right == track.keys.end()) return;
    auto left = std::prev(right);
    // An overriding key after a loop is a cut, never a spline subdivision.
    if (left->loop || (!left->outgoing && !right->incoming)) return;
    const double t = keyProgress(*left,frame-left.key(),right.key()-left.key());
    const double delta = (right->value-left->value)/3;
    const double a = left->value + left->outgoing.value_or(delta);
    const double b = right->value + right->incoming.value_or(-delta);
    const double u = std::lerp(left->value,a,t);
    const double v = std::lerp(a,b,t);
    const double w = std::lerp(b,right->value,t);
    left->outgoing = handle(u-left->value);
    key.incoming = handle(std::lerp(u,v,t)-key.value);
    key.outgoing = handle(std::lerp(v,w,t)-key.value);
    right->incoming = handle(w-right->value);
}
}
QString channelName(int c) { return QString::fromLatin1(properties.at(c).label); }
QString easeName(Ease ease) { return QString::fromLatin1(curves.at(int(ease)).label); }
double channelMin(int c) { return properties.at(c).minimum; }
double channelMax(int c) { return properties.at(c).maximum; }
double channelDefault(int c) { return properties.at(c).initial; }

QJsonArray EaseCurve::encode() const {
    QJsonArray tuple{x1,y1,x2,y2,overshoot};
    if (tuned()) {
        tuple.append(strength);
        tuple.append(amplitude);
        tuple.append(period);
    }
    return tuple;
}

std::optional<EaseCurve> EaseCurve::decode(const QJsonArray &tuple,int schema) {
    if (tuple.size()!=5 && (schema<23 || tuple.size()!=8)) return {};
    if (!tuple[4].isBool()) return {};
    for (int i=0;i<tuple.size();++i) if (i!=4 && !tuple[i].isDouble()) return {};
    EaseCurve c{tuple[0].toDouble(),tuple[1].toDouble(),tuple[2].toDouble(),tuple[3].toDouble(),tuple[4].toBool()};
    if (tuple.size()==8) {
        c.strength=tuple[5].toDouble();
        c.amplitude=tuple[6].toDouble();
        c.period=tuple[7].toDouble();
    }
    if (!c.valid()) return {};
    return c;
}

bool EaseCurve::valid() const {
    const double low=overshoot ? -2. : 0., high=overshoot ? 3. : 1.;
    return strength>=0 && strength<=1 && amplitude>=0 && amplitude<=3 && period>=.05 && period<=2 &&
           x1>=0 && x1<=1 && x2>=0 && x2<=1 &&
           y1>=low && y1<=high && y2>=low && y2<=high;
}

double EaseCurve::value(double t) const {
    if (t<=0) return 0;
    if (t>=1) return 1;
    if (!valid()) return t;
    // The horizontal controls affect time. Invert the monotone X cubic
    // first, including x1=1, x2=0 where the tangent vanishes midway.
    auto bezier=[](double u,double a,double b) {
        const double v=1.-u;
        return 3.*v*u*(v*a+u*b)+u*u*u;
    };
    double lo=0, hi=1, u=t;
    for (int i=0;i<46;++i) {
        const double x=bezier(u,x1,x2);
        if (x==t) break;
        if (x<t) lo=u;
        else hi=u;
        u=(lo+hi)*.5;
    }
    const double y=bezier(u,y1,y2);
    return overshoot ? y : std::clamp(y,0.,1.);
}

int Track::loopStart(int keyFrame) const {
    const auto it=keys.constFind(keyFrame);
    return it==keys.cend() ? -1 : earlierKey(keys,keyFrame,it->loop);
}

int Track::sampleFrame(int frame) const {
    // The most recent authored key owns the clock up to the next key.
    // Each remap moves strictly earlier, including through nested loops.
    while (true) {
        auto it=keys.upperBound(frame);
        if (it==keys.cbegin()) break;
        --it;
        if (frame==it.key() || !it->loop) break;
        const int first=earlierKey(keys,it.key(),it->loop);
        if (first<0) break;
        const int period=it.key()-first+1;
        frame=first+(frame-first)%period;
    }
    return frame;
}

void Track::reconcileLoops() {
    // A move or delete can leave fewer preceding keys than the loop used.
    // Clamp to the remaining count, dropping a loop on the very first key.
    int prior=0;
    for (auto it=keys.begin(); it!=keys.end(); ++it,++prior)
        if (it->loop>prior) it->loop=prior;
}

double Track::value(int frame) const {
    if (keys.isEmpty()) return base;
    frame=sampleFrame(frame);
    auto right = keys.lowerBound(frame);
    if (right == keys.cend()) return keys.last().value;
    if (right == keys.cbegin() || right.key() == frame) return right->value;
    const auto left = std::prev(right);
    const double t = keyProgress(*left,frame-left.key(),right.key()-left.key());
    const double delta = right->value - left->value;
    if (!left->outgoing && !right->incoming) return left->value + delta*t;
    const double a = left->value + left->outgoing.value_or(delta/3.);
    const double b = right->value + right->incoming.value_or(-delta/3.);
    const double u = 1.-t;
    return u*u*u*left->value + 3*u*u*t*a + 3*u*t*t*b + t*t*t*right->value;
}

Motion::Motion() {
    for (int i=0; i<ChannelCount; ++i) tracks[i].base = channelDefault(i);
}
double Motion::value(int channel, int frame) const {
    return std::clamp(tracks.at(channel).value(frame),channelMin(channel),channelMax(channel));
}
QPointF Motion::pivot(QSize size, int frame) const {
    return {size.width()*.5 + value(PivotX,frame), size.height()*.5 + value(PivotY,frame)};
}
QTransform Motion::matrix(QSize size, int frame) const {
    const auto center = pivot(size,frame);
    QTransform matrix;
    matrix.translate(center.x()+value(PositionX,frame),center.y()+value(PositionY,frame));
    matrix.rotate(value(Rotation,frame));
    matrix.scale(value(ScaleX,frame)/100.,value(ScaleY,frame)/100.);
    matrix.translate(-center.x(),-center.y());
    return matrix;
}

bool Motion::valid() const {
    for (int i=0; i<ChannelCount; ++i) {
        const auto &track = tracks[i];
        if (!allowed(i,track.base) || track.keys.size()>MaxFrames) return false;
        int prior=0;
        for (auto it=track.keys.cbegin(); it!=track.keys.cend(); ++it,++prior) {
            if (it->loop<0 || it->loop>prior || !it->curve.valid()) return false;
            for (auto offset : {it->incoming,it->outgoing})
                if (offset && (!position(i) || !(std::abs(*offset)<=HandleLimit))) return false;
            if (!inBounds(i,it.key()) || !allowed(i,it->value) || it->ease < Ease::Linear ||
                it->ease >= Ease::Count || it->step < 1 || it->step > MaxFrames) return false;
        }
    }
    return true;
}
bool Motion::keyed() const {
    return std::any_of(tracks.begin(),tracks.end(),[](const Track &t){return !t.keys.isEmpty();});
}
bool Motion::empty() const {
    for (int i=0; i<ChannelCount; ++i)
        if (!tracks[i].keys.isEmpty() || tracks[i].base != channelDefault(i)) return false;
    return true;
}
PositionPath Motion::pathAt(int frame) const {
    // A key on either axis defines a knot. A horizontal-only move can be
    // bent in Y without first creating or aligning Y keys by hand.
    PositionPath result;
    if (frame<0 || frame>=MaxFrames) return result;
    // Find neighbours in the union of X and Y key times. This keeps the
    // lookup logarithmic even when the keys are many minutes apart.
    auto before = [&](int time) {
        int nearest = -1;
        for (int c : {PositionX,PositionY}) {
            const auto &keys = tracks[c].keys;
            const auto it = keys.lowerBound(time);
            if (it!=keys.cbegin()) nearest = std::max(nearest,std::prev(it).key());
        }
        return nearest;
    };
    auto after = [&](int time) {
        int nearest = MaxFrames;
        for (int c : {PositionX,PositionY}) {
            const auto &keys = tracks[c].keys;
            const auto it = keys.upperBound(time);
            if (it!=keys.cend()) nearest = std::min(nearest,it.key());
        }
        return nearest==MaxFrames ? -1 : nearest;
    };
    result.first = before(frame+1);
    result.last = after(frame);
    if (result.first<0) {
        result.first = result.last;
        result.last = after(result.first);
    } else if (result.last<0) {
        result.last = result.first;
        result.first = before(result.last);
    }
    if (!result.valid()) return result;
    for (int c : {PositionX,PositionY}) {
        const auto &keys = tracks[c].keys;
        const auto a=keys.value(result.first), b=keys.value(result.last);
        result.curved |= a.outgoing.has_value() || b.incoming.has_value();
        const auto start=value(c,result.first), end=value(c,result.last);
        const auto third=(end-start)/3.;
        auto axis = [c](QPointF &point) -> qreal & { return c==PositionX ? point.rx() : point.ry(); };
        axis(result.start)=start;
        axis(result.end)=end;
        axis(result.outgoing)=a.outgoing.value_or(third);
        axis(result.incoming)=b.incoming.value_or(-third);
    }
    return result;
}
bool Motion::linkedPosition(int frame) const {
    const auto x=tracks[PositionX].keys.value(frame), y=tracks[PositionY].keys.value(frame);
    return (x.incoming || x.outgoing || y.incoming || y.outgoing) &&
           tracks[PositionX].keys.contains(frame) && tracks[PositionY].keys.contains(frame);
}

bool Motion::setPath(int frame, bool enable) {
    const auto path=pathAt(frame);
    if (!path.valid() || path.curved==enable) return false;
    if (!enable) {
        for (int c : {PositionX,PositionY}) {
            auto &keys=tracks[c].keys;
            if (keys.contains(path.first)) keys[path.first].outgoing.reset();
            if (keys.contains(path.last)) keys[path.last].incoming.reset();
        }
        return true;
    }
    // Use the first authored axis's outgoing timing for both components.
    const auto &x=tracks[PositionX].keys;
    const Key timing=(x.contains(path.first) ? x : tracks[PositionY].keys).value(path.first);
    const auto delta=path.end-path.start;
    const double length=std::hypot(delta.x(),delta.y());
    const QPointF normal=length>0 ? QPointF(delta.y(),-delta.x())/length : QPointF(0,-1);
    const auto rise=normal*std::clamp(length*.25,30.,160.);
    const auto third=length<48 ? QPointF(-normal.y(),normal.x())*24 : delta/3.;
    const auto out=rise+third, in=rise-third;
    for (int c : {PositionX,PositionY}) {
        setKey(c,path.first);
        setKey(c,path.last);
        auto &keys=tracks[c].keys;
        auto &a=keys[path.first];
        auto &b=keys[path.last];
        // With staggered keys, the first insertion can change the sampled
        // value at the far end. Restore both pre-edit endpoint positions.
        a.value=c==PositionX ? path.start.x() : path.start.y();
        b.value=c==PositionX ? path.end.x() : path.end.y();
        a.ease=timing.ease;
        a.curve=timing.curve;
        a.step=timing.step;
        a.outgoing=c==PositionX ? out.x() : out.y();
        b.incoming=c==PositionX ? in.x() : in.y();
    }
    return true;
}

bool Motion::setPathHandle(int frame, bool incoming, QPointF offset) {
    const auto path=pathAt(frame);
    if (!path.curved || !(std::abs(offset.x())<=HandleLimit && std::abs(offset.y())<=HandleLimit) ||
        offset==(incoming ? path.incoming : path.outgoing)) return false;
    for (int c : {PositionX,PositionY}) {
        setKey(c,path.first);
        setKey(c,path.last);
        auto &key=tracks[c].keys[incoming ? path.last : path.first];
        (incoming ? key.incoming : key.outgoing)=c==PositionX ? offset.x() : offset.y();
    }
    return true;
}

bool Motion::setKey(int channel, int frame) {
    if (!inBounds(channel,frame) || tracks[channel].keys.contains(frame)) return false;
    auto add=[&](int c) {
        auto &track=tracks[c];
        if (track.keys.contains(frame)) return;
        Key next{value(c,frame)};
        const auto right = std::as_const(track.keys).lowerBound(frame);
        if (right != track.keys.cbegin()) {
            const auto &prior = *std::prev(right);
            next.ease = prior.ease;
            next.curve = prior.curve;
            next.step = prior.step;
        }
        if (position(c)) splitCubic(track,frame,next);
        track.keys.insert(frame,next);
    };
    if (position(channel)) {
        const auto path=pathAt(frame);
        if (path.curved && frame>path.first && frame<path.last)
            add(channel==PositionX ? PositionY : PositionX);
    }
    add(channel);
    return true;
}
bool Motion::deleteKey(int channel, int frame) {
    if (!inBounds(channel,frame) || !tracks[channel].keys.contains(frame)) return false;
    auto remove=[&](int c) {
        auto &track=tracks[c];
        if (track.keys.size()==1) track.base=track.keys.first().value;
        track.keys.remove(frame);
        track.reconcileLoops();
        if (!track.keys.isEmpty()) {
            track.keys.first().incoming.reset();
            track.keys.last().outgoing.reset();
        }
    };
    if (position(channel) && linkedPosition(frame))
        remove(channel==PositionX ? PositionY : PositionX);
    remove(channel);
    return true;
}

bool Motion::setLoop(int channel,int frame,int previousKeys) {
    if (!inBounds(channel,frame) || previousKeys<0) return false;
    auto &keys=tracks[channel].keys;
    const auto it=keys.constFind(frame);
    if (it==keys.cend() || it->loop==previousKeys ||
        (previousKeys && earlierKey(keys,frame,previousKeys)<0)) return false;
    keys[frame].loop=previousKeys;
    return true;
}

bool Motion::loopTogether(const QVector<int> &channels,int frame,int previousKeys) {
    if (channels.isEmpty() || channels.size()>ChannelCount || previousKeys<0) return false;
    std::array<bool,ChannelCount> included{};
    for (int c : channels) {
        if (!inBounds(c,frame) || included[c]) return false;
        included[c]=true;
    }
    if (!previousKeys) {
        bool changed=false;
        for (int c : channels) changed |= setLoop(c,frame,0);
        return changed;
    }
    const int first=earlierKey(tracks[channels.first()].keys,frame,previousKeys);
    if (first<0) return false;
    // Sample the untouched animation at both boundaries before inserting
    // anything. Linked X/Y keys can cause an insertion in the other axis.
    Motion edited=*this;
    for (int c : channels) {
        edited.setKey(c,first);
        edited.setKey(c,frame);
    }
    for (int c : channels) {
        auto &keys=edited.tracks[c].keys;
        keys[first].value=value(c,first);
        keys[frame].value=value(c,frame);
        keys[frame].loop=int(std::distance(keys.lowerBound(first),keys.lowerBound(frame)));
    }
    if (!edited.valid() || edited==*this) return false;
    *this=std::move(edited);
    return true;
}

bool Motion::setValue(int channel, int frame, double v, bool autoKey, bool anchorFirst) {
    if (!inBounds(channel,frame) || !allowed(channel,v) || value(channel,frame)==v) return false;
    auto &track = tracks[channel];
    if (keyAtPlayhead(channel,track.keys.size(),autoKey)) {
        if (track.keys.isEmpty() && frame>0 && anchorFirst) setKey(channel,0);
        setKey(channel,frame);
        track.keys[frame].value = v;
    } else if (track.keys.isEmpty()) track.base = v;
    else track.keys.first().value = v;
    return true;
}

static QTransform sampleWorld(const Scene &scene,QSize size,int row,int frame,int fps) {
    QPointF compensation;
    QTransform transform;
    int depth=0;
    for (int i=row; i>=0 && i<scene.layers.size() && depth<MaxLayers;
         i=transformParent(scene,i),++depth) {
        const auto &layer = scene.layers[i];
        if (!layer.effects.isEmpty()) {
            const int local=std::max(0,layerFrame(scene,i,frame));
            transform*=modifiedMotion(layer.motion,layer.effects,local,fps).matrix(size,local);
            // Parallax lives in stage space, after the complete parent chain.
            // Only camera translation participates. Zoom and roll are unchanged.
            compensation+=cameraParallax(scene,layer.effects,local,frame);
        } else if (!layer.motion.empty()) transform *= layer.motion.matrix(size,std::max(0,layerFrame(scene,i,frame)));
        if (!layer.parentOffset.isIdentity()) transform *= layer.parentOffset;
    }
    if (!compensation.isNull()) transform*=QTransform::fromTranslate(compensation.x(),compensation.y());
    return transform;
}
QTransform worldTransform(const Scene &scene,QSize size,int row,int frame) {
    return sampleWorld(scene,size,row,frame,Rate);
}
QTransform worldTransform(const Document &doc,QSize size,int row,int frame) {
    return sampleWorld(doc,size,row,frame,doc.fps);
}
}
