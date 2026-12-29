#pragma once

#include "session.h"
#include "effect_inspection.h"
#include <QWidget>
#include <functional>
#include <memory>

namespace cel {

// One inspector for the selected layer. Only a drag has a draft, and the
// session and timeline keep owning time, history and document storage.
class LiveEffects final : public QWidget {
public:
    explicit LiveEffects(Session &, QWidget *parent=nullptr);
    ~LiveEffects() override;
    std::function<void()> prepare, closeRequested, rasterizeRequested, resetAllOrigins;
    std::function<void(const Document *)> preview;
    std::function<bool(Document,int row)> commit;
    std::function<void(int effect,int param)> propertySelected;
    std::function<void(bool)> autoKeyChanged, pickChanged, rigRequested;
    std::function<void(int compare,bool draft)> displayChanged;
    std::function<void(EffectInspection)> inspectionChanged;
    std::function<void()> actualSize,positionKeys;
    std::function<void(const QString &)> notice;
    std::function<void(int frame)> seek;
    std::function<void(int row)> chooseRow;

    void sync();
    void setProperty(int index,int param); // -1 is the RGBA property
    int index() const;
    int property() const;
    void toggleKey();
    void keyAll();
    void jump(int direction);
    void setAutoKey(bool enabled);
    void setAnchorFirst(bool enabled);
    void toggleLibrary();
    void showLibrary(bool show);
    void setPickedColor(QColor color);
    // Absolute offsets from the regular grid, in percent. An edge edits
    // two vertices together, so releasing it produces one undo entry.
    void setHandle(int handle,QPointF percent,bool final,
                   int linked=-1,QPointF linkedPercent={});
    bool cancel();
    bool picking() const;
    bool dragging() const;
    int compare() const; // 0 result, 1 split, 2 before
    bool draft() const;
    void returnToEditing();
    void setPreviewQuality(int divisor);
    EffectInspection inspection() const;

private:
    struct Panel;
    std::unique_ptr<Panel> panel;
};

}
