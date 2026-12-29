#include "sound.h"
#include <QDataStream>
#include <QIODevice>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace cel {
QString ffmpegPath() {
    auto path = QStandardPaths::findExecutable("ffmpeg");
#ifdef Q_OS_MACOS
    if (path.isEmpty()) path = QStandardPaths::findExecutable("ffmpeg", {"/opt/homebrew/bin", "/usr/local/bin"});
#endif
    return path;
}

QByteArray waveHeader(qsizetype pcmBytes,int channels) {
    if ((channels!=1 && channels!=2) || pcmBytes<0 || pcmBytes%(2*channels) || pcmBytes>0xffffffffLL-36) return {};
    QByteArray header;
    QDataStream stream(&header, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + pcmBytes);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(channels) << quint32(SampleRate)
           << quint32(2 * channels * SampleRate) << quint16(2 * channels) << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(pcmBytes);
    return header;
}

void reversePcm(QByteArray &pcm,int channels) {
    if (channels!=1 && channels!=2) return;
    const int stride=channels*2;
    if (pcm.size()%stride) return;
    // Reverse sample frames as a unit, preserving channel order and endianness.
    auto *data=pcm.data();
    for (qsizetype a=0,b=pcm.size()-stride;a<b;a+=stride,b-=stride)
        std::swap_ranges(data+a,data+a+stride,data+b);
}

double AudioClip::gainAt(int index) const {
    if (gainKeys.isEmpty()) return gainDb;
    const auto next=gainKeys.lowerBound(index);
    if (next==gainKeys.cend()) return gainKeys.last();
    if (next==gainKeys.cbegin() || next.key()==index) return next.value();
    auto prev=next;
    --prev;
    return std::lerp(prev.value(),next.value(),double(index-prev.key())/(next.key()-prev.key()));
}

namespace {
void sumClips(const Scene &scene,qint64 base,int size,double *block,int channels) {
    for (const auto &clip : scene.audio) {
        if (clip.muted || clip.start<0 || clip.start>=base+size || clip.start+clip.count<=base || clip.offset<0 ||
            clip.count<=0 || clip.count>clip.samples()-clip.offset) continue;
        const auto first=std::max(base,clip.start);
        const int index=clip.offset+int(first-clip.start);
        const int stop=clip.offset+int(std::min<qint64>(clip.count,base+size-clip.start));
        if (index>=stop) continue;
        const int stride=2*clip.channels;
        const auto *source=clip.pcm.constData()+stride*index;
        auto *out=block+(first-base)*channels;
        // A straight line in dB is a geometric ramp in amplitude. Restart
        // at exact key positions, including on seeks into a trimmed clip.
        for (int at=index;at<stop;) {
            const auto key=clip.gainKeys.upperBound(at);
            const int end=key==clip.gainKeys.cend() ? stop : std::min(key.key(),stop);
            const double db=clip.gainAt(at);
            double gain=std::pow(10.,db/20.);
            const double ratio=std::pow(10.,(clip.gainAt(end)-db)/(20.*(end-at)));
            for (;at<end;++at,source+=stride,gain*=ratio) {
                const double left=qFromLittleEndian<qint16>(source);
                const double right=clip.channels==1 ? left : qFromLittleEndian<qint16>(source+2);
                if (channels==1) *out+++=gain*(left+right)*.5;
                else {
                    *out+++=gain*left;
                    *out+++=gain*right;
                }
            }
        }
    }
}

// Resolve the audible subset of the symbol graph once per request. Cache
// identical submixes for repeated placements within each small output block.
struct Mixer {
    struct Link { int row; const Symbol *symbol; const Instance *instance; int start,end; };
    QHash<const Scene *,QVector<Link>> routes;
    QHash<QString,const Symbol *> library;
    using Key=std::tuple<const Scene *,qint64,int>;
    std::map<Key,QVector<double>> scratch;
    bool references;
    int channels;
    Mixer(const QVector<Symbol> &symbols,bool refs,int output=1):references(refs),channels(output) {
        for (const auto &symbol : symbols) library.insert(symbol.id,&symbol);
    }
    bool resolve(const Scene &scene) {
        if (routes.contains(&scene)) return !routes.value(&scene).isEmpty() || !scene.audio.isEmpty();
        routes.insert(&scene,{});
        QVector<Link> rows;
        for (int i=0;i<scene.layers.size();++i) {
            const auto &row=scene.layers[i];
            if (!stackVisible(scene.layers,i)) continue;
            bool muted=false;
            for (int r=i;r>=0;r=stackParent(scene.layers,r))
                muted |= scene.layers[r].audioMuted || (!references && scene.layers[r].referenceOnly);
            if (muted) continue;
            auto link=[&](const Instance &ref,int start,int end) {
                if (ref.source.isEmpty() || ref.mode==Playback::Freeze) return;
                const auto *symbol=library.value(ref.source);
                if (symbol && symbol->fps>0 && symbol->scene.length>0 && resolve(symbol->scene))
                    rows.append({i,symbol,&ref,start,end});
            };
            link(row.instance,0,MaxFrames);
            for (const auto &drawing:row.drawings)
                for (int a=0;a<drawing.artwork.size();++a) {
                    const auto &ref=drawing.artwork[a].instance;
                    if (!ref.source.isEmpty() && stackVisible(drawing.artwork,a))
                        link(ref,drawing.begin,drawing.end);
                }
        }
        routes[&scene]=rows;
        return !rows.isEmpty() || !scene.audio.isEmpty();
    }
    void sum(const Scene &scene,int fps,qint64 base,int count,double *out,int depth=0) {
        if (depth>MaxSymbols) return;
        count=int(std::min<qint64>(count,frameSample(scene.length,fps)-base));
        if (count<=0) return;
        sumClips(scene,base,count,out,channels);
        const auto &links=routes.constFind(&scene).value();
        if (links.isEmpty()) return;
        for (int offset=0;offset<count;) {
            const qint64 now=base+offset;
            const int frame=int(((now+1)*fps-1)/SampleRate);
            const int n=std::min(count-offset,int(frameSample(frame+1,fps)-now));
            for (const auto &[row,source,placement,start,endFrame] : links) {
                const auto &ins=*placement;
                const int local=layerFrame(scene,row,frame,true);
                if (local<start || local>=endFrame) continue;
                const int rate=source->fps, length=source->scene.length;
                // Frozen poses, custom Time cues and non-real-time frame
                // matching have no continuous source sound clock.
                if (local<ins.first() || local>=ins.outFrame || (ins.matchFrames && rate!=fps) ||
                    (!ins.time.isEmpty() && ins.time.firstKey()<=local)) continue;
                // A clip can start before frame zero after dragging a
                // trimmed tail left. Round its origin down on both sides
                // of zero, as integer division alone truncates toward zero.
                const auto origin=ins.origin();
                const qint64 startSample=origin<0 ? -(qint64(-origin)*SampleRate+fps-1)/fps : frameSample(origin,fps);
                const qint64 pos=now-frameSample(frame,fps)+frameSample(local,fps)
                               -startSample+frameSample(ins.offset,rate);
                const int period=ins.mode==Playback::PingPong && length>1 ? 2*length-2 : length;
                const bool loop=ins.mode==Playback::Loop || (ins.mode==Playback::PingPong && length>1);
                for (int i=0;i<n;) {
                    // Recompute each wrap from the absolute clock. Repeated
                    // fractional frame durations must never accumulate drift.
                    const qint64 at=pos+i;
                    const auto cycle=loop ? ((at+1)*rate-1)/SampleRate/period : 0;
                    const auto begin=cycle*period*SampleRate/rate;
                    const auto end=(cycle*period+length)*SampleRate/rate;
                    const auto next=(cycle+1)*period*SampleRate/rate;
                    if (at>=end) {
                        if (!loop) break;
                        i+=int(std::min<qint64>(n-i,next-at));
                        continue;
                    }
                    const auto sample=at-begin;
                    const int take=int(std::min<qint64>(n-i,end-at));
                    // Bound cached samples to 16 MiB. When full, mix directly
                    // into the caller, preserving unclipped addition.
                    const Key key{&source->scene,sample,take};
                    auto it=scratch.find(key);
                    if (it==scratch.end() && scratch.size()>=512U/unsigned(channels)) {
                        sum(source->scene,rate,sample,take,out+(offset+i)*channels,depth+1);
                    } else {
                        if (it==scratch.end()) {
                            it=scratch.try_emplace(key,take*channels,0.).first;
                            sum(source->scene,rate,sample,take,it->second.data(),depth+1);
                        }
                        for (int j=0;j<take*channels;++j) out[(offset+i)*channels+j]+=it->second[j];
                    }
                    i+=take;
                }
            }
            offset+=n;
        }
    }
};
} // namespace

