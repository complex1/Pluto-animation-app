#pragma once
#include "session.h"
#include <functional>
class QWidget;
namespace cel {
using RigEffectEditor=std::function<bool(QWidget *,Session &,bool mesh,QString &)>;
bool editEffects(QWidget *parent,Session &,QString &error,RigEffectEditor rig={});
}
