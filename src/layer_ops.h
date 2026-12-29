#pragma once
#include "model.h"
#include <QColorSpace>
#include <QSet>
#include <algorithm>
#include <type_traits>

namespace cel::layerops {
enum class Edit {
    Show, Lock, Rename, Opacity, Add, Duplicate, Remove, Up, Down, Copy, Paste,
    Group, Ungroup, IntoAbove, IntoBelow, Out, Collapse,
    Clip, MaskShow, MaskHide, MaskInvert, SelectionMask,
    Normal, Multiply, Screen, PassThrough
};

// Blend commands occupy a consecutive range at the end of Edit.
inline Edit blendEdit(Blend mode) { return Edit(int(Edit::Normal)+int(mode)); }
inline Blend editBlend(Edit command) { return Blend(int(command)-int(Edit::Normal)); }
static_assert(int(Edit::PassThrough)-int(Edit::Normal)==int(Blend::PassThrough));

// A selection always moves complete subtrees. Selecting a group and some of
// its children together must never copy, delete or move those children twice.
struct Batch {
    QVector<int> roots;
    QSet<Edit> allowed;
    int above = -1, below = -1, parent = -1;
    bool can(Edit action) const { return allowed.contains(action); }

    template<class T>
    Batch(const QVector<T> &items, const QVector<int> &indices, int copies,
          bool parentLocked, bool hasSelection) {
        const int total = int(items.size());
        if (indices.isEmpty()) {
            if (!parentLocked && total == 0) allowed.insert(Edit::Add);
            return;
        }
        int end = 0, count = 0, leaves = 0;
        bool contiguous = true, writable = !parentLocked, changeState = !parentLocked;
        bool control = false, removable = true, allGroups = true, allClipped = true, canClip = true;
        for (int i : indices) {
            if (i < end || i >= total) continue;
            if (!roots.isEmpty() && (i != end || items[i].stack.depth != items[roots.first()].stack.depth))
                contiguous = false;
            roots.append(i);
            end = stackEnd(items, i);
            count += end - i;
            writable &= !stackLocked(items, i);
            changeState &= !stackLocked(items, stackParent(items, i));
            if constexpr (std::is_same_v<T,Layer>)
                allGroups &= items[i].stack.group || !items[i].instance.source.isEmpty();
            else allGroups &= items[i].stack.group;
            allClipped &= items[i].stack.clipped;
            canClip &= items[i].stack.mask == Mask::Show;
            for (int j = i; j < end; ++j) {
                leaves += !items[j].stack.group && !stackGuide(items[j]);
                removable &= !items[j].locked;
            }
        }
        if (roots.isEmpty()) return;
        const int first = roots.first();
        const auto &base = items[first].stack;
        const bool single = roots.size() == 1;
        parent = stackParent(items, first);
        for (int i = parent + 1; i < first; i = stackEnd(items, i)) above = i;
        if (end < total && items[end].stack.depth == base.depth) below = end;
        const bool insert = !parentLocked && !stackLocked(items, parent);
        const bool inside = base.group && !base.collapsed;
        allowed.insert(Edit::Copy);
        if (insert && count + total <= MaxLayers) allowed.insert(Edit::Duplicate);
        if (insert && (!inside || !items[first].locked)) {
            if (total < MaxLayers) allowed.insert(Edit::Add);
            if (copies && copies + total <= MaxLayers) allowed.insert(Edit::Paste);
        }
        if (changeState) allowed.unite({Edit::Lock, Edit::Show});
        if constexpr (std::is_same_v<T,Layer>) {
            if (std::any_of(roots.cbegin(),roots.cend(),[&](int i){return items.at(i).camera;})) {
                allowed.intersect({Edit::Show, Edit::Lock, Edit::Add, Edit::Paste});
                if (single && writable) allowed.unite({Edit::Rename, Edit::Remove});
                return;
            }
            control = std::any_of(roots.cbegin(),roots.cend(),[&](int i){return items.at(i).transformOnly;});
            if (control) canClip = false;
        }
        if (single && base.group && !parentLocked) allowed.insert(Edit::Collapse);
        if (!writable) return;
        if (!control) {
            allowed.insert(Edit::Opacity);
            for (int n=0;n<int(Blend::Count);++n)
                if (Blend(n)!=Blend::PassThrough) allowed.insert(blendEdit(Blend(n)));
        }
        if (allGroups) allowed.insert(Edit::PassThrough);
        if (removable && leaves < std::count_if(items.cbegin(), items.cend(),
                                               [](const T &item){
                return !item.stack.group && !stackGuide(item);
            }))
            allowed.insert(Edit::Remove);
        if (single) {
            allowed.insert(Edit::Rename);
            // Removing a group would silently discard its effect stack,
            // including for artwork groups nested inside a drawing.
            if (base.group && items[first].effects.isEmpty()) allowed.insert(Edit::Ungroup);
            if constexpr (std::is_same_v<T,Layer>)
                if (items[first].skeleton) allowed.remove(Edit::Ungroup);
            const int previous=previousPaint(items,first);
            const bool isMask = previous>=0 && items[previous].stack.clipped;
            if (!control && !base.clipped && (isMask || base.mask != Mask::Show))
                allowed.unite({Edit::MaskShow, Edit::MaskHide, Edit::MaskInvert});
            if (std::is_same_v<T, Artwork> && hasSelection && !isMask && !base.clipped &&
                base.mask == Mask::Show && total < MaxLayers) allowed.insert(Edit::SelectionMask);
        }
        if (!contiguous) return;
        if (canClip && (nextPaint(items,roots.last())>=0 || allClipped)) allowed.insert(Edit::Clip);
        if (total < MaxLayers) allowed.insert(Edit::Group);
        if (above >= 0) {
            allowed.insert(Edit::Up);
            if (items[above].stack.group && !items[above].locked) allowed.insert(Edit::IntoAbove);
        }
        if (below >= 0) {
            allowed.insert(Edit::Down);
            if (items[below].stack.group && !items[below].locked) allowed.insert(Edit::IntoBelow);
        }
        if (parent >= 0) allowed.insert(Edit::Out);
    }

