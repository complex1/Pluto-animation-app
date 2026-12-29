#pragma once
#include "psd.h"
class QWidget;
namespace cel {
struct PsdChoice {
    bool merged=false,place=false,fit=false;
    std::optional<QVector<int>> selectedRows;
    bool editable=false;
    bool restore=false;
};
// Pass the destination scene for import. With no destination this reviews
// an export, so a valid PSD may exceed the timeline's editable row limit.
std::optional<PsdChoice> reviewPsd(QWidget *parent,const PsdFile &file,const QString &name,
                                   int frame,const Document *destination=nullptr);
}
