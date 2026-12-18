#pragma once
#include "session.h"
class QWidget;
namespace cel {
enum class RigPage { Setup, Animate, IK, Bind };
bool editRig(QWidget *parent,Session &,RigPage,QString &error);
bool editLayerMesh(QWidget *parent,Session &,QString &error);
}
