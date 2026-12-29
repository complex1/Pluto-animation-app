#pragma once
#include "export.h"

namespace cel {
enum class ImageFormat { Png, Jpeg, Tiff, Bmp, Tga };
struct ImageOptions : SequenceOptions {
    ImageFormat format=ImageFormat::Png;
    bool allScenes=false, drawingsOnly=false, omitBackground=false, nearest=false;
    // Drawings ignore step. start=-1 uses the original one-based frame
    // numbers. Other starts count output files, even for simultaneous cels.
    int step=1, start=-1, padding=4, quality=95;
    QColor matte=Qt::white;
    int sampling=0;
};
struct ImageSample {
    QString name;
    int source,scene,local,held; // One-based frames, zero-based scene, extra frames in a hold.
};
struct ImagePlan {
    int count=0;
    QString firstName, lastName, error;
    QVector<ImageSample> examples{}; // First three, plus the last file when distinct.
};

QString imageExtension(ImageFormat);
// Count and names remain usable when only the destination is invalid.
ImagePlan imagePlan(const Document &,const ImageOptions &);
// One-based source number for a preview sample, including held drawings. Zero if absent.
int sequenceSourceFrame(const Document &,const ImageOptions &,int index);
// index is a zero-based output index. Returns a null image outside the plan.
QImage sequencePreview(const Document &,const ImageOptions &,int index,QSize previewSize,
                       QString *name=nullptr);
SequenceResult writeImageSequence(Document snapshot,ImageOptions options,
                                  const std::function<bool(int)> &progress={});
}
