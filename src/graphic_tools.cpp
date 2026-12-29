#include "graphic_tools.h"
#include "pen_value.h"
#include <QtWidgets>

namespace cel {
namespace {
bool apply(Session &s,Document doc,int row,QString &error) {
    if (!doc.valid()) {
        error="Check the layer, geometry and timing. No changes were applied.";
        return false;
    }
    if (!fitsStorage(doc,error)) return false;
    return s.commit(std::move(doc),{row,s.target.frame,0});
}

class RevealPreview final : public QWidget {
public:
    Layer layer{};
    QSize page;
    int frame=0;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#161924"));
        const auto box=layer.graphicBounds(frame).intersected(QRectF({},page));
        if (box.isEmpty()) return;
        const auto scale=std::min((width()-30.)/box.width(),(height()-26.)/box.height());
        p.translate(rect().center());
        p.scale(scale,scale);
        p.translate(-box.center());
        const auto progress=layer.reveal.at(frame);
        if (layer.vectorArt) drawVector(p,layer.vectorAt(frame),progress,frame);
        else if (layer.title) drawTitle(p,*layer.title,progress,frame);
    }
};
}

QImage graphicBackdrop(const Session &s,bool editing) {
    const auto &doc=s.project.doc;
    auto stage=doc;
    if (editing) stage.layers[s.target.row].visible=false;
    auto image=stage.stageImage(s.target.frame,true);
    if (!editing) return image;
    // Work in the layer's own coordinates, even after it was transformed.
    const auto matrix=worldTransform(doc,doc.size,s.target.row,s.target.frame);
    if (matrix.isIdentity()) return image;
    if (!matrix.isInvertible()) return {};
    QImage local(doc.size,QImage::Format_ARGB32_Premultiplied);
    local.fill(Qt::transparent);
    QPainter paint(&local);
    paint.setRenderHint(QPainter::SmoothPixmapTransform);
    paint.setTransform(matrix.inverted());
    paint.drawImage(0,0,image);
    paint.end();
    return local;
}

bool putGraphic(Session &s,Layer layer,bool replace,QString &error) {
    error.clear();
    auto doc=s.project.doc;
    if (!layer.graphic()) return false;
    int index=s.target.row;
    if (replace) {
        const auto &old=s.row();
        if (!old.graphic() || layer.id!=old.id || stackLocked(doc.layers,index)) {
            error="Select and unlock the graphic layer first.";
            return false;
        }
        if (old.vectorArt==layer.vectorArt && old.title==layer.title && old.reveal==layer.reveal && old.morph==layer.morph) return false;
        doc.layers[index]=std::move(layer);
    } else {
        if (doc.layers.size()>=MaxLayers) {
            error="This timeline already contains 128 layers.";
            return false;
        }
        // A new object is authored in stage coordinates. Keep it outside a
        // transformed group so the editor preview and placement agree.
        while (doc.layers[index].stack.depth>0) index=stackParent(doc.layers,index);
        index=stackInsertionPoint(doc.layers,index);
        layer.id=doc.nextId++;
        layer.reveal.start=s.target.frame;
        doc.layers.insert(index,std::move(layer));
    }
    return apply(s,std::move(doc),index,error);
}

bool separatePaths(Session &s,QString &error) {
    error.clear();
    if (s.row().mesh || s.row().binding!=Binding{}) {
        error="Remove the mesh and reset custom bindings before separating these paths.";
        return false;
    }
    if (!s.row().vectorArt || s.row().vectorArt->shapes.size()<2) {
        error="Choose a vector layer containing multiple shapes.";
        return false;
    }
    const int r=s.target.row;
    auto doc=s.project.doc;
    const auto &shapes=s.row().vectorArt->shapes;
    if (stackLocked(doc.layers,r)) {error="Unlock this layer first.";return false;}
    if (doc.layers.size()+shapes.size()>MaxLayers) {
        error=QString("Separating %1 paths would exceed the 128-layer limit.").arg(shapes.size());
        return false;
    }
    // Keep the original row ID and its transform as the enclosing group.
    // Compositing the children together preserves group opacity and masks.
    doc.layers[r].vectorArt.reset();
    doc.layers[r].morph.clear();
    doc.layers[r].stack.group=true;
    doc.layers[r].reveal={};
    for (int i=0;i<shapes.size();++i) {
        Layer child{doc.nextId++,QString("Path %1").arg(i+1),true,false,{}};
        child.stack.depth=s.row().stack.depth+1;
        child.vectorArt=VectorArt{{shapes[i]}};
        child.reveal=s.row().reveal;
        const auto &tracks=s.row().morph;
        for (auto it=tracks.lowerBound({i,0});it!=tracks.cend() && it.key().first==i;++it)
            child.morph.insert({0,it.key().second},it.value());
        doc.layers.insert(r+1,std::move(child));
    }
    return apply(s,std::move(doc),r,error);
}

