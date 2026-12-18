#pragma once

#include "rig.h"
#include <algorithm>
#include <type_traits>
#include <utility>

namespace cel::layerops {
enum class DropPosition { Before, After, Inside };

// Indices refer to the original stack. A drop moves the selected sibling
// subtrees in display order, even for a non-contiguous selection. Return the
// first moved row, or -1 without modifying the input on a rejected drop.
template<class T>
int moveBlock(QVector<T> &items, QVector<int> roots, int target, DropPosition position) {
    const int count=int(items.size());
    if (count>MaxLayers || roots.isEmpty() || target<0 || target>=count ||
        position<DropPosition::Before || position>DropPosition::Inside) return -1;
    const auto &rows=std::as_const(items);
    const bool inside=position==DropPosition::Inside;
    if (inside && !rows[target].stack.group) return -1;
    const int parent=inside ? target : stackParent(rows,target);
    if (stackLocked(rows,parent)) return -1;
    const int boundary=inside ? target+1 :
        position==DropPosition::Before ? target : stackEnd(rows,target);

    std::sort(roots.begin(),roots.end());
    if (roots.first()<0 || roots.last()>=count) return -1;
    const int oldParent=stackParent(rows,roots.first());
    QVector<int> moving;
    for (int root : std::as_const(roots)) {
        if (!moving.isEmpty() && root<=moving.last()) continue; // covered by a selected group
        if (stackParent(rows,root)!=oldParent || stackLocked(rows,root)) return -1;
        if constexpr (std::is_same_v<T,Layer>) {
            if (rows[root].camera) return -1;
        }
        const int end=stackEnd(rows,root);
        if (root<=target && target<end) return -1;
        for (int i=root;i<end;++i) moving.append(i);
    }
    // Insert at the target boundary while skipping the original ranges.
    // Dropping after a group therefore always lands below all its children.
    QVector<int> order;
    int first=-1;
    for (int i=0;i<=count;++i) {
        if (i==boundary) {
            first=int(order.size());
            order+=moving;
        }
        if (i<count && !moving.contains(i)) order.append(i);
    }
    const int delta=rows[target].stack.depth+int(inside)-rows[roots.first()].stack.depth;
    if (!delta && std::is_sorted(order.cbegin(),order.cend())) return -1;

    QVector<T> next;
    next.reserve(count);
    for (int i : std::as_const(order)) {
        auto item=rows[i];
        if (moving.contains(i)) item.stack.depth+=delta;
        if (inside && i==target) item.stack.collapsed=false;
        next.append(std::move(item));
    }
    // Like the layer menu, follow the new paint order for clipping. A guide
    // cannot supply alpha. Never detach a locked clip to make a move legal.
    for (int i=0;i<count;++i) {
        if (!next[i].stack.clipped || nextPaint(next,i)>=0 || nextPaint(rows,order[i])<0) continue;
        if (stackLocked(next,i)) return -1;
        next[i].stack.clipped=false;
    }
    if constexpr (std::is_same_v<T,Layer>) {
        Scene candidate;
        candidate.layers=next;
        if (!validHierarchy(candidate) || !validRigs(candidate)) return -1;
        // Bone IDs are local to a rig. The same ID in a different skeleton
        // must not silently take over a hand-picked binding.
        Scene original;
        original.layers=rows;
        for (int i=0;i<count;++i) {
            if (candidate.layers.at(i).binding.bones.isEmpty()) continue;
            if (order.at(rigOwner(candidate,i))!=rigOwner(original,order[i])) return -1;
        }
    }
    items.swap(next);
    return first;
}
} // namespace cel::layerops
