#pragma once

#include "model.h"
#include "playback_clock.h"
#include <QWidget>
#include <functional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace cel {
struct Loop {
    int first = 0;
    int last = Frames - 1;
    bool returnToStart = false;
    PreviewMode mode=PreviewMode::Loop;
};

// The editor hosts this widget in place of the transport. Values are staged
// here until the artist accepts, so cancel never changes project history.
class TimelineInputs final : public QWidget {
public:
    enum class Mode { Jump, Duration, Loop, Number, Rate };
    explicit TimelineInputs(QWidget *parent=nullptr);
    Mode mode() const {return current;}

    // The playhead and Loop use zero-based frames. Jump reports a one-based
    // frame, Duration a frame count, and Number the signed value as entered.
    // Rate reports the new fps and whether to preserve the duration.
    void open(Mode,int currentFrame,int extent,int length,int fps,Loop);
    void openRate(int length,int fps,bool hasAudio,int scenes,bool symbolSource=false);
    void openNumber(QString label,int value,int minimum,int maximum);
    std::function<int()> playhead;
    std::function<void(int,bool)> accepted;
    std::function<void(Loop)> rangeAccepted;
    std::function<std::optional<QPair<int,int>>()> drawingRange;
    std::function<void()> cancelRequested;

protected:
    bool eventFilter(QObject *,QEvent *) override;

private:
    Mode current=Mode::Jump;
    int initial=0, extent=1, length=1, fps=1;
    bool rateHasAudio=false,rateSource=false;
    int rateScenes=1;
    QLabel *symbol,*title,*separator,*summary;
    QSpinBox *first,*last;
    QDoubleSpinBox *seconds;
    QComboBox *playback;
    QCheckBox *holds,*rewind,*keepDuration;
    QPushButton *markIn,*markOut,*reset,*selection,*apply,*cancel;

    void showFields(QString label);
    void refresh();
    void submit();
    int playheadValue() const;
};
} // namespace cel
