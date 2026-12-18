#include "model.h"
#include <algorithm>
#include <cmath>

namespace cel {
QPointF pointAt(const PointTrack &track,int frame) {
    if (track.isEmpty()) return {};
    const auto right=track.lowerBound(frame);
    if (right==track.cend()) return track.last().value;
    if (right==track.cbegin() || right.key()==frame) return right->value;
    const auto left=std::prev(right);
    const double amount=keyProgress(Key{0,left->ease},frame-left.key(),right.key()-left.key());
    return left->value+(right->value-left->value)*amount;
}

VectorArt morphArt(VectorArt art,const Morph &morph,int frame) {
    for (auto it=morph.cbegin();it!=morph.cend();++it) {
        const auto [shape,index]=it.key();
        const auto point=pointAt(it.value(),frame);
        art.shapes[shape].path.setElementPositionAt(index,point.x(),point.y());
    }
    return art;
}
QVector<int> morphFrames(const Morph &morph) {
    QSet<int> frames;
    for (const auto &track : morph)
        for (auto k=track.cbegin();k!=track.cend();++k) frames.insert(k.key());
    auto sorted=frames.values();
    std::sort(sorted.begin(),sorted.end());
    return sorted;
}

bool validMorph(const VectorArt &art,const Morph &morph) {
    qsizetype count=0;
    for (auto it=morph.cbegin();it!=morph.cend();++it) {
        const auto [shape,index]=it.key();
        if (shape<0 || shape>=art.shapes.size() || index<0 ||
            index>=art.shapes[shape].path.elementCount() || it->isEmpty() ||
            it->firstKey()<0 || it->lastKey()>=MaxFrames) return false;
        count+=it->size();
        if (count>MaxPointKeys) return false;
        for (const auto &key : *it)
            if (!(std::abs(key.value.x())<=HandleLimit && std::abs(key.value.y())<=HandleLimit)
                || key.ease<Ease::Linear || key.ease>=Ease::Custom) return false;
    }
    return true;
}
QJsonArray encodeMorph(const Morph &morph) {
    QJsonArray tracks;
    for (auto it=morph.cbegin();it!=morph.cend();++it) {
        QJsonArray keys;
        for (auto k=it->cbegin();k!=it->cend();++k)
            keys.append(QJsonArray{k.key(),k->value.x(),k->value.y(),int(k->ease)});
        tracks.append(QJsonArray{it.key().first,it.key().second,keys});
    }
    return tracks;
}
std::optional<Morph> decodeMorph(const VectorArt &art,const QJsonArray &tracks) {
    Morph morph;
    if (tracks.isEmpty() || tracks.size()>MaxVectorElements) return {};
    qsizetype count=0;
    for (const auto value : tracks) {
        const auto tuple=value.toArray();
        if (tuple.size()!=3) return {};
        const PointId id{tuple[0].toInt(-1),tuple[1].toInt(-1)};
        if (morph.contains(id)) return {};
        const auto keys=tuple[2].toArray();
        count+=keys.size();
        if (keys.isEmpty() || count>MaxPointKeys) return {};
        auto &track=morph[id];
        for (const auto pair : keys) {
            const auto key=pair.toArray();
            if (key.size()!=4 || !key[1].isDouble() || !key[2].isDouble()) return {};
            const int frame=key[0].toInt(-1);
            if (!track.isEmpty() && track.lastKey()>=frame) return {};
            track.insert(frame,{{key[1].toDouble(),key[2].toDouble()},Ease(key[3].toInt(-1))});
        }
    }
    if (!validMorph(art,morph)) return {};
    return morph;
}
}
