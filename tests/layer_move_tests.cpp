#include "layer_move.h"
#include <iostream>
#include <stdexcept>

using namespace cel;
using namespace cel::layerops;
using enum cel::layerops::DropPosition;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
Layer make(int id,int depth=0,bool group=false) {
    Layer item{id,QString::number(id),true,false,{}};
    item.stack.depth=depth;
    item.stack.group=group;
    return item;
}
QVector<int> ids(const QVector<Layer> &items) {
    QVector<int> result;
    for (const auto &item : items) result.append(item.id);
    return result;
}
template<class T>
void reject(QVector<T> &rows,QVector<int> roots,int target,DropPosition position) {
    const auto snapshot=rows;
    CHECK(moveBlock(rows,roots,target,position)==-1);
    CHECK(rows.constData()==snapshot.constData());
}

void subtrees() {
    Document doc=Document::create(false);
    auto &rows=doc.layers;
    rows={make(1,0,true),make(2,1,true),make(3,2),make(4),make(5),make(6,0,true),make(7,1)};
    doc.nextId=8;
    rows[2].drawings.append(doc.blankDrawing(3,9));
    rows[0].stack.collapsed=true;
    rows[5].stack.collapsed=true;
    const auto original=doc;
    CHECK(doc.valid());
    // De-duplicate the nested selection and keep non-adjacent roots in stack order.
    CHECK(moveBlock(rows,{4,2,0,0},5,Inside)==2);
    CHECK(ids(rows)==QVector<int>({4,6,1,2,3,5,7}));
    CHECK(!rows[1].stack.collapsed && rows[2].stack.collapsed);
    CHECK(rows[2].stack.depth==1 && rows[4].stack.depth==3 && rows[5].stack.depth==1);
    CHECK(rows[4].drawings[0].id==original.layers[2].drawings[0].id && doc.valid());
    CHECK(original.layers[5].stack.collapsed && original.layers[2].stack.depth==2);
    CHECK(moveBlock(rows,{2},1,After)==4);
    CHECK(ids(rows)==QVector<int>({4,6,5,7,1,2,3}) && rows[4].stack.depth==0);
    CHECK(moveBlock(rows,{4},0,Before)==0);
    CHECK(ids(rows)==QVector<int>({1,2,3,4,6,5,7}) && doc.valid());
}

void guards() {
    QVector<Layer> rows{make(1),make(2,0,true),make(3,1),make(4)};
    reject(rows,{},0,After);
    reject(rows,{-1},0,Before);
    reject(rows,{4},1,Inside);
    reject(rows,{0},4,Before);
    reject(rows,{0},0,Before);
    reject(rows,{1},2,Inside);
    reject(rows,{1},2,After);
    reject(rows,{0},3,Inside);
    reject(rows,{0,2},3,Before);
    reject(rows,{1},3,Before);
    reject(rows,{2},1,Inside);
    reject(rows,{3},1,After);
    rows[1].locked=true;
    reject(rows,{1},3,After);
    reject(rows,{2},0,Before);
    reject(rows,{0},2,After);
    reject(rows,{3},1,Inside);
    CHECK(moveBlock(rows,{3},1,Before)==1); // Adjacent to the lock is outside it.
    rows[2].locked=false;
    CHECK(moveBlock(rows,{3},2,After)==3 && rows[3].stack.depth==0); // Same index, new parent.
}

void artwork() {
    QVector<Artwork> art(5);
    for (int i=0;i<art.size();++i) art[i].name=QString::number(i);
    art[1].stack.group=true;
    art[2].stack.depth=1;
    art[0].opacity=.375;
    art[4].alphaLocked=true;
    CHECK(moveBlock(art,{4,0},1,Inside)==1);
    CHECK(art[1].opacity==.375 && art[2].alphaLocked && art[3].name=="2");
    CHECK(stackEnd(art,0)==4 && art[4].name=="3");
    art[0].locked=true;
    reject(art,{3},4,After);
    reject(art,{4},0,Inside);
}

void clipping() {
    QVector<Layer> rows{make(1),make(2),make(3),make(4)};
    rows[0].stack.clipped=true;
    rows[1].transformOnly=true;
    rows[2].stack.mask=Mask::Invert;
    rows[3].camera=true;
    reject(rows,{3},0,Before);
    CHECK(moveBlock(rows,{1},3,After)==3 && nextPaint(rows,0)==1);
    CHECK(moveBlock(rows,{0,1},2,After)==1);
    CHECK(rows[1].stack.clipped && rows[2].stack.mask==Mask::Invert);
    rows[1].locked=true;
    reject(rows,{2},0,Before); // Moving the mask would strand a locked clip.
    rows[1].locked=false;
    CHECK(moveBlock(rows,{2},0,Before)==0);
    CHECK(!rows[2].stack.clipped && nextPaint(rows,2)<0);
}

void hierarchy() {
    QVector<Layer> rows{make(1),make(2,0,true),make(3,1),make(4)};
    rows[0].transformOnly=true;
    rows[1].parentId=1;
    reject(rows,{0},1,Inside); // Implicit group edge would form a cycle.
    CHECK(moveBlock(rows,{0},1,After)==2 && rows[0].parentId==rows[2].id);
    rows={make(1,0,true),make(2,1),make(3,0,true),make(4,1)};
    Bone joint;
    joint.name="Elbow";
    joint.id=1;
    joint.tail={0,20};
    rows[0].skeleton=rows[2].skeleton=Skeleton{{joint},{}};
    rows[1].binding.bones={1};
    reject(rows,{1},2,After);
    reject(rows,{1},2,Inside); // Same bone number, different rig.
    CHECK(moveBlock(rows,{0},2,After)==2 && rows[3].binding.bones==QVector<int>({1}));
}
}

int main() {
    try {
        subtrees();
        guards();
        artwork();
        clipping();
        hierarchy();
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
