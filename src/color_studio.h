#pragma once
#include <QColor>
#include <QWidget>
#include <functional>
#include <memory>

namespace cel {
class ColorStudio final : public QWidget {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit ColorStudio(QWidget *parent=nullptr);
    ~ColorStudio() override;
    void setColors(QColor primary,QColor secondary,bool remember=false,bool second=false);
    std::function<void(QColor,QColor)> changed;
    std::function<void()> closeRequested,pickRequested;
    bool secondarySelected() const;
    bool dragging() const;
    bool cancel();
    bool importPalette(const QString &path,QString &error);
    bool exportPalette(const QString &path,QString &error) const;
};
}
