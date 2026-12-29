#pragma once
#include "graphics.h"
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
    struct Paint {
        QColor color;
        std::optional<Gradient> gradient{};
        bool complete=false;
    };
    QStringList paletteNames() const;
    int activePalette() const;
    void selectPalette(int index);
    QVector<Paint> paints() const;
    bool saveGradient(const Gradient &value);
    bool removeGradient(int index);
    std::function<void(const Gradient &,bool pair)> applyGradient;
    bool importPalette(const QString &path,QString &error);
    bool exportPalette(const QString &path,QString &error) const;
};
}
