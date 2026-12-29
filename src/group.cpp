#include "group.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
GroupPlan loopDrawings(const Document &doc,const QSet<int> &selected) {
    auto fail=[](QString message) {return GroupPlan{{},-1,std::move(message)};};
    if (selected.isEmpty()) return fail("Select one or more drawings on the timeline first.");
    QVector<int> rows;
    int begin=MaxFrames,end=0,count=0;
    for (int i=0;i<doc.layers.size();++i) {
        const auto &row=doc.layers[i];
        for (const auto &d : row.drawings) {
            if (!selected.contains(d.id)) continue;
            if (stackLocked(doc.layers,i)) return fail("Unlock the selected drawing layers and their groups first.");
            if (rows.isEmpty() || rows.last()!=i) rows.append(i);
            begin=std::min(begin,d.begin);
            end=std::max(end,d.end);
            ++count;
        }
    }
    if (count!=selected.size()) return fail("Select drawings in the current scene.");
    const int first=rows.first(),depth=doc.layers[first].stack.depth;
    int stop=MaxFrames,extra=1;
    for (int i : rows) {
        const auto &row=doc.layers[i];
        if (row.stack.depth!=depth || rows.last()-first+1!=rows.size())
            return fail("Choose neighboring drawing layers in one group to preserve their stack order.");
        const int above=previousPaint(doc.layers,i);
        if (row.stack.clipped || row.stack.mask!=Mask::Show || (above>=0 && doc.layers[above].stack.clipped))
            return fail("Group the mask and its clipped layers first, then choose Group playback.");
        bool partial=false;
        for (const auto &d : row.drawings) if (!selected.contains(d.id)) {
            if (d.begin<end && d.end>begin) return fail("Include all drawings between the first and last selected frames.");
            partial=true;
            if (d.begin>=end) stop=std::min(stop,d.begin);
        }
        if (partial) ++extra;
    }
    if (doc.layers.size()+extra>MaxLayers) return fail("Make space for the group and its drawing layers first.");
    auto next=doc;
    Layer group{next.nextId++,"Drawing cycle",true,false,{}};
    group.stack.depth=depth;
    group.stack.group=true;
    group.stack.blend=Blend::PassThrough;
    group.playback=GroupPlayback{begin,end,stop==MaxFrames ? 0 : stop,Playback::Loop};
    QVector<Layer> block{group},outside;
    for (int i : rows) {
        Layer child=doc.layers[i];
        Layer other=child;
        child.drawings.removeIf([&](const Drawing &d){return !selected.contains(d.id);});
        other.drawings.removeIf([&](const Drawing &d){return selected.contains(d.id);});
        if (!other.drawings.isEmpty()) {
            // Held poses outside the chosen interval retain the original
            // row ID. Their parent links and keyframes remain intact.
            outside.append(std::move(other));
            child.id=next.nextId++;
            child.name+=" · Cycle";
        }
        ++child.stack.depth;
        block.append(std::move(child));
    }
    next.layers.remove(first,rows.size());
    int dest=first;
    for (auto &row : block) next.layers.insert(dest++,std::move(row));
    for (auto &row : outside) next.layers.insert(dest++,std::move(row));
    if (!next.valid()) return fail("The selected layers cannot form a valid group.");
    return {std::move(next),first,{}};
}

GroupPlayback groupRange(const Document &doc,int row) {
    const auto &group=doc.layers.at(row);
    if (group.playback) return *group.playback;
    int first=MaxFrames,end=0;
    for (int i=row+1;i<stackEnd(doc.layers,row);++i) {
        const auto &layer=doc.layers[i];
        if (layer.playback) {
            first=std::min(first,layer.playback->begin);
            end=std::max(end,groupEnd(*layer.playback,doc.length));
            i=stackEnd(doc.layers,i)-1;
            continue;
        }
        if (!layer.drawings.isEmpty()) {
            first=std::min(first,layer.drawings.first().begin);
            end=std::max(end,layer.drawings.last().end);
        }
        if (layer.clip) {
            first=std::min(first,layer.clip->begin);
            end=std::max(end,layer.clip->end);
        }
        if (const auto *clip=doc.symbol(layer.instance.source)) {
            const auto &ins=layer.instance;
            const int span=clip->scene.length-ins.offset;
            const int count=ins.matchFrames ? span : (span*doc.fps+clip->fps-1)/clip->fps;
            first=std::min(first,ins.first());
            end=std::max(end,std::min(ins.outFrame,std::max(ins.origin()+count,ins.first()+1)));
        }
        for (const auto &track : layer.motion.tracks) if (!track.keys.isEmpty()) {
            first=std::min(first,track.keys.firstKey());
            end=std::max(end,track.keys.lastKey()+1);
        }
    }
    return {end ? first : 0,end ? end : doc.length,0,Playback::Loop};
}

