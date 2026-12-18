#pragma once
#include <QColor>
#include <QWidget>
#include <functional>
#include <memory>

namespace cel {
// Small reusable RGBA editor. During a pointer drag, changed(value,false)
// supplies a preview. Release and exact entries each send changed(value,true).
class InlineColor final : public QWidget {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit InlineColor(QWidget *parent=nullptr);
    ~InlineColor() override;
    void setColor(QColor);
    QColor color() const;
    std::function<void(QColor,bool final)> changed;
    std::function<void()> pickRequested;
    bool dragging() const;
    void cancel();
};
}
