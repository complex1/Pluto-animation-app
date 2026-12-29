#pragma once
#include "motion.h"
#include <QJsonArray>

namespace cel {
// Local-frame style keys use the same interpolation and retiming as Motion.
// The two-field form keeps existing linear keys byte-compatible.
inline bool styledTiming(const Track &track) {
    for (const auto &k:track.keys)
        if (k.ease!=Ease::Linear || k.step!=1 || k.curve!=EaseCurve{}) return true;
    return false;
}
inline bool validStyle(const Track &track,double high) {
    if (!(track.base>=0 && track.base<=high) || track.keys.size()>100000) return false;
    for (auto i=track.keys.cbegin();i!=track.keys.cend();++i)
        if (i.key()<0 || i.key()>=100000 || !(i->value>=0 && i->value<=high) ||
            i->ease<Ease::Linear || i->ease>=Ease::Count || !i->curve.valid() || i->step<1 || i->step>100000 ||
            i->loop || i->incoming || i->outgoing) return false;
    return true;
}
inline QJsonArray encodeStyle(const Track &track) {
    QJsonArray out{track.base};
    for (auto i=track.keys.cbegin();i!=track.keys.cend();++i) {
        QJsonArray key{i.key(),i->value};
        if (*i!=Key{i->value}) {
            key.append(int(i->ease));
            key.append(i->step);
            key.append(i->curve.encode());
        }
        out.append(key);
    }
    return out;
}
inline bool readStyle(const QJsonValue &data,Track &track,double high=100) {
    if (data.isUndefined()) return true;
    const auto values=data.toArray();
    if (values.isEmpty() || values.size()>100001) return false;
    track.base=values.first().toDouble(-1);
    int previous=-1;
    for (int i=1;i<values.size();++i) {
        auto pair=values.at(i).toArray();
        const int frame=pair.at(0).toInt(-1);
        if ((pair.size()!=2 && pair.size()!=5) || frame<=previous) return false;
        Key key{pair.at(1).toDouble(-1)};
        if (pair.size()==5) {
            key.ease=Ease(pair.at(2).toInt(-1));
            key.step=pair.at(3).toInt(-1);
            auto c=EaseCurve::decode(pair.at(4).toArray());
            if (!c) return false;
            key.curve=*c;
        }
        track.keys.insert(frame,key);
        previous=frame;
    }
    return validStyle(track,high);
}
}