bool groupDialog(QWidget *parent,Session &s,const QSet<int> &drawings) {
    const bool wrap=!drawings.isEmpty();
    auto plan=wrap ? loopDrawings(s.project.doc,drawings) : GroupPlan{s.project.doc,s.target.row,{}};
    if (!plan.doc) {
        QMessageBox::information(parent,"Loop selected drawings",plan.error);
        return false;
    }
    auto &doc=*plan.doc;
    auto &row=doc.layers[plan.row];
    if (!row.stack.group || stackLocked(doc.layers,plan.row)) return false;
    const auto original=groupRange(doc,plan.row);
    QDialog dialog(parent);
    dialog.setWindowTitle(wrap ? "Loop selected drawings" : "Group playback");
    dialog.setMinimumWidth(420);
    auto *body=new QVBoxLayout(&dialog);
    body->setContentsMargins(18,16,18,16);
    body->setSpacing(12);
    auto *title=new QLabel(dialog.fontMetrics().elidedText(row.name,Qt::ElideRight,355));
    title->setTextFormat(Qt::PlainText);
    title->setStyleSheet(ui::style("color:@text;font-weight:600;"));
    body->addWidget(title);
    auto *mode=new QComboBox;
    mode->setAccessibleName("Group playback mode");
    mode->addItems({"Once","Repeat","Ping-pong"});
    mode->setCurrentIndex(int(original.mode));
    body->addWidget(mode);
    auto *grid=new QGridLayout;
    body->addLayout(grid);
    auto field=[&](int col,const QString &label,int n) {
        auto *spin=new QSpinBox;
        spin->setRange(1,MaxFrames);
        spin->setAccessibleName(label);
        spin->setValue(n);
        spin->setKeyboardTracking(false);
        grid->addWidget(new QLabel(label),0,col);
        grid->addWidget(spin,1,col);
        grid->setColumnStretch(col,1);
        return spin;
    };
    auto *first=field(0,"Source start",original.begin+1);
    auto *last=field(1,"Source end",original.end);
    auto *stop=field(2,"Play through",original.until ? original.until : std::max(doc.length,original.end));
    auto *automatic=new QCheckBox("Automatic end");
    automatic->setChecked(!original.until);
    body->addWidget(automatic);
    auto *status=new QLabel;
    status->setMinimumHeight(61);
    status->setWordWrap(true);
    status->setStyleSheet(ui::style("color:@onSelected;background:@selected;border-radius:6px;padding:9px;"));
    body->addWidget(status);
    auto *note=new QLabel("Child drawings, keys and symbols use the source frames. The group’s own transform stays on its enclosing timeline.");
    note->setWordWrap(true);
    note->setStyleSheet(ui::style("color:@muted;"));
    body->addWidget(note);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto *ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(wrap ? "Create group" : "Apply");
    ok->setObjectName("accent");
    body->addWidget(buttons);
    bool clear=false;
    if (!wrap && row.playback) {
        auto *disable=buttons->addButton("Remove playback",QDialogButtonBox::ActionRole);
        QObject::connect(disable,&QPushButton::clicked,&dialog,[&]{clear=true;dialog.accept();});
    }
    GroupPlayback result;
    auto refresh=[&] {
        stop->setEnabled(!automatic->isChecked());
        result={first->value()-1,last->value(),automatic->isChecked() ? 0 : stop->value(),Playback(mode->currentIndex())};
        const int span=result.end-result.begin;
        const int cycle=result.mode==Playback::PingPong ? std::max(1,2*span-2) : span;
        const int through=groupEnd(result,doc.length);
        const bool valid=span>0 && (result.until==0 || result.until>result.begin);
        if (automatic->isChecked()) {
            const QSignalBlocker block(stop);
            stop->setValue(through);
        }
        ok->setEnabled(valid);
        if (!valid) status->setText("The source end and playback end must be on or after the start.");
        else if (through<=result.begin) status->setText("Extend the scene to include the start frame.");
        else status->setText(QString("%1 frames per cycle   ·   Plays from %2 through %3%4")
            .arg(cycle).arg(result.begin+1).arg(through)
            .arg(through>doc.length ? "\nExtend the scene to see the full range." : ""));
    };
    for (auto *spin : {first,last,stop}) QObject::connect(spin,&QSpinBox::valueChanged,&dialog,refresh);
    QObject::connect(mode,&QComboBox::currentIndexChanged,&dialog,refresh);
    QObject::connect(automatic,&QCheckBox::toggled,&dialog,refresh);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    refresh();
    if (dialog.exec()!=QDialog::Accepted) return false;
    if (clear) row.playback.reset();
    else {
        if (!wrap && row.playback==result) return false;
        row.playback=result;
    }
    QString error;
    if (!fitsStorage(doc,error)) {
        QMessageBox::warning(parent,"Group playback",error);
        return false;
    }
    return s.commit(std::move(doc),{plan.row,wrap ? result.begin : s.target.frame,0});
}
} // namespace cel
