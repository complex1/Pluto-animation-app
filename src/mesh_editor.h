#pragma once
#include "mesh.h"

class QWidget;
namespace cel {
bool editMesh(QWidget *parent,std::optional<Mesh> &mesh,const QImage &texture,int frame,int length,int fps);
}
