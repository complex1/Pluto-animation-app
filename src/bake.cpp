#include "bake.h"
#include "rig.h"

namespace cel {
bool bakeEffects(Session &session,QString &error) {
    error.clear();
    const int row=session.target.row,frame=session.target.frame;
    const auto &source=session.row();
    const auto &doc=session.project.doc;
    if (source.referenceOnly) {
        error="Turn off Reference only before baking this layer.";
        return false;
    }
    if (stackGuide(source) || stackLocked(doc.layers,row) || !stackVisible(doc.layers,row)
        || layerFrame(doc,row,frame)<0 || source.effects.isEmpty()) {
        error="Choose a visible, unlocked layer or group with effects on a source frame.";
        return false;
    }
    if (doc.layers.size()>=MaxLayers) {
        error="Make room for the new pixel layer first. Each scene can have 128 layers.";
        return false;
    }
    // Isolate the source with its entire dependency graph still available.
    // Apply ancestor transforms and rigging, but leave the parent's grade,
    // opacity and clipping for the actual composite.
    auto isolated=doc;
    isolated.background=QColor();
    auto &rows=isolated.layers;
    const int end=stackEnd(rows,row);
    for (int i=0;i<rows.size();++i) {
        if (i>=row && i<end) continue;
        auto &layer=rows[i];
        layer.visible=i<row && layer.stack.group && stackEnd(rows,i)>row;
        if (!layer.visible) continue;
        layer.opacity=1;
        layer.motion.tracks[Opacity]={100,{}};
        layer.stack.blend=Blend::PassThrough;
        layer.stack.mask=Mask::Show;
        layer.stack.clipped=false;
        layer.effects.removeIf([&](const Effect &fx){
            return spatialEffect(fx.type) || (fx.type==Fx::Noise && int(fx.value(0,layerFrame(doc,i,frame)))==Opacity);
        });
    }
    rows[row].stack.blend=Blend::Normal;
    rows[row].stack.mask=Mask::Show;
    rows[row].stack.clipped=false;
    const auto image=isolated.image(frame);
    if (image.isNull()) {error="Could not render the selected layer.";return false;}
    auto next=doc;
    Layer result{next.nextId++,source.name.left(215)+QString(" · Frame %1").arg(frame+1),true,false,{}};
    result.parentId=-1;
    result.parentOffset=doc.cameraFrame(frame);
    result.stack=source.stack;
    result.stack.group=result.stack.collapsed=false;
    if (result.stack.blend==Blend::PassThrough) result.stack.blend=Blend::Normal;
    auto drawing=next.blankDrawing(0,std::max(next.length,frame+1));
    drawing.artwork.first().pixels.importImage(image);
    auto &tiles=drawing.artwork.first().pixels.tiles;
    for (auto it=tiles.begin();it!=tiles.end();) {
        const auto *pixels=reinterpret_cast<const QRgb *>(it->constBits());
        if (std::none_of(pixels,pixels+it->width()*it->height(),[](QRgb p){return qAlpha(p)>0;}))
            it=tiles.erase(it);
        else ++it;
    }
    if (tiles.isEmpty()) {error="The selected layer is transparent at this frame.";return false;}
    result.drawings.append(std::move(drawing));
    // Layer visibility also gates the symbol mixer. Preserve sound from
    // audible sources by suppressing just their visual contribution.
    isolated.audio.clear();
    if (sceneHasSound(isolated,doc.symbols,true)) next.layers[row].opacity=0;
    else next.layers[row].visible=false;
    next.layers.insert(row,std::move(result));
    if (rigOwner(next,row)>=0) next.layers[row].binding.mode=BindMode::Off;
    if (!next.valid()) {error="The still could not retain the layer hierarchy.";return false;}
    if (!fitsStorage(next,error)) return false;
    return session.commit(std::move(next),{row,frame,0});
}
}
