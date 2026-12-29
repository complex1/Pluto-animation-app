#pragma once
#include "psd.h"
#include <functional>

namespace cel {
void readPsdGraphics(PsdLayer &,QSize,QByteArrayView text,QByteArrayView mask,
                     QByteArrayView fill,QByteArrayView stroke);
std::optional<PsdFile> decodeEmbeddedPsb(const QByteArray &);
void readPsdSmart(PsdLayer &,QByteArrayView);
void readPsdEmbedded(QByteArrayView,QMap<QString,QByteArray> &);
void readPsdTimeline(QByteArrayView,PsdFile &,int resource);
void readPsdMetadata(QByteArrayView,PsdFile &,PsdLayer &);
QByteArray psdLayerMetadata(const PsdFile &,const PsdLayer &,int id);
QByteArray psdTimelineResource(const PsdFile &);
bool separatePsdExposures(const PsdFile &file);
void psdMotion(const PsdFile &,const PsdLayer &,Layer &,int origin,int fps,double scale);
enum class PsdOutput { Frames, Video, LayeredZip, EditableFrames, EditableVideo };
bool writePsdAnimation(const Document &,int first,int last,PsdOutput,const QString &path,
                       QString &error,const std::function<bool(int)> &progress={});
}
