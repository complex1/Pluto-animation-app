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

QByteArray waveHeader(qsizetype pcmBytes) {
    QByteArray header;
    QDataStream stream(&header, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + pcmBytes);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(1) << quint32(SampleRate)
           << quint32(2 * SampleRate) << quint16(2) << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(pcmBytes);
    return header;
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
void sumClips(const Scene &scene,qint64 base,int size,double *block) {
    for (const auto &clip : scene.audio) {
        if (clip.muted || clip.start<0 || clip.start>=base+size || clip.start+clip.count<=base || clip.offset<0 ||
            clip.count<=0 || clip.count>clip.pcm.size()/2-clip.offset) continue;
        const auto first=std::max(base,clip.start);
        const int index=clip.offset+int(first-clip.start);
        const int stop=clip.offset+int(std::min<qint64>(clip.count,base+size-clip.start));
        if (index>=stop) continue;
        const auto *source=clip.pcm.constData()+2*index;
        auto *out=block+(first-base);
        // A straight line in dB is a geometric ramp in amplitude. Restart
        // at exact key positions, including on seeks into a trimmed clip.
        for (int at=index;at<stop;) {
            const auto key=clip.gainKeys.upperBound(at);
            const int end=key==clip.gainKeys.cend() ? stop : std::min(key.key(),stop);
            const double db=clip.gainAt(at);
            double gain=std::pow(10.,db/20.);
            const double ratio=std::pow(10.,(clip.gainAt(end)-db)/(20.*(end-at)));
            for (;at<end;++at,source+=2,gain*=ratio)
                *out++ += gain*qFromLittleEndian<qint16>(source);
        }
    }
}

// Resolve the audible subset of the symbol graph once per request. Cache
// identical submixes for repeated placements within each small output block.
struct Mixer {
    struct Link { int row; const Symbol *symbol; };
    QHash<const Scene *,QVector<Link>> routes;
    QHash<QString,const Symbol *> library;
    using Key=std::tuple<const Scene *,qint64,int>;
    std::map<Key,QVector<double>> scratch;
    bool references;
    Mixer(const QVector<Symbol> &symbols,bool refs):references(refs) {
        for (const auto &symbol : symbols) library.insert(symbol.id,&symbol);
    }
    bool resolve(const Scene &scene) {
        if (routes.contains(&scene)) return !routes.value(&scene).isEmpty() || !scene.audio.isEmpty();
        routes.insert(&scene,{});
        QVector<Link> rows;
        for (int i=0;i<scene.layers.size();++i) {
            const auto &row=scene.layers[i];
            if (row.instance.source.isEmpty() || row.instance.mode==Playback::Freeze ||
                !stackVisible(scene.layers,i)) continue;
            bool muted=false;
            for (int r=i;r>=0;r=stackParent(scene.layers,r))
                muted |= scene.layers[r].audioMuted || (!references && scene.layers[r].referenceOnly);
            const auto *symbol=library.value(row.instance.source);
            if (!muted && symbol && symbol->fps>0 && symbol->scene.length>0 && resolve(symbol->scene))
                rows.append({i,symbol});
        }
        routes[&scene]=rows;
        return !rows.isEmpty() || !scene.audio.isEmpty();
    }
    void sum(const Scene &scene,int fps,qint64 base,int count,double *out,int depth=0) {
        if (depth>MaxSymbols) return;
        count=int(std::min<qint64>(count,frameSample(scene.length,fps)-base));
        if (count<=0) return;
        sumClips(scene,base,count,out);
        const auto &links=routes.constFind(&scene).value();
        if (links.isEmpty()) return;
        for (int offset=0;offset<count;) {
            const qint64 now=base+offset;
            const int frame=int(((now+1)*fps-1)/SampleRate);
            const int n=std::min(count-offset,int(frameSample(frame+1,fps)-now));
            for (const auto &[row,source] : links) {
                const auto &ins=scene.layers[row].instance;
                const int local=layerFrame(scene,row,frame,true);
                const int rate=source->fps, length=source->scene.length;
                // Frozen poses, custom Time cues and non-real-time frame
                // matching have no continuous source sound clock.
                if (local<ins.first() || local>=ins.outFrame || (ins.matchFrames && rate!=fps) ||
                    (!ins.time.isEmpty() && ins.time.firstKey()<=local)) continue;
                const qint64 pos=now-frameSample(frame,fps)+frameSample(local,fps)
                               -frameSample(ins.start,fps)+frameSample(ins.offset,rate);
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
                    if (it==scratch.end() && scratch.size()>=512) {
                        sum(source->scene,rate,sample,take,out+offset+i,depth+1);
                    } else {
                        if (it==scratch.end()) {
                            it=scratch.try_emplace(key,take,0.).first;
                            sum(source->scene,rate,sample,take,it->second.data(),depth+1);
                        }
                        for (int j=0;j<take;++j) out[offset+i+j]+=it->second[j];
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
                         qint64 first,qint64 count,bool references) {
    if (fps<1 || fps>SampleRate || scene.length<=0 || first<0 || count<=0 || count>MaxClipSamples) return {};
    QByteArray output(count*2,'\0');
    const auto samples=std::min(count,frameSample(scene.length,fps)-first);
    Mixer mixer(symbols,references);
    if (samples<=0 || !mixer.resolve(scene)) return output;
    std::array<double,4096> block;
    for (qint64 base=first;base<first+samples;base+=block.size()) {
        const int size=int(std::min<qint64>(block.size(),first+samples-base));
        std::fill_n(block.begin(),size,0.);
        mixer.scratch.clear();
        mixer.sum(scene,fps,base,size,block.data());
        auto *dest=output.data()+2*(base-first);
        for (int i=0;i<size;++i)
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