    // Clipboard depths are relative to each selected root, so pasting between
    // parent groups preserves descendants without linking the original parent.
    template<class T> QVector<T> collect(const QVector<T> &items) const {
        QVector<T> result;
        for (int i : roots) {
            const int end = stackEnd(items, i);
            for (int j = i; j < end; ++j) {
                auto copy = items[j];
                copy.stack.depth -= items[i].stack.depth;
                result.append(std::move(copy));
            }
        }
        return result;
    }

    template<class T>
    int restructure(Edit action, QVector<T> &items, Document &doc, const QVector<T> &clipboard) const {
        const int first = roots.first();
        const int end = stackEnd(items, roots.last());
        const auto base = items.at(first).stack;
        int dest = first;
        if (action == Edit::Duplicate || action == Edit::Paste) {
            const bool duplicate = action == Edit::Duplicate;
            auto copies = duplicate ? collect(items) : clipboard;
            const bool inside = !duplicate && base.group && !base.collapsed;
            dest = inside ? first + 1 : stackInsertionPoint(items, first);
            if constexpr (std::is_same_v<T, Layer>) {
                QHash<int,int> ids;
                for (const auto &item : std::as_const(copies)) ids.insert(item.id,doc.nextId++);
                for (auto &item : copies) {
                    item.id = ids.value(item.id);
                    item.parentId = ids.value(item.parentId,item.parentId);
                }
            }
            int next = dest;
            for (auto &item : copies) {
                if (duplicate && !item.stack.depth) item.name += " copy";
                item.stack.depth += base.depth + inside;
                if constexpr (std::is_same_v<T, Layer>) {
                    for (auto &drawing : item.drawings) drawing.id = doc.nextId++;
                }
                items.insert(next++, std::move(item));
            }
        } else if (action == Edit::Remove) {
            for (auto i = roots.crbegin(); i != roots.crend(); ++i)
                items.remove(*i, stackEnd(items, *i) - *i);
            dest = std::min(first, int(items.size()) - 1);
            while (stackHidden(items, dest)) dest = stackParent(items, dest);
        } else if (action == Edit::Group) {
            T group{};
            if constexpr (std::is_same_v<T, Layer>) group.id = doc.nextId++;
            else group.pixels.size = doc.size;
            group.name = "Group";
            group.stack.group = true;
            group.stack.depth = base.depth;
            group.stack.blend = Blend::PassThrough;
            for (int i = first; i < end; ++i) ++items[i].stack.depth;
            items.insert(first, std::move(group));
        } else if (action == Edit::Ungroup) {
            for (int i = first + 1; i < end; ++i) --items[i].stack.depth;
            items.removeAt(first);
            dest = std::min(first, int(items.size()) - 1);
            while (stackHidden(items, dest)) dest = stackParent(items, dest);
        } else if (action == Edit::Up) {
            std::rotate(items.begin() + above, items.begin() + first, items.begin() + end);
            dest = above;
        } else if (action == Edit::Down) {
            const int after = stackEnd(items, below);
            std::rotate(items.begin() + first, items.begin() + end, items.begin() + after);
            dest += after - end;
        } else if (action == Edit::IntoAbove || action == Edit::IntoBelow) {
            for (int i = first; i < end; ++i) ++items[i].stack.depth;
            if (action == Edit::IntoBelow) {
                items.move(below, first);
                dest++;
                items[first].stack.collapsed = false;
            } else items[above].stack.collapsed = false;
        } else if (action == Edit::Out) {
            const int after = stackEnd(items, parent);
            for (int i = first; i < end; ++i) --items[i].stack.depth;
            std::rotate(items.begin() + first, items.begin() + end, items.begin() + after);
            dest += after - end;
        }
        // A bottom sibling has no alpha source. Detach any stranded chain
        // after reparenting instead of leaving invisible, uneditable paint.
        for (int i = int(items.size()) - 1; i >= 0; --i) {
            if (items[i].stack.clipped && nextPaint(items,i)<0 &&
                !stackLocked(items, i)) items[i].stack.clipped = false;
        }
        return dest;
    }
};

// Preserve fractional selection coverage, including soft edges. Keep the mask
// as editable white paint below its subject so it can be revised or inverted.
inline bool addMask(QVector<Artwork> &items, int index, const QImage &alpha, QSize size) {
    if (alpha.size() != size || alpha.format() != QImage::Format_Alpha8) return false;
    Artwork mask;
    mask.name = "Selection mask";
    mask.stack.depth = items.at(index).stack.depth;
    mask.stack.mask = Mask::Hide;
    mask.pixels.size = size;
    for (int i = 0; i < mask.pixels.tileCount(); ++i) {
        const auto rect = mask.pixels.tileRect(i);
        QImage white(rect.size(), QImage::Format_ARGB32_Premultiplied);
        white.setColorSpace(QColorSpace::SRgb);
        bool covered = false;
        for (int y = 0; y < rect.height(); ++y) {
            const auto *line = alpha.constScanLine(rect.y() + y) + rect.x();
            auto *dest = reinterpret_cast<QRgb *>(white.scanLine(y));
            for (int x = 0; x < rect.width(); ++x) {
                covered |= line[x] != 0;
                dest[x] = line[x] * 0x01010101u;
            }
        }
        if (covered) mask.pixels.tiles.insert(i, white);
    }
    if (mask.pixels.tiles.isEmpty()) return false;
    items[index].stack.clipped = true;
    items.insert(stackEnd(items, index), std::move(mask));
    return true;
}
} // namespace cel::layerops