bool sceneHasSound(const Scene &scene,const QVector<Symbol> &symbols,bool references) {
    return !scene.audio.isEmpty() || (!symbols.isEmpty() && Mixer(symbols,references).resolve(scene));
}

QByteArray mixSceneRange(const Scene &scene,const QVector<Symbol> &symbols,int fps,
                         qint64 first,qint64 count,bool references,int channels) {
    if (channels!=1 && channels!=2) return {};
    if (fps<1 || fps>SampleRate || scene.length<=0 || first<0 || count<=0 || count>MaxClipSamples) return {};
    QByteArray output(count*2*channels,'\0');
    const auto samples=std::min(count,frameSample(scene.length,fps)-first);
    Mixer mixer(symbols,references,channels);
    if (samples<=0 || !mixer.resolve(scene)) return output;
    constexpr int chunk=4096;
    std::array<double,2*chunk> block;
    for (qint64 base=first;base<first+samples;base+=chunk) {
        const int size=int(std::min<qint64>(chunk,first+samples-base));
        std::fill_n(block.begin(),size*channels,0.);
        mixer.scratch.clear();
        mixer.sum(scene,fps,base,size,block.data());
        auto *dest=output.data()+2*channels*(base-first);
        for (int i=0;i<size*channels;++i)
            qToLittleEndian<qint16>(qRound(std::clamp(block[i],-32768.,32767.)),dest+2*i);
    }
    return output;
}
QByteArray Scene::mix(int fps) const {
    return fps>0 ? mixRange(fps,0,frameSample(length,fps)) : QByteArray{};
}
QByteArray Scene::mixRange(int fps,qint64 first,qint64 count) const {
    return mixSceneRange(*this,{},fps,first,count);
}
QByteArray Document::mix(int fps,bool references) const {
    return fps>0 ? mixRange(fps,0,frameSample(length,fps),references) : QByteArray{};
}
QByteArray Document::mixRange(int fps,qint64 first,qint64 count,bool references) const {
    return mixSceneRange(*this,symbols,fps,first,count,references);
}
bool Document::hasSound(bool references) const { return sceneHasSound(*this,symbols,references); }
} // namespace cel
