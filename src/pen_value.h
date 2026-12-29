#pragma once
#include <QString>
#include <functional>
class QWidget;
class QAbstractSpinBox;
class QSlider;

namespace cel {
// Existing spin boxes remain the authority for range, precision and commits.
// Preview is optional and temporary. Its cleanup runs before a commit too.
void penValue(QAbstractSpinBox *field,bool logarithmic=false);
QWidget *penRow(QString label,QAbstractSpinBox *field,QSlider *slider=nullptr,bool logarithmic=false);
void penPreview(QAbstractSpinBox *field,std::function<void(double)> preview,std::function<void()> cancel);
// Flip the position of the readout without reversing text or numeric direction.
void setPenSide(QWidget *window,bool left);
void cancelPenEdit();
}
