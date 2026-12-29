#pragma once
#include "brush_pack.h"
#include <functional>
class QWidget;
class QPixmap;

namespace cel {
// A path passed explicitly at launch can stage a native pack. Interactive
// imports and all Photoshop imports first show a choice of tips and losses.
std::optional<BrushPack> importBrushPack(QWidget *parent,const QString &path,int room,
    const std::function<QPixmap(const Preset &)> &preview,QString &error,bool review=true,
    QStringList *conversionNotes=nullptr);
bool exportBrushFile(QWidget *parent,const QString &name,bool pack,const QByteArray &data,QString &error);
}
