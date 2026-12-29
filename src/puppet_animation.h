#pragma once
#include "puppet_mesh.h"

namespace cel {
// Rest points and the two absolute position tracks use source artwork
// coordinates. Rotation is clockwise in degrees, keyed on the scene clock.
struct PuppetPinTrack {
    QPointF rest;
    Track x,y,rotation;
    Motion motion() const;
    bool operator==(const PuppetPinTrack &) const = default;
};

struct PuppetAnimation {
    PuppetGrid grid=PuppetGrid::Triangles;
    int density=20,expansion=3;
    QImage mask; // Full-canvas Alpha8 selection at binding, null for the whole artwork.
    QVector<PuppetPinTrack> pins;
    bool operator==(const PuppetAnimation &) const = default;
};

QVector<PuppetPin> puppetPose(const PuppetAnimation &,int frame);
QVector<int> puppetFrames(const PuppetAnimation &);
bool validPuppet(const PuppetAnimation &,QSize canvas);
}
