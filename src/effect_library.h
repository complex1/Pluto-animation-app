#pragma once

#include "effects.h"
#include <QWidget>
#include <functional>
#include <memory>

namespace cel {

class EffectLibrary final : public QWidget {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit EffectLibrary(QWidget *parent=nullptr);
    ~EffectLibrary() override;
    std::function<void(Fx)> add;
    std::function<void(bool mesh)> rig;
    void filter(const QString &query);
    void setAvailable(bool canAdd,bool canRig);
};

}