bool compactPaths(Session &s,QString &error) {
    error.clear();
    const int r=s.target.row;
    auto doc=s.project.doc;
    auto &layers=doc.layers;
    const int end=stackEnd(layers,r);
    auto &root=layers[r];
    if (!root.stack.group || root.stack.blend==Blend::PassThrough || root.playback ||
        stackLocked(layers,r) || end<=r+1) {
        error="Select an unlocked, isolated path group without group playback.";
        return false;
    }
    VectorArt combined;
    const Reveal timing=layers[r+1].reveal;
    for (int i=end-1;i>r;--i) {
        const auto &child=layers.at(i);
        const bool drives=std::any_of(layers.cbegin(),layers.cend(),[&](const Layer &other){return other.parentId==child.id;});
        if (!child.vectorArt || child.skeleton || !child.effects.isEmpty() || child.mesh || child.binding!=Binding{} || child.stack!=Stack{root.stack.depth+1} || !child.visible || child.locked ||
            child.opacity!=1 || !child.motion.empty() || child.parentId || !child.parentOffset.isIdentity() ||
            child.reveal!=timing || drives) {
            error="Keep these paths separate to preserve independent keys, styling, timing or parenting.";
            return false;
        }
        for (auto it=child.morph.cbegin();it!=child.morph.cend();++it)
            root.morph.insert({int(combined.shapes.size())+it.key().first,it.key().second},it.value());
        combined.shapes+=child.vectorArt->shapes;
    }
    root.stack.group=root.stack.collapsed=false;
    root.vectorArt=std::move(combined);
    root.reveal=timing;
    layers.remove(r+1,end-r-1);
    return apply(s,std::move(doc),r,error);
}

bool revealDialog(QWidget *parent,Session &s,QString &error) {
    if (!s.row().graphic()) return false;
    QDialog dialog(parent);
    dialog.setWindowTitle("Animate reveal");
    dialog.setMinimumWidth(470);
    auto *form=new QFormLayout(&dialog);
    form->setSpacing(12);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *preview=new RevealPreview;
    preview->setFixedHeight(170);
    preview->page=s.project.doc.size;
    preview->layer=s.row();
    form->addRow(preview);
    auto *direction=new QComboBox;
    direction->addItems({"Show from frame","Reveal","Hide"});
    const auto initial=s.row().reveal;
    direction->setCurrentIndex(initial.duration<2 ? 0 : initial.reverse ? 2 : 1);
    form->addRow("Animation",direction);
    auto *start=new QSpinBox;
    auto *end=new QSpinBox;
    start->setObjectName("revealStart");
    end->setObjectName("revealEnd");
    for (auto *n:{start,end}) {
        n->setAccessibleName(n==start?"First frame":"Last frame");
        n->setKeyboardTracking(false);
        n->setButtonSymbols(QAbstractSpinBox::NoButtons);
        n->setProperty("penRate",.125);
        n->setFixedHeight(40);
        penValue(n);
    }
    start->setRange(1,MaxFrames);
    start->setValue(initial.start+1);
    end->setRange(1,MaxFrames);
    end->setValue(initial.start+(initial.duration>1 ? initial.duration : std::max(2,s.project.doc.fps)));
    form->addRow("First frame",start);
    form->addRow("Last frame",end);
    auto *ease=new QComboBox;
    ease->addItems({"Linear","Ease in and out"});
    ease->setCurrentIndex(initial.smooth);
    form->addRow("Timing",ease);
    auto *slider=new QSlider(Qt::Horizontal);
    auto *readout=new QLabel;
    form->addRow(readout,slider);
    auto *explain=new QLabel(s.row().title ?
        "Reveal complete characters without changing the final line breaks." :
        "Outline length follows the curve. Filled areas fade over the same interval.");
    explain->setWordWrap(true);
    form->addRow(explain);
    auto *actions=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    actions->button(QDialogButtonBox::Ok)->setText("Apply");
    actions->button(QDialogButtonBox::Ok)->setObjectName("accent");
    auto *play=actions->addButton("Play",QDialogButtonBox::ActionRole);
    form->addRow(actions);
    QTimer timer;
    timer.setInterval(qRound(1000./s.project.doc.fps));
    auto update=[&] {
        preview->frame=slider->value()-1;
        readout->setText(QString("Frame %1").arg(slider->value()));
        preview->update();
    };
    auto refresh=[&] {
        const QSignalBlocker a(start),b(end),c(slider);
        const bool animated=direction->currentIndex()!=0;
        start->setMaximum(MaxFrames-int(animated));
        end->setMinimum(std::min(MaxFrames,start->value()+1));
        for (QWidget *w : QList<QWidget *>{end,ease,slider,play}) w->setEnabled(animated);
        timer.stop();
        play->setText("Play");
        preview->layer.reveal={start->value()-1,animated ? end->value()-start->value()+1 : 0,
                               direction->currentIndex()==2,ease->currentIndex()==1};
        slider->setRange(start->value(),animated ? end->value() : start->value());
        slider->setValue((slider->minimum()+slider->maximum())/2);
        update();
    };
    QObject::connect(direction,&QComboBox::currentIndexChanged,&dialog,refresh);
    QObject::connect(ease,&QComboBox::currentIndexChanged,&dialog,refresh);
    for (auto *w : {start,end}) QObject::connect(w,&QSpinBox::valueChanged,&dialog,refresh);
    QObject::connect(slider,&QSlider::valueChanged,&dialog,update);
    QObject::connect(play,&QPushButton::clicked,&dialog,[&] {
        if (timer.isActive()) {timer.stop();play->setText("Play");}
        else {slider->setValue(slider->minimum());timer.start();play->setText("Stop");}
    });
    QObject::connect(&timer,&QTimer::timeout,&dialog,[&] {
        if (slider->value()==slider->maximum()) {timer.stop();play->setText("Play");}
        else slider->setValue(slider->value()+1);
    });
    QObject::connect(actions,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    refresh();
    return dialog.exec()==QDialog::Accepted && putGraphic(s,preview->layer,true,error);
}
} // namespace cel
