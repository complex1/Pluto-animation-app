#include "color_controls.h"
#include "slider_style.h"
#include "pen_text.h"
#include "pen_value.h"
#include "artwork_space.h"
#include "editor_palette.h"
#include "property_keys.h"
#include "compatibility.h"
#include "gif.h"
#include "../tools/stroke_bench.h"
#include "../tools/figure_study.h"
#include "../tools/puppet_study.h"
#include "live_puppet.h"
#include "canvas.h"
#ifdef PLUTO_CODEX_BRIDGE
#include "codex_bridge.h"
#endif
#include "playback_clock.h"
#include "frame_rate.h"
#include "navigator_panel.h"
#include "navigator_map.h"
#include "canvas_size.h"
#include "ruler_bar.h"
#include "guide_actions.h"
#include "expand_canvas.h"
#include "selection_panel.h"
#include "selection_actions.h"
#include "figure_panel.h"
#include "brush_editor.h"
#include "brush_context.h"
#include "brush_picker.h"
#include "vector_erase_bar.h"
#include "inspector_drawer.h"
#include "live_liquify.h"
#include "live_transform.h"
#include "live_spacing.h"
#include "live_onion.h"
#include "live_sheet.h"
#include "live_references.h"
#include "exposure_grid.h"
#include "onion_math.h"
#include "color_studio.h"
#include "rig.h"
#include "live_rig.h"
#include "live_mesh.h"
#include "titles.h"
#include "morph.h"
#include "mesh.h"
#include "live_effects.h"
#include "bake.h"
#include "assets.h"
#include "group.h"
#include <vector>
#include "dialogs.h"
#include "export.h"
#include "export_dialog.h"
#include "psd_document.h"
#include "psd_animation.h"
#include "floating_color.h"
#include "psd_dialog.h"
#include "layers.h"
#include "layer_bake.h"
#include "hierarchy.h"
#include "movie.h"
#include "motion_panel.h"
#include "sequence_import.h"
#include "sound.h"
#include "graphic_tools.h"
#include "live_paths.h"
#include "live_guides.h"
#include "live_gradient.h"
#include "live_background.h"
#include "live_title.h"
#include "svg_preview.h"
#include "record.h"
#include "video.h"
#include "symbols.h"
#include "project_home.h"
#include "pose_panel.h"
#include "timeline.h"
#include "timeline_inputs.h"
#include "workspace_icons.h"
#include "ui_theme.h"
#include "workspace_panel.h"
#include "shortcut_map.h"
#include <QScopeGuard>
#include <QtWidgets>
#include <functional>
#include <numbers>

using namespace cel;
namespace {
const QColor &accent=ui::accentRole.color;
const QColor &ink=ui::textRole.color;
QStringList colors={"#26243C","#FDF8ED","#FF836D","#F6C66A","#71D5C4","#72B5FF","#AD93FF"};
QString two(int n) {return QString::number(n).rightJustified(2,'0');}

// Elide only the collapsed scene selector. The popup still lists full names.
class SceneSelector final : public QComboBox {
    void paintEvent(QPaintEvent *) override {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        const auto field=style()->subControlRect(QStyle::CC_ComboBox,&option,QStyle::SC_ComboBoxEditField,this);
        option.currentText=fontMetrics().elidedText(option.currentText,Qt::ElideRight,field.width()-5);
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ComboBox,option);
        painter.drawControl(QStyle::CE_ComboBoxLabel,option);
    }
};

// Keep all drawing tools reachable when the timeline or the ruler bar
// takes vertical space on a laptop display.
class ToolRail final : public QWidget {
public:
    QSize minimumSizeHint() const override {return {52,374};}
protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        fitButtons();
    }
public:
    void fitButtons() {
        auto buttons=findChildren<QPushButton *>(QString(),Qt::FindDirectChildrenOnly);
        buttons.removeIf([](QPushButton *b){return b->isHidden();});
        if (buttons.isEmpty()) return;
        const int n=int(buttons.size());
        const int gap=std::clamp((height()-18-36*n)/n,1,5);
        layout()->setSpacing(gap);
        const int cap=std::clamp((height()-18-gap*n)/n,20,36);
        for (auto *button:buttons) {
            if (!button->property("toolHeight").isValid())
                button->setProperty("toolHeight",button->height());
            button->setFixedHeight(std::min(cap,button->property("toolHeight").toInt()));
        }
    }
};

// Give brief feedback for failed actions without reserving a second toolbar.
// This is an ordinary child overlay, so it never steals a stroke or exports.
class CanvasNotice final : public QLabel {
    QTimer dismiss;
    void place() {
        const QRect area=parentWidget()->rect().adjusted(10,10,-10,-10);
        const int w=std::min(area.width(),fontMetrics().horizontalAdvance(text())+30);
        const int h=std::max(sizeHint().height(),heightForWidth(w));
        setGeometry(area.center().x()-w/2,area.bottom()-h,w,h);
    }
    bool eventFilter(QObject *,QEvent *event) override {
        if (isVisible()) {
            if (event->type()==QEvent::Resize) place();
            if (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::TabletPress) hide();
        }
        return false;
    }
public:
    explicit CanvasNotice(QWidget *surface) : QLabel(surface) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAlignment(Qt::AlignCenter);
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
        setStyleSheet(ui::style("background:@bar;color:@text;border:1px solid @line;"
                                "border-radius:5px;padding:6px 10px;"));
        surface->installEventFilter(this);
        dismiss.setSingleShot(true);
        connect(&dismiss,&QTimer::timeout,this,&QWidget::hide);
        hide();
    }
    void setText(const QString &message) {
        if (message.isEmpty()) {hide();return;}
        QLabel::setText(message);
        place();raise();show();
        dismiss.start(4000);
    }
};

// The snapshot shares immutable Qt data with the undo history. Subsequent
// strokes detach the tiles they touch. Only the GUI thread adopts the new
// recovery identity, after the worker has verified and published the save.
class BackupTask final : public QThread {
    const Document snapshot;
    void run() override {
        saved=library.backup(snapshot,error);
        if (saved && !projectId.isEmpty() && interval>0)
            library.keepVersion(snapshot,projectId,interval,retention,error);
    }
public:
    ProjectLibrary library;
    QString projectId;
    int interval=0,retention=5;
    const quint64 version;
    QString error;
    bool saved=false;

    BackupTask(QObject *owner,const ProjectLibrary &previous,Document doc,quint64 revision)
        : QThread(owner),snapshot(std::move(doc)),library(previous),version(revision) {}
};

class Editor final : public QMainWindow {
    Session s;
#ifdef PLUTO_CODEX_BRIDGE
    CodexBridge codex{s};
    QPushButton *connectionBadge=nullptr;
    QAction *connectionTarget=nullptr,*lastAction=nullptr,*disconnectCodex=nullptr;
    QString lastEdit;
    void syncConnection(const QString &change={}) {
        if (!connectionBadge) return;
        connectionBadge->setVisible(codex.running());
        if (!codex.running()) {lastEdit.clear();return;}
        const auto &doc=s.project.doc;
        const auto scene=QString("%1 · %2").arg(doc.activeScene+1).arg(doc.sceneName);
        if (!change.isEmpty())
            lastEdit=QString("%1 · %2 · %3 · F%4").arg(QTime::currentTime().toString("HH:mm:ss"),change,
                doc.sceneName).arg(s.target.frame+1);
        const auto target=inSource()?QString("Paused · editing a symbol"):name()+" / "+scene;
        const auto last=lastEdit.isEmpty()?QString("No Codex edits"):lastEdit;
        connectionTarget->setText(target.left(96).replace("&","&&"));
        lastAction->setText(last.left(96).replace("&","&&"));
        connectionBadge->setText(inSource()?"Paused":QString("Codex · %1").arg(doc.activeScene+1));
        connectionBadge->setToolTip(("Connected · "+target+"\n"+last+"\nClick for Disconnect").toHtmlEscaped());
        connectionBadge->setAccessibleName("Codex connected · "+target+" · "+last);
    }
#endif
    struct SourceContext {
        Session session;
        QString source;
        Loop loop;
        int zoom,property,x,y;
        bool motion,poses,markers;
        Canvas::View view;
    };
    std::vector<SourceContext> parents;
    bool markersRequested=false;
    QHBoxLayout *crumbs;
    QPushButton *editGraphicButton,*revealButton,*morphButton;
    QPushButton *rigButton,*meshButton,*bonesButton,*fxButton;
    QPushButton *contextButton,*originalFrame,*assetsButton,*groupButton;
    PosePanel *poses = new PosePanel(s);
    QPushButton *poseButton;
    std::array<QShortcut*,9> poseShortcuts{};
    QWidget *sourceBar;
    QLabel *sourceName;
    QPushButton *cameraButton, *throughCamera, *symbolButton, *editSourceButton;
    ProjectLibrary library;
    ProjectFolders projectFolders;
    ProjectHome *home=nullptr;
    bool restoreInspector=false;
    QList<QAction*> hiddenForHome;
    bool atHome() const {return home && !home->isHidden();}
    Canvas *canvas = new Canvas(s);
    Timeline *timeline = new Timeline(s.project.doc);
    PropertyKeys *properties = new PropertyKeys(s);
    Layers *layers = new Layers(s);
    MotionPanel *motion = new MotionPanel(s);
    LiveEffects *live = new LiveEffects(s);
    bool returnToMotion=false;
    bool effectsOpen() const { return pages->currentWidget()==live; }
    InspectorDrawer *drawer = new InspectorDrawer(this);
    DrawerPages *pages = drawer->pages;
    QHBoxLayout *dockBody=nullptr;
    QWidget *masks=nullptr;
    QPushButton *transformTab=nullptr,*motionTab=nullptr,*maskTab=nullptr;
    QPushButton *motionButton;
    QMenu *drawingMenu, *motionMenu;
    QWidget *drawingControls, *keyControls;
    QPushButton *compactHold=nullptr,*timeSelect=nullptr;
    QPushButton *holdPresets[3]{}, *holdExact{}, *reverseDrawings{}, *stretchDrawings{}, *clipStart{}, *clipDuration{}, *videoTime{}, *splitExposure{};
    QList<int> drawingSplit;
    QDockWidget *dock = new QDockWidget("Inspector", this);
    QScrollArea *tracks = new QScrollArea;
    QSplitter *splitter = new QSplitter(Qt::Vertical);
    QPushButton *pen, *eraser, *smudge, *picker, *hand, *undo=nullptr, *redo=nullptr, *play, *onion, *preview, *traceOut;
    QPushButton *counter, *rate, *durationButton, *loopButton, *collapse, *swatch;
    QSlider *sizeSlider, *strength;
    QSpinBox *sizeValue,*strengthValue,*smoothValue;
    QPushButton *brushMore,*pickerDone;
    Tool beforePicker=Tool::Pen;
    Selection penTarget{};
    quint64 penRevision=0;
    bool savedExpanded=false,savedTools=false,savedSpacing=false,savedReferences=false,showRulers=false;
    RulerBar *rulerBar=nullptr;
    GuideActions *guideActions=nullptr;
    QPushButton *rulerTool=nullptr;
    QPushButton *scale;
    QLabel *title, *status, *input, *values;
    CanvasNotice *tip;
    VectorEraseBar *eraseBar;
    QLabel *smudgeMode;
    QWidget *top, *transport, *caption, *rail;
    using TimeMode = TimelineInputs::Mode;
    QStackedWidget *timeStack = new QStackedWidget;
    TimelineInputs *timeInputs = new TimelineInputs;
    std::function<void(int)> applyNumber;
    quint64 inputVersion = 0;
    int inputScene = -1;
    QList<QPushButton *> swatches;
    QHash<QString, QAction *> actions;
    QStringList commandOrder,stripOrder,hiddenTools;
    QHash<QString,QPushButton *> toolButtons;
    QHBoxLayout *stageRow=nullptr;
    QMenu *layoutMenu=nullptr;
    QPushButton *workspaceButton=nullptr;
    WorkspaceProfiles profiles;
    bool applyingKeyPreferences=false;
    ShortcutMap shortcuts;
    WorkspacePanel *settingsPanel=nullptr;
    NavigatorPanel *navigator=nullptr;
    QFrame *handBar=nullptr;
    std::unique_ptr<QSettings> preferences;
    QTimer flushPreferences;
    int beforeDockWidth=0;
    QPushButton *fill, *selectTool, *transformButton, *toolSettings, *rowAlpha, *artAlpha, *soundMenu;
    QComboBox *sceneList;
    SoundPlayer player;
    QTimer timer, autosave, scrub;
    QElapsedTimer clock;
    Loop loop;
    int first = 0, pausePosition = 0;
    bool playingWithAudio=false,reversePass=false;
    std::optional<quint64> backupVersion;
    BackupTask *pendingBackup=nullptr;
    QThread *savedVersionTask=nullptr;
    bool focusedView = false, restoreDock = true, restoreTracks = true;
    ColorStudio *inks = nullptr;
    FloatingColor *floatingColor=nullptr;
    LivePaths *paths = new LivePaths(s);
    LiveTitle *letters = new LiveTitle(s);
    LiveRig *bones = new LiveRig(s);
    LiveMesh *meshPanel = new LiveMesh(s);
    LiveLiquify *liquid = new LiveLiquify(s);
    LiveTransform *transform = new LiveTransform(s,*canvas);
    LivePuppet *puppet=new LivePuppet(s,*canvas);
    QPushButton *puppetTool=nullptr;
    HierarchyPanel *parentPanel = new HierarchyPanel(s);
    bool parentingFromMotion=false;
    LiveSpacing *spacing = new LiveSpacing(s);
    LiveOnion *onions = new LiveOnion(s,*canvas);
    QPushButton *onionTab=nullptr;
    LiveSheet *sheet=new LiveSheet(s,*canvas);
    QPushButton *sheetTab=nullptr,*referenceTab=nullptr;
    LiveReferences *references=new LiveReferences(s,*canvas);
    QPushButton *spacingTab=nullptr;
    QPushButton *liquifyTool=nullptr;
    QPushButton *textTool=nullptr,*pathTool=nullptr,*boneTool=nullptr,*meshTool=nullptr;
    LiveGradient *gradients = new LiveGradient(s);
    LiveGuides *aids = new LiveGuides(s);
    LiveBackground *background = new LiveBackground(s);
    QPushButton *layersTab=nullptr,*colorTab=nullptr,*gradientTab=nullptr,*guideTab=nullptr,
                *symmetryTab=nullptr,*backgroundTab=nullptr;
    CanvasInspector *activeInspector() const {
        auto *page=pages->currentWidget();
        if (page==paths) return paths;
        if (page==letters) return letters;
        if (page==bones) return bones;
        if (page==meshPanel) return meshPanel;
        if (page==liquid) return liquid;
        if (page==transform) return transform;
        if (page==puppet) return puppet;
        if (page==parentPanel) return parentPanel;
        if (page==spacing) return spacing;
        if (page==onions) return onions;
        if (page==sheet) return sheet;
        if (page==gradients) return gradients;
        if (page==aids) return aids;
        if (page==background) return background;
        return nullptr;
    }
    bool editingStudio() const {
        const auto *p=activeInspector();
        return p==paths || p==letters || p==bones || p==meshPanel;
    }
    bool inspectorKeys() const {
        const auto *p=activeInspector();
        return (p==paths && paths->morphing()) || p==bones || p==meshPanel || (p==puppet && puppet->animating());
    }
    bool creativeOpen() const {return (masks && pages->currentWidget()==masks) || activeInspector() || pages->currentWidget()==references || (inks && pages->currentWidget()==inks);}
    BrushPicker *brushButton;
    BrushOutput *brushOutput;
    PressureTest *pressureTest;
    QPushButton *brushStudioButton,*wandTool;
    QPushButton *shapeToggle,*figureTool;
    FigurePanel *figurePanel;
    QComboBox *shapeDelay;
    QWidget *brushFields,*inkFields;
    QSlider *smooth,*fillThreshold;
    QSpinBox *fillThresholdValue;
    SelectionPanel *selectionPanel;
    SelectionActions *selectionActions=nullptr;
    FillPanel *fillPanel=nullptr;
    bool fillExpanded=false;
    PickerPanel *pickerPanel;
    using Shape=SelectionOptions::Shape;
    Shape lastLasso=Shape::Freehand;
    QTimer inkSave;
    bool rememberInks=false;

    QString name() const { return s.project.doc.name; }
    QString fileStem() const {
        auto stem = name();
        return stem.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
    }

    static QWidget *strip(QLayout *host,int h=40) {
        auto panel=new QWidget;
        panel->setObjectName("strip");
        auto row=new QHBoxLayout(panel);
        row->setContentsMargins(12,0,12,0);row->setSpacing(6);
        panel->setFixedHeight(h);
        if (host) host->addWidget(panel);
        return panel;
    }
    static QBoxLayout *box(QWidget *w) {return static_cast<QBoxLayout*>(w->layout());}
    static QLabel *label(QBoxLayout *row,QString text,QString style={}) {
        auto *l=new QLabel(text);
        if(!style.isEmpty()) l->setStyleSheet(style);
        row->addWidget(l);
        return l;
    }
    QPushButton *button(QBoxLayout *row,QString caption,QString help,
                        std::function<void()> action={}) {
        auto *b=new QPushButton(caption);
        b->setFocusPolicy(Qt::NoFocus);
        b->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        b->setAutoDefault(false);
        b->setCursor(Qt::PointingHandCursor);
        row->addWidget(b);
        if (action) connect(b, &QPushButton::clicked, this, action);
        b->setToolTip(help);
        b->setAccessibleName(help);
        return b;
    }

    void scene() {
        if (!preview->isChecked()) return;
        preview->setChecked(false);
        canvas->replay(false);
    }

    void stop() {
        timer.stop();
        scrub.stop();
        player.stop();
        if (canvas->playing) canvas->releasePreviews();
        canvas->playing = false;
        play->setIcon(workspaceIcon(Glyph::Play,accent));
    }

    void prepare() {
        if (canvas->navigationHand) setHand(false);
        references->cancel();
        layers->cancel();
        canvas->cancelInspectorGesture();
        if (effectsOpen() && live->dragging()) live->cancel();
        canvas->finish();
        stop();
        scene();
    }

    // Resolve pending pixels before reading a document to edit or changing
    // any selection. Apply may replace the document. Stay must leave the
    // original drawer, target and checked controls intact.
    bool resolveTransform() {
        if (activeInspector()!=transform || transform->resolvePreview()) return true;
        refresh();
        return false;
    }

    bool prepareChange() {
        if (!resolveTransform()) return false;
        prepare();
        return true;
    }

    void select(int row, int frame) {
        if ((row!=s.target.row || frame!=s.target.frame) && !resolveTransform()) return;
        references->cancel();
        layers->cancel();
        canvas->cancelInspectorGesture();
        canvas->finish();
        if (timer.isActive()) stop();
        scene();
        const int extent = s.project.doc.extent();
        s.select({row, (frame + extent) % extent, row == s.target.row ? s.target.art : 0});
        if (actions["Scrub audio"]->isChecked() && s.project.doc.hasSound(true) &&
            s.target.frame < s.project.doc.length) {
            // Play the latest frame each tick, even when pointer events never pause.
            if (!scrub.isActive()) scrub.start(20);
        } else {
            scrub.stop();
            player.stop();
        }
        refresh(Refresh::Seek);
    }

    void seek(int frame) { select(s.target.row, frame); }

    void updateCounter(int frame) {
        const int end = s.project.doc.length;
        counter->setText(two(frame+1) + (frame<end ? " / " : "  ·  end ") + two(end));
    }

    void updateTransportLabels(int width) {
        const auto &doc=s.project.doc;
        if (holdExact && !doc.layers.isEmpty() && s.target.row>=0 && s.target.row<doc.layers.size()) {
            const auto selection=timeline->selectedDrawings();
            const bool hold=selection.size()==1 && !timeline->soundSelected();
            const bool multi=selection.size()>1 && !timeline->soundSelected();
            const bool clip=timelineClip(doc,s.target.row).has_value() && !timeline->soundSelected();
            const auto &ref=s.row().instance;
            const auto *source=ref.time.isEmpty() ? nullptr : doc.symbol(ref.source);
            for (auto *b:holdPresets) b->setVisible(hold && width>=1240);
            holdExact->setVisible(hold && width>=1240);
            compactHold->setVisible(hold && width<1240);
            for (auto *b:{reverseDrawings,stretchDrawings}) b->setVisible(multi && width>=1170);
            for (auto *b:{clipStart,clipDuration}) b->setVisible(clip && width>=1170);
            videoTime->setVisible(source && source->video && width>=1000);
            const auto warning=clip ? clipSplitWarning(doc,s.target.row,s.target.frame) : QString{};
            splitExposure->setToolTip(warning.isEmpty() ? withKey(actions["Split hold"]->text(),"Split hold") : warning);
        }
        const auto range=QString("%1–%2").arg(loop.first+1).arg(loop.last+1);
        const auto fps=QString("%1 fps").arg(doc.fps);
        const auto mode=loop.mode==PreviewMode::Once ? "Once" : loop.mode==PreviewMode::Boomerang ? "Boomerang" : "Loop";
        const auto duration=QString::number(double(doc.length)/doc.fps,'f',2)+" s";
        // Keep the playhead and all five transport buttons visible on a
        // laptop, including when the counter has six digits on each side.
        const bool compact=width<890 || (width<970 && doc.length>=1000);
        loopButton->setText(compact ? QString{} : range);
        loopButton->setToolTip(withKey("Loop range…","Loop range…")+"\n"+mode+"  ·  "+range);
        loopButton->setAccessibleDescription(range);
        rate->setText(fps);
        rate->setToolTip(withKey(inSource()?"Change symbol frame rate":"Change project frame rate","Project frame rate…")+
                         "\n"+fps+"  ·  "+duration);
        rate->setAccessibleName(inSource()?"Symbol frame rate":"Project frame rate");
        rate->setAccessibleDescription(fps);
        durationButton->setVisible(!compact);
        durationButton->setText(duration);
        durationButton->setToolTip(withKey("Scene duration…","Scene duration…")+"\n"+duration);
        durationButton->setAccessibleDescription(duration);
    }

    bool playRange(int start, int end,bool reverse=false) {
        const auto &doc = s.project.doc;
        if (!doc.hasSound(true)) return false;
        const auto from = frameSample(start, doc.fps);
        player.playRange(doc, doc.fps, from, frameSample(end, doc.fps) - from, doc.symbols,reverse);
        return true;
    }

    void togglePlayback() {
        if (!resolveTransform()) return;
        if (activeInspector()==transform || (activeInspector()==puppet && !puppet->animating()) || activeInspector()==parentPanel) leaveInspector();
        references->cancel();
        closeTime();
        layers->cancel();
        canvas->cancelInspectorGesture();
        if (effectsOpen() && (live->dragging() || live->picking())) live->cancel();
        canvas->finish();
        scene();
        if (timer.isActive()) {
            stop();
            if (loop.returnToStart) s.select({s.target.row, pausePosition, s.target.art});
        } else {
            pausePosition = s.target.frame;
            first = pausePosition;
            reversePass=false;
            if (first < loop.first || first > loop.last || (loop.mode==PreviewMode::Once && first==loop.last))
                first = loop.first;
            s.select({s.target.row, first, s.target.art});
            canvas->playing = true;
            scrub.stop();
            player.stop();
            playingWithAudio=playRange(first, loop.last + 1);
            clock.start();
            timer.start(playingWithAudio ? 8 :
                silentPlayback(0,s.project.doc.fps,first,loop.first,loop.last).delayMs);
            play->setIcon(workspaceIcon(Glyph::Pause,accent));
        }
        refresh();
    }

    void tick() {
        const auto fps = s.project.doc.fps;
        const auto elapsed=clock.elapsed();
        const auto step=silentPlayback(elapsed,fps,first,loop.first,loop.last,loop.mode);
        const auto finish=[this] {
            stop();
            presentFrame(loop.last);
            refresh();
        };
        if (!playingWithAudio) {
            if (step.finished) return finish();
            timer.start(step.delayMs);
            return presentFrame(step.frame);
        }
        const auto played=player.positionSamples();
        // Reverse only the inner frames so neither turn repeats an endpoint.
        const int end=reversePass ? loop.last : loop.last+1;
        const auto from=frameSample(first,fps),to=frameSample(end,fps);
        const auto samples=played>=0 ? played : elapsed*SampleRate/1000;
        if (samples<to-from) {
            const auto sample=reversePass ? to-1-samples : from+samples;
            return presentFrame(std::clamp(int(((sample+1)*fps-1)/SampleRate),first,end-1));
        }
        if (loop.mode==PreviewMode::Once) return finish();
        reversePass=!reversePass && loop.mode==PreviewMode::Boomerang && loop.last-loop.first>1;
        first=loop.first+int(reversePass);
        playingWithAudio=playRange(first,reversePass ? loop.last : loop.last+1,reversePass);
        clock.restart();
        presentFrame(reversePass ? loop.last-1 : first);
    }

    void presentFrame(int frame) {
        if (s.target.frame == frame) return;
        s.select({s.target.row, frame, s.target.art});
        updateCounter(frame);
        if (navigator) navigator->sync(true);
        timeline->setArtworkFocus(s.childTarget() && (effectsOpen() || pages->currentWidget()==motion || !s.propertyMotion().tracks[Opacity].keys.isEmpty()) ? s.target.art : -1);
        timeline->sync(s.target.row, frame);
        if (!properties->isHidden()) properties->sync();
        if (effectsOpen()) live->sync();
        else if (auto *panel=activeInspector()) panel->sync();
        else if (posesOpen()) poses->sync(editingMarkers());
        else if (canvas->motionMode()) motion->sync();
        layers->sync();
        canvas->update();
    }

    void beginDrawerHistory() {
        // Changing symbol workspaces can replace the Session without
        // changing pages. In that case Qt emits no currentChanged signal.
        if (s.toolHistory) return;
        auto *panel=activeInspector();
        if (pages->currentWidget()==motion || effectsOpen() || panel==paths || panel==letters ||
            panel==liquid || panel==puppet || panel==bones || panel==meshPanel)
            s.beginToolHistory(canvas->pixelSelection());
    }

    void syncDrawerTarget() {
        if (pages->currentIndex()<=0) return;
        const auto *art=s.artwork();
        const QString row=s.row().name,paint=art?art->name:row;
        const QString target=s.childTarget()?row+" › "+paint:row;
        const auto tool=canvas->tool;
        const QString brush=tool==Tool::Eraser?"Eraser":tool==Tool::Smudge?"Smudge":
            tool==Tool::Fill?"Fill":tool==Tool::Figure?"Shape":"Brush";
        const bool painting=canvas->drawingWithDrawer;
        const QString scope=activeInspector()==transform || activeInspector()==puppet || activeInspector()==liquid ?
            paint:target;
        drawer->setTarget((painting?brush+" → "+paint+"  ·  ":"")+scope+"   F"+QString::number(s.target.frame+1),
            drawerTitle()+" → "+scope+"\n"+brush+" → "+row+" › "+paint);
    }

    void syncHistory() {
        const bool transforming=activeInspector()==transform && transform->active();
        const bool warping=activeInspector()==puppet && puppet->active() && !puppet->animating();
        const QString scope=transforming?"Transform step":warping?"Puppet pose":s.toolHistory?
            drawerTitle()+" edit":"Project edit";
        for(const auto *id:{"Undo","Redo"}) {
            auto *b=id[0]=='U' ? undo : redo;
            const auto label=withKey(QString(id)+" · "+scope,id);
            actions[id]->setToolTip(label);
            if (b) {b->setToolTip(label);b->setAccessibleName(label);}
        }
        actions["Undo"]->setEnabled(transforming ? transform->canUndo() :
                                   warping ? puppet->canUndo() : !s.before.isEmpty());
        actions["Redo"]->setEnabled(transforming ? transform->canRedo() :
                                   warping ? puppet->canRedo() : !s.after.isEmpty());
    }

    void history(bool back) {
        if (activeInspector()==transform && transform->active()) {transform->history(back);return;}
        if (activeInspector()==puppet && puppet->active() && !puppet->animating()) {puppet->history(back);return;}
        if (s.toolHistory) {
            // An unfinished gesture is itself the edit to cancel. Never also
            // remove the last completed pin, slider or timeline adjustment.
            if (timeline->cancelInteraction() || layers->cancel() || canvas->cancelMotion() ||
                canvas->cancelInspectorGesture()) {
                refresh();
                return;
            }
            if (effectsOpen() && live->dragging()) {
                canvas->cancelEffectDrag();
                if (live->dragging()) live->cancel();
                return;
            }
            if (back ? s.before.isEmpty() : s.after.isEmpty()) return;
        }
        prepare();
        timeline->resetSelection();
        layers->clearSelection();
        const auto &doc = s.project.doc;
        const int active = doc.activeScene, count = doc.sceneCount(), length = doc.length, fps=doc.fps;
        const auto oldSize=doc.size;
        if (canvas->history(back)) {
            if (oldSize!=doc.size) resetCanvasView();
            if (active != doc.activeScene || count != doc.sceneCount()) resetSceneView();
            else if (fps!=doc.fps) {
                if (length!=doc.length) retimeLoop({fps,doc.fps,length});
                resetRatePreviews();
            } else if (length != doc.length) loop = {0,doc.length-1,loop.returnToStart,loop.mode};
        }
        refresh();
        timeline->revealPlayhead();
    }

    void edit(ExposureEdit action) {
        if (activeInspector()==sheet && sheet->handleEdit(action)) return;
        if (activeInspector()==onions && !onions->allowsDrawing()) {
            tip->setText("Choose Draw before editing exposures.");
            return;
        }
        if (activeInspector()==spacing) {tip->setText("Finish the timing guide before editing drawings.");return;}
        if (!prepareChange()) return;
        if (!s.atSource()) { tip->setText(s.blocked()); return; }
        if (timeline->editSelected(action)) return;
        const int oldLength = s.project.doc.length;
        const bool changed = s.edit(action);
        if (oldLength != s.project.doc.length)
            loop = {0, s.project.doc.length-1, loop.returnToStart,loop.mode};
        refresh();
        if (!changed) {
            if (s.row().stack.group) tip->setText("Select a drawing inside the group.");
            else if (stackLocked(s.project.doc.layers,s.target.row)) tip->setText("Unlock this row or group to edit timing.");
            else if (action == ExposureEdit::Delete && s.drawing()) tip->setText("Unlock the artwork before deleting this drawing.");
            else if (action == ExposureEdit::Clear) tip->setText("Select an unlocked artwork layer with ink.");
            else if (action == ExposureEdit::Split) tip->setText("Place the playhead inside a hold to split it.");
            else tip->setText("Check the selected drawing and available frames.");
        }
    }

    void resetSceneView() {
        canvas->releasePreviews();
        timeline->resetThumbnails();
        onions->resetScene();
        sheet->resetScene();
        closeTime();
        layers->cancel();
        timeline->cancelInteraction();
        if (canvas->editingRulers()) canvas->setRulerMode(false);
        canvas->bypassEffects=false;
        canvas->restArtwork=false;
        canvas->cameraPreview = false;
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        canvas->fillOptions = {};
        loop = {0, s.project.doc.length - 1, loop.returnToStart,loop.mode};
        tracks->horizontalScrollBar()->setValue(0);
        tracks->verticalScrollBar()->setValue(0);
    }

    bool posesOpen() const { return pages->currentWidget()==poses; }

    bool selectTimeTrack(int frame, bool requireKeys) {
        const auto &rows=s.project.doc.layers;
        for (int i=0; i<rows.size(); ++i) {
            const auto &instance=rows[i].instance;
            if (instance.source.isEmpty() || (requireKeys && instance.time.isEmpty()) ||
                stackHidden(rows,i) || !stackVisible(rows,i)) continue;
            s.select({i,frame,0});
            return true;
        }
        return false;
    }

    void showPoses(bool on) {
        if (!resolveTransform()) return;
        if (effectsOpen()) setMotion(false);
        prepare();
        if (on) {
            if (focusedView) toggleFocus();
            if (!markersRequested && !inSource() && s.row().instance.source.isEmpty() && !selectTimeTrack(s.target.frame,true))
                selectTimeTrack(s.target.frame,false);
            dock->show();
            tracks->show();
            pages->setCurrentWidget(poses);
        } else pages->setCurrentIndex(canvas->motionMode() ? 1 : 0);
        canvas->setFocus();
        refresh();
    }

    void splitSymbol() {
        if (!prepareChange()) return;
        const auto result=symbolops::split(s);
        timeline->resetSelection();
        refresh();
        if (!result) tip->setText(result.error);
        else tip->setText("Split into two linked rows. Timing stays continuous.");
    }

    bool selectMotionTrack(int frame) {
        const auto &rows = s.project.doc.layers;
        for (int row=0; row<rows.size(); ++row) {
            if (stackHidden(rows,row) || !rows[row].motion.keyed()) continue;
            s.select({row,frame,0});
            // Open on the most animated property so its curve is visible.
            const auto &keys = rows[row].motion.tracks;
            int channel = PositionX;
            for (int c=1; c<ChannelCount; ++c)
                if (keys[c].keys.size()>keys[channel].keys.size()) channel=c;
            if (rows[row].motion.hasPath(frame)) channel = PositionX;
            motion->setProperty(channel);
            timeline->setProperty(channel);
            return true;
        }
        return false;
    }

    void selectFirstTrack(int frame) {
        if (posesOpen() && !inSource() && selectTimeTrack(frame,true)) return;
        if (canvas->motionMode() && selectMotionTrack(frame)) return;
        const auto &rows = s.project.doc.layers;
        for (int row = 0; row < rows.size(); ++row) {
            if (!rows[row].special() && !rows[row].stack.group && !stackHidden(rows,row) && stackVisible(rows,row) &&
                !stackLocked(rows,row)) {
                const auto *pose = rows[row].at(frame);
                if (pose) {
                    const auto &items = pose->artwork;
                    for (int art = 0; art < items.size(); ++art) {
                        if (items[art].stack.group || stackHidden(items,art) || !stackVisible(items,art) ||
                            stackLocked(items,art)) continue;
                        s.select({row, frame, art});
                        return;
                    }
                    continue;
                }
                s.select({row, frame, 0});
                return;
            }
        }
        s.select({0, frame, 0});
    }

    void switchScene(int index) {
        if (!prepareChange()) return;
        if (index != s.project.doc.activeScene && s.project.doc.switchScene(index)) {
            selectFirstTrack(0);
            resetSceneView();
        }
        canvas->setFocus();
        refresh();
    }

    void resizeTimeline(int frames, bool continueHolds, int playhead = -1) {
        if (!prepareChange()) return;
        if (s.setLength(frames,continueHolds,playhead)) {
            timeline->resetSelection();
            loop = {0,frames-1,loop.returnToStart,loop.mode};
            refresh();
            timeline->revealPlayhead();
            canvas->setFocus();
        }
    }

    bool timeEditing() const {return timeStack->currentWidget()==timeInputs;}
    bool timeCurrent() const {return inputVersion==s.version && inputScene==s.project.doc.activeScene;}

    void closeTime() {
        if (!timeEditing()) return;
        applyNumber={};
        timeStack->setCurrentWidget(transport);
        canvas->setFocus();
    }

    void showTime() {
        prepare();
        if (focusedView) toggleFocus();
        applyNumber={};
        inputVersion=s.version;
        inputScene=s.project.doc.activeScene;
        timeStack->setCurrentWidget(timeInputs);
    }

    void beginTime(TimeMode mode) {
        showTime();
        const auto &doc=s.project.doc;
        timeInputs->open(mode,s.target.frame,doc.extent(),doc.length,doc.fps,loop);
    }

    void goToFrame() {beginTime(TimeMode::Jump);}

    void editRate() {
        showTime();
        const auto &doc=s.project.doc;
        bool audio=false;
        for (int i=0;i<doc.sceneCount() && !audio;++i)
            audio=sceneHasSound(doc.sceneAt(i),doc.symbols,true);
        timeInputs->openRate(doc.length,doc.fps,audio,doc.sceneCount(),inSource());
    }

    void retimeLoop(const FrameScale &scale) {
        const int last=s.project.doc.length-1;
        loop.first=std::min(last,scale.point(loop.first));
        loop.last=std::clamp(scale.frame(loop.last+1)-1,loop.first,last);
    }

    void resetRatePreviews() {
        canvas->releasePreviews();
        onions->resetScene();
        sheet->resetScene();
        timeline->cancelInteraction();
        timeline->resetSelection();
        layers->clearSelection();
    }

    void applyRate(int fps,bool keepDuration) {
        if (!prepareChange()) return;
        const auto &doc=s.project.doc;
        if (fps==doc.fps) return;
        const FrameScale scale{doc.fps,fps,doc.length};
        const auto version=s.version;
        RateLoss skipped;
        QString error;
        auto next=changeFrameRate(doc,fps,keepDuration,error,&skipped);
        if (!next) return alert(error);
        if (skipped.drawings || skipped.keys) {
            QStringList what;
            if (skipped.drawings) what<<QString("%1 drawing%2").arg(skipped.drawings).arg(skipped.drawings==1?"":"s");
            if (skipped.keys) what<<QString("%1 keyframe%2").arg(skipped.keys).arg(skipped.keys==1?"":"s");
            const auto warning=QString("At %1 fps, keeping the duration will remove %2 from the timeline. "
                "Choose a higher rate to keep everything. Continue?").arg(fps).arg(what.join(" and "));
            QStringList affected;
            for (const auto &scene:skipped.scenes)
                affected<<QString("%1 · %2 → %3 frames · %4 drawings and %5 keys skipped")
                    .arg(scene.name).arg(scene.before).arg(scene.after).arg(scene.drawings).arg(scene.keys);
            QMessageBox report(QMessageBox::Warning,"Shorter timeline",warning,
                               QMessageBox::Ok|QMessageBox::Cancel,this);
            report.setTextFormat(Qt::PlainText);
            report.setDefaultButton(QMessageBox::Cancel);
            report.setInformativeText(affected.mid(0,4).join("\n"));
            if (affected.size()>4) report.setDetailedText(affected.join("\n"));
            if (report.exec()!=QMessageBox::Ok ||
                version!=s.version || !timeCurrent()) return;
        }
        auto where=s.target;
        if (keepDuration) where.frame=scale.point(where.frame);
        if (!s.commit(std::move(*next),where)) return alert("Could not apply that frame rate.");
        if (keepDuration) retimeLoop(scale);
        resetRatePreviews();
        refresh();
        timeline->revealPlayhead();
        canvas->setFocus();
    }

    void connectTimeInputs() {
        timeInputs->drawingRange=[this]() -> std::optional<QPair<int,int>> {
            const auto block=DrawingBlock::capture(s.project.doc,timeline->selectedDrawings());
            if (block.parts.isEmpty() || block.end>s.project.doc.length || timeline->soundSelected()) return {};
            return QPair{block.first,block.end-1};
        };
        timeInputs->playhead=[this]{return s.target.frame;};
        timeInputs->cancelRequested=[this]{closeTime();};
        timeInputs->accepted=[this](int value,bool holds) {
            const auto mode=timeInputs->mode();
            auto apply=std::move(applyNumber);
            const bool valid=timeEditing() && timeCurrent();
            closeTime();
            if (!valid) return;
            if (mode==TimeMode::Number) {
                if (apply) apply(value);
            } else if (mode==TimeMode::Rate) applyRate(value,holds);
            else if (mode==TimeMode::Duration) resizeTimeline(value,holds);
            else if (value>s.project.doc.extent()) resizeTimeline(value,holds,value-1);
            else {
                seek(value-1);
                timeline->revealPlayhead();
            }
        };
        timeInputs->rangeAccepted=[this](Loop range){
            if (!timeEditing() || !timeCurrent()) {closeTime();return;}
            closeTime();
            prepare();
            loop=range;
            refresh();
        };
        timeline->requestNumber=[this](QString label,int value,int lo,int hi,auto apply){
            showTime();
            applyNumber=std::move(apply);
            timeInputs->openNumber(label,value,lo,hi);
        };
        timeline->rangeChanged=[this](int first,int last){
            closeTime();
            prepare();
            loop={first,last,loop.returnToStart,loop.mode};
            refresh();
        };
    }

    enum class SceneEdit { Add, Duplicate, Rename, Earlier, Later, Remove, Duration };
    void editScene(SceneEdit action) {
        if (!prepareChange()) return;
        auto next = s.project.doc;
        auto selection = s.target;
        const int i = next.activeScene;
        if (action == SceneEdit::Duration) {
            beginTime(TimeMode::Duration);
            return;
        } else if (action == SceneEdit::Earlier || action == SceneEdit::Later) {
            if (!next.moveScene(i + (action == SceneEdit::Earlier ? -1 : 1))) return;
        } else if (action == SceneEdit::Remove) {
            if (!next.removeScene()) return;
            selection = {};
        } else {
            QString name = action == SceneEdit::Add ? QString("Scene %1").arg(next.sceneCount()+1) : next.sceneName;
            if (action == SceneEdit::Duplicate) name += " copy";
            name = penPrompt(this, "Scene", "Scene name", QLineEdit::Normal, name).trimmed();
            if (name.isEmpty()) return;
            if (action == SceneEdit::Rename) {
                if (next.sceneName == name) return;
                next.sceneName = name;
            } else {
                if (!next.addScene(name, action == SceneEdit::Duplicate)) return;
                selection = {};
            }
        }
        QString error;
        if (action == SceneEdit::Duplicate && !fitsStorage(next, error)) return alert(error);
        if (s.commit(std::move(next), selection) && action != SceneEdit::Rename) resetSceneView();
        refresh();
        timeline->revealPlayhead();
    }

    enum class GraphicEdit { Vector, Blank, Title, Import, Edit, Separate, Combine, Reveal, Morph };
    void graphic(GraphicEdit action,QString path={}) {
        if (!prepareChange()) return;
        QString error;
        if (action==GraphicEdit::Edit || action==GraphicEdit::Morph || action==GraphicEdit::Reveal) {
            if (!s.graphicRow().graphic() || s.targetLocked()) return;
            if (action==GraphicEdit::Reveal || s.graphicRow().title) {
                if (!openInspector(letters)) return;
                letters->open(action==GraphicEdit::Reveal);
            } else {
                if (!openInspector(paths)) return;
                paths->setInk(canvas->color);
                paths->open(action==GraphicEdit::Morph);
            }
            refresh();
            timeline->revealSelectedRow();
            return;
        }
        bool success=false;
        if (action==GraphicEdit::Separate) success=separatePaths(s,error);
        else if (action==GraphicEdit::Combine) success=compactPaths(s,error);
        else {
            const auto page=s.project.doc.size;
            bool splitSvg=false;
            Layer layer{0,"Vector",true,false,{}};
            if (action==GraphicEdit::Title) {
                Title text;
                text.text="Your title";
                text.size=std::clamp(page.height()*.13,1.,2048.);
                text.box={page.width()*.1,page.height()*.39,page.width()*.8,page.height()*.36};
                text.fill=canvas->color;
                if (text.fill.alpha()==0) text.fill=Qt::white;
                layer.name=text.text;
                layer.title=text;
            } else {
                VectorArt art;
                if (action==GraphicEdit::Import) {
                    if (path.isEmpty()) path=QFileDialog::getOpenFileName(this,"Import SVG",{},"SVG artwork (*.svg)");
                    if (path.isEmpty()) return;
                    const auto imported=importSvg(path,page,error);
                    if (!imported) return alert(error);
                    const auto choice=previewSvg(this,s,*imported);
                    if (!choice) return;
                    splitSvg=*choice;
                    art=imported->art;
                    layer.name=QFileInfo(path).completeBaseName();
                    if (layer.name.isEmpty()) layer.name="SVG";
                }
                layer.vectorArt=std::move(art);
            }
            // Layer insertion belongs to project history. The next drawer
            // starts with the new layer intact, even for Text → Text.
            if (s.toolHistory) leaveInspector();
            if (s.artworkScope) {
                success=s.addArtworkContent(layer);
                if (!success) error="Choose an unlocked drawing with room for another artwork layer.";
            } else if (splitSvg) {
                Session trial{s.project,s.target,{},{},{},{}};
                if (putGraphic(trial,std::move(layer),false,error) && separatePaths(trial,error))
                    success=s.commit(std::move(trial.project.doc),trial.target);
            } else success=putGraphic(s,std::move(layer),false,error);
        }
        if (!error.isEmpty()) {tip->setText(error);return;}
        if (!success) return;
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        if (action==GraphicEdit::Vector) {
            if (!openInspector(paths)) return;
            paths->setInk(canvas->color);
            paths->open(false,true);
        } else if (action==GraphicEdit::Title) {
            if (!openInspector(letters)) return;
            letters->open(false,true);
        } else {
            chooseTool(Tool::Pen);
            if (posesOpen()) showPoses(false);
        }
        refresh();
        timeline->revealPlayhead();
        timeline->revealSelectedRow();
    }

    // The pin inspector borrows the property timeline and transport, while
    // the canvas continues routing pointer gestures to the pin handles.
    bool pinLanes=false;
    void syncPinTimeline() {
        const bool on=activeInspector()==puppet && puppet->animating();
        if (pinLanes!=on) {
            pinLanes=on;
            if (!on) timeline->setPuppetFocus(-1,-1,-1,PositionX);
            const bool keyView=on || canvas->motionMode();
            timeline->setMotionMode(keyView);
            drawingControls->setVisible(!keyView);
            keyControls->setVisible(keyView);
            drawingMenu->setEnabled(!keyView);
            motionMenu->setEnabled(keyView);
        }
        if (on && !canvas->playing && s.drawing()) {
            timeline->effectAnchorFirst=canvas->anchorFirst;
            timeline->setPuppetFocus(s.drawing()->id,s.target.art,puppet->focusPin(),puppet->property());
        }
    }

    void focusEffect(int index,int param) {
        if (!effectsOpen()) return;
        if (index<0 || index>=s.propertyEffects().size()) index=-1;
        timeline->effectAnchorFirst=canvas->anchorFirst;
        timeline->setEffectFocus(index<0 ? -2 : index,param);
        canvas->fx.index=index;
        canvas->fx.property=param;
        live->setPreviewQuality(canvas->effectDivisor);
        canvas->fx.inspect=live->inspection();
        canvas->fx.comparison=live->compare();
        canvas->fx.draft=live->draft();
        canvas->fx.picking=live->picking();
        canvas->updateCursor();
        canvas->update();
    }

    void connectEffects() {
        pages->addWidget(live);
        live->prepare=[this] {
            // Editing pauses on the visible frame, even if playback is
            // configured to rewind on a manual stop.
            if (timer.isActive()) {stop();canvas->update();}
            else {scrub.stop();player.stop();}
            scene();
        };
        live->closeRequested=[this]{setMotion(returnToMotion);};
        live->rasterizeRequested=[this]{layers->rasterizeEffects();};
        live->resetAllOrigins=[this]{resetParallaxOrigin();};
        live->seek=[this](int frame){seek(frame);timeline->revealPlayhead();};
        live->chooseRow=[this](int row){timeline->resetSelection();select(row,s.target.frame);};
        live->notice=timeline->notice;
        live->autoKeyChanged=[this](bool automatic){
            canvas->autoKey=automatic;
            motion->setAutoKey(automatic);
        };
        live->propertySelected=[this](int index,int param){
            focusEffect(index,param);
        };
        timeline->effectPropertySelected=[this](int index,int param){
            if (!effectsOpen()) return;
            live->setProperty(index,param);
            focusEffect(index,param);
        };
        live->preview=[this](const Document *doc){
            if (doc) canvas->fx.preview=*doc;
            else canvas->fx.preview.reset();
            timeline->setEffectPreview(doc);
            if (navigator) navigator->sync(true);
            canvas->update();
        };
        live->commit=[this](Document doc,int row){
            QString error;
            if (!effectsOpen() || stackLocked(s.project.doc.layers,s.target.row) || stackGuide(s.row()) ||
                !fitsStorage(doc,error) || !s.commit(std::move(doc),{row,s.target.frame,s.target.art})) {
                timeline->notice(error.isEmpty() ? "The layer cannot accept this effect edit." : error);
                return false;
            }
            timeline->resetSelection();
            refresh();
            return true;
        };
        live->pickChanged=[this](bool active){
            if (active) {stop();canvas->bypassEffects=false;actions["Bypass effects preview"]->setChecked(false);}
            canvas->fx.picking=active;
            canvas->updateCursor();
            canvas->update();
        };
        live->inspectionChanged=[this](EffectInspection state){
            if (!effectsOpen()) return;
            canvas->fx.inspect=state;
            canvas->update();
        };
        live->actualSize=[this]{canvas->setViewScale(1.);};
        live->positionKeys=[this]{
            if (!effectsOpen() || !prepareChange()) return;
            setMotion(true);
            const auto &tracks=s.propertyMotion().tracks;
            const int channel=tracks[PositionX].keys.isEmpty() && !tracks[PositionY].keys.isEmpty()?PositionY:PositionX;
            motion->setProperty(channel);
            timeline->setProperty(channel);
            timeline->revealPlayhead();
            refresh();
        };
        canvas->returnToEffect=[this]{live->returnToEditing();};
        live->displayChanged=[this](int mode,bool draft){
            canvas->fx.comparison=mode;
            canvas->fx.draft=draft;
            canvas->updateCursor();
            canvas->update();
        };
        live->rigRequested=[this](bool mesh){rig(RigPage::Setup,mesh);};
        canvas->effectPicked=[this](QColor color){live->setPickedColor(color);};
        canvas->effectMoved=[this](int i,QPointF delta,bool done,int other,QPointF second){
            live->setHandle(i,delta,done,other,second);
        };
        canvas->cancelEffect=[this]{if (live->dragging()) live->cancel();};
    }

    void effects(bool bake=false) {
        if (!prepareChange()) return;
        if (!bake) {
            if (effectsOpen()) {
                if (focusedView || !dock->isVisible()) {
                    if (focusedView) toggleFocus();
                    dock->show();
                    tracks->show();
                } else setMotion(returnToMotion);
                return;
            }
            if (focusedView) toggleFocus();
            returnToMotion=canvas->motionMode() && !posesOpen();
            const bool camera=canvas->cameraPreview;
            canvas->bypassEffects=false;
            canvas->restArtwork=false;
            canvas->fx.active=true;
            // Retain the canvas and splitter geometry on entry. Effects
            // borrow the timeline's key controls, not its transform tool.
            if (!canvas->motionMode()) setMotion(true,true);
            canvas->cameraPreview=camera;
            timeline->resetSelection();
            pages->setCurrentWidget(live);
            dock->show();
            tracks->show();
            live->setAutoKey(canvas->autoKey);
            live->setAnchorFirst(canvas->anchorFirst);
            refresh();
            timeline->revealFocusedProperty();
            timeline->revealPlayhead();
            return;
        }
        QString error;
        if (!bakeEffects(s,error)) {
            if (!error.isEmpty()) alert(error);
            return;
        }
        canvas->bypassEffects=false;
        canvas->restArtwork=false;
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        refresh();
        timeline->revealPlayhead();
        tip->setText(s.project.doc.layers.at(s.target.row+1).visible ?
            "Baked a still. Original opacity is zero to keep its sound." :
            "Baked a still. The original is hidden below it.");
    }

    void rig(RigPage page=RigPage::Setup,bool mesh=false) {
        if (!openInspector(mesh?static_cast<CanvasInspector *>(meshPanel):static_cast<CanvasInspector *>(bones))) return;
        if (mesh) meshPanel->open();
        else bones->open(page);
        refresh();
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
    }

    void toggleRulers(bool show) {
        if (show) {
            if (!resolveTransform()) return;
            if (creativeOpen()) leaveInspector();
            if (focusedView) toggleFocus();
            chooseTool(Tool::Pen);
        }
        showRulers=show;
        canvas->setRulerMode(show && canvas->activeRuler()>=0);
        canvas->setFocus();
        refresh();
    }

    void syncKeyActions() {
        const bool keys=canvas->motionMode() || inspectorKeys();
        const bool writable=s.atSource() && !stackLocked(s.project.doc.layers,s.target.row)
            && (!effectsOpen() || !s.propertyEffects().isEmpty());
        actions["Toggle property key"]->setEnabled(keys && writable);
        actions["Previous key"]->setEnabled(keys);
        actions["Next key"]->setEnabled(keys);
    }

    void syncInspectorTabs() {
        if (!layersTab) return;
        if (spacingTab) spacingTab->setChecked(pages->currentWidget()==spacing);
        if (onionTab) onionTab->setChecked(pages->currentWidget()==onions);
        if (sheetTab) sheetTab->setChecked(pages->currentWidget()==sheet);
        if (referenceTab) referenceTab->setChecked(pages->currentWidget()==references);
        textTool->setChecked(pages->currentWidget()==letters && !letters->revealing());
        pathTool->setChecked(pages->currentWidget()==paths);
        boneTool->setChecked(pages->currentWidget()==bones);
        meshTool->setChecked(pages->currentWidget()==meshPanel);
        liquifyTool->setChecked(pages->currentWidget()==liquid);
        transformButton->setChecked(pages->currentWidget()==transform);
        if (puppetTool) puppetTool->setChecked(pages->currentWidget()==puppet);
        if (activeInspector()==transform || activeInspector()==puppet || activeInspector()==parentPanel) {
            for (auto *tool : {pen,eraser,smudge,hand,picker,selectTool,wandTool,fill,figureTool}) tool->setChecked(false);
        }
        morphButton->setChecked(pages->currentWidget()==paths && paths->morphing());
        revealButton->setChecked(pages->currentWidget()==letters && letters->revealing());
        timeline->setRevealEditing(revealButton->isChecked() && !s.childTarget());
        layersTab->setEnabled(pages->currentIndex()!=0);
        transformTab->setChecked(pages->currentWidget()==transform);
        motionTab->setChecked(pages->currentWidget()==motion);
        maskTab->setChecked(pages->currentWidget()==masks);
        fxButton->setChecked(effectsOpen());
        if (pages->currentIndex()>0) drawer->setTitle(drawerTitle());
        colorTab->setChecked(pages->currentWidget()==inks);
        gradientTab->setChecked(pages->currentWidget()==gradients);
        guideTab->setChecked(pages->currentWidget()==aids && !aids->symmetryPage());
        symmetryTab->setChecked(pages->currentWidget()==aids && aids->symmetryPage());
        backgroundTab->setChecked(pages->currentWidget()==background);
    }

    void leaveInspector() {
        if (activeInspector()==parentPanel && parentingFromMotion) {
            setMotion(true);
            return;
        }
        prepare();
        if (canvas->motionMode()) setMotion(false);
        pages->setCurrentIndex(0);
        if (!profiles.current.timeline) tracks->hide();
        canvas->setFocus();
        refresh();
    }

    bool openInspector(QWidget *page) {
        if (!prepareChange()) return false;
        if (focusedView) toggleFocus();
        if (canvas->motionMode()) setMotion(false);
        if (canvas->editingRulers()) canvas->setRulerMode(false);
        canvas->cameraPreview=false;
        if (page!=liquid && page!=transform && page!=puppet) canvas->restArtwork=false;
        if (page==liquid || page==onions) canvas->tool=Tool::Pen;
        if (page==gradients || page==aids || (page==inks && canvas->tool!=Tool::Fill && canvas->tool!=Tool::Pen && canvas->tool!=Tool::Figure))
            canvas->tool=Tool::Pen;
        if (page==gradients || page==paths || page==letters || page==bones || page==meshPanel) {
            canvas->bypassEffects=false;
            canvas->tool=Tool::Pen;
        }
        dock->show();
        tracks->setVisible(profiles.current.timeline || page==sheet || page==onions || page==spacing || page==puppet);
        pages->setCurrentWidget(page);
        canvas->setFocus();
        return true;
    }

    void openReferences() {
        if (!openInspector(references)) return;
        closeTime();
        if (canvas->tool!=Tool::Pen && canvas->tool!=Tool::Eraser && canvas->tool!=Tool::Smudge && canvas->tool!=Tool::Fill && canvas->tool!=Tool::Figure)
            canvas->tool=Tool::Pen;
        references->open();
        refresh();
    }

    void openSheet() {
        if (!openInspector(sheet)) return;
        closeTime();
        if (canvas->tool!=Tool::Pen && canvas->tool!=Tool::Eraser && canvas->tool!=Tool::Smudge && canvas->tool!=Tool::Fill && canvas->tool!=Tool::Figure)
            canvas->tool=Tool::Pen;
        const auto rows=drawingTracks(s.project.doc);
        if (!rows.contains(s.target.row) && !rows.isEmpty()) s.select({rows.first(),s.target.frame});
        timeline->resetSelection();
        sheet->open(spacing->activePath());
        refresh();
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
    }

    void openOnions() {
        if (!openInspector(onions)) return;
        onions->open();
        refresh();
    }

    void createTimedDrawings(int index) {
        prepare();
        auto doc=s.project.doc;
        if (index<0 || index>=doc.spacing.paths.size()) return;
        const auto &p=doc.spacing.paths.at(index);
        if (p.points.isEmpty()) return;
        if (doc.layers.size()>=MaxLayers) {
            tip->setText("This scene already has 128 layers.");
            return;
        }
        // Snapshot the plan once. Revising a guide later must never retime,
        // clear or replace artwork that has already been painted.
        Layer row{doc.nextId++,QString("Timing %1 · Ink").arg(index+1),true,false,{}};
        for (int i=0;i<p.points.size();++i) {
            const int end=i+1<p.points.size()?p.points.at(i+1).frame:p.last+1;
            if (end>p.points[i].frame) row.drawings.append(doc.blankDrawing(p.points[i].frame,end));
        }
        doc.layers.prepend(std::move(row));
        const int initial=p.points.first().frame;
        QString error;
        if (!fitsStorage(doc,error) || !s.commit(std::move(doc),{0,initial,0})) {
            tip->setText(error.isEmpty()?"Unable to add these drawings. Try fewer points.":error);
            return;
        }
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        chooseTool(Tool::Pen);
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
        if (s.project.doc.spacing.paths[index].last>=s.project.doc.length)
            tip->setText("Some drawings are beyond the scene end. Adjust duration to include them in playback.");
    }

    void openSpacing(int path=-1,int point=-1) {
        if (!openInspector(spacing)) return;
        // Lay out the drawer before calculating the first guide hit or zoom.
        centralWidget()->layout()->activate();
        spacing->open(path,point);
        refresh();
    }

    void symmetrySettings() {
        if (!openInspector(aids)) return;
        aids->open(true);
        refresh();
    }

    void guides(bool fisheye=false) {
        if (!openInspector(aids)) return;
        aids->open(false,fisheye);
        refresh();
    }

    void openGradient(int shape=-1) {
        if (!openInspector(gradients)) return;
        gradients->open(shape);
        refresh();
    }

    static bool navigatorView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"navigator","navigator-rotate","navigator-fit","navigator-left"}.contains(view);
    }

    bool showNavigatorExample(QString view) {
        if (view.startsWith("compact-")) {resize(1060,700);view.remove(0,8);}
        if (QCoreApplication::arguments().contains("--check-project")) {
            setMotion(false);
            const auto rows=drawingTracks(s.project.doc);
            if (!rows.isEmpty()) select(rows.first(),s.target.frame);
            if (view=="navigator-left") {
                selectLayout("Left-handed");
                profiles.current.navigatorPosition={0.,0.};
            }
        }
        profiles.current.navigatorFolded=false;
        navigator->restore(profiles.current);
        showNavigator(true);
        canvas->resetView();
        if (view!="navigator-fit") {
            const auto size=s.project.doc.size;
            canvas->setViewScale(canvas->fitScale()*2.35);
            canvas->centerOnStage({size.width()*(view=="navigator-left" ? .5 : .614),size.height()*.46});
            if (view=="navigator-rotate") canvas->rotate(-24);
        }
        return true;
    }

    static bool workspaceView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"workspace","workspace-tools","workspace-left","workspace-drawing",
                           "shortcuts","shortcut-conflict"}.contains(view);
    }

    bool showWorkspaceExample(QString view) {
        if (view.startsWith("compact-")) {resize(1060,700);view.remove(0,8);}
        const bool sample=QCoreApplication::arguments().contains("--check-project");
        if (sample) {
            setMotion(false);
            const auto rows=drawingTracks(s.project.doc);
            if (!rows.isEmpty()) select(rows.first(),s.target.frame);
            if (view=="workspace-left") selectLayout("Left-handed");
            if (view=="workspace-drawing") selectLayout("Drawing");
        }
        if (view=="workspace-drawing") return true;
        openWorkspace(view.startsWith("shortcut"));
        if (view=="workspace-tools") settingsPanel->findChild<QPushButton *>("workspaceEditTools")->click();
        if (view.startsWith("shortcut")) {
            auto *category=settingsPanel->findChild<QComboBox *>("shortcutCategory");
            category->setCurrentText("Draw");
            if (view=="shortcut-conflict" && sample) {
                auto *record=settingsPanel->findChild<QPushButton *>("shortcutRecord");
                record->click();
                QKeyEvent e(QEvent::KeyPress,Qt::Key_E,Qt::NoModifier);
                QApplication::sendEvent(record,&e);
            }
        }
        return true;
    }

    static bool referenceView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"board","board-draw","board-color","board-empty"}.contains(view);
    }

    bool showReferenceExample(QString view) {
        const bool compact=view.startsWith("compact-");
        if (compact) {resize(1060,700);view.remove(0,8);}
        if (QCoreApplication::arguments().contains("--check-project")) {
            auto &boards=s.project.doc.references;
            if (view=="board-color" && boards.boards.size()>1) boards.active=1;
            if (view=="board-empty") boards={};
        }
        setMotion(false);
        const auto rows=drawingTracks(s.project.doc);
        if (!rows.isEmpty()) select(rows.first(),s.target.frame);
        openReferences();
        if (view=="board-draw") references->draw();
        timeline->setTrackLabelWidth(compact?164:192);
        const int height=compact?178:202;
        splitter->setSizes({splitter->height()-height,height});
        return true;
    }

    static bool sheetView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"sheet","sheet-range","sheet-onions","sheet-hold"}.contains(view);
    }

    bool showSheetExample(QString view) {
        const auto &doc=s.project.doc;
        if (drawingTracks(doc).isEmpty()) return false;
        const bool compact=view.startsWith("compact-");
        if (compact) {resize(1060,700);view.remove(0,8);}
        const auto rows=drawingTracks(doc);
        setMotion(false);
        select(rows.first(),s.target.frame);
        openSheet();
        timeline->setTrackLabelWidth(compact?164:192);
        const int height=compact?178:202;
        splitter->setSizes({splitter->height()-height,height});
        if (view=="sheet-range" && rows.size()>1) {
            sheet->selectCell(rows.at(1),0,false);
            sheet->selectCell(rows.at(1),std::min(13,doc.extent()-1),true);
        } else if (view=="sheet-onions" && doc.extent()>=18) {
            canvas->previous.opacity=.5;canvas->next.opacity=.5;
            sheet->pinFrame(4);sheet->pinFrame(17);
        } else if (view=="sheet-hold" && QCoreApplication::arguments().contains("--check-project")) {
            auto *grid=static_cast<ExposureGrid *>(sheet->findChild<QAbstractScrollArea *>("sheetGrid"));
            if (const auto *pose=s.drawing();pose && grid) {
                const auto cell=grid->cellRect(s.target.row,pose->end-1);
                const auto start=QPointF(cell.center().x(),cell.bottom()-1);
                const auto end=start+QPointF(0,cell.height()*2);
                QMouseEvent press(QEvent::MouseButtonPress,start,start,start,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                QMouseEvent move(QEvent::MouseMove,end,end,end,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(grid->viewport(),&press);
                QApplication::sendEvent(grid->viewport(),&move);
            }
        }
        return true;
    }

    static bool onionView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"onions","trace","assist","assist-pins","assist-path","assist-draw"}.contains(view);
    }

    bool showOnionExample(QString view) {
        const bool compact=view.startsWith("compact-");
        if (compact) {resize(1060,700);view.remove(0,8);}
        const auto &doc=s.project.doc;
        if (doc.layers.size()<2 || doc.spacing.paths.isEmpty()) return false;
        setMotion(false);
        select(0,s.target.frame);
        canvas->onions.layerId=doc.layers.at(1).id;
        canvas->previous.opacity=.73;canvas->next.opacity=.73;
        canvas->previous.color=QColor("#ff7569");canvas->next.color=QColor("#52d3f6");
        openOnions();
        timeline->setTrackLabelWidth(compact?180:200);
        const int height=compact?158:183;
        splitter->setSizes({splitter->height()-height,height});
        timeline->revealPlayhead();
        const auto &guide=doc.spacing.paths.first();
        const auto chart=[&](int f){return onionPathPosition(guide,f);};
        const auto bar=[this](const char *id){return onions->findChild<QPushButton *>(id);};
        if (view!="onions") {
            onions->pin(4);onions->pin(17);
            if (view=="trace") {
                bar("onionShift")->click();
                onions->findChild<QDoubleSpinBox *>("onionAngle")->setValue(12);
                onions->findChild<QDoubleSpinBox *>("onionX")->setValue(110);
            } else {
                bar("onionAssist")->click();
                if (view=="assist-pins") bar("onionTwo")->click();
                if (view=="assist-path" || view=="assist-draw") {
                    auto *p=onions->findChild<QComboBox *>("onionPath");
                    p->setCurrentIndex(1);p->activated(1);
                    if (view=="assist-draw") bar("onionDraw")->click();
                } else {
                    for (int f:{4,17}) if (auto a=chart(f)) {
                        mouse(QEvent::MouseButtonPress,*a);mouse(QEvent::MouseButtonRelease,*a);
                        if (view=="assist-pins") {
                            auto b=*a+QPointF(92,f==4?-25:19);
                            mouse(QEvent::MouseButtonPress,b);mouse(QEvent::MouseButtonRelease,b);
                        }
                    }
                    if (view=="assist-pins") bar("onionAlign")->click();
                    else if (auto target=chart(s.target.frame)) {
                        mouse(QEvent::MouseButtonPress,*target);mouse(QEvent::MouseButtonRelease,*target);
                    }
                }
            }
        }
        refresh();
        return true;
    }

    static bool spacingView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"spacing","spacing-ink","spacing-new"}.contains(view);
    }

    bool showSpacingExample(QString view) {
        const bool compact=view.startsWith("compact-");
        if (compact) {resize(1060,700);view.remove(0,8);}
        setMotion(false);
        select(0,s.target.frame);
        openSpacing();
        if (view=="spacing-ink") chooseTool(Tool::Pen);
        if (view=="spacing-new") spacing->findChild<QPushButton *>("spacingNew")->click();
        timeline->setTrackLabelWidth(compact?182:201);
        const int height=compact?164:192;
        splitter->setSizes({splitter->height()-height,height});
        timeline->revealPlayhead();
        refresh();
        return true;
    }

    static bool tracksView(QString view) {
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"tracks","layers","layer-search","timing-loop","track-rename","duration","frame-rate","key-tracks"}.contains(view);
    }

    bool showTracksExample(QString view) {
        const bool compact=view.startsWith("compact-");
        if (compact) {resize(1060,700);view.remove(0,8);}
        const auto &doc=s.project.doc;
        setMotion(false);
        pages->setCurrentIndex(0);
        dock->show();
        tracks->show();
        int row=0;
        for (int i=0;i<doc.layers.size();++i) {
            const auto &layer=doc.layers[i];
            const bool match=view=="layers" ? layer.opacity<1 && layer.stack.blend!=Blend::Normal :
                                               layer.name.contains("Scarf");
            if (match && !stackHidden(doc.layers,i)) {row=i;break;}
        }
        select(row,s.target.frame);
        if (view=="key-tracks") {
            selectMotionTrack(s.target.frame);
            setMotion(true);
        }
        const int h=compact?196:264;
        splitter->setSizes({splitter->height()-h,h});
        timeline->setTrackLabelWidth(compact?178:210);
        if (view!="layers") loop={std::max(0,s.target.frame-14),std::min(doc.length-1,s.target.frame+14),false};
        refresh();
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
        if (view=="layer-search") {
            actions["Find layer"]->trigger();
            layers->findChild<QLineEdit *>("layerSearch")->setText(doc.layers[row].name.section(' ',0,0));
        } else if (view=="timing-loop") beginTime(TimeMode::Loop);
        else if (view=="duration") beginTime(TimeMode::Duration);
        else if (view=="frame-rate") {
            rate->click();
            timeInputs->findChild<QSpinBox *>("timelineFrame")->setValue(doc.fps==12 ? 24 : 12);
        }
        else if (view=="track-rename") timeline->renameLayer(row);
        return true;
    }

    static bool studioView(QString view) {
        if (navigatorView(view) || workspaceView(view) || referenceView(view) || sheetView(view) || onionView(view) || spacingView(view) || tracksView(view)) return true;
        if (view.startsWith("compact-")) view.remove(0,8);
        return QStringList{"paths","morph","title","reveal","setup","rig","ik","bind","mesh","transform"}.contains(view);
    }

    bool showStudioExample(QString view) {
        if (navigatorView(view)) return showNavigatorExample(view);
        if (workspaceView(view)) return showWorkspaceExample(view);
        if (referenceView(view)) return showReferenceExample(view);
        if (sheetView(view)) return showSheetExample(view);
        if (onionView(view)) return showOnionExample(view);
        if (spacingView(view)) return showSpacingExample(view);
        if (tracksView(view)) return showTracksExample(view);
        if (view.startsWith("compact-")) {resize(1060,700);view.remove(0,8);}
        const auto &doc=s.project.doc;
        if (view=="transform") {
            setMotion(false);
            for (int i=0;i<doc.layers.size();++i) {
                const auto &row=doc.layers[i];
                const auto *drawing=row.at(s.target.frame);
                if (!drawing || drawing->artwork.isEmpty() || drawing->artwork.first().pixels.tiles.isEmpty() ||
                    !stackVisible(doc.layers,i) || stackLocked(doc.layers,i) || stackHidden(doc.layers,i)) continue;
                select(i,s.target.frame);
                if (!actions["Transform pixels…"]->isEnabled()) continue;
                actions["Transform pixels…"]->trigger();
                if (transform->active()) return true;
            }
            return false;
        }
        const bool rigView=view=="setup" || view=="rig" || view=="ik" || view=="bind" || view=="mesh";
        int chosen=-1;
        for (int i=0;i<doc.layers.size();++i) {
            const auto &layer=doc.layers[i];
            if (!stackVisible(doc.layers,i) || stackHidden(doc.layers,i) || stackLocked(doc.layers,i)) continue;
            if (rigView) {
                if (view=="mesh" ? !layer.mesh : !layer.skeleton) continue;
            } else if (view=="morph") {
                if (layer.morph.isEmpty()) continue;
            } else if (view=="title") {
                if (layer.title && (chosen<0 || layer.title->size>doc.layers[chosen].title->size)) chosen=i;
                continue;
            } else if (!layer.vectorArt || layer.vectorArt->shapes.isEmpty() ||
                       (view=="reveal" && layer.reveal.duration<2)) continue;
            if (chosen<0) chosen=i;
            if (view=="paths" && layer.reveal.duration<2) continue;
            chosen=i;
            break;
        }
        if (chosen<0) return false;
        select(chosen,s.target.frame);
        if (rigView) rig(view=="setup" ? RigPage::Setup : view=="bind" ? RigPage::Bind :
                         view=="ik" ? RigPage::IK : RigPage::Animate,view=="mesh");
        else graphic(view=="morph" ? GraphicEdit::Morph :
                     view=="reveal" ? GraphicEdit::Reveal : GraphicEdit::Edit);
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
        return editingStudio();
    }

    void showGradientExample() {
        // Prefer a visible multistop gradient large enough to drag at fit zoom.
        const auto &doc=s.project.doc;
        int chosen=-1,path=-1;
        double best=0;
        const QRectF page({},doc.size);
        for (int row=0;row<doc.layers.size();++row) {
            const auto &layer=doc.layers.at(row);
            if (!layer.vectorArt || stackHidden(doc.layers,row) || stackLocked(doc.layers,row)
                || !stackVisible(doc.layers,row) || layer.reveal.at(s.target.frame)<=0) continue;
            const auto matrix=worldTransform(doc,doc.size,row,s.target.frame);
            const auto &shapes=layer.vectorArt->shapes;
            for (int i=0;i<shapes.size();++i) {
                const auto &g=shapes[i].gradient;
                if (!g) continue;
                const QLineF line(matrix.map(g->start),matrix.map(g->end));
                if (!page.contains(line.p1()) || !page.contains(line.p2())) continue;
                const auto score=std::min(line.length(),page.height()*.4)*(g->stops.isEmpty()?1.:3.);
                if (score>best) {best=score;chosen=row;path=i;}
            }
        }
        if (chosen>=0) select(chosen,s.target.frame);
        openGradient(path);
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
    }

    void addGradientLayer() {
        prepare();
        const auto page=s.project.doc.size;
        Layer layer{0,"Gradient",true,false,{}};
        VectorShape shape;
        shape.path.addRect(QRectF({},page));
        shape.fill=canvas->color;
        shape.stroke=Qt::transparent;
        Gradient g;
        g.start={page.width()*.18,page.height()*.5};
        g.end={page.width()*.82,page.height()*.5};
        g.first=canvas->color;
        g.last=canvas->secondary;
        shape.gradient=g;
        layer.vectorArt=VectorArt{{shape}};
        QString error;
        const bool created=s.artworkScope?s.addArtworkContent(layer):putGraphic(s,std::move(layer),false,error);
        if (!created) {
            tip->setText(error.isEmpty()?"Could not add this gradient layer.":error);
            return;
        }
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        gradients->open(0);
        refresh();
        timeline->revealSelectedRow();
    }

    void connectInspectors() {
        transform->actionViewport=[this] {
            auto area=canvas->rect();
            if (!drawer->isVisible()) return area;
            const QRect overlay(canvas->mapFromGlobal(drawer->mapToGlobal(QPoint())),drawer->size());
            if (area.intersects(overlay)) {
                if (overlay.left()<=0) area.setLeft(overlay.right()+1);
                else area.setRight(overlay.left()-1);
            }
            return area;
        };
        for (CanvasInspector *tool:QList<CanvasInspector *>{puppet,letters,bones,paths,gradients})
            tool->actionViewport=transform->actionViewport;
        references->setActionViewport(transform->actionViewport);
        transform->historyChanged=[this]{syncHistory();};
        transform->reopen=[this]{transformPixelsOnCanvas();};
        transform->animate=[this]{setMotion(true);};
        puppet->historyChanged=[this]{syncHistory();};
        puppet->chooseArtwork=[this](int index){
            if (!puppet->animating() || !s.drawing() || index<0 ||
                index>=s.drawing()->artwork.size() || index==s.target.art) return;
            prepare();
            timeline->resetSelection();
            layers->clearSelection();
            s.select({s.target.row,s.target.frame,index});
            refresh();
            canvas->setFocus();
        };
        puppet->modeChanged=[this]{refresh();};
        puppet->focusChanged=[this]{syncPinTimeline();};
        puppet->canvasPressed=[this]{timeline->resetSelection();};
        puppet->autoKeyChanged=[this](bool on){
            canvas->autoKey=on;
            motion->setAutoKey(on);
            live->setAutoKey(on);
        };
        timeline->puppetPropertySelected=[this](int pin,int channel){
            if (puppet->animating()) puppet->focusProperty(pin,channel);
        };
        for (CanvasInspector *panel:std::array<CanvasInspector *,14>{gradients,aids,background,letters,bones,meshPanel,paths,liquid,spacing,onions,sheet,transform,puppet,parentPanel}) {
            pages->addWidget(panel);
            panel->prepare=[this] {
                // A widget may already own the first sample of a gesture.
                // Pause and preserve the visible frame without cancelling it.
                stop();scene();timeline->resetSelection();
                canvas->cameraPreview=false;
                actions["Camera preview"]->setChecked(false);
                throughCamera->setChecked(false);
            };
            panel->closeRequested=[this]{leaveInspector();};
            panel->seek=[this](int frame){
                seek(std::clamp(frame,0,s.project.doc.extent()-1));
                timeline->revealPlayhead();
            };
            panel->notice=[this](QString message){tip->setText(message);};
            panel->chooseRow=[this](int row){
                timeline->resetSelection();
                select(row,s.target.frame);
                timeline->revealSelectedRow();
            };
            panel->pick=[this,panel](auto receive) {
                panel->prepare();
                canvas->sampleForInspector(std::move(receive));
                canvas->update();
            };
            panel->preview=[this,panel](const Document *draft){
                if (activeInspector()!=panel) return;
                canvas->previewInspector(draft);
                if (!draft) {
                    syncInspectorTabs();
                    if (panel==paths) syncKeyActions();
                    pen->setChecked(panel->allowsDrawing() && canvas->tool==Tool::Pen && !canvas->editingRulers());
                    canvas->updateCursor();
                }
            };
            panel->commit=[this,panel](Document next){
                if (activeInspector()!=panel) return false;
                if (panel==liquid && (!s.artwork() || !s.blocked().isEmpty())) return false;
                if ((panel==gradients || panel==letters || panel==paths || panel==meshPanel) &&
                    (!s.atSource() || stackLocked(s.project.doc.layers,s.target.row))) {
                    tip->setText("Choose an unlocked layer at its source frame.");
                    return false;
                }
                QString error;
                const auto typing=panel==letters ? letters->continueTypingFrom() : 0;
                if (!fitsStorage(next,error) || !s.commit(std::move(next),s.target,{},typing)) {
                    tip->setText(error.isEmpty()?"The project could not accept this edit.":error);
                    return false;
                }
                refresh();
                return true;
            };
        }
        sheet->shortcut=[this](const QKeySequence &key,bool execute){
            for (const auto &[id,edit]:std::array<std::pair<const char *,ExposureEdit>,4>{{
                {"Add drawing",ExposureEdit::Add},{"Split hold",ExposureEdit::Split},
                {"Duplicate drawing",ExposureEdit::Duplicate},{"Delete drawing",ExposureEdit::Delete}}}) {
                if (!actions[id]->shortcuts().contains(key)) continue;
                if (execute) sheet->handleEdit(edit);
                return true;
            }
            if (key==QKeySequence(Qt::Key_Delete) && actions["Delete drawing"]->shortcut()==QKeySequence(Qt::Key_Backspace)) {
                for (auto *a:actions) if (a->isEnabled() && a->shortcuts().contains(key)) return false;
                if (execute) sheet->handleEdit(ExposureEdit::Delete);
                return true;
            }
            return false;
        };
        sheet->navigate=[this](int row,int frame){
            if (activeInspector()!=sheet) return;
            timeline->resetSelection();
            layers->clearSelection();
            select(row,frame);
            timeline->revealPlayhead();
            timeline->revealSelectedRow();
        };
        sheet->prepare=[this]{
            prepare();
            canvas->cameraPreview=false;
            timeline->resetSelection();
        };
        sheet->publish=[this](Document next,int row,int frame){
            if (activeInspector()!=sheet || s.target.row!=row) return false;
            QString error;
            const int old=s.project.doc.length;
            if (!fitsStorage(next,error) || !s.commit(std::move(next),{row,frame,s.target.art})) {
                tip->setText(error.isEmpty()?"The timing edit could not be applied.":error);
                return false;
            }
            if (old!=s.project.doc.length && loop.last==old-1) loop.last=s.project.doc.length-1;
            layers->clearSelection();
            refresh();
            timeline->revealPlayhead();
            return true;
        };
        sheet->focusPath=[this](int path){timeline->setSpacingFocus(path,false);};
        sheet->pinFrame=[this](int f){
            if (activeInspector()!=sheet) return;
            prepare();
            // Establish the current source even when the onion panel has
            // never opened. Otherwise its first sync would clear this pin.
            canvas->onion=true;
            onions->syncView();
            onions->pin(f);
            refresh();
        };
        onions->framesChanged=[this](const QVector<int> &before,const QVector<int> &after){
            timeline->setOnionFrames(before,after,canvas->previous.color,canvas->next.color,
                canvas->onions.before.pinned>=0,canvas->onions.after.pinned>=0);
        };
        onions->controlsChanged=[this]{
            auto &l=profiles.current;
            if (preferences && (l.wrapOnions!=canvas->onions.wrap || l.linkOnions!=canvas->onions.linked)) {
                l.wrapOnions=canvas->onions.wrap;
                l.linkOnions=canvas->onions.linked;
                saveWorkspace();
            }
            onion->setChecked(canvas->onion);
            pen->setChecked(canvas->tool==Tool::Pen && onions->allowsDrawing());
        };
        onions->closeRequested=[this]{chooseTool(Tool::Pen);};
        timeline->pinOnion=[this](int f){
            if (activeInspector()==sheet && dock->isVisible()) {sheet->pinFrame(f);return;}
            if (activeInspector()!=onions || !dock->isVisible()) openOnions();
            onions->pin(f);
        };
        spacing->attach(canvas);
        spacing->repaintCanvas=[this]{canvas->update();};
        spacing->focusPath=[this](int path){timeline->setSpacingFocus(path,activeInspector()==spacing);};
        spacing->createDrawings=[this](int index){createTimedDrawings(index);};
        spacing->closeRequested=[this]{chooseTool(Tool::Pen);};
        timeline->openSpacing=[this](int path,int point){openSpacing(path,point);};
        parentPanel->applied=[this]{finishParentEdit();};
        liquid->selectionMask=[this]{return canvas->selectionMask();};
        liquid->editingRest=[this]{return canvas->restArtwork;};
        liquid->canEditAt=[this](QPointF point){return canvas->canEditPixels(point);};
        liquid->artworkTransform=[this]{return canvas->artworkTransform();};
        liquid->repaintCanvas=[this]{if (activeInspector()==liquid) canvas->update();};
        background->backdropChanged=[this](int choice){canvas->previewBackdrop=choice;canvas->update();};
        letters->history=[this](bool back){history(back);};
        paths->gradientRequested=[this](int shape){openGradient(shape);};
        paths->propertyRequested=letters->propertyRequested=[this](QString name){
            if (properties->isHidden()) actions["Property keyframes"]->trigger();
            properties->sync();
            properties->findChild<QComboBox *>("propertyTarget")->setCurrentText(name);
        };
        gradients->setLibrary(inks);
        gradients->createLayer=[this]{addGradientLayer();};
        inks->applyGradient=[this](const Gradient &g,bool pair){
            const auto &row=s.graphicRow();
            if (!row.vectorArt || row.vectorArt->shapes.isEmpty() || !openInspector(gradients)) {
                tip->setText("Choose a vector path to apply a gradient.");
                return;
            }
            gradients->open();
            if (!gradients->useGradient(g,pair)) tip->setText("Choose a visible, unlocked vector path.");
            refresh();
        };
        pages->addWidget(references);
        references->changed=[this]{refresh();};
        references->closeRequested=[this]{leaveInspector();};
        onions->flipChanged=[this]{
            references->sync(preview->isChecked());
            if (navigator) navigator->sync(true);
        };
        pages->addWidget(inks);
        drawer->usePageClose(live,"fxClose");
        drawer->usePageClose(bones,"rigClose");
        drawer->usePageClose(meshPanel,"meshClose");
        drawer->usePageClose(inks,"colorClose");
        drawer->usePageClose(gradients,"gradientClose");
        drawer->usePageClose(background,"backgroundClose");
        drawer->usePageClose(aids,"guidesClose");
        drawer->usePageClose(letters,"titleClose");
        drawer->usePageClose(paths,"pathsClose");
        drawer->usePageClose(liquid,"liquifyClose");
        inks->closeRequested=[this]{leaveInspector();};
        inks->pickRequested=[this]{
            prepare();
            canvas->cameraPreview=false;
            canvas->sampleForInspector([this,second=inks->secondarySelected()](QColor c){
                if (c.isValid()) (second ? canvas->pickedSecondary : canvas->picked)(c);
            });
        };
        connect(pages,&QStackedWidget::currentChanged,this,[this]{
            if (pages->currentIndex()!=0) layers->cancel();
            canvas->drawingWithDrawer=false;
            canvas->setInspector(activeInspector());
            spacing->showBar(activeInspector()==spacing && !canvas->playing && !canvas->cameraPreview);
            // A live tool owns both Undo and Redo until its drawer closes.
            // Transform previews have a private pose stack until Apply.
            s.endToolHistory();
            beginDrawerHistory();
            if (activeInspector()!=liquid) liquid->closeTool();
            if (activeInspector()!=transform) transform->closeTool();
            if (activeInspector()!=puppet) puppet->closeTool();
            syncPinTimeline();
            if (activeInspector()!=parentPanel) parentPanel->closeTool();
            syncHistory();
            syncInspectorTabs();
            placeDrawer();
        });
    }

    void toggleMasks() {
        if (pages->currentWidget()==masks) {leaveInspector();return;}
        if (!openInspector(masks)) return;
        refresh();
    }

    QString drawerTitle() const {
        auto *page=pages->currentWidget();
        if (page==motion) return "Motion";
        if (page==poses) return "Poses";
        if (page==masks) return "Masks";
        if (page==bones) return "Bones";
        if (page==meshPanel) return "Mesh";
        if (page==live) return "Effects";
        if (page==transform) return "Transform";
        if (page==puppet) return "Puppet Warp";
        if (page==parentPanel) return "Hierarchy";
        if (page==liquid) return "Liquify";
        if (page==onions) return "Onion skin";
        if (page==spacing) return "Timing and spacing";
        if (page==sheet) return "Exposure sheet";
        if (page==references) return "References";
        if (page==letters) return letters->revealing() ? "Reveal" : "Text";
        if (page==paths) return paths->morphing() ? "Morph" : "Paths";
        if (page==gradients) return "Gradient";
        if (page==inks) return "Color";
        if (page==aids) return aids->symmetryPage() ? "Symmetry" : "Drawing guides";
        return "Background";
    }

    void placeDrawer() {
        if (atHome()) return;
        if (!dockBody || !stageRow || !centralWidget() || !isVisible()) return;
        const bool left=dockWidgetArea(dock)==Qt::LeftDockWidgetArea;
        const auto direction=left ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight;
        dockBody->setDirection(direction);
        setPenSide(this,left);
        if (selectionActions) static_cast<QHBoxLayout *>(selectionActions->layout())->setDirection(direction);
        if (handBar) static_cast<QHBoxLayout *>(handBar->layout())->setDirection(direction);
        const bool open=pages->currentIndex()>0 && dock->isVisible() && !focusedView;
        // Reserve space for manipulation handles even in a temporary drawer.
        const int available=centralWidget()->width()-(rail->isHidden() ? 0 : rail->width());
        const int w=std::clamp(available/3,300,334);
        const bool sameEdge=!rail->isHidden() && (left!=profiles.current.toolsRight);
        const int inset=open && (drawer->pinned() || sameEdge || activeInspector()==spacing || activeInspector()==transform || activeInspector()==meshPanel || activeInspector()==puppet || pages->currentWidget()==motion) ?
                        std::min(w,std::max(0,available-canvas->minimumWidth())) : 0;
        const QMargins margins(left?inset:0,0,left?0:inset,0);
        if (margins!=stageRow->contentsMargins()) stageRow->setContentsMargins(margins);
        if (open) {
            const int x=centralWidget()->x()+(left ? 0 : centralWidget()->width()-w);
            const int y=canvas->mapTo(this,QPoint()).y();
            drawer->setGeometry(x,y,w,canvas->height());
            drawer->setTitle(drawerTitle());
            syncDrawerTarget();
            drawer->raise();
            if (settingsPanel && settingsPanel->isVisible()) settingsPanel->raise();
        }
        drawer->setVisible(open);
    }

    void inspectorTabs() {
        auto *tabs=new QWidget;
        tabs->setObjectName("inspectorTabs");
        tabs->setAttribute(Qt::WA_StyledBackground);
        tabs->setFixedWidth(42);
        tabs->setStyleSheet(ui::style("QWidget#inspectorTabs{background:@bg;border-left:1px solid @line;border-right:1px solid @line;}"));
        auto *row=new QVBoxLayout(tabs);
        row->setContentsMargins(4,6,4,6);
        row->setSpacing(3);
        auto tab=[this,row](QString action,Glyph glyph,QString name) {
            auto *a=actions[action];
            auto *b=button(row,{},withKey(action,action));
            iconButton(b,glyph,withKey(action,action),34);
            b->setIconSize({21,21});
            b->setProperty("commandId",action);
            b->setObjectName(name);
            b->setCheckable(true);
            b->setEnabled(a->isEnabled());
            connect(a,&QAction::enabledChanged,b,&QWidget::setEnabled);
            connect(b,&QPushButton::clicked,this,[this,b,a](bool on){
                // Clicking the active tab closes the drawer, including tabs
                // whose menu commands normally switch sub-tools or add content.
                if (!on && b->objectName()=="inspectorTransform" && activeInspector()==transform)
                    transformPixelsOnCanvas();
                else if (!on) leaveInspector();
                else a->trigger();
                syncInspectorTabs();
                if (b==fxButton) b->setChecked(effectsOpen());
            });
            return b;
        };
        auto divider=[row] {
            auto *line=new QWidget;
            line->setFixedHeight(1);
            line->setStyleSheet(ui::style("background:@line;"));
            row->addSpacing(2);row->addWidget(line);row->addSpacing(2);
        };
        transformTab=tab("Transform pixels…",Glyph::Transform,"inspectorTransform");
        transformTab->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(transformTab,&QPushButton::customContextMenuRequested,this,[this](QPoint pos){
            QMenu menu;
            for (auto id:{"Transform pixels…","Puppet Warp…","Liquify…"}) menu.addAction(actions[id]);
            menu.exec(transformTab->mapToGlobal(pos));
        });
        boneTool=tab("Set up bones…",Glyph::Bones,"boneTool");
        boneTool->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(boneTool,&QPushButton::customContextMenuRequested,this,[this](QPoint pos){
            QMenu menu;
            for (const auto &key : {"Set up bones…","Animate bones…","IK targets…","Bind artwork…","Mesh deformation…","Show bones","Edit rest artwork"})
                menu.addAction(actions[key]);
            menu.exec(boneTool->mapToGlobal(pos));
        });
        fxButton=tab("Layer effects…",Glyph::Effects,"liveFxButton");
        puppetTool=tab("Puppet Warp…",Glyph::Pin,"puppetTool");
        fxButton->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(fxButton,&QPushButton::customContextMenuRequested,this,[this](QPoint pos){
            QMenu menu;
            menu.addAction(actions["Bypass effects preview"]);
            menu.addAction(actions["Rasterize effects"]);
            menu.addAction(actions["Bake frame to pixels"]);
            menu.exec(fxButton->mapToGlobal(pos));
        });
        motionTab=tab("Motion mode",Glyph::Motion,"inspectorMotion");
        maskTab=button(row,{},"Masks",[this]{toggleMasks();});
        maskTab->setObjectName("inspectorMasks");
        maskTab->setCheckable(true);
        iconButton(maskTab,Glyph::Mask,"Masks and clipping",34);
        maskTab->setIconSize({21,21});
        divider();
        colorTab=tab("Color studio…",Glyph::Colors,"inspectorColor");
        gradientTab=tab("Gradient…",Glyph::Gradient,"inspectorGradient");
        backgroundTab=tab("Background color…",Glyph::Background,"inspectorBackground");
        referenceTab=tab("Reference boards",Glyph::References,"inspectorReferences");
        divider();
        guideTab=tab("Drawing guides…",Glyph::Grid,"inspectorGuides");
        symmetryTab=tab("Symmetry…",Glyph::Symmetry,"inspectorSymmetry");
        spacingTab=tab("Timing and spacing",Glyph::Spacing,"inspectorSpacing");
        onionTab=tab("Onion settings…",Glyph::Onion,"inspectorOnion");
        sheetTab=tab("Exposure sheet",Glyph::Sheet,"inspectorSheet");
        row->addStretch();
        layersTab=button(row,{},"Drawing tools and layers",[this]{if (resolveTransform()) leaveInspector();});
        layersTab->setObjectName("inspectorLayers");
        iconButton(layersTab,Glyph::Layers,"Return to drawing and layers",34);
        dockBody->addWidget(tabs);
    }

    void addMedia(bool recording,QString path={}) {
        if (!prepareChange()) return;
        const int before=s.project.doc.length;
        if (recording ? recordDialog(this,s) : videoDialog(this,s,path)) {
            if (before!=s.project.doc.length) loop={0,s.project.doc.length-1,loop.returnToStart,loop.mode};
            canvas->clearSelection();
            timeline->resetSelection();
            layers->clearSelection();
            refresh();
            timeline->revealPlayhead();
        }
    }

    void mediaFlag(bool guide) {
        if (!prepareChange()) return;
        auto next=s.project.doc;
        auto &row=next.layers[s.target.row];
        if (stackLocked(next.layers,s.target.row)) return alert("Unlock the layer before changing playback.");
        if (guide) row.referenceOnly=!row.referenceOnly;
        else row.audioMuted=!row.audioMuted;
        if (!s.commit(std::move(next),s.target)) alert("Could not change the layer settings.");
        refresh();
    }

    void audioEdit(bool add,int preferred=-1) {
        if (!prepareChange()) return;
        auto next = s.project.doc;
        const int frame = s.target.frame;
        if (add ? importSound(this, next, frame) : editSound(this, next, frame,preferred)) {
            QString error;
            if (!fitsStorage(next, error)) return alert(error);
            if (!s.commit(std::move(next), s.target)) alert("Could not apply the audio edits.");
        }
        refresh();
    }

    void importFrames() {
        if (!prepareChange()) return;
        auto next = s.project.doc;
        if (importSequence(this, next, s.target.frame)) {
            const int oldLength = s.project.doc.length;
            if (!s.commit(std::move(next), {0, s.target.frame, 0})) alert("Could not import this sequence.");
            if (oldLength != s.project.doc.length) {
                loop = {0,s.project.doc.length-1,loop.returnToStart,loop.mode};
                timeline->resetSelection();
                layers->clearSelection();
                canvas->clearSelection();
            }
        }
        refresh();
    }

    bool editableLayer(bool row) const {
        if (!s.atSource() || s.row().special() || s.row().stack.group || stackLocked(s.project.doc.layers,s.target.row)) return false;
        return row || (s.artwork() && !s.artwork()->stack.group && !s.artwork()->special() &&
                       !stackLocked(s.drawing()->artwork,s.target.art));
    }

    void toggleAlpha(bool row) {
        if (!prepareChange()) return;
        if (!editableLayer(row)) return;
        auto next = s.project.doc;
        auto &layer = next.layers[s.target.row];
        auto &value = row ? layer.alphaLocked :
            layer.drawings[layer.indexAt(s.target.frame)].artwork[s.target.art].alphaLocked;
        value = !value;
        s.commit(std::move(next), s.target);
        refresh();
    }

    void resetCanvasView() {
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        canvas->cameraPreview=false;
        canvas->resetView();
        canvas->setFocus();
    }

    void extendCanvas(bool crop=false) {
        if (!prepareChange()) return;
        if (inSource()) return;
        const auto extra=chooseCanvasExtension(this,s.project.doc,s.target.frame,crop);
        if (!extra) return;
        auto next=s.project.doc;
        QString error;
        if (!(crop ? cropCanvas(next,*extra,error) : expandCanvas(next,*extra,error))) return alert(error);
        if (!s.commit(std::move(next),s.target)) return alert("Could not resize this canvas.");
        resetCanvasView();
        refresh();
    }

    void selectCamera() {
        if (!prepareChange()) return;
        const auto &doc = s.project.doc;
        int row = doc.cameraRow();
        if (row<0) {
            if (doc.layers.size()>=MaxLayers) return alert("Make space for a camera layer first.");
            auto next = doc;
            Layer camera{next.nextId++,"Camera",true,false,{}};
            camera.camera = true;
            next.layers.prepend(camera);
            QString error;
            if (!fitsStorage(next,error)) return alert(error);
            if (!s.commit(std::move(next),{0,s.target.frame,0})) return;
            row = 0;
        }
        canvas->cameraPreview = false;
        if (focusedView) toggleFocus();
        dock->show();
        tracks->show();
        timeline->resetSelection();
        layers->clearSelection();
        s.select({row,s.target.frame,0});
        setMotion(true);
        pages->setCurrentWidget(motion);
        motion->setProperty(PositionX);
        timeline->setProperty(PositionX);
        canvas->setFocus();
        refresh();
    }

    void resetParallaxOrigin() {
        if (!prepareChange()) return;
        auto next=s.project.doc;
        const int frame=s.target.frame;
        if (next.cameraRow()<0) return;
        QStringList impacted;
        int changed=0;
        for (int i=0;i<next.layers.size();++i) {
            if (stackLocked(next.layers,i)) continue;
            const int local=layerFrame(next,i,frame);
            auto reset=[&](Effects &effects,const QString &target) {
              const int prior=changed;
              for (auto &fx:effects) {
                if (fx.type!=Fx::Parallax) continue;
                auto &track=fx.params[1];
                if (track.keys.isEmpty()) {
                    if (track.base==frame+1) continue;
                    track.base=frame+1;
                } else {
                    if (local<0 || fx.value(1,local)==frame+1) continue;
                    // Preserve authored origins and group time mappings.
                    auto key=track.keys.value(local,Key{0,Ease::Hold});
                    key.value=frame+1;
                    track.keys.insert(local,key);
                }
                ++changed;
              }
              if (changed!=prior) impacted.append(target);
            };
            auto &row=next.layers[i];
            reset(row.effects,row.name);
            const int exposure=row.indexAt(local);
            if (exposure>=0) {
                auto &parts=row.drawings[exposure].artwork;
                for (int part=0;part<parts.size();++part)
                    if (!stackLocked(parts,part)) reset(parts[part].effects,row.name+" / "+parts[part].name);
            }
        }
        if (!changed) {tip->setText("No unlocked parallax origins to change at this frame.");return;}
        QString error;
        if (!next.valid() || !fitsStorage(next,error)) return alert(error.isEmpty() ? "Too many effect keys." : error);
        // Scrub the exact proposed composite. Don't move the timeline or
        // temporarily install the proposed origins for comparison.
        const auto version=s.version;
        QMenu menu(this);
        menu.setObjectName("parallaxReview");
        auto *preview=new QWidgetAction(&menu);
        auto *panel=new QWidget;
        auto *layout=new QVBoxLayout(panel);
        layout->addWidget(new QLabel(QString("Set %1 unlocked origins at frame %2").arg(changed).arg(frame+1)));
        auto *names=new QListWidget;
        names->addItems(impacted);
        names->setMaximumHeight(88);
        names->setSelectionMode(QAbstractItemView::NoSelection);
        layout->addWidget(names);
        auto *caption=new QLabel;
        auto *compare=new QLabel;
        auto *scrub=new QSlider(Qt::Horizontal);
        scrub->setAccessibleName("Preview camera pan");
        scrub->setRange(0,next.extent()-1);
        scrub->setValue(frame);
        scrub->setTracking(false);
        auto showAt=[&](int f) {
            const QSize size=next.outputSize().scaled(184,138,Qt::KeepAspectRatio).expandedTo({1,1});
            QPixmap pair(2*size.width()+4,size.height());
            pair.fill(QColor("#24262a"));
            QPainter painter(&pair);
            painter.drawImage(0,0,s.project.doc.imageAtSize(f,size));
            painter.drawImage(size.width()+4,0,next.imageAtSize(f,size));
            painter.end();
            caption->setText(QString("Camera · frame %1     Before  /  After").arg(f+1));
            compare->setPixmap(pair);
        };
        layout->addWidget(caption);
        layout->addWidget(compare);
        layout->addWidget(scrub);
        connect(scrub,&QSlider::valueChanged,&menu,showAt);
        showAt(frame);
        preview->setDefaultWidget(panel);
        menu.addAction(preview);
        auto *cancel=menu.addAction("Cancel");
        auto *apply=menu.addAction("Set all listed origins");
        menu.setDefaultAction(cancel);
        if (menu.exec(QCursor::pos())!=apply || s.version!=version || s.target.frame!=frame) return;
        if (!s.commit(std::move(next),s.target)) return;
        refresh();
        tip->setText(QString("Set %1 parallax origin(s) at frame %2.").arg(changed).arg(frame+1));
    }

    void toggleGuide() {
        if (!prepareChange()) return;
        const int camera = s.project.doc.cameraRow();
        if (camera>=0) rowToggle(camera,false);
    }

    void removeCamera() {
        if (!prepareChange()) return;
        const auto row = s.project.doc.cameraRow();
        if (row<0 || s.project.doc.layers[row].locked) return;
        auto next = s.project.doc;
        next.layers.removeAt(row);
        const int target = s.target.row==row ? 0 : s.target.row-int(s.target.row>row);
        timeline->resetSelection();
        layers->clearSelection();
        s.commit(std::move(next),{target,s.target.frame,s.target.art});
        refresh();
    }

    void previewCamera() {
        if (!prepareChange()) return;
        if (s.project.doc.cameraRow()<0 && !s.project.doc.expanded()) return;
        canvas->cameraPreview = !canvas->cameraPreview;
        canvas->setFocus();
        refresh();
    }

    bool inSource() const { return !parents.empty(); }
    bool editingMarkers() const {
        return markersRequested || (inSource() && s.row().instance.source.isEmpty());
    }
    bool unsaved() const {
        return s.dirty() || std::any_of(parents.cbegin(),parents.cend(),
            [](const SourceContext &view){return view.session.dirty();});
    }

    void breadcrumbs() {
        while (auto *item=crumbs->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        if (!inSource()) return;
        // Retain quick access to the scene and nearest two ancestors.
        // A menu holds every intermediate level in deeper hierarchies.
        const auto depth=int(parents.size());
        auto go=[this](int level) {
            while (int(parents.size())>level) if (!leaveSource(true)) break;
        };
        for (int i=0;i<depth;++i) {
            if (depth>3 && i==1) {
                auto *more=button(crumbs,"…","Enclosing symbols");
                auto *menu=new QMenu(more);
                more->setMenu(menu);
                for (;i<depth-2;++i)
                    menu->addAction(parents[i].session.project.doc.name,this,[go,i]{go(i);});
            }
            const auto &doc=parents[i].session.project.doc;
            const auto text=i ? doc.name : doc.sceneName;
            auto *b=button(crumbs,fontMetrics().elidedText(text,Qt::ElideRight,110)+"   ›",
                "Apply edits and return to "+text,[go,i]{go(i);});
            b->setStyleSheet(ui::style("QPushButton{color:@onSelected;background:@selected;}"));
        }
        const auto &name=s.project.doc.name;
        const int placements=symbolops::uses(parents.back().session.project.doc,parents.back().source);
        const QString links=QString(" · %1 linked").arg(placements);
        sourceName->setText(fontMetrics().elidedText(name,Qt::ElideRight,114)+links);
        sourceName->setToolTip(name+links+" placements in this workspace. Nested symbols keep their own links.");
        contextButton->setEnabled(!canvas->context.isNull());
        contextButton->setChecked(canvas->showContext && !canvas->context.isNull());
    }

    void enterSource(const QString &id) {
        if (id.isEmpty()) return;
        if (!prepareChange()) return;
        const auto &doc=s.project.doc;
        const auto *source=doc.symbol(id);
        if (!source) return;
        auto content=symbolops::workspace(doc,*source);
        const int t=layerFrame(doc,s.target.row,s.target.frame);
        const bool child=s.childTarget() && s.artwork()->instance.source==id;
        const auto &instance=child?s.artwork()->instance:s.row().instance;
        const bool placed=instance.source==id;
        const int local=placed ? symbolFrame(*source,instance,t,doc.fps) : -1;
        const int frame=std::max(0,local);
        auto view=canvas->viewState();
        canvas->context={};
        if (placed && local>=0) {
            // The active instance is omitted from the frozen reference.
            // Project the enclosing artwork back into the source's space.
            auto parent=doc;
            if (child) s.propertyArt(parent).visible=false;
            else parent.layers[s.target.row].visible=false;
            const auto space=child?artworkSpace(doc,s.target.row,*s.drawing(),s.target.art,t,s.target.frame):QTransform{};
            const auto center=QTransform::fromTranslate((doc.size.width()-source->size.width())*.5,
                                                     (doc.size.height()-source->size.height())*.5);
            const auto matrix=content.cameraFrame(local).inverted()*center*space*
                              worldTransform(doc,doc.size,s.target.row,s.target.frame);
            bool ok=false;
            canvas->contextToStage=matrix.inverted(&ok);
            if (ok) {
                auto image=parent.stageImage(s.target.frame,true);
                if (!view.context.isNull()) {
                    QPainter p(&image);
                    p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
                    p.setTransform(view.contextToStage);
                    p.drawImage(0,0,view.context);
                }
                canvas->context=image;
            }
        }
        const bool showMarkers=posesOpen() || !content.markers.isEmpty();
        // A symbol workspace has its own version sequence.
        finishPendingBackup();
        s.endToolHistory();
        parents.push_back({std::move(s),id,loop,timeline->zoom(),motion->property(),
            tracks->horizontalScrollBar()->value(),tracks->verticalScrollBar()->value(),
            canvas->motionMode(),posesOpen(),markersRequested,std::move(view)});
        s=Session{Project{std::move(content),{},0},{0,frame,0},{},{},{},{}};
        markersRequested=showMarkers;
        backupVersion.reset();
        canvas->resetView();
        resetSceneView();
        timeline->setZoom(100);
        const bool animated=selectMotionTrack(frame);
        if (!animated) selectFirstTrack(frame);
        setMotion(animated);
        pages->setCurrentIndex(animated ? 1 : 0);
        if (showMarkers) showPoses(true);
        beginDrawerHistory();
        breadcrumbs();
        canvas->setFocus();
        refresh();
        timeline->revealPlayhead();
    }

    Document updatedHost() const {
        auto draft=s.project.doc;
        for (auto it=parents.crbegin();it!=parents.crend();++it)
            draft=symbolops::publish(it->session.project.doc,it->source,draft);
        return draft;
    }

    bool leaveSource(bool apply) {
        if (!inSource()) return true;
        if (!prepareChange()) return false;
        auto &prior=parents.back();
        if (s.dirty() && apply) {
            QString error;
            const auto project=updatedHost();
            if (!project.valid() || !fitsStorage(project,error)) {
                alert(error.isEmpty() ? "Could not apply the symbol. Check the nested links and timing." : error);
                return false;
            }
            auto next=parents.size()==1 ? project :
                symbolops::publish(prior.session.project.doc,prior.source,s.project.doc);
            if (!prior.session.commit(std::move(next),prior.session.target)) {
                alert("Could not apply the source. Check its layers and timing.");
                return false;
            }
        }
        finishPendingBackup();
        auto saved=std::move(prior);
        parents.pop_back();
        s=std::move(saved.session);
        markersRequested=saved.markers;
        resetSceneView();
        loop=saved.loop;
        timeline->setZoom(saved.zoom);
        setMotion(saved.motion);
        pages->setCurrentIndex(saved.poses ? 2 : saved.motion ? 1 : 0);
        motion->setProperty(saved.property);
        timeline->setProperty(saved.property);
        canvas->restoreView(saved.view);
        beginDrawerHistory();
        breadcrumbs();
        backupVersion.reset();
        if (!unsaved()) library.clearBackup();
        else if (autosave.isActive()) backup();
        canvas->setFocus();
        refresh();
        tracks->horizontalScrollBar()->setValue(saved.x);
        tracks->verticalScrollBar()->setValue(saved.y);
        return true;
    }

    void groupPlayback(bool wrap) {
        if (!prepareChange()) return;
        const auto ids=wrap ? timeline->selectedDrawings() : QSet<int>{};
        if (wrap && ids.isEmpty()) {
            tip->setText("Select the drawings to repeat first.");
            return;
        }
        if (!groupDialog(this,s,ids)) return;
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        canvas->setFocus();
        refresh();
        timeline->revealPlayhead();
    }

    void assets() {
        if (inSource()) return;
        if (!prepareChange()) return;
        timeline->resetSelection();
        layers->clearSelection();
        const int previousLength=s.project.doc.length;
        const auto version=s.version;
        AssetLocation location;
        const auto id=assetDialog(this,s,&location);
        if (previousLength!=s.project.doc.length) loop={0,s.project.doc.length-1,loop.returnToStart,loop.mode};
        if (s.version!=version) {
            canvas->clearSelection();
            if (!s.row().instance.source.isEmpty()) setMotion(true);
        }
        refresh();
        if (!id.isEmpty()) enterSource(id);
        else if (location.scene>=0 || !location.source.isEmpty()) {
            if (!location.source.isEmpty()) enterSource(location.source);
            else if (location.scene!=s.project.doc.activeScene) switchScene(location.scene);
            setMotion(false);
            s.select(location.target);
            refresh();
            if (location.sound>=0) timeline->focusSound(location.sound);
            timeline->revealSelectedRow();
            timeline->revealPlayhead();
        }
    }

    void symbols(SymbolAction action) {
        if (action==SymbolAction::Edit && s.childTarget() && !s.artwork()->instance.source.isEmpty()) {
            const QString id=s.artwork()->instance.source;
            enterSource(id);
            return;
        }
        const auto rows=layers->selectedRows();
        if (!prepareChange()) return;
        timeline->resetSelection();
        layers->clearSelection();
        const auto version = s.version;
        const auto id = symbolDialog(this,s,action,rows);
        if (s.version!=version && !s.row().instance.source.isEmpty()) {
            canvas->clearSelection();
            canvas->cameraPreview = false;
            setMotion(true);
        }
        refresh();
        if (!id.isEmpty()) enterSource(id);
    }

    void syncSequence() {
        const auto &doc = s.project.doc;
        const bool editing = inSource();
        const bool instance = !s.row().instance.source.isEmpty();
        const int camera = doc.cameraRow();
        const bool canPreview=camera>=0 || doc.expanded();
        if (!canPreview) canvas->cameraPreview = false;
        sourceBar->setVisible(editing && !focusedView);
        sceneList->setEnabled(!editing);
        const auto *media=doc.symbol(s.row().instance.source);
        const bool canChange=!stackLocked(doc.layers,s.target.row);
        actions["Mute layer audio"]->setEnabled(canChange && (media || s.row().stack.group));
        actions["Mute layer audio"]->setChecked(s.row().audioMuted);
        actions["Reference only"]->setEnabled(canChange && media);
        actions["Reference only"]->setChecked(s.row().referenceOnly);
        for (const auto &key : {"New project…","Open project…","Open folder…","Open demo",
                                "Extend canvas…","Crop canvas…","Rename scene…","Project assets…","Project information…"})
            actions[key]->setEnabled(!editing);
        actions["New transform layer…"]->setEnabled(doc.layers.size()<MaxLayers);
        actions["Select parent"]->setEnabled(transformParent(doc,s.target.row)>=0);
        actions["New scene…"]->setEnabled(!editing && doc.sceneCount()<MaxScenes);
        actions["Duplicate scene…"]->setEnabled(!editing && doc.sceneCount()<MaxScenes);
        actions["Convert to symbol…"]->setEnabled(!s.row().special() || s.row().graphic() || layers->selectedRows().size()>1);
        const bool fxAllowed=canChange && !stackGuide(s.row()) && !s.targetLocked();
        actions["Layer effects…"]->setEnabled(effectsOpen() || fxAllowed || !s.propertyEffects().isEmpty());
        actions["Rasterize effects"]->setEnabled(fxAllowed && !s.propertyEffects().isEmpty() &&
                                                 layerops::rasterizeEffectsWarning(s).isEmpty());
        actions["Bake frame to pixels"]->setEnabled(fxAllowed && !s.artworkScope && !s.propertyEffects().isEmpty());
        actions["Bypass effects preview"]->setChecked(canvas->bypassEffects);
        fxButton->setChecked(effectsOpen());
        fxButton->setToolTip(withKey(QString("Layer effects  ·  %1").arg(s.propertyEffects().size()),"Layer effects…")+
            "\nRight-click for preview and baking");
        fxButton->setIcon(workspaceIcon(Glyph::Effects,canvas->bypassEffects ? QColor(ui::playhead) :
            s.propertyEffects().isEmpty() ? ink : accent));
        const int owner=rigOwner(doc,s.target.row);
        const bool canRig=!stackGuide(s.row()) && !stackLocked(doc.layers,owner>=0 ? owner : s.target.row);
        actions["Set up bones…"]->setEnabled(canRig);
        for (const auto &key : {"Animate bones…","IK targets…","Bind artwork…"})
            actions[key]->setEnabled(canRig && owner>=0);
        actions["Mesh deformation…"]->setEnabled(canChange && !s.row().stack.group && !stackGuide(s.row()));
        actions["Show bones"]->setChecked(canvas->showBones);
        actions["Edit rest artwork"]->setChecked(canvas->restArtwork);
        rigButton->setVisible(owner>=0);
        bonesButton->setVisible(owner>=0);
        bonesButton->setChecked(canvas->showBones);
        meshButton->setVisible(bool(s.row().mesh));
        actions["Enable symmetry"]->setChecked(canvas->symmetry.enabled);
        actions["Erase whole paths"]->setChecked(canvas->wholePathEraser);
        actions["Trim to intersections"]->setChecked(canvas->trimEraser);
        actions["Show guides"]->setChecked(canvas->guide.visible);
        actions["Drawing assist"]->setChecked(canvas->guide.assist);
        const auto &graphicRow=s.graphicRow();
        const bool graphic=graphicRow.graphic();
        const bool nestedSymbol=s.childTarget() && !s.artwork()->instance.source.isEmpty();
        for (const auto key : {"New vector layer","Draw paths…","New text…","Import SVG…"})
            actions[key]->setEnabled(s.artworkScope ? canChange && (!s.drawing() || s.drawing()->artwork.size()<MaxLayers)
                                                   : doc.layers.size()<MaxLayers);
        actions["Edit graphic…"]->setEnabled(graphic && !s.targetLocked());
        actions["Animate reveal…"]->setEnabled(graphic && !s.targetLocked());
        actions["Morph paths…"]->setEnabled(!s.targetLocked() && graphicRow.vectorArt && !graphicRow.vectorArt->shapes.isEmpty());
        morphButton->setVisible(bool(graphicRow.vectorArt));
        actions["Separate paths"]->setEnabled(canChange && s.row().vectorArt && s.row().vectorArt->shapes.size()>1);
        actions["Combine paths"]->setEnabled(canChange && s.row().stack.group);
        editGraphicButton->setVisible(graphic);
        editGraphicButton->setToolTip(withKey(graphicRow.title ? "Edit text" : "Edit paths","Edit graphic…"));
        editGraphicButton->setAccessibleName(editGraphicButton->toolTip());
        revealButton->setVisible(graphic);
        for (const auto &key : {"Edit source","Instance settings…","Make independent…"})
            actions[key]->setEnabled(instance);
        actions["Edit source"]->setEnabled(instance || nestedSymbol);
        actions["Make independent…"]->setEnabled((instance || nestedSymbol) && !s.targetLocked());
        actions["Apply and return"]->setEnabled(editing);
        actions["Discard source edits"]->setEnabled(editing);
        actions["Remove camera"]->setEnabled(camera>=0 && !doc.layers[camera].locked);
        actions["Reset parallax origin"]->setEnabled(camera>=0);
        actions["Camera guide"]->setEnabled(camera>=0);
        actions["Camera guide"]->setChecked(camera>=0 && doc.layers[camera].visible);
        actions["Camera preview"]->setEnabled(canPreview);
        actions["Camera preview"]->setChecked(canvas->cameraPreview);
        cameraButton->setIcon(workspaceIcon(camera>=0 ? Glyph::Camera : Glyph::AddCamera));
        cameraButton->setChecked(s.row().camera && canvas->motionMode());
        throughCamera->setVisible(canPreview);
        throughCamera->setChecked(canvas->cameraPreview);
        assetsButton->setVisible(!editing);
        groupButton->setVisible(s.row().stack.group);
        actions["Group playback…"]->setEnabled(s.row().stack.group && !stackLocked(doc.layers,s.target.row));
        actions["Loop selected drawings…"]->setEnabled(!canvas->motionMode());
        const int original=layerFrame(doc,s.target.row,s.target.frame);
        originalFrame->setVisible(original>=0 && original!=s.target.frame && layerFrame(doc,s.target.row,original)==original);
        originalFrame->setToolTip(QString("Edit original frame %1").arg(original+1));
        originalFrame->setAccessibleName(originalFrame->toolTip());
        editSourceButton->setVisible((instance || nestedSymbol) && !posesOpen());
        actions["Pose picker"]->setEnabled(editing || posesOpen() || !doc.symbols.isEmpty());
        actions["Pose picker"]->setChecked(posesOpen());
        actions["Add frame marker…"]->setEnabled(doc.markers.size()<MaxMarkers && s.target.frame<doc.length);
        poseButton->setVisible(editing || instance || posesOpen());
        poseButton->setIcon(workspaceIcon(editingMarkers() ? Glyph::Marker : Glyph::Poses));
        poseButton->setToolTip(withKey(editingMarkers() ? "Frame markers" : "Pose picker","Pose picker"));
        poseButton->setChecked(posesOpen());
        syncPoseShortcuts();
    }

    void syncPoseShortcuts() {
        const auto *clip=s.project.doc.symbol(s.row().instance.source);
        for (int i=0; i<int(poseShortcuts.size()); ++i)
            poseShortcuts[i]->setEnabled(!atHome() && posesOpen() && dock->isVisible() && !editingMarkers() && clip &&
                i<clip->scene.markers.size() && clip->scene.markers[i].end<=clip->scene.length);
    }

    void syncFillThreshold() {
        // Keep the drag origin fixed. Only releasing a fill adopts its preview threshold.
        const auto value=canvas->pendingFillThreshold().value_or(canvas->fillOptions.threshold);
        const QSignalBlocker sliderBlock(fillThreshold),valueBlock(fillThresholdValue);
        fillThreshold->setValue(value);
        fillThresholdValue->setValue(value);
    }

    void syncTools() {
        const auto &doc = s.project.doc;
        QStringList entries;
        for (int i=0; i<doc.sceneCount(); ++i)
            entries << QString("%1  ·  %2").arg(i+1).arg(doc.sceneAt(i).sceneName);
        if (sceneList->count() > entries.size()) sceneList->clear();
        for (int i = 0; i < entries.size(); ++i) {
            if (sceneList->count() == i) sceneList->addItem(entries[i]);
            else if (sceneList->itemText(i) != entries[i]) sceneList->setItemText(i, entries[i]);
        }
        sceneList->setCurrentIndex(doc.activeScene);
        sceneList->setToolTip(doc.sceneName);
        syncSequence();
        actions["Move earlier"]->setEnabled(doc.activeScene > 0);
        actions["Move later"]->setEnabled(doc.activeScene + 1 < doc.sceneCount());
        actions["Delete scene"]->setEnabled(doc.sceneCount() > 1);
        actions["Edit sound…"]->setEnabled(!doc.audio.isEmpty());
        actions["Deselect"]->setEnabled(canvas->hasSelection());
        soundMenu->setIcon(workspaceIcon(doc.hasSound(true) ? Glyph::SoundOn : Glyph::Audio));
        soundMenu->setToolTip(QString("Sound and recording  ·  %1 clips").arg(doc.audio.size()));
        const auto *art = s.artwork();
        rowAlpha->setChecked(s.row().alphaLocked);
        rowAlpha->setEnabled(editableLayer(true));
        artAlpha->setChecked(art && art->alphaLocked);
        artAlpha->setEnabled(editableLayer(false));
        const bool animate = canvas->motionMode();
        motionButton->setChecked(animate && !effectsOpen());
        actions["Motion mode"]->setChecked(animate && !effectsOpen());
        const bool keyView=animate || puppet->animating();
        actions["Custom easing…"]->setEnabled(!effectsOpen() && !puppet->animating());
        actions["Property loop…"]->setEnabled(!effectsOpen() && !puppet->animating());
        for (const auto &key : {"Add drawing", "Duplicate drawing", "Extend drawing", "Split hold",
                                "Clear artwork", "Delete drawing", "Invert selection"})
            actions[key]->setEnabled(!keyView && s.atSource() && !s.row().special());
        const bool symbol=!s.row().instance.source.isEmpty();
        const bool clip=timelineClip(doc,s.target.row).has_value();
        const bool sound=timeline->soundSelected();
        actions["Split hold"]->setText(sound ? "Split sound" : clip ? (s.row().title ? "Split text" : "Split video") :
            symbol ? "Split symbol" : "Split hold");
        if (symbol || clip) actions["Split hold"]->setEnabled(s.atSource() && !stackLocked(doc.layers,s.target.row));
        for (const auto &key : {"Copy keys", "Paste keys", "Delete keys"})
            actions[key]->setEnabled(keyView);
        const bool unlocked = s.atSource() && !stackLocked(doc.layers,s.target.row)
            && (!effectsOpen() || !s.propertyEffects().isEmpty());
        actions["Key pose"]->setEnabled(keyView && unlocked);
        syncKeyActions();
        if (editingStudio()) {
            for (const auto &key:{"Add drawing","Duplicate drawing","Extend drawing","Split hold",
                 "Clear artwork","Delete drawing","Invert selection"}) actions[key]->setEnabled(false);
        }
        actions["Delete drawing"]->setText(sound ? "Remove audio clip" : "Delete drawing");
        if (sound) {
            actions["Split hold"]->setEnabled(true);
            actions["Delete drawing"]->setEnabled(true);
            actions["Delete keys"]->setEnabled(false);
        } else if (clip && activeInspector()==letters)
            actions["Split hold"]->setEnabled(s.atSource() && !stackLocked(doc.layers,s.target.row));
        const bool ink = art && !art->stack.group && !art->pixels.tiles.isEmpty();
        const bool writable = !canvas->cameraPreview && s.blocked().isEmpty();
        const bool folder=s.row().stack.group || (art && art->stack.group);
        const bool canTransform=folder ? !canvas->cameraPreview && canTransformGroup(s,!s.row().stack.group,
            s.row().stack.group ? s.target.row : s.target.art) : ink && writable;
        const auto transformHint=withKey(folder ? "Transform group" : canvas->hasSelection() ?
            "Transform selected pixels" : "Transform active artwork pixels","Transform pixels…");
        transformButton->setEnabled(canTransform);
        transformButton->setToolTip(transformHint);
        transformButton->setAccessibleName(transformHint);
        transformTab->setToolTip(transformHint);
        actions["Puppet Warp…"]->setEnabled(ink && writable);
        actions["Transform pixels…"]->setEnabled(canTransform);
        actions["Transform pixels…"]->setText(folder ? "Transform group…" : "Transform pixels…");
        actions["Cut pixels"]->setEnabled(!keyView && ink && writable);
        actions["Clear selected pixels"]->setEnabled(!keyView && ink && writable && canvas->hasSelection());
        actions["Copy pixels"]->setEnabled(!keyView && ink);
        actions["Duplicate & Move"]->setEnabled(!keyView && ink && writable && canvas->hasSelection() &&
            s.drawing()->artwork.size()<MaxLayers && !canvas->selectingPixels());
        actions["Preview paste…"]->setEnabled(!keyView && writable);
        actions["Paste as artwork"]->setEnabled(!keyView && writable && canvas->hasPixelClipboard());
        actions["Paste and merge"]->setEnabled(!keyView && writable && canvas->hasPixelClipboard());
        const auto tool = canvas->tool;
        const bool bucket=(canvas->drawingWithDrawer || !animate) && tool==Tool::Fill;
        const bool rasterFill=bucket && !s.row().special() && !s.row().stack.group;
        fill->setChecked(bucket);
        const bool select=!animate && tool==Tool::Select && !activeInspector();
        const bool wand=select && canvas->selectionOptions.shape==Shape::Wand;
        const bool sampling=!animate && tool==Tool::Picker && !activeInspector();
        selectTool->setChecked(select && !wand);
        wandTool->setChecked(wand);
        brushFields->setVisible(!select && !sampling);
        const bool shapes=(!animate || canvas->drawingWithDrawer) && tool==Tool::Figure && figureTool->isChecked();
        const bool fillOnly=shapes && closedFigure(canvas->figureKind) && canvas->figureStyle==FigureStyle::Fill;
        figurePanel->setVisible(shapes);
        if (shapes) figurePanel->sync();
        sizeSlider->parentWidget()->setVisible(!bucket && !fillOnly);
        fillThreshold->parentWidget()->setVisible(rasterFill);
        if (rasterFill) syncFillThreshold();
        const bool drawing=(!animate || canvas->drawingWithDrawer) && (tool==Tool::Pen || tool==Tool::Eraser || tool==Tool::Smudge);
        brushMore->setVisible(drawing);
        const bool advanced=drawing && brushMore->isChecked();
        brushMore->setIcon(workspaceIcon(advanced?Glyph::Up:Glyph::Down));
        smooth->parentWidget()->setVisible(advanced);
        shapeToggle->setVisible(advanced);
        shapeDelay->setVisible(advanced);
        shapeToggle->setChecked(canvas->shapeAssist);
        actions["Shape Assist"]->setChecked(canvas->shapeAssist);
        shapeDelay->setEnabled(canvas->shapeAssist);
        const QSignalBlocker delayBlock(shapeDelay);
        shapeDelay->setCurrentIndex(shapeDelay->findData(canvas->shapeHoldMs));
        inkFields->setVisible(!select);
        selectionPanel->setVisible(select);
        pickerPanel->setVisible(sampling);
        pickerDone->setVisible(sampling);
        if (select) selectionPanel->sync();
        if (sampling) pickerPanel->sync();
        sizeSlider->setEnabled(!select && !sampling);
        sizeValue->setEnabled(!select && !sampling);
        strength->setEnabled(tool!=Tool::Eraser);
        strengthValue->setEnabled(strength->isEnabled());
        strength->parentWidget()->setVisible(tool!=Tool::Eraser);
        const bool fillControls=rasterFill || (bucket && s.graphicRow().vectorArt);
        toolSettings->setVisible(!select && (fillControls || canvas->hasSelection()));
        toolSettings->setText(fillControls ? "Fill options" : "Deselect");
        toolSettings->setIcon(workspaceIcon(!fillControls ? Glyph::Close : fillExpanded ? Glyph::Up : Glyph::Down));
        toolSettings->setToolTip(fillControls ? "Show or hide boundary and paint options · Shift+G" : "Remove selection");
        fillPanel->setVisible(fillControls && fillExpanded);
        if (fillControls && fillExpanded) fillPanel->sync();
        fillPanel->syncRetry(rasterFill && !s.graphicRow().vectorArt && (!activeInspector() ||
                             canvas->drawingWithDrawer || activeInspector()->allowsDrawing()));
    }

    void rowToggle(int row, bool lock) {
        if (!prepareChange()) return;
        auto next = s.project.doc;
        if (stackLocked(next.layers, stackParent(next.layers,row))) {
            tip->setText("Unlock the parent group first.");
            return;
        }
        auto &layer = next.layers[row];
        if (lock) layer.locked = !layer.locked;
        else layer.visible = !layer.visible;
        s.commit(std::move(next), s.target);
        refresh();
    }

    void editParents(bool create) {
        if (!prepareChange()) return;
        auto selected=layers->selectedRows();
        if (selected.isEmpty()) selected.append(s.target.row);
        if (activeInspector()!=parentPanel) parentingFromMotion=canvas->motionMode();
        if (!openInspector(parentPanel)) return;
        closeTime();
        parentPanel->open(selected,create);
        refresh();
    }

    void finishParentEdit() {
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        setMotion(true);
        pages->setCurrentWidget(motion);
        dock->show();
        tracks->show();
        canvas->setFocus();
        refresh();
        timeline->revealPlayhead();
    }

    void editTiming(bool loops) {
        if (!prepareChange()) return;
        setMotion(true);
        pages->setCurrentWidget(motion);
        dock->show();
        refresh();
        if (loops) motion->editLoop();
        else motion->editCurve();
    }

    void setMotion(bool on,bool openingFx=false) {
        if (on && !resolveTransform()) return;
        const bool leavingFx=effectsOpen();
        if (leavingFx) {
            canvas->cancelEffectDrag();
            if (live->dragging() || live->picking()) live->cancel();
            live->returnToEditing();
            canvas->endEffects();
            timeline->setEffectPreview(nullptr);
            timeline->setEffectFocus(-1,0);
            pages->setCurrentIndex(on ? 1 : 0);
            if (on) {
                canvas->cameraPreview=false;
                dock->show();
                canvas->setFocus();
                refresh();
                return;
            }
        }
        if (!leavingFx) canvas->cameraPreview = false;
        if (on == canvas->motionMode()) return;
        prepare();
        if (on && focusedView) toggleFocus();
        canvas->setMotionMode(on);
        timeline->setMotionMode(on);
        drawingControls->setVisible(!on);
        keyControls->setVisible(on);
        drawingMenu->setEnabled(!on);
        motionMenu->setEnabled(on);
        pages->setCurrentIndex(on ? 1 : 0);
        if (on) {
            dock->show();
            tracks->show();
            drawingSplit = isVisible() ? splitter->sizes() : QList<int>{605,174};
            const int height = isVisible() ? splitter->height() : this->height();
            const int laneSpace = std::clamp(height / 3,210,286);
            if (!openingFx) splitter->setSizes({height-laneSpace,laneSpace});
        } else {
            if (drawingSplit.size()==2 && drawingSplit.last()>0) splitter->setSizes(drawingSplit);
            if (!profiles.current.timeline) tracks->hide();
        }
        canvas->setFocus();
        refresh();
    }

    void chooseTool(Tool tool) {
        cancelPenEdit();
        if (!resolveTransform()) return;
        if (tool==Tool::Picker && canvas->tool!=Tool::Picker) beforePicker=canvas->tool;
        if (pages->currentWidget()==references) references->draw();
        const bool paint=tool==Tool::Pen || tool==Tool::Eraser || tool==Tool::Smudge || tool==Tool::Fill || tool==Tool::Figure;
        const auto *inspector=activeInspector();
        const bool handles=effectsOpen() || pages->currentWidget()==motion ||
                           inspector==bones || inspector==meshPanel;
        const bool keep=drawer->pinned() && paint && drawer->isVisible() &&
            (handles || pages->currentWidget()==masks || (inspector && inspector->allowsDrawing()));
        if (keep) {
            // End an active manipulation before the brush takes ownership.
            // A pending pixel/warp draft may never be painted through.
            prepare();
            if (effectsOpen()) {canvas->cancelEffectDrag();live->cancel();}
            canvas->drawingWithDrawer=handles;
            canvas->cameraPreview=false;
            canvas->tool=tool;
            canvas->setFocus();
            refresh();
            return;
        }
        if (creativeOpen() && !((pages->currentWidget()==inks || pages->currentWidget()==sheet ||
                                   pages->currentWidget()==references) &&
            paint)) {
            pages->setCurrentIndex(0);
            if (!profiles.current.timeline) tracks->hide();
        }
        canvas->cameraPreview = false;
        setMotion(false);
        prepare();
        if (canvas->editingRulers()) canvas->setRulerMode(false);
        canvas->tool = tool;
        if (tool==Tool::Select || tool==Tool::Picker || tool==Tool::Fill || tool==Tool::Figure) {
            if (posesOpen()) showPoses(false);
            if (!focusedView) dock->show();
        }
        canvas->setFocus();
        refresh();
    }

    void chooseSelection(Shape shape) {
        if (!resolveTransform()) return;
        canvas->finish();
        if (shape!=Shape::Wand) {
            lastLasso=shape;
            selectTool->setIcon(SelectionPanel::icon(shape));
            selectTool->setToolTip(withKey(SelectionPanel::name(shape),"Select")+"   ·   Right-click for selection tools");
        }
        canvas->selectionOptions.shape=shape;
        chooseTool(Tool::Select);
    }

    void toggleFloatingColor() {
        if (!floatingColor) {
            floatingColor=new FloatingColor(canvas);
            if (preferences) floatingColor->restorePosition(preferences->value("color/position",QPoint(14,14)).toPoint());
            floatingColor->moved=[this](QPoint p){if (preferences) preferences->setValue("color/position",p);};
            floatingColor->closeRequested=[this]{actions["Floating color picker"]->trigger();};
            floatingColor->changed=[this](QColor color,bool secondary,bool final){
                (secondary?canvas->secondary:canvas->color)=color;
                inks->setColors(canvas->color,canvas->secondary,final,secondary);
                syncColors();
                canvas->update();
                if (final) saveInksSoon();
            };
            floatingColor->pick=[this](bool secondary){
                prepare();
                canvas->sampleForInspector([this,secondary](QColor color){
                    if (color.isValid()) (secondary?canvas->pickedSecondary:canvas->picked)(color);
                });
            };
        }
        floatingColor->sync(canvas->color,canvas->secondary);
        floatingColor->setVisible(actions["Floating color picker"]->isChecked());
        if (floatingColor->isVisible()) floatingColor->raise();
        else canvas->setFocus();
    }

    void syncColors() {
        if (floatingColor) floatingColor->sync(canvas->color,canvas->secondary);
        auto hex=canvas->color.name().toUpper();
        if (canvas->color.alpha()!=255) hex+=QString::number(canvas->color.alpha(),16).rightJustified(2,'0').toUpper();
        swatch->setToolTip("Edit color  ·  "+hex+"\nRight-click for a floating picker");
        swatch->setAccessibleName("Edit color "+hex);
        swatch->setIcon(color_controls::swatchIcon(canvas->color,canvas->secondary));
        swatch->setIconSize({2*color_controls::swatchSide+3,color_controls::swatchSide});
        for (int i=0;i<swatches.size();++i)
            swatches[i]->setChecked(canvas->color==QColor(colors[i]));
    }

    // Active tools belong to the user's workspace, independent of the project.
    void saveInksSoon() {
        if (rememberInks) inkSave.start(400);
    }

    void saveInks() {
        if (!rememberInks) return;
        const QJsonObject active{{"brush",encodeBrush(canvas->brush)},{"size",canvas->penSize},
            {"strength",canvas->strength},{"primary",canvas->color.name(QColor::HexArgb)},
            {"secondary",canvas->secondary.name(QColor::HexArgb)}};
        QSettings settings(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
        settings.setValue("active/v3",QJsonDocument(active).toJson(QJsonDocument::Compact));
    }

    void restoreInks() {
        QSettings settings(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
        const auto data=settings.value("active/v3",settings.value("active/v2",settings.value("active/v1"))).toByteArray();
        if (data.isEmpty() || data.size()>2*1024*1024) return;
        const auto o=QJsonDocument::fromJson(data).object();
        const auto brush=decodeBrush(o.value("brush").toObject());
        const QColor a(o.value("primary").toString()), b(o.value("secondary").toString());
        const int w=o.value("size").toInt(), strengthValue=o.value("strength").toInt();
        if (!brush || !a.isValid() || !b.isValid() || !brush->allowsSize(w) ||
            strengthValue<1 || strengthValue>100) return;
        canvas->brush=*brush;
        canvas->penSize=w;
        canvas->color=a;
        canvas->secondary=b;
        strength->setValue(strengthValue);
    }

    void openColors() {
        prepare();
        inks->setColors(canvas->color,canvas->secondary);
        if (!openInspector(inks)) return;
        refresh();
    }

    void previewPixels(bool duplicate) {
        if (!prepareChange() || !s.blocked().isEmpty()) return;
        std::optional<PixelClip> clip;
        bool merge=false;
        if (!duplicate) {
            QMenu choices;
            const auto rev=s.version;
            const auto where=s.target;
            const auto *art=s.artwork();
            const auto target=art?art->name:s.row().name;
            auto add=[&](const QString &label,bool system){
                choices.addSection(label);
                for(bool into:{false,true}){
                    auto *a=choices.addAction(into?"Paste and merge → "+target:"Paste as new artwork");
                    a->setData((system?2:0)+(into?1:0));
                    a->setEnabled(into?bool(art):!s.drawing() || s.drawing()->artwork.size()<MaxLayers);
                }
            };
            if (canvas->hasPixelClipboard()) add("Pluto selection",false);
            const auto *data=QApplication::clipboard()->mimeData();
            if (data && data->hasImage()) add("System clipboard",true);
            if (choices.isEmpty()) {tip->setText("Copy pixels or an image first.");return;}
            auto *choice=choices.exec(canvas->mapToGlobal(canvas->rect().center()));
            if (!choice || s.version!=rev || where.row!=s.target.row || where.art!=s.target.art || where.frame!=s.target.frame) return;
            merge=choice->data().toInt()&1;
            clip=choice->data().toInt()&2 ? PixelClip::fromImage(QApplication::clipboard()->image()):canvas->copiedPixels();
            if (!clip) {tip->setText("Choose a supported image with visible pixels.");return;}
        }
        if (!openInspector(transform)) return;
        closeTime();
        timeline->resetSelection();
        if (!(duplicate ? transform->openDuplicate() : transform->openPaste(*clip,merge))) {
            leaveInspector();
            tip->setText("Select painted pixels on an editable artwork layer with room to paste.");
            return;
        }
        refresh();
    }

    void transformPixelsOnCanvas() {
        if (activeInspector()==transform && transform->active()) {
            transform->quickSelect();
            syncInspectorTabs();
            return;
        }
        if (!openInspector(transform)) return;
        closeTime();
        timeline->resetSelection();
        if (!transform->open()) {
            leaveInspector();
            tip->setText((s.row().stack.group || (s.artwork() && s.artwork()->stack.group)) ?
                "Choose a visible, unlocked group with editable artwork on an original frame." :
                "Select an area containing editable artwork pixels.");
            return;
        }
        refresh();
    }

    void puppetWarp() {
        if (activeInspector()==puppet) {leaveInspector();return;}
        if (!openInspector(puppet)) return;
        closeTime();
        timeline->resetSelection();
        if (!puppet->open()) {
            leaveInspector();
            tip->setText("Choose painted pixels on an editable artwork layer. For rigged artwork, enable Edit rest artwork.");
            return;
        }
        refresh();
    }

    void liquify() {
        if (activeInspector()==liquid) {leaveInspector();return;}
        if (!openInspector(liquid)) return;
        timeline->resetSelection();
        liquid->open();
        refresh();
        timeline->revealSelectedRow();
        timeline->revealPlayhead();
    }

    void resizeBrush(int direction) {
        if (activeInspector()==liquid) liquid->resizeBrush(direction);
        else sizeSlider->setValue(canvas->brushSize()+direction);
    }

    void brushStudio(int tab=0,bool createNew=false,const QString &packPath={}) {
        prepare();
        if (!tab && (canvas->brush.wetActive() || canvas->tool==Tool::Smudge)) tab=3;
        if (!tab && canvas->brush.dual.enabled) tab=4;
        if (!tab && canvas->brush.dynamics!=StampDynamics{}) tab=5;
        double size=canvas->penSize, power=canvas->strength;
        QString error;
        if (!editBrush(this,canvas->brush,size,power,canvas->color,canvas->secondary,error,
                       canvas->linearBlend,canvas->pressureExponent,tab,createNew,packPath,canvas->tool==Tool::Smudge)) {
            if (!error.isEmpty()) alert(error);
            return;
        }
        canvas->nextStroke.reset();
        canvas->penSize=qRound(size);
        strength->setValue(qRound(power));
        saveInksSoon();
        chooseTool(canvas->tool==Tool::Figure || canvas->tool==Tool::Smudge ? canvas->tool : Tool::Pen);
        if (canvas->brush.active() && s.graphicRow().graphic())
            tip->setText("Use a pixel drawing for textured strokes. Vector paths use solid ink.");
    }

    void brushExample(int frame,int preset=2) {
        setMotion(false);
        showPoses(false);
        const auto &layers=s.project.doc.layers;
        for (int i=0;i<layers.size();++i) {
            const auto &layer=layers[i];
            if (layer.at(frame) && !layer.special() && !layer.stack.group &&
                !stackLocked(layers,i) && stackVisible(layers,i)) {
                s.select({i,frame,0});
                break;
            }
        }
        canvas->nextStroke.reset();
        canvas->brush=defaultBrush(preset);
        static constexpr int sizes[]={58,72,56,46,48,46,82};
        canvas->penSize=preset>=7 && preset<=13 ? sizes[preset-7] : 35;
        canvas->color=QColor(preset==2 ? "#ff876a" : preset==11 ? "#df5140" :
                             preset==12 ? "#08756d" : preset==13 ? "#5643ba" : "#3441a8");
        canvas->secondary=QColor(preset==2 ? "#ffe5a0" : "#ea714c");
        inks->setColors(canvas->color,canvas->secondary);
        const QSignalBlocker block(strength);
        strength->setValue(100);
        strengthValue->setValue(100);
        canvas->strength=100;
        chooseTool(Tool::Pen);
        timeline->revealPlayhead(true);
        timeline->revealSelectedRow();
    }

    void shapeExample(int frame) {
        brushExample(frame,0);
        canvas->shapeAssist=true;
        canvas->color=QColor("#ffe680");
        canvas->penSize=8;
        inks->setColors(canvas->color,canvas->secondary);
        refresh();
        canvas->setFocus();
    }

    void chooseColor(QColor color) {
        if (!color.isValid()) return;
        canvas->color = color;
        inks->setColors(canvas->color,canvas->secondary,true);
        saveInksSoon();
        chooseTool(canvas->tool==Tool::Fill || canvas->tool==Tool::Figure ? canvas->tool : Tool::Pen);
    }

    void setBackground(bool clear) {
        if (!prepareChange()) return;
        if (clear) {
            auto next=s.project.doc;
            next.background=QColor();
            if (s.project.doc.background.isValid()) s.commit(std::move(next),s.target);
        } else if (!openInspector(background)) return;
        refresh();
    }

    void importPsd(QString path={}) {
        if (!prepareChange()) return;
        if (path.isEmpty())
            path=QFileDialog::getOpenFileName(this,"Import PSD",{},"Photoshop document (*.psd)");
        if (path.isEmpty()) return;
        const auto stem=QFileInfo(path).completeBaseName();
        QString error;
        auto file=readPsd(path,error);
        if (!file) return alert(error);
        const int frame=s.target.frame;
        auto options=reviewPsd(this,*file,stem,frame,&s.project.doc);
        if (!options) return;
        auto next=options->restore ? restorePsdSource(*file,error) : psdDocument(*file,options->merged,stem,error,options->place?&s.project.doc:nullptr,
                              options->place?frame:0,options->fit,options->selectedRows,options->editable);
        if (!next) return alert(error);
        if (options->restore || !options->place) {
            if (confirm()) install({std::move(*next),{},0},{},true,false);
            return;
        }
        // A file import is a project edit independent of an open tool's Undo stack.
        if (activeInspector() || effectsOpen()) leaveInspector();
        if (!s.commit(std::move(*next),{0,frame,0})) return alert("Could not add PSD layers.");
        timeline->resetSelection();
        layers->clearSelection();
        canvas->clearSelection();
        refresh();
        timeline->revealSelectedRow();
    }

    void exportPsdAnimation() {
        prepare();
        QDialog dialog(this);
        dialog.setWindowTitle("Export Photoshop animation");
        QFormLayout form(&dialog);
        QComboBox format;
        format.addItems({"Frame animation · rendered cels","Video timeline · rendered cels","Layered PSD sequence · ZIP",
                         "Frame animation + editable Pluto project","Video timeline + editable Pluto project"});
        QSpinBox first,last;
        for (auto *box:{&first,&last}) box->setRange(1,s.project.doc.length);
        last.setValue(s.project.doc.length);
        form.addRow("Format",&format);
        form.addRow("First frame",&first);
        form.addRow("Last frame",&last);
        QLabel hint("Timelines use one raster layer per frame, up to 256.\nZIP preserves separate layers per frame.");
        const auto renderedHint=hint.text();
        hint.setWordWrap(true);
        hint.setMinimumWidth(326);
        connect(&format,&QComboBox::currentIndexChanged,&dialog,[&](int i){
            hint.setText(i<3 ? renderedHint : "Includes your entire editable Pluto project, including all scenes, hidden layers, audio, references and frames outside the selected range. Use Import PSD → Pluto source to restore it.");
        });
        form.addRow(&hint);
        QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form.addRow(&buttons);
        if (!dialog.exec()) return;
        const auto mode=PsdOutput(format.currentIndex());
        const int a=first.value()-1,b=last.value()-1;
        if (b<a) return alert("Last frame must follow first frame.");
        const QString suffix=mode==PsdOutput::LayeredZip?"zip":"psd";
        const auto path=QFileDialog::getSaveFileName(this,dialog.windowTitle(),fileStem()+"-animation."+suffix,"Animation (*."+suffix+")");
        if (path.isEmpty()) return;
        if (!path.endsWith("."+suffix,Qt::CaseInsensitive)) return alert("Choose a ."+suffix+" filename.");
        runExport(this,dialog.windowTitle(),b-a+1,[snapshot=s.project.doc,a,b,mode,path](const auto &progress) {
            QString error;
            const bool ok=writePsdAnimation(snapshot,a,b,mode,path,error,progress);
            return SequenceResult{ok?SequenceStatus::Completed:error.isEmpty()?SequenceStatus::Cancelled:SequenceStatus::Failed,error};
        });
    }

    void exportPsd() {
        prepare();
        refresh();
        const int frame=s.target.frame;
        auto file=psdFrame(s.project.doc,frame);
        if (file.composite.isNull()) return alert(file.layersError);
        const auto stem=fileStem()+"-"+two(frame+1);
        auto options=reviewPsd(this,file,stem,frame);
        if (!options) return;
        auto path=QFileDialog::getSaveFileName(this,"Export PSD",stem+".psd","Photoshop document (*.psd)");
        if (path.isEmpty()) return;
        if (!path.endsWith(".psd",Qt::CaseInsensitive)) {
            path+=".psd";
            if (QFileInfo::exists(path) && QMessageBox::question(this,"Replace PSD?",
                "Replace "+QFileInfo(path).fileName()+"?",QMessageBox::Yes|QMessageBox::No,
                QMessageBox::No)!=QMessageBox::Yes) return;
        }
        QString error;
        if (options->merged) file=mergedPsd(file.composite,stem);
        if (!writePsd(path,file,error)) return alert(error);
        status->setText("Saved PSD");
        status->setToolTip(path);
    }

    void importImage(QString path = {}) {
        if (!prepareChange()) return;
        if (path.isEmpty())
            path = QFileDialog::getOpenFileName(this, "Import background", {}, "Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.gif *.webp *.heif *.heic)");
        if (path.isEmpty()) return;
        const auto ext=QFileInfo(path).suffix().toLower();
        if (ext=="gif" || ext=="webp") {
            Session draft{Project{s.project.doc,{},0},s.target,{},{},{},{}};
            auto result=assetops::importFiles(draft,{path},{},this);
            if (!result) return alert(result.error);
            const auto *asset=draft.project.doc.symbol(result.id);
            if (asset && !asset->image) {
                result=assetops::place(draft,result.id);
                if (!result) return alert(result.error);
                if (!s.commit(std::move(draft.project.doc),draft.target)) return alert("Could not place animation.");
                refresh();
                return;
            }
        }
        const QImage placed = placeImage(this, path, s.project.doc.size);
        if (placed.isNull()) return;
        QString error;
        if (!s.addRow(QFileInfo(path).completeBaseName(), placed, &error))
            alert(error.isEmpty() ? "Could not add a background. A scene supports up to 128 timeline layers." : error);
        refresh();
    }

    void toggleFocus() {
        if (settingsPanel && settingsPanel->isVisible()) closeWorkspace();
        closeTime();
        if (!focusedView) {
            restoreDock = dock->isVisible();
            restoreTracks = tracks->isVisible();
        }
        focusedView = !focusedView;
        navigator->setVisible(!focusedView && profiles.current.navigator);
        sourceBar->setVisible(inSource() && !focusedView);
        top->setVisible(!focusedView && profiles.current.header);
        rail->setVisible(!focusedView && profiles.current.tools);
        caption->setVisible(!focusedView);
        timeStack->setVisible(!focusedView);
        if (focusedView) properties->hide();
        rulerBar->setVisible(showRulers && !focusedView && !canvas->motionMode());
        dock->setVisible(!focusedView && restoreDock);
        tracks->setVisible(!focusedView && restoreTracks);
        canvas->setFocus();
        canvas->updateCursor();
    }

    void cancel() {
        if (canvas->navigationHand) {setHand(false);return;}
        if (atHome()) {
            if (home->canResume()) leaveHome();
            return;
        }
        if (canvas->figureActive()) {canvas->cancelFigure();return;}
        if (canvas->pendingFillThreshold()) {canvas->finish();refresh();return;}
        if (canvas->cancelFillRetry()) {refresh();return;}
        if (settingsPanel && settingsPanel->isVisible()) {
            if (!settingsPanel->cancel()) closeWorkspace();
            return;
        }
        if (navigator->cancel() || references->cancel()) return;
        if (timeline->cancelInteraction() || layers->cancel()) {refresh();return;}
        if (timeEditing()) {closeTime();return;}
        if (canvas->cancelInspectorGesture()) {refresh();return;}
        if (creativeOpen() && !timer.isActive() && !focusedView && !canvas->editingShape() &&
            !canvas->selectingPixels() && !canvas->tracing) {
            if (pages->currentWidget()==inks && inks->cancel()) return;
            leaveInspector();
            return;
        }
        if (effectsOpen() && !focusedView && !timer.isActive()) {
            const bool interrupted=live->dragging();
            canvas->cancelEffectDrag();
            if (interrupted) {
                if (live->dragging()) live->cancel();
            } else if (!live->cancel()) setMotion(returnToMotion);
            refresh();
            return;
        }
        if (pages->currentIndex()>0 && !focusedView && !timer.isActive() &&
            !canvas->editingShape() && !canvas->tracing) {
            leaveInspector();
            return;
        }
        if (canvas->editingRulers() && !canvas->cameraPreview && !canvas->playing) {
            if (!canvas->cancelRulerDrag()) canvas->setRulerMode(false);
            refresh();
            return;
        }
        if (canvas->editingShape()) {canvas->restoreFreehand();return;}
        canvas->cameraPreview = false;
        timeline->resetSelection();
        if (canvas->tracing) {
            canvas->finish();
            s.history(true);
            s.after.clear();
        } else canvas->finish();
        if (focusedView) toggleFocus();
        stop();
        scene();
        refresh();
    }

    void updateMonitor() {
        const auto &trace = s.trace;
        const bool captured = !trace.points.isEmpty();
        preview->setEnabled(captured);
        traceOut->setEnabled(captured);
        if (!captured) {
            input->setText("Ready to record");
            values->setText("Draw on the canvas to inspect a stroke.");
            return;
        }
        const auto &pt = trace.points.constLast();
        input->setText(trace.device.toUpper() + "     " + QString::number(trace.points.size()) + " samples");
        values->setText(QString("Position     %1, %2\nPressure     %3%\nTilt         %4°, %5°\nRotation     %6\nElapsed      %7 ms")
            .arg(qRound(pt.position.x())).arg(qRound(pt.position.y())).arg(qRound(pt.pressure * 100))
            .arg(qRound(pt.tiltX)).arg(qRound(pt.tiltY))
            .arg(pt.rotation ? QString::number(*pt.rotation, 'f', 1) + "°" : "—")
            .arg(pt.timeMs - trace.points.first().timeMs));
    }

    enum class Refresh { Edit, Pixels, Seek };
    void refresh(Refresh reason=Refresh::Edit) {
        if (penRevision!=s.version || penTarget.row!=s.target.row || penTarget.art!=s.target.art ||
            penTarget.frame!=s.target.frame) {
            penTarget=s.target;
            penRevision=s.version;
            cancelPenEdit();
        }
        // View-only moves use syncNavigation. A full edit refresh may also
        // represent a transient change inside the same history revision.
        const bool pixelsOnly=reason==Refresh::Pixels;
        if (!pixelsOnly && !canvas->playing && !canvas->tracing)
            canvas->releasePreviews(reason==Refresh::Seek);
        if (timeEditing() && !timeCurrent()) closeTime();
        timeline->setAudioRevision(s.version,pixelsOnly);
        const auto &doc = s.project.doc;
        const auto frame = s.target.frame;
        const auto *pose = s.drawing();
        syncHistory();
        title->setText(title->fontMetrics().elidedText(name(), Qt::ElideRight, 160));
        title->setToolTip(s.path.isEmpty() || ProjectFolders::inStorage(s.path) ? name() : s.path);
#ifdef PLUTO_CODEX_BRIDGE
        syncConnection();
#endif
        if (!unsaved()) clearBackup();
        status->setToolTip({});
        status->setText(unsaved() ? (backupVersion == s.version ? "Backed up" :
                        pendingBackup && pendingBackup->version==s.version ? "Backing up…" : "Unsaved") :
                        (s.path.isEmpty() ? "" : "Saved"));
        if (canvas->editingRulers() && doc.rulers.isEmpty()) canvas->setRulerMode(false);
        const bool barOpen=showRulers && !canvas->motionMode() && !focusedView;
        rulerBar->setVisible(barOpen);
        if (barOpen) rulerBar->sync();
        if (canvas->editingRulers() && activeInspector()) pages->setCurrentIndex(0);
        actions["Ruler toolbar"]->setChecked(barOpen);
        rulerTool->setChecked(barOpen);
        const bool paintMode=canvas->drawingWithDrawer ||
            ((!activeInspector() || activeInspector()->allowsDrawing()) && !canvas->editingRulers() && !canvas->motionMode());
        pen->setChecked(paintMode && canvas->tool==Tool::Pen);
        figureTool->setChecked(paintMode && canvas->tool==Tool::Figure);
        smudge->setChecked(paintMode && canvas->tool==Tool::Smudge);
        eraser->setChecked(paintMode && canvas->tool==Tool::Eraser);
        eraseBar->sync(eraser->isChecked() && !preview->isChecked());
        smudgeMode->setVisible(smudge->isChecked());
        if (smudge->isChecked()) {
            const auto &row=s.graphicRow();
            smudgeMode->setText(!row.vectorArt ?
                QString("Carry  %1%  ·  Pixels").arg(canvas->brush.smudge.wetness) :
                row.morph.isEmpty() ? QString("Push points  ·  Vector") :
                QString("Push points  ·  ◆ Key F%1").arg(s.sourceFrame()+1));
            smudgeMode->setToolTip(!row.vectorArt ? "Adjust Carry in Brush Studio → Wet Mix → Smudge" :
                row.morph.isEmpty() ? "Move editable points under the brush" :
                "Moving points will set morph keys at this source frame");
        }
        picker->setChecked(!canvas->motionMode() && canvas->tool == Tool::Picker);
        hand->setChecked(canvas->navigationHand || (!canvas->motionMode() && canvas->tool == Tool::Hand));
        {
            const QSignalBlocker block(sizeSlider),blockValue(sizeValue);
            const bool erase=canvas->tool==Tool::Eraser;
            const int low=erase ? 1 : canvas->brush.minSize;
            const int high=erase ? 128 : canvas->brush.maxSize;
            sizeSlider->setRange(low,high);
            sizeValue->setRange(low,high);
            sizeSlider->setToolTip(low==high ? QString("Fixed size · %1 px").arg(low) :
                                   QString("Size · %1–%2 px").arg(low).arg(high));
            sizeSlider->setValue(canvas->brushSize());
            sizeValue->setValue(canvas->brushSize());
            sizeValue->setToolTip(sizeSlider->toolTip());
        }
        syncTools();
        brushButton->sync(canvas->brush,canvas->penSize,canvas->strength);
        brushOutput->setVisible(pen->isChecked());
        if (pen->isChecked()) brushOutput->sync();
        if (pressureTest->isVisible()) pressureTest->update();
        syncColors();
        updateCounter(frame);
        actions["Add one second"]->setEnabled(doc.length < MaxFrames);
        timeline->setSpacingFocus(activeInspector()==sheet ? sheet->activePath() : spacing->activePath(),activeInspector()==spacing);
        const int minTracks=doc.spacing.paths.isEmpty()?100:156;
        if (tracks->minimumHeight()!=minTracks) tracks->setMinimumHeight(minTracks);
        canvas->onions.first=loop.first;
        canvas->onions.last=loop.last;
        timeline->setPlaybackRange(loop.first,loop.last);
        loopButton->setIcon(workspaceIcon(Glyph::Loop,loop.first || loop.last!=doc.length-1 ? accent : QColor(ui::muted)));
        const bool through=canvas->cameraPreview || canvas->playing;
        const auto visibleSize=through?doc.outputSize():doc.size;
        syncNavigation(true);
        scale->setToolTip(QString("Extend canvas…  %1\nDrawing canvas    %2 × %3 px\nCamera frame    %4 × %5 px")
            .arg(actions["Extend canvas…"]->shortcut().toString(QKeySequence::NativeText))
            .arg(doc.size.width()).arg(doc.size.height()).arg(doc.outputSize().width()).arg(doc.outputSize().height()));
        QString message;
        if (preview->isChecked()) message = "Stroke preview    ·    Esc to return";
        else if (timer.isActive()) message = withKey("Playing    ·    Pause","Play or pause");
        else if (canvas->cameraPreview) message = withKey("Through camera    ·    Return to the stage","Camera preview");
        else if (!s.atSource() && !editingMarkers()) message=s.blocked();
        else if (posesOpen() && editingMarkers()) message = withKey("Mark a pose or range","Add frame marker…")+"    ·    "+withKey("Layers","Pose picker");
        else if (posesOpen() && !s.row().instance.source.isEmpty())
            message = "Choose a pose or press 1–9    ·    Drag a diamond to retime";
        else if (effectsOpen()) {
            if (stackLocked(doc.layers,s.target.row)) message="Locked layer";
            else if (live->picking()) message="Pick a color on the canvas";
            else message=s.row().name;
        }
        else if (canvas->motionMode()) {
            if (stackLocked(doc.layers,s.target.row)) message = withKey("Locked layer    ·    Return to layers","Motion mode");
            else if (s.row().camera && !s.row().visible) message = "Camera guide hidden    ·    Camera → Camera guide to show";
            else if (s.row().camera) message = withKey("Drag to pan    ·    Pull a corner to zoom    ·    Preview","Camera preview");
            else if (s.row().transformOnly && !stackVisible(doc.layers,s.target.row))
                message = "Transform guides hidden    ·    Use the eye in the timeline to show them";
            else if (s.propertyMotion().hasPath(frame)) message = "Drag the cyan handles to bend the path    ·    Shift to snap";
            else if (s.row().transformOnly) {
                const int count=int(std::count_if(doc.layers.cbegin(),doc.layers.cend(),
                    [&](const Layer &l){return l.parentId==s.row().id;}));
                message = count ? QString("%1 linked    ·    Drag to move    ·    Corners scale    ·    Stem rotates").arg(count)
                                : "Select child layers and choose Motion → Set parent…";
            }
            else message = withKey("Drag to move    ·    Corners scale    ·    Stem rotates    ·    Exit","Motion mode");
        }
        else if (canvas->tool==Tool::Figure && (s.graphicRow().vectorArt || s.blocked().isEmpty()))
            message=canvas->figureKind==FigureKind::Arc ? "Drag a line, set the bend, then Apply" :
                figureName(canvas->figureKind)+"    ·    Drag to draw    ·    Esc to cancel";
        else if (s.graphicRow().vectorArt && canvas->tool==Tool::Pen)
            message = QString("%1 vector paths%2").arg(s.graphicRow().vectorArt->shapes.size())
                .arg(canvas->guide.assist ? "    ·    Assist" : "");
        else if (s.graphicRow().vectorArt && canvas->tool==Tool::Fill) message="Tap inside a path to change its fill";
        else if (canvas->tool==Tool::Smudge) message=s.graphicRow().vectorArt ? "Smudge    ·    Push path points" : "Smudge    ·    Drag existing pigment";
        else if (s.graphicRow().vectorArt && canvas->tool==Tool::Eraser) message=canvas->trimEraser ? "Trim to intersections" : canvas->wholePathEraser ? "Erase whole paths    ·    Esc to cancel" : "Cut paths    ·    Esc to cancel";
        else if (canvas->tool == Tool::Hand) message = "Drag to pan    ·    Scroll to zoom";
        else if (canvas->tool == Tool::Picker) message = withKey("Drag to sample    ·    Shift for secondary    ·    Brush","Brush");
        else if (canvas->tool==Tool::Select && canvas->selectionOptions.shape==Shape::Polygon)
            message="Click corners    ·    Return closes    ·    Backspace removes a point";
        else if (canvas->tool==Tool::Select && canvas->selectionOptions.shape==Shape::Wand)
            message="Drag to adjust tolerance    ·    Shift adds    ·    Option / Alt subtracts";
        else if (canvas->tool == Tool::Select && canvas->hasSelection())
            message = actions["Transform pixels…"]->isEnabled() ?
                actions["Transform pixels…"]->shortcut().toString(QKeySequence::NativeText)
                + " transform   ·   Shift add   ·   Alt subtract" :
                withKey("Selection active    ·    Paint inside it","Brush");
        else if (canvas->tool==Tool::Select && s.graphicRow().vectorArt)
            message=canvas->selectVectorPoints ? "Lasso points    ·    Drag inside to move points" :
                "Lasso vectors    ·    Drag inside to move    ·    Delete to cut";
        else if (canvas->tool == Tool::Select) message = "Drag a region    ·    Shift adds    ·    Option / Alt subtracts";
        else if (!s.blocked().isEmpty()) message = s.blocked();
        else if (frame >= doc.length) message = "Beyond scene end    ·    Change the end frame in Scene";
        else if (canvas->tool == Tool::Fill) message = "Drag to adjust threshold    ·    Release to fill";
        else if (!pose) message = "Empty frame    ·    Draw to create a new drawing";
        else {
            QString target = s.row().name;
            if (target != s.artwork()->name) target += "   /   " + s.artwork()->name;
            message = QString("%1    ·    Frames %2–%3").arg(target).arg(pose->begin + 1).arg(pose->end);
        }
        if (canvas->symmetry.enabled && !canvas->symmetryPaused && !canvas->motionMode() && activeInspector()!=liquid &&
            (canvas->tool==Tool::Pen || canvas->tool==Tool::Eraser || canvas->tool==Tool::Smudge || canvas->tool==Tool::Figure))
            message.prepend(QString("Symmetry ×%1    ·    ").arg(symmetryTransforms(canvas->symmetry,doc.size).size()));
        if (canvas->bypassEffects) {
            message="FX bypassed    ·    Exports keep enabled effects";
            fxButton->setToolTip(message+"\n"+fxButton->toolTip());
        }
        else if (!s.propertyEffects().isEmpty() && !canvas->restArtwork && !canvas->motionMode())
            message=withKey(s.propertyEffects().first().name+"    ·    Edit effects","Layer effects…");
        else if (canvas->restArtwork) message="Rest artwork    ·    Rig → Edit rest artwork to return";
        else if (s.row().skeleton && !canvas->motionMode())
            message=withKey(QString("%1 bones    ·    %2 IK targets    ·    Pose").arg(s.row().skeleton->bones.size()).arg(s.row().skeleton->chains.size()),"Animate bones…");
        if (canvas->tool==Tool::Select && !canvas->motionMode() && (s.row().special() || s.row().stack.group))
            message="Select a pixel drawing to edit pixels in this region.";
        if (canvas->editingShape())
            message="Drag handles    ·    Enter to apply    ·    Esc for freehand";
        if (canvas->editingRulers() && !canvas->cameraPreview && !canvas->playing)
            message="Drag to place   ·   Enter to draw";
        scale->setToolTip(scale->toolTip()+"\n"+message);
        scale->setAccessibleDescription(QString("%1 × %2 px  ·  %3")
            .arg(visibleSize.width()).arg(visibleSize.height()).arg(message));
        onion->setChecked(canvas->onion);
        updateMonitor();
        canvas->updateCursor();
        if (!pixelsOnly) canvas->update();
        timeline->setArtworkFocus(s.childTarget() && (effectsOpen() || pages->currentWidget()==motion || !s.propertyMotion().tracks[Opacity].keys.isEmpty()) ? s.target.art : -1);
        timeline->sync(s.target.row, frame);
        updateTransportLabels(transport->width());
        if (!properties->isHidden()) properties->sync();
        spacing->showBar(activeInspector()==spacing && !canvas->playing && !canvas->cameraPreview);
        if (activeInspector()!=onions || canvas->playing) onions->syncView();
        references->sync(preview->isChecked());
        actions["Show or hide references"]->setEnabled(!s.project.doc.references.boards.isEmpty() &&
            !canvas->playing && !canvas->cameraPreview && !preview->isChecked());
        if (auto *panel=activeInspector()) panel->sync();
        syncInspectorTabs();
        if (effectsOpen()) {
            live->sync();
            focusEffect(live->index(),live->property());
        } else if (canvas->motionMode()) motion->sync();
        if (!canvas->tracing) layers->sync();
        if (guideActions) guideActions->sync(paintMode && !canvas->cameraPreview && !canvas->playing &&
            (canvas->tool==Tool::Pen || canvas->tool==Tool::Eraser || canvas->tool==Tool::Smudge),eraseBar->tracking());
        if (selectionActions) selectionActions->sync(actions["Selection shortcuts"]->isChecked() && !activeInspector());
        if (!canvas->playing) syncDrawerTarget();
        poses->sceneMode=!inSource() && markersRequested;
        if (posesOpen()) poses->sync(editingMarkers());
        poses->syncFavorites(!focusedView && !canvas->playing && !canvas->cameraPreview && !s.childTarget());
    }

    void alert(const QString &message) { QMessageBox::warning(this, "Pluto", message); }

    void finishPendingBackup() {
        auto *task=pendingBackup;
        if (!task) return;
        task->wait();
        pendingBackup=nullptr;
        // Even a now-outdated snapshot owns its path, hash and revision.
        // Retain these for the next checkpoint and for safe cleanup.
        library=std::move(task->library);
        if (task->saved) backupVersion=task->version;
        if (task->version==s.version && unsaved()) {
            status->setToolTip(task->error);
            status->setText(task->saved ? "Backed up" : "Backup failed");
        }
        task->deleteLater();
    }

    void clearBackup() {
        finishPendingBackup();
        library.clearBackup();
        backupVersion.reset();
    }

    void backup() {
        if (pendingBackup || canvas->tracing || !unsaved() || QApplication::activeModalWidget()) return;
        if (s.version==backupVersion && library.hasBackup()) return;
        backupVersion.reset();
        status->setText("Backing up…");
        status->setToolTip({});
        auto *task=new BackupTask(this,library,inSource() ? updatedHost() : s.project.doc,s.version);
        if (preferences && !savedVersionTask) {
            task->projectId=inSource()?parents.front().session.project.id:s.project.id;
            task->interval=std::clamp(preferences->value("history/minutes",20).toInt(),0,1440);
            task->retention=std::clamp(preferences->value("history/count",5).toInt(),1,30);
        }
        pendingBackup=task;
        connect(task,&QThread::finished,this,[this,task] {
            // Save, project replacement or Undo may already have consumed it.
            if (pendingBackup==task) finishPendingBackup();
        },Qt::QueuedConnection);
        task->start(QThread::LowPriority);
    }

    // A quick Save can precede the first recovery timer. Take a due
    // version there too without doing a second image encode on the UI thread.
    void scheduleSavedVersion() {
        if (!preferences || s.project.id.isEmpty() || savedVersionTask) return;
        const int minutes=std::clamp(preferences->value("history/minutes",20).toInt(),0,1440);
        if (!minutes) return;
        const int keep=std::clamp(preferences->value("history/count",5).toInt(),1,30);
        const auto id=s.project.id;
        auto *task=QThread::create([doc=s.project.doc,id,minutes,keep]{
            QString error;
            if (!ProjectLibrary::keepVersion(doc,id,minutes,keep,error))
                qWarning()<<"Could not save a local project version"<<error;
        });
        task->setParent(this);
        savedVersionTask=task;
        connect(task,&QThread::finished,this,[this,task] {
            if (savedVersionTask==task) savedVersionTask=nullptr;
            task->deleteLater();
        },Qt::QueuedConnection);
        task->start(QThread::LowPriority);
    }

    void versions() {
        if (inSource() || s.project.id.isEmpty()) {
            alert("Return to a saved project to view its versions.");return;
        }
        prepare();
        finishPendingBackup();
        if (savedVersionTask) savedVersionTask->wait();
        QDialog dialog(this);
        dialog.setWindowTitle("Project versions");
        dialog.resize(454,410);
        auto *box=new QVBoxLayout(&dialog);
        auto *info=new QLabel(QString("%1  ·  %2 × %3  ·  %4 fps\n%5 scenes  ·  %6 symbols  ·  %7 audio assets")
            .arg(name()).arg(s.project.doc.size.width()).arg(s.project.doc.size.height()).arg(s.project.doc.fps)
            .arg(s.project.doc.sceneCount()).arg(s.project.doc.symbols.size()).arg(s.project.doc.audioAssets.size()));
        info->setTextFormat(Qt::PlainText);
        box->addWidget(info);
        auto *list=new QListWidget;
        box->addWidget(list);
        auto *options=new QFormLayout;
        auto *minutes=new QSpinBox;
        minutes->setRange(0,1440);minutes->setSuffix(" min");minutes->setSpecialValueText("Off");
        auto *keep=new QSpinBox;
        keep->setRange(1,30);
        minutes->setValue(preferences?preferences->value("history/minutes",20).toInt():20);
        keep->setValue(preferences?preferences->value("history/count",5).toInt():5);
        options->addRow("Automatic versions",minutes);
        options->addRow("Keep latest versions",keep);
        box->addLayout(options);
        auto *note=new QLabel("Versions keep all scenes, editable layers and original audio locally. Older versions rotate. "
                              "Open copy starts an unsaved project and leaves the master and snapshot intact.");
        note->setWordWrap(true);box->addWidget(note);
        auto *buttons=new QDialogButtonBox;
        auto *capture=buttons->addButton("Save version",QDialogButtonBox::ActionRole);
        auto *restore=buttons->addButton("Open copy",QDialogButtonBox::ActionRole);
        auto *done=buttons->addButton("Done",QDialogButtonBox::AcceptRole);
        box->addWidget(buttons);
        auto reload=[&] {
            list->clear();
            for (const auto &path:library.versions(s.project.id)) {
                auto *item=new QListWidgetItem(ProjectLibrary::versionLabel(path),list);
                item->setData(Qt::UserRole,path);
                item->setToolTip(item->text()+"\n"+path);
            }
            restore->setEnabled(list->count()>0);
            if (list->count()) list->setCurrentRow(0);
        };
        reload();
        connect(capture,&QPushButton::clicked,&dialog,[&]{
            QString error;
            if (!library.keepVersion(s.project.doc,s.project.id,0,keep->value(),error)) alert(error);
            reload();
        });
        std::optional<Project> loaded;
        connect(restore,&QPushButton::clicked,&dialog,[&]{
            if (!list->currentItem()) return;
            QString error;
            loaded=load(list->currentItem()->data(Qt::UserRole).toString(),error);
            if (!loaded) alert(error); else dialog.accept();
        });
        connect(done,&QPushButton::clicked,&dialog,&QDialog::accept);
        if (!dialog.exec()) return;
        if (preferences) {
            preferences->setValue("history/minutes",minutes->value());
            preferences->setValue("history/count",keep->value());
        }
        if (loaded && confirm()) {
            loaded->id.clear();loaded->revision=0;loaded->manifestHash.clear();
            install(std::move(*loaded),{},true,false);
        }
    }

    void exportCompatibility() {
        if (!prepareChange()) return;
        auto path=QFileDialog::getSaveFileName(this,"Compatibility copy · active scene only · flattened frames and mono audio",
            QDir(projectFolders.root()).filePath(fileStem()+"-compatibility.celproj"),"Project (*.celproj)");
        if (path.isEmpty()) return;
        if (!path.endsWith(".celproj",Qt::CaseInsensitive)) path+=".celproj";
        if (QFileInfo::exists(path)) return alert("Choose a new project name for this copy.");
        runExport(this,"compatibility copy",s.project.doc.length,[doc=s.project.doc,path](const auto &progress){
            return compatibilityCopy(doc,path,progress);
        });
    }

    bool ensureLibrary() {
        if (!projectFolders.configured()) {
            const auto location=QFileDialog::getExistingDirectory(this,"Choose a folder for your Pluto library",projectFolders.root());
            if (location.isEmpty()) return false;
            QString error;
            if (!(home?home->changeRoot(location,error):projectFolders.setRoot(location,error))) {
                alert(error);
                return false;
            }
        }
        if (projectFolders.accessible(projectFolders.top())) return true;
        alert("Reconnect the library drive or choose a different location in Home settings.");
        return false;
    }

    void rememberSaved(const QString &path,const Project &project) {
        QString warning;
        library.remember(path,project,&warning);
        if (!warning.isEmpty()) alert("The project is on disk, but Home could not update its listing. "+warning);
    }

    void importProjectCopy() {
        if (!ensureLibrary()) return;
        const auto source=QFileDialog::getExistingDirectory(this,"Import a copy of a .celproj package",projectFolders.root());
        if (!source.isEmpty()) importPackage(source);
    }

    void importPackage(const QString &source) {
        QString error;
        auto copy=cel::load(source,error);
        if (!copy) {alert(error);return;}
        if (copy->recovered) {alert("This package needs recovery. Use Open project to inspect the recovered revision first.");return;}
        auto folder=home->destination();
        auto label=projectFolders.suggestedName(folder,copy->doc.name);
        if (!libraryDestination(this,projectFolders,folder,label,"Import project copy") || !confirm()) return;
        copy->doc.name=label;
        const auto path=projectFolders.createProject(folder,*copy,error);
        if (path.isEmpty()) {alert(error);return;}
        rememberSaved(path,*copy);
        install(std::move(*copy),path,false,false);
    }

    void exportEditableCopy() {
        if (!resolveTransform()) return;
        while (inSource()) if (!leaveSource(true)) return;
        prepare();
        auto path=QFileDialog::getSaveFileName(this,"Export editable project",fileStem()+".celproj","Project (*.celproj)");
        if (path.isEmpty()) return;
        if (!path.endsWith(".celproj",Qt::CaseInsensitive)) path+=".celproj";
        if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) return alert("Choose an unused name for the exported project.");
        const auto parent=QFileInfo(path).dir().canonicalPath();
        if (parent.isEmpty() || parent.contains("/Pluto Library/Projects",Qt::CaseInsensitive) ||
            parent.contains(QRegularExpression("\\.celproj(/|$)",QRegularExpression::CaseInsensitiveOption))) {
            alert("Choose a destination outside the library and any existing project.");
            return;
        }
        QString error;
        Project copy{s.project.doc,{},0};
        QTemporaryDir staging(QDir(parent).filePath(".pluto-export-XXXXXX"));
        if (!staging.isValid()) return alert(staging.errorString());
        if (!cel::save(staging.path(),copy,error)) return alert(error);
        if (!QDir().rename(staging.path(),path)) return alert("Could not publish the exported project. Choose another name.");
        staging.setAutoRemove(false);
    }

    bool saveAs(bool copy) {
        if (!resolveTransform()) return false;
        while (inSource()) if (!leaveSource(true)) return false;
        prepare();
        QString path = s.path;
        Project project = s.project;
        const bool hasBoards=!project.doc.references.boards.isEmpty();
        const bool needsCopy=project.legacy || (!path.isEmpty() && !savedReferences &&
            (hasBoards || (!savedExpanded && project.doc.expanded()) || (!savedTools && project.doc.storesTools()) ||
             (!savedSpacing && project.doc.storesSpacing())));
        const bool managed=ProjectFolders::inStorage(path);
        const auto folder=managed?projectFolders.folderForProject(path):QString{};
        const bool differentLibrary=managed && !projectFolders.managedPath(path);
        if (path.isEmpty() || copy || needsCopy || differentLibrary) {
            if (!ensureLibrary()) return false;
            auto destination=folder.isEmpty()?projectFolders.top():folder;
            const QString version=hasBoards ? "P7.8" : "P7.5";
            const auto purpose=needsCopy?"Save a "+version+" copy":copy?QString("Save as"):
                differentLibrary?QString("Save a copy in this library"):QString("Save project");
            auto title=projectFolders.suggestedName(destination,project.doc.name+(needsCopy?"-"+version:QString{}));
            if (!libraryDestination(this,projectFolders,destination,title,purpose)) return false;
            project.doc.name=title;
            QString error;
            path=projectFolders.createProject(destination,project,error);
            if (path.isEmpty()) {alert(error);return false;}
            finishSave(std::move(project),path);
            return true;
        }
        if (managed && folder.isEmpty()) {
            alert("Reconnect the library drive or use Save as to save a separate copy.");
            return false;
        }
        status->setText("Saving…");
        status->repaint();
        QString message;
        if (!cel::save(path, project, message)) {
            status->setText("Save failed");
            alert(message);
            return false;
        }
        finishSave(std::move(project),path);
        return true;
    }

    void finishSave(Project project,const QString &path) {
#ifdef PLUTO_CODEX_BRIDGE
        codex.invalidate();
#endif
        s.project = std::move(project);
        s.saved = s.version;
        s.path = path;
        savedExpanded=s.project.doc.expanded();
        savedTools=s.project.doc.storesTools();
        savedSpacing=s.project.doc.storesSpacing();
        savedReferences=!s.project.doc.references.boards.isEmpty();
        clearBackup();
        rememberSaved(path,s.project);
        scheduleSavedVersion();
        refresh();
    }

    bool confirm() {
        if (!resolveTransform()) return false;
        while (inSource()) if (!leaveSource(true)) return false;
        prepare();
        if (!s.dirty()) return true;
        auto choice = QMessageBox::question(this, "Unsaved changes", "Save changes to " + name() + "?",
                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        return choice == QMessageBox::Discard || (choice == QMessageBox::Save && saveAs(false));
    }

    void install(Project next, const QString &path, bool dirty, bool demo) {
        if (canvas->navigationHand) setHand(false);
        if (navigator) navigator->forgetView();
        leaveHome();
        canvas->nextStroke.reset();
#ifdef PLUTO_CODEX_BRIDGE
        lastEdit.clear();
        codex.invalidate();
#endif
        if (effectsOpen()) setMotion(false);
        timeline->resetSelection();
        clearBackup();
        savedExpanded=next.doc.expanded();
        savedTools=next.doc.storesTools();
        savedSpacing=next.doc.storesSpacing();
        savedReferences=!next.doc.references.boards.isEmpty();
        references->resetProject();
        s = Session{std::move(next), {0, demo ? 14 : 0, 0}, path, {}, {}, {}};
        pages->setCurrentIndex(0);
        const bool timed=selectTimeTrack(s.target.frame,true);
        const bool animated=!timed && selectMotionTrack(s.target.frame);
        if (!timed && !animated) selectFirstTrack(s.target.frame);
        if (dirty) s.version = ++s.sequence;
        resetSceneView();
        canvas->onion = false;
        canvas->selectRuler(0);
        showRulers=!s.project.doc.rulers.isEmpty();
        canvas->resetView();
        setMotion(animated);
        pages->setCurrentIndex(timed ? 2 : animated ? 1 : 0);
        if (timed) {
            dock->show();
            tracks->show();
            const int height=splitter->height();
            if (height>400) splitter->setSizes({height-236,236});
        }
        timeline->setZoom(100);
        tracks->horizontalScrollBar()->setValue(0);
        tracks->verticalScrollBar()->setValue(0);
        canvas->setFocus();
        refresh();
        if (profiles.current!=WorkspaceLayout{} && !focusedView) applyWorkspace();
    }

    void leaveHome() {
        if (!atHome()) return;
        home->hide();
        for (auto *action:hiddenForHome) action->setVisible(true);
        hiddenForHome.clear();
        centralWidget()->setEnabled(true);
        dock->setVisible(restoreInspector);
        syncPoseShortcuts();
        placeWorkspace();
        canvas->setFocus();
    }

    void placeHome() {
        const int y=menuBar()->isNativeMenuBar()?0:menuBar()->height();
        home->setGeometry(0,y,width(),height()-y);
        home->raise();
    }

    void showHome(bool active=true) {
        if (atHome()) return;
        if (!prepareChange()) return;
        if (settingsPanel && settingsPanel->isVisible()) closeWorkspace();
#ifdef PLUTO_CODEX_BRIDGE
        codex.invalidate();
#endif
        if (!home) {
            home=new ProjectHome(library,projectFolders,this);
            home->hide();
            home->create=[this]{createProject(false);};
            home->demo=[this]{createProject(true);};
            home->browse=[this]{openProject(true);};
            home->importProject=[this]{importProjectCopy();};
            home->open=[this](const QString &path){requestOpen(path);};
            home->resume=[this]{leaveHome();};
            home->closeAndRename=[this](ProjectEntry item,QString title,QString &error) -> QString {
                if (inSource() || s.path.isEmpty() || QFileInfo(item.path)!=QFileInfo(s.path) ||
                    item.manifestHash!=s.project.manifestHash) {
                    error="The open project changed. Reopen its saved revision before renaming.";
                    return {};
                }
                if (item.folderId.isEmpty() && ProjectFolders::renamedPath(item.path,title,error).isEmpty()) return {};
                if (!confirm()) return {};
                // Saving an older format may have taken us to a new copy.
                // Never rename the old package on behalf of that copy.
                if (QFileInfo(item.path)!=QFileInfo(s.path)) {
                    home->present(name(),s.path);
                    error="The project was saved as a new copy. Select that copy to rename it.";
                    return {};
                }
                finishPendingBackup();
                item.manifestHash=s.project.manifestHash;
                if (!s.dirty()) {
                    item.fps=s.project.doc.fps;
                    item.frames=s.project.doc.length;
                    item.size=s.project.doc.outputSize();
                }
                // Keep the entire session intact until the on-disk rename
                // succeeds, including when the save prompt is cancelled.
                const auto path=library.renameProject(item,title,{},error);
                if (!path.isEmpty()) {
                    install({Document::create(false),{},0},{},false,false);
                    showHome(false);
                }
                return path;
            };
        }
        // Suppress editor shortcuts while searching or browsing. Keep File,
        // Help and their relevant commands available in the native menu bar.
        auto hideAction=[this](QAction *action) {
            if (!action->isVisible()) return;
            hiddenForHome.append(action);
            action->setVisible(false);
        };
        for (auto *a:menuBar()->actions())
            if (a->menu() && a->menu()->title()!="&File" && a->menu()->title()!="&Help") hideAction(a);
        for (auto it=actions.cbegin();it!=actions.cend();++it) {
            if (it.key()=="New project…" || it.key()=="Open project…" || it.key()=="Open folder…" ||
                it.key()=="Open demo" || it.key()=="About Pluto") continue;
            hideAction(it.value());
        }
        centralWidget()->setEnabled(false);
        restoreInspector=!dock->isHidden();
        dock->hide();
        drawer->hide();
        placeHome();
        home->present(active ? name()+(s.dirty()?" • Unsaved":"") : QString{},s.path);
        syncPoseShortcuts();
    }

    void createProject(bool demo) {
        prepare();
        if (demo) {
            if (confirm()) install({Document::create(true),{},0},{},false,true);
            return;
        }
        if (!ensureLibrary()) return;
        const auto folder=atHome()?home->destination():projectFolders.top();
        if (!projectFolders.accessible(folder)) {alert("Choose an available folder in Projects.");return;}
        QString selectedFolder=folder;
        bool startWithKeys=false;
        auto doc=newDocument(this,folder,[&](const QString &name) {
            return projectFolders.projectNameError(selectedFolder,name);
        },&startWithKeys,&selectedFolder,projectFolders.top(),&projectFolders);
        if (!doc || !confirm()) return;
        Project project{std::move(*doc),{},0};
        QString error;
        const auto path=projectFolders.createProject(selectedFolder,project,error);
        if (path.isEmpty()) {alert(error);return;}
        rememberSaved(path,project);
        install(std::move(project),path,false,false);
        motion->setAutoKey(startWithKeys);
        if (startWithKeys) setMotion(true);
    }

    void openProject(bool browse) {
        if (!browse && !atHome()) {showHome();return;}
        prepare();
        requestOpen(QFileDialog::getExistingDirectory(this,"Choose a .celproj folder",projectFolders.root()));
    }

    void requestOpen(const QString &path) {
        if (path.isEmpty()) return;
        if (!s.path.isEmpty() && QFileInfo(path)==QFileInfo(s.path)) {
            leaveHome();
            return;
        }
        if (confirm()) openPath(path);
    }

    void openPath(const QString &path) {
        QString message;
        auto project = cel::load(path, message);
        if (!project) {
            alert(message);
            return;
        }
        const bool recover = project->recovered || library.isBackup(path);
        if (recover) {
            alert(message.isEmpty() ? "Opened a recovery copy. Save it to a new project folder." : message);
        } else if (!ProjectFolders::inStorage(path) || projectFolders.managedPath(path)) rememberSaved(path,*project);
        install(std::move(*project), recover ? QString{} : path, recover, false);
    }

    void png() {
        prepare();
        refresh();
        auto file = QFileDialog::getSaveFileName(this, "Export current frame",
                          fileStem() + "-" + two(s.target.frame + 1) + ".png", "PNG (*.png)");
        if (file.isEmpty()) return;
        if (!file.endsWith(".png", Qt::CaseInsensitive)) file += ".png";
        QSaveFile output(file);
        if (!output.open(QIODevice::WriteOnly) || !s.project.doc.image(s.target.frame).save(&output, "PNG") ||
            !output.commit()) alert("PNG export failed. " + output.errorString());
    }

    void traces(bool write) {
        canvas->finish();stop();
        if(write) {
            auto path=QFileDialog::getSaveFileName(this,"Save stroke",QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(s.trace.device+".json"),"Stroke (*.json)");
            if(path.isEmpty()) return;
            QSaveFile f(path);
            auto bytes=QJsonDocument(s.trace.toJson()).toJson(QJsonDocument::Compact);
            if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit()) alert(f.errorString());
        } else {
            auto path=QFileDialog::getOpenFileName(this,"Replay stroke",{},"Stroke (*.json)");
            if(path.isEmpty()) return;
            QFile f(path);
            if(!f.open(QIODevice::ReadOnly)||f.size()>16*1024*1024) return alert("Unable to read this stroke.");
            auto trace=Stroke::parse(QJsonDocument::fromJson(f.readAll()).object());
            if(!trace) return alert("Invalid stroke file.");
            canvas->setReplayTrace(*trace);preview->setChecked(true);canvas->replay(true);refresh();
        }
    }

    bool eventFilter(QObject *object,QEvent *event) override {
        // Backspace on the canvas removes a pin. A selected timeline diamond
        // keeps the Delete keys shortcut until the next canvas press.
        if (object==canvas && event->type()==QEvent::ShortcutOverride &&
            puppet->animating() && !timeline->hasSelectedKeys()) {
            const auto *key=static_cast<QKeyEvent *>(event);
            if (key->modifiers()==Qt::NoModifier &&
                (key->key()==Qt::Key_Backspace || key->key()==Qt::Key_Delete)) {
                event->accept();
                return true;
            }
        }
        if (event->type()==QEvent::MouseButtonRelease &&
            (object->objectName()=="projectLogo" || object->objectName()=="projectWordmark") &&
            static_cast<QMouseEvent *>(event)->button()==Qt::LeftButton) {
            showHome();
            return true;
        }
        if ((object==dock || object==canvas) && (event->type()==QEvent::Resize ||
            event->type()==QEvent::Move || event->type()==QEvent::Show)) placeDrawer();
        if (object==tracks && (event->type()==QEvent::Show || event->type()==QEvent::Hide)) {
            const bool visible=event->type()==QEvent::Show;
            collapse->setIcon(workspaceIcon(visible ? Glyph::Timeline : Glyph::ExpandTimeline));
        }
        if (object==canvas && event->type()==QEvent::Resize) placeHand();
        if (event->type()==QEvent::Resize && (object==top || object==transport)) {
            const auto width=static_cast<QResizeEvent *>(event)->size().width();
            const bool compact=width<925;
            const bool narrow=width<825;
            if (object==top) {
                // Leave room for the rig, bones and mesh controls without
                // taking a pixel from the canvas when the selection changes.
                box(top)->setSpacing(narrow?0:2);
                box(top)->setContentsMargins(narrow?4:8,0,narrow?4:8,0);
                sceneList->setFixedWidth(narrow?78:compact?96:135);
                title->setMinimumWidth(narrow?34:46);
                top->findChild<QLabel *>("projectWordmark")->setVisible(!compact);
                top->findChild<QPushButton *>("saveProject")->setVisible(!compact);
            } else {
                box(transport)->setSpacing(narrow?0:3);
                box(transport)->setContentsMargins(narrow?4:8,0,narrow?4:8,0);
                for (auto *b:drawingControls->findChildren<QPushButton *>("exposureShortcut"))
                    b->setVisible(!compact);
                updateTransportLabels(width);
            }
        }
        return QMainWindow::eventFilter(object,event);
    }

    QString binding(const QString &id) const {
        const auto *a=actions.value(id);
        return a ? a->shortcut().toString(QKeySequence::NativeText) : QString{};
    }
    QString withKey(const QString &text,const QString &id) const {
        const auto key=binding(id);
        return key.isEmpty() ? text : text+"  ·  "+key;
    }

    void addShortcutEditor(QMenu &menu,const QString &id) {
        if (shortcuts.indexOf(id)<0) return;
        if (!menu.isEmpty()) menu.addSeparator();
        auto *edit=menu.addAction(withKey("Edit shortcut…",id),this,[this,id] {
            openWorkspace(true);
            settingsPanel->focusShortcut(id);
        });
        edit->setObjectName("editToolShortcut");
        edit->setData(id);
    }

    void shortcutHints() {
        for (auto *button:findChildren<QPushButton *>()) {
            const auto id=button->property("commandId").toString();
            if (!id.isEmpty()) button->setToolTip(withKey(id,id));
        }
        const auto hint=[this](QWidget *area,const QString &object,const QString &caption,const QString &id) {
            if (auto *b=area->findChild<QPushButton *>(object)) {
                b->setToolTip(withKey(caption,id));
                b->setAccessibleName(caption);
            }
        };
        hint(sheet,"sheetAdd","New blank drawing here","Add drawing");
        hint(sheet,"sheetSplit","Split a hold at this frame","Split hold");
        hint(sheet,"sheetDuplicate","Duplicate after this drawing","Duplicate drawing");
        hint(sheet,"sheetDelete","Delete selected drawings","Delete drawing");
        hint(onions,"onionEye","Show or hide onion skins","Onion skins");
        hint(references,"refVisible","Show or hide floating images","Show or hide references");
        hint(references,"refClose","Keep images on canvas and close","Reference boards");
        figureTool->setToolTip(withKey("Shapes","Shapes")+"   ·   Right-click to choose a shape");
        shapeToggle->setToolTip(withKey("Hold at the end of a stroke to recognize a shape","Shape Assist"));
        selectTool->setToolTip(withKey(SelectionPanel::name(lastLasso),"Select")+"   ·   Right-click for selection tools");
        onion->setToolTip(withKey("Onion skins","Onion skins")+"\n"+
            withKey("Right-click for Shift & Trace and Inbetween Assist","Onion settings…"));
    }

    void placeWorkspace() {
        if (atHome()) {placeHome();return;}
        placeDrawer();
        if (!settingsPanel || !settingsPanel->isVisible()) return;
        const int y=centralWidget()->y()+52;
        const int w=380;
        // Anchor away from the inspector so a width adjustment never moves
        // the slider under the pointer.
        const int x=profiles.current.inspectorLeft ? width()-w-62 : 62;
        settingsPanel->setGeometry(x,y,w,std::min(settingsPanel->preferredHeight(),height()-y-10));
        settingsPanel->raise();
    }

    void closeWorkspace() {
        if (!settingsPanel) return;
        settingsPanel->hide();
        workspaceButton->setChecked(false);
        canvas->setFocus();
    }

    void openWorkspace(bool keyboard) {
        if (settingsPanel->isVisible() && !keyboard) {closeWorkspace();return;}
        if (focusedView) toggleFocus();
        prepare();closeTime();
        settingsPanel->open(keyboard);
        workspaceButton->setChecked(true);
        placeWorkspace();
        refresh();
    }

    void saveWorkspace(bool keys=false) {
        if (!preferences) return;
        if (keys) shortcuts.save(*preferences);
        else profiles.save(*preferences);
        // QSettings batches writes between events. Report a filesystem
        // error after the user finishes dragging a divider or a slider.
        flushPreferences.start(240);
    }

    void syncWorkspaceSize() {
        if (!settingsPanel || focusedView) return;
        const auto &l=profiles.current;
        if (l.inspector && !dock->isHidden()) {
            const int widthCap=std::max(285,width()-730);
            resizeDocks({dock},{std::min(l.inspectorWidth,widthCap)+42},Qt::Horizontal);
        }
        if (l.timeline && !tracks->isHidden() && splitter->height()>100) {
            const int h=splitter->height();
            const int th=std::clamp(l.timelineHeight,tracks->minimumHeight(),
                std::max(tracks->minimumHeight(),h-374-splitter->handleWidth()));
            splitter->setSizes({h-th-splitter->handleWidth(),th});
            if (canvas->motionMode()) drawingSplit=splitter->sizes();
        }
    }

    void placeHand() {
        if (!handBar || !canvas->navigationHand) return;
        const QRect area=transform->actionViewport ? transform->actionViewport() : canvas->rect();
        const int w=std::max(0,std::min(area.width()-6,296));
        handBar->setGeometry(area.center().x()-w/2,area.top()+8,w,46);
        handBar->raise();
    }
    void setHand(bool on) {
        if (on && !canvas->acceptsNavigation()) {hand->setChecked(false);return;}
        if (on && !handBar) {
            handBar=new QFrame(canvas);
            handBar->setObjectName("handBar");
            handBar->setStyleSheet(ui::style("#handBar{background:@panel;border:1px solid @line;border-radius:7px;}#handBar QPushButton{padding:0;}"));
            auto *strip=new QHBoxLayout(handBar);
            if (profiles.current.inspectorLeft) strip->setDirection(QBoxLayout::RightToLeft);
            strip->setContentsMargins(4,3,4,3);strip->setSpacing(2);
            const auto item=[&](QString id,Glyph icon,QString help,std::function<void()> run) {
                auto *b=button(strip,{},help,run);
                b->setObjectName("hand"+id);
                b->setIcon(workspaceIcon(icon));
                b->setFixedHeight(38);b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
                strip->setStretchFactor(b,1);
            };
            item("Out",Glyph::Minus,"Zoom out",[this]{actions["Zoom out"]->trigger();});
            item("In",Glyph::Plus,"Zoom in",[this]{actions["Zoom in"]->trigger();});
            item("Fit",Glyph::Fit,"Fit canvas",[this]{canvas->fitStage();});
            item("Left",Glyph::Undo,"Rotate left 15°",[this]{canvas->rotate(-15);});
            item("Right",Glyph::Redo,"Rotate right 15°",[this]{canvas->rotate(15);});
            item("Reset",Glyph::Level,"Reset view",[this]{canvas->resetView();});
            item("Done",Glyph::Check,"Return to previous tool",[this]{setHand(false);});
        }
        canvas->navigationHand=on;
        hand->setChecked(on);
        if (handBar) {handBar->setVisible(on);placeHand();}
        canvas->setFocus();
        canvas->updateCursor();
    }

    void syncNavigation(bool artworkChanged=false) {
        placeHand();
        if (fillPanel) fillPanel->placeRetry();
        if (selectionActions) selectionActions->place();
        if (!navigator) return;
        const double value=canvas->viewScale()*100;
        scale->setText(QString::number(value,'f',value<10 ? 1 : 0)+"%");
        actions["Auto fit"]->setChecked(canvas->autoFit());
        for (const auto *key:{"Fit once","Auto fit","Actual size","Reset rotation"})
            actions[key]->setEnabled(canvas->acceptsNavigation());
        navigator->sync(artworkChanged);
    }

    void showNavigator(bool show) {
        profiles.current.navigator=show;
        actions["Navigator"]->setChecked(show);
        toolButtons["Navigator"]->setChecked(show);
        navigator->setVisible(show && !focusedView);
    }

    void toggleNavigator() {
        const bool reveal=focusedView || !profiles.current.navigator;
        if (focusedView) toggleFocus();
        showNavigator(reveal);
        rememberPanels();
    }

    void applyWorkspace() {
        if (atHome()) return;
        if (focusedView) toggleFocus();
        const auto &l=profiles.current;
        if (canvas->lightSurround!=l.light) {
            canvas->lightSurround=l.light;
            ui::setLight(l.light);
            setEditorPalette(*qApp);
            brushStudioButton->setIcon(brushWrenchIcon());
            brushButton->sync(canvas->brush,canvas->penSize,canvas->strength);
            shapeToggle->setIcon(SelectionPanel::icon(Shape::Ellipse));
            wandTool->setIcon(SelectionPanel::icon(Shape::Wand));
            selectTool->setIcon(SelectionPanel::icon(lastLasso));
            rulerTool->setIcon(RulerBar::icon(RulerKind::Straight));
            figureTool->setIcon(FigurePanel::toolIcon());
            for (auto *widget:QApplication::allWidgets()) {
                const auto css=widget->styleSheet();
                const auto updated=ui::refreshStyle(css);
                if (updated!=css) widget->setStyleSheet(updated);
                widget->update();
            }
        }
        canvas->contextOpacity=l.contextOpacity;
        canvas->cameraDarkness=l.cameraDarkness;
        canvas->alwaysShade=l.alwaysShade;
        canvas->onions.wrap=l.wrapOnions;
        canvas->onions.linked=l.linkOnions;
        if (l.linkOnions) canvas->next.opacity=canvas->previous.opacity;
        actions["Drawing thumbnails"]->setChecked(l.thumbnails);
        timeline->setThumbnails(l.thumbnails);
        {
            // Apply both option buttons before writing anything back. Each
            // individual toggle reports the full pair, including its sibling.
            QScopedValueRollback guard(applyingKeyPreferences,true);
            motion->setAutoKey(l.autoKey);
            motion->setAnchorFirst(l.anchorFirst);
            motion->setManualFirst(l.manualFirst);
            timeline->manualFirst=l.manualFirst;
            timeline->effectAnchorFirst=l.anchorFirst;
            timeline->setKeyFilters(l.allKeyLayers,l.keyedOnly,l.summaryAlways,l.selectedEffectOnly);
            if (activeInspector()==puppet && puppet->animating()) puppet->sync();
        }
        if (activeInspector()==onions) onions->sync();
        top->setVisible(l.header);
        const auto area=l.inspectorLeft?Qt::LeftDockWidgetArea:Qt::RightDockWidgetArea;
        if (dockWidgetArea(dock)!=area) addDockWidget(area,dock);
        dock->setVisible(l.inspector);
        tracks->setVisible(l.timeline);
        stageRow->setDirection(l.toolsRight?QBoxLayout::RightToLeft:QBoxLayout::LeftToRight);
        auto *buttons=static_cast<QVBoxLayout *>(rail->layout());
        if (stripOrder!=l.order || hiddenTools!=l.hidden) {
            stripOrder=l.order;hiddenTools=l.hidden;
            while (buttons->count()) delete buttons->takeAt(0);
            for (const auto &id:l.order) {
                auto *button=toolButtons.value(id);
                if (!button) continue;
                if (id=="Fit canvas" && id==l.order.last()) buttons->addStretch();
                buttons->addWidget(button);
                button->setVisible(!l.hidden.contains(id));
            }
            if (l.order.last()!="Fit canvas") buttons->addStretch();
        }
        rail->setVisible(l.tools && l.hidden.size()!=l.order.size());
        static_cast<ToolRail *>(rail)->fitButtons();
        layout()->activate();
        centralWidget()->layout()->activate();
        syncWorkspaceSize();
        placeWorkspace();
        navigator->restore(l);
        showNavigator(l.navigator);
        actions["Tool strip"]->setChecked(l.tools);
        actions["Top bar"]->setChecked(l.header);
        settingsPanel->sync();
        canvas->update();
    }

    void selectLayout(const QString &id) {
        if (!profiles.select(id)) return;
        applyWorkspace();
        saveWorkspace();
    }

    void rebuildLayoutsMenu() {
        layoutMenu->clear();
        for (const auto &id:profiles.names()) {
            auto *a=layoutMenu->addAction(QString(id).replace("&","&&"));
            a->setCheckable(true);a->setChecked(id==profiles.active);
            connect(a,&QAction::triggered,this,[this,id]{selectLayout(id);});
        }
    }

    void rememberPanels() {
        saveWorkspace();
        if (settingsPanel->isVisible()) settingsPanel->sync();
    }

    void setupWorkspace(bool remember) {
        for (const auto &id:commandOrder)
            shortcuts.add(id,actions.value(id)->property("category").toString(),actions.value(id));
        if (remember) {
            preferences=std::make_unique<QSettings>(QSettings::IniFormat,QSettings::UserScope,"Pluto","workspace");
            profiles.load(*preferences);
            shortcuts.load(*preferences);
        }
        navigator=new NavigatorPanel(canvas);
        navigator->closeRequested=[this]{toggleNavigator();};
        navigator->placementChanged=[this]{navigator->store(profiles.current);rememberPanels();};
        canvas->viewChanged=[this]{syncNavigation();};
        motion->frameImage=[this](QSize size){return canvas->framingPreview(size);};
        canvas->previewChanged=[this]{
            if (pages->currentWidget()==motion && s.row().camera) motion->updateImage();
            if (canvas->tool==Tool::Fill) syncFillThreshold();
            navigator->sync(true);
        };
        settingsPanel=new WorkspacePanel(profiles,shortcuts,this);
        settingsPanel->closeRequested=[this]{closeWorkspace();};
        settingsPanel->pageChanged=[this]{placeWorkspace();};
        settingsPanel->changed=[this]{applyWorkspace();saveWorkspace();};
        settingsPanel->toolIcon=[this](const QString &id){return toolButtons.value(id)->icon();};
        settingsPanel->toolShortcut=[this](const QString &id){return binding(id);};
        shortcuts.changed=[this]{shortcutHints();saveWorkspace(true);refresh();};
        shortcutHints();
        flushPreferences.setSingleShot(true);
        connect(&flushPreferences,&QTimer::timeout,this,[this]{
            if (!preferences) return;
            preferences->sync();
            if (preferences->status()!=QSettings::NoError) {
                settingsPanel->storeError();
                tip->setText("Could not save workspace preferences.");
            }
        });
        connect(splitter,&QSplitter::splitterMoved,this,[this]{
            if (focusedView || canvas->motionMode() || tracks->isHidden()) return;
            profiles.current.timelineHeight=std::clamp(tracks->height(),100,480);
            rememberPanels();
        });
        connect(dock,&QDockWidget::dockLocationChanged,this,[this](Qt::DockWidgetArea area){
            if (area!=Qt::LeftDockWidgetArea && area!=Qt::RightDockWidgetArea) return;
            if (profiles.current.inspectorLeft==(area==Qt::LeftDockWidgetArea)) return;
            profiles.current.inspectorLeft=area==Qt::LeftDockWidgetArea;
            rememberPanels();
            placeWorkspace();
        });
        connect(layoutMenu,&QMenu::aboutToShow,this,[this]{rebuildLayoutsMenu();});
        if (profiles.current!=WorkspaceLayout{})
            QTimer::singleShot(0,this,[this]{applyWorkspace();});
    }

    void resizeEvent(QResizeEvent *event) override {
        QMainWindow::resizeEvent(event);
        placeWorkspace();
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button()==Qt::LeftButton) beforeDockWidth=dock->width();
        QMainWindow::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        QMainWindow::mouseReleaseEvent(event);
        if (beforeDockWidth>0 && beforeDockWidth!=dock->width() && dock->isVisible() && !focusedView) {
            profiles.current.inspectorWidth=std::clamp(dock->width()-42,285,440);
            rememberPanels();
        }
        beforeDockWidth=0;
    }

    void closeEvent(QCloseEvent *event) override {
        if (!confirm()) {
            event->ignore();
            return;
        }
#ifdef PLUTO_CODEX_BRIDGE
        codex.stop();
#endif
        if (inkSave.isActive()) saveInks();
        if (preferences) preferences->sync();
        clearBackup();
        event->accept();
    }

    bool event(QEvent *event) override {
        if (event->type() == QEvent::WindowDeactivate && canvas) canvas->finish();
        return QMainWindow::event(event);
    }

    QAction *command(QMenu *menu, QString caption, QKeySequence key, std::function<void()> action) {
        auto *item = menu->addAction(caption);
        if (!key.isEmpty()) item->setShortcut(key);
        connect(item, &QAction::triggered, this, [action] { action(); });
        item->setProperty("category",menu->title().remove('&'));
        commandOrder.append(caption);
        actions.insert(caption, item);
        return item;
    }

    QPushButton *control(QBoxLayout *row, const QString &text, const QString &commandName) {
        auto *action = actions.value(commandName);
        const auto shortcut = action->shortcut().toString(QKeySequence::NativeText);
        auto *b = button(row, text, commandName + (shortcut.isEmpty() ? "" : "  " + shortcut),
                         [action] { action->trigger(); });
        b->setProperty("commandId",commandName);
        connect(action,&QAction::enabledChanged,b,&QPushButton::setEnabled);
        b->setEnabled(action->isEnabled());
        return b;
    }

    void aboutPluto() {
        QDialog dialog(this);
        dialog.setWindowTitle("About Pluto");
        dialog.setObjectName("aboutPluto");
        dialog.setFixedSize(344,348);
        dialog.setStyleSheet(R"(
            QDialog#aboutPluto { background:#282A2D; }
            QLabel#brandName { font-size:34px;font-weight:700;color:#EBEDF0; }
            QLabel#version { font-size:12px;color:#B3B8C0; }
            QLabel#product { font-size:14px;color:#8CBDF2; }
        )");
        auto *stack=new QVBoxLayout(&dialog);
        stack->setContentsMargins(20,22,20,20);
        stack->setSpacing(4);
        auto center=[&](QString id,QString text){
            auto *label=new QLabel(text);
            label->setObjectName(id);
            stack->addWidget(label,0,Qt::AlignCenter);
            return label;
        };
        auto mark=QPixmap(":/assets/brand/pluto-mark.png").scaled(296,296,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        mark.setDevicePixelRatio(2.);
        center("brandMark",{})->setPixmap(mark);
        center("brandName",qApp->applicationDisplayName());
        center("product","Drawing & animation");
        center("version","Version "+qApp->applicationVersion());
        stack->addStretch();
        auto *close=new QPushButton("Close");
        close->setDefault(true);
        close->setFixedWidth(96);
        stack->addWidget(close,0,Qt::AlignCenter);
        connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
        dialog.exec();
    }

#ifdef PLUTO_CODEX_BRIDGE
    void setupCodex(QMenu *file) {
        codex.blocked=[this]() -> QString {
            if (atHome()) return "Open a project or return to the editor in Pluto.";
            if (inSource()) return "Return to the main scene in Pluto. A symbol timeline is open.";
            if (QApplication::activeModalWidget() || QApplication::activePopupWidget() ||
                (settingsPanel && settingsPanel->isVisible()) || timeEditing())
                return "Finish the active dialog or timing edit in Pluto.";
            if (QApplication::mouseButtons()!=Qt::NoButton || !canvas->acceptsExternalEdit() ||
                (effectsOpen() && (live->dragging() || live->picking() || canvas->fx.inspect.cycleFrame>=0)) ||
                (activeInspector()==transform && transform->active()) || puppet->active())
                return "Finish the current gesture, preview or playback in Pluto before editing.";
            return {};
        };
        codex.install=[this](Project project,QString path,bool dirty) {
            prepare();
            if (!path.isEmpty()) library.remember(path,project);
            install(std::move(project),path,dirty,false);
        };
        codex.saved=[this](Project project,QString path){finishSave(std::move(project),path);};
        codex.history=[this](bool back){
            history(back);
            syncConnection(back?"Undo":"Redo");
        };
        codex.showFrame=[this](int frame){seek(frame);timeline->revealPlayhead();};
        codex.changed=[this] {
            timeline->resetSelection();
            layers->clearSelection();
            refresh();
            timeline->revealPlayhead();
            syncConnection("Edited canvas");
            tip->setText("Codex updated the canvas. Use Undo to revert the edit.");
        };
        auto *action=command(file,"Connect to Codex",{},[this] {
            auto *link=actions["Connect to Codex"];
            if (link->isChecked()) {
                QString error;
                if (!codex.start(error)) {
                    link->setChecked(false);
                    tip->setText(error);
                    qWarning().noquote()<<error;
                    return;
                }
            } else codex.stop();
            syncConnection();
            setWindowTitle(codex.running() ? "Pluto · Codex connected" : "Pluto");
            tip->setText(codex.running() ? "Codex can now read and edit this canvas. Disconnect from File."
                                         : "Codex disconnected.");
        });
        action->setCheckable(true);
        action->setToolTip("Allow local tools running as your user to preview and edit the open canvas until disconnected.");
    }
#endif

    void menus() {
        auto *file = menuBar()->addMenu("&File");
        command(file, "Home", {}, [this] { showHome(); });
        command(file, "New project…", QKeySequence::New, [this] { createProject(false); });
        command(file, "Open project…", QKeySequence::Open, [this] { openProject(false); });
        command(file, "Open folder…", QKeySequence("Ctrl+Shift+O"), [this] { openProject(true); });
        command(file, "Open demo", {}, [this] { createProject(true); });
        file->addSeparator();
        command(file,"Project information…",{},[this]{
            prepare();
            projectInformation(this,s.project,s.path,s.target.frame,canvas->previewBytes(),
                               [this]{canvas->releasePreviews();});
        });
        command(file,"Project versions…",{},[this]{versions();})
            ->setToolTip("Save or open a local snapshot of the complete editable project");
        command(file, "Save project", QKeySequence::Save, [this] { saveAs(false); });
        command(file, "Save as…", QKeySequence::SaveAs, [this] { saveAs(true); })
            ->setToolTip("Continue in a new library project with all scenes, editable layers and original audio");
        command(file,"Export editable project…",{},[this]{exportEditableCopy();})
            ->setToolTip("Save a portable .celproj copy and keep editing this project");
        command(file,"Export compatibility copy…",{},[this]{exportCompatibility();})
            ->setToolTip("Active scene only · rendered exposures with mono sound for earlier Pluto releases");
#ifdef PLUTO_CODEX_BRIDGE
        setupCodex(file);
#endif
        command(file,"Import PSD…",{},[this]{importPsd();});
        command(file,"Import SVG…",{},[this]{graphic(GraphicEdit::Import);});
        command(file, "Import video…", {}, [this] { addMedia(false); });
        command(file, "Import background…", QKeySequence("Ctrl+I"), [this] { importImage(); });
        file->addSeparator();
        command(file,"Export animated PSD…",{},[this]{exportPsdAnimation();});
        command(file,"Export layered PSD…",{},[this]{exportPsd();});
        command(file, "Export current PNG…", QKeySequence("Ctrl+Shift+E"), [this] { png(); });
        auto output=[this,file](const QString &label,ExportKind kind,QKeySequence shortcut={}) {
            command(file,label,shortcut,[this,kind] {
                prepare();
                refresh();
                exportAnimation(this,s.project.doc,fileStem(),kind,s.target.frame,loop.first,loop.last);
            });
        };
        output("Export animated GIF…",ExportKind::Gif);
        output("Export transparent video…",ExportKind::AlphaMovie);
        output("Export image sequence…",ExportKind::Images,QKeySequence("Ctrl+Alt+E"));
        command(file, "Import image sequence…", {}, [this] { importFrames(); });
        output("Export MP4…",ExportKind::ReviewMovie,QKeySequence("Ctrl+Alt+M"));
        auto *scenes = menuBar()->addMenu("&Scene");
        auto sceneAction = [&](QString name, SceneEdit action) {
            command(scenes, name, {}, [this, action] { editScene(action); });
        };
        sceneAction("New scene…", SceneEdit::Add);
        sceneAction("Duplicate scene…", SceneEdit::Duplicate);
        sceneAction("Rename scene…", SceneEdit::Rename);
        sceneAction("Move earlier", SceneEdit::Earlier);
        sceneAction("Move later", SceneEdit::Later);
        sceneAction("Delete scene", SceneEdit::Remove);
        scenes->addSeparator();
        command(scenes, "Scene duration…", QKeySequence("Ctrl+Shift+L"), [this] { editScene(SceneEdit::Duration); });
        command(scenes, "Project frame rate…", {}, [this] { editRate(); });
        command(scenes,"Extend canvas…",QKeySequence("Ctrl+Shift+C"),[this]{extendCanvas();});
        command(scenes,"Crop canvas…",{},[this]{extendCanvas(true);});
        auto *camera = menuBar()->addMenu("&Camera");
        camera->addAction(actions["Crop canvas…"]);
        camera->addAction(actions["Extend canvas…"]);
        command(camera,"Add or select camera",QKeySequence("Shift+C"),[this]{selectCamera();});
        command(camera,"Camera preview",Qt::Key_J,[this]{previewCamera();})->setCheckable(true);
        command(camera,"Reset parallax origin",{},[this]{resetParallaxOrigin();})
            ->setToolTip("Anchor unlocked parallax effects to the current camera position");
        command(camera,"Camera guide",{},[this]{toggleGuide();})->setCheckable(true);
        camera->addSeparator();
        command(camera,"Remove camera",{},[this]{removeCamera();});
        auto *symbol = menuBar()->addMenu("S&ymbols");
        command(symbol,"Project assets…",QKeySequence("Ctrl+Shift+A"),[this]{assets();});
        command(symbol,"Symbol library…",QKeySequence("Ctrl+L"),[this]{symbols(SymbolAction::Library);});
        command(symbol,"New symbol…",{},[this]{symbols(SymbolAction::New);});
        command(symbol,"Convert to symbol…",QKeySequence("Shift+B"),[this]{symbols(SymbolAction::Convert);});
        symbol->addSeparator();
        command(symbol,"Pose picker",Qt::Key_P,[this]{markersRequested=false;showPoses(!posesOpen() || !dock->isVisible());})->setCheckable(true);
        command(symbol,"Add frame marker…",QKeySequence("Shift+P"),[this]{
            if (!resolveTransform()) return;
            markersRequested=true;
            showPoses(true);
            poses->addMarker();
        });
        for (int i=0; i<int(poseShortcuts.size()); ++i) {
            poseShortcuts[i]=new QShortcut(QKeySequence(QString::number(i+1)),this);
            connect(poseShortcuts[i],&QShortcut::activated,this,[this,i]{poses->applyMarker(i);});
        }
        command(symbol,"Edit source",Qt::Key_U,[this]{symbols(SymbolAction::Edit);});
        command(symbol,"Instance settings…",QKeySequence("Shift+U"),[this]{symbols(SymbolAction::Settings);});
        command(symbol,"Make independent…",{},[this]{symbols(SymbolAction::Unlink);});
        symbol->addSeparator();
        command(symbol,"Apply and return",QKeySequence("Ctrl+Return"),[this]{leaveSource(true);});
        command(symbol,"Discard source edits",{},[this]{
            if (!resolveTransform()) return;
            if (!s.dirty() || QMessageBox::question(this,"Discard symbol edits?",
                "Discard edits made since entering this symbol?",QMessageBox::Discard | QMessageBox::Cancel,
                QMessageBox::Cancel)==QMessageBox::Discard) leaveSource(false);
        });
        auto *sound = menuBar()->addMenu("&Sound");
        command(sound, "Record voice…", {}, [this] { addMedia(true); });
        sound->addAction(actions["Import video…"]);
        command(sound, "Import sound…", QKeySequence("Ctrl+Alt+I"), [this] { audioEdit(true); });
        command(sound, "Edit sound…", {}, [this] { audioEdit(false); });
        sound->addSeparator();
        command(sound,"Mute layer audio",{},[this]{mediaFlag(false);})->setCheckable(true);
        auto *guide=command(sound,"Reference only",{},[this]{mediaFlag(true);});
        guide->setCheckable(true);
        guide->setToolTip("Show this layer in the editor and omit its picture and sound from exports.");
        symbol->addAction(guide);
        symbol->addAction(actions["Mute layer audio"]);
        auto *audition = command(sound, "Scrub audio", {}, [this] {
            if (!actions["Scrub audio"]->isChecked() && !timer.isActive()) {
                scrub.stop();
                player.stop();
            }
        });
        audition->setCheckable(true);
        audition->setChecked(true);
        auto *editMenu = menuBar()->addMenu("&Edit");
        command(editMenu, "Undo", QKeySequence::Undo, [this] { history(true); });
        command(editMenu, "Redo", QKeySequence::Redo, [this] { history(false); });
        editMenu->addSeparator();
        auto pixels = [this,editMenu](QString name, QKeySequence key, auto operation, QString reason) {
            command(editMenu, name, key, [this,operation,reason] {
                if (!resolveTransform()) return;
                setMotion(false);
                prepare();
                timeline->resetSelection();
                const bool ok = operation();
                canvas->setFocus();
                refresh();
                if (!ok && !reason.isEmpty()) tip->setText(reason);
            });
        };
        pixels("Cut pixels", QKeySequence::Cut, [this]{ return canvas->copyPixels(true); },
               "Select painted pixels on an unlocked artwork layer.");
        pixels("Copy pixels", QKeySequence::Copy, [this]{ return canvas->copyPixels(); },
               "The selection contains no painted pixels.");
        pixels("Clear selected pixels", {}, [this]{return canvas->clearSelectedPixels();},
               "Select painted pixels on an unlocked artwork layer.");
        pixels("Paste as artwork", QKeySequence::Paste, [this]{ return canvas->pastePixels(); },
               "Check the layer limit and available space on the canvas.");
        pixels("Paste and merge", QKeySequence("Ctrl+Shift+V"), [this]{ return canvas->pastePixels(true); },
               "Choose an editable artwork layer.");
        command(editMenu,"Duplicate & Move",{},[this]{previewPixels(true);});
        command(editMenu,"Preview paste…",{},[this]{previewPixels(false);});
        command(editMenu,"Transform pixels…",QKeySequence("Ctrl+T"),[this]{transformPixelsOnCanvas();});
        command(editMenu,"Puppet Warp…",QKeySequence("Ctrl+Shift+P"),[this]{puppetWarp();});
        command(editMenu,"Liquify…",QKeySequence("Ctrl+Shift+X"),[this]{liquify();});
        editMenu->addSeparator();
        command(editMenu,"Find layer",QKeySequence::Find,[this]{
            if (!prepareChange()) return;
            if (focusedView) toggleFocus();
            if (canvas->motionMode()) setMotion(false);
            pages->setCurrentIndex(0);
            dock->show();
            refresh();
            layers->focusSearch();
        });
        command(editMenu,"Rename layer",Qt::Key_F2,[this]{
            if (!resolveTransform()) return;
            if (dock->isVisible()) layers->renameCurrent();
            else if (tracks->isVisible()) timeline->renameLayer(s.target.row);
        });
        command(editMenu, "Add timeline layer", QKeySequence("Ctrl+Shift+N"), [this] {
            if (!prepareChange()) return;
            if (!s.addRow("Layer " + QString::number(s.project.doc.layers.size() + 1)))
                tip->setText("Check the parent group lock and the 128-layer limit.");
            else {
                timeline->resetSelection();
                layers->clearSelection();
                timeline->revealSelectedRow();
            }
            refresh();
        });
        command(editMenu, "Background color…", {}, [this] { setBackground(false); });
        command(editMenu, "Transparent background", {}, [this] { setBackground(true); });
        auto *draw = menuBar()->addMenu("&Draw");
        command(draw, "Brush", Qt::Key_B, [this] { chooseTool(Tool::Pen); });
        command(draw,"Shapes",QKeySequence("Shift+S"),[this]{chooseTool(Tool::Figure);});
        auto *assist=command(draw,"Shape Assist",QKeySequence("Shift+H"),[this]{
            const bool enabled=actions["Shape Assist"]->isChecked();
            if (canvas->editingShape()) canvas->restoreFreehand();
            canvas->shapeAssist=enabled;
            if (rememberInks) {
                QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
                prefs.setValue("shapeAssist/enabled",canvas->shapeAssist);
            }
            canvas->setFocus();
            refresh();
        });
        assist->setCheckable(true);
        assist->setChecked(canvas->shapeAssist);
        command(draw, "Smudge", {}, [this] { chooseTool(Tool::Smudge); });
        command(draw, "Eraser", Qt::Key_E, [this] { chooseTool(Tool::Eraser); });
        command(draw, "Color picker", Qt::Key_I, [this] { chooseTool(Tool::Picker); });
        command(draw, "Fill", Qt::Key_G, [this] { chooseTool(Tool::Fill); });
        draw->addAction(actions["Puppet Warp…"]);
        draw->addAction(actions["Liquify…"]);
        command(draw, "Fill settings…", QKeySequence("Shift+G"), [this] {
            if (!resolveTransform()) return;
            if (focusedView) toggleFocus();
            fillExpanded=true;
            chooseTool(Tool::Fill);
        });
        auto *shortcuts=command(draw,"Selection shortcuts",{},[this]{refresh();});
        shortcuts->setCheckable(true);
        shortcuts->setChecked(true);
        command(draw,"Select",Qt::Key_V,[this]{chooseSelection(lastLasso);});
        auto *shapes=draw->addMenu("Selection tools");
        for (auto shape:{Shape::Freehand,Shape::Rectangle,Shape::Ellipse,Shape::Polygon,Shape::Wand}) {
            const auto key=shape==Shape::Wand ? QKeySequence("Alt+W") : QKeySequence{};
            command(shapes,SelectionPanel::name(shape),key,[this,shape]{chooseSelection(shape);})
                ->setIcon(SelectionPanel::icon(shape));
        }
        command(draw, "Selection settings…", QKeySequence("Shift+V"), [this] {
            if (focusedView) toggleFocus();
            if (canvas->tool!=Tool::Select || activeInspector() || canvas->motionMode())
                chooseSelection(canvas->selectionOptions.shape);
            else {dock->show();canvas->setFocus();refresh();}
        });
        command(draw, "Invert selection", QKeySequence("Ctrl+Shift+I"), [this] {
            if (!prepareChange()) return;
            canvas->invertSelection(); refresh();
        });
        command(draw, "Deselect", QKeySequence("Ctrl+D"), [this] {
            if (!prepareChange()) return;
            canvas->clearSelection(); refresh();
        });
        command(draw,"Brush studio…",QKeySequence("Ctrl+B"),[this]{brushStudio();});
        command(draw,"New brush…",{},[this]{brushStudio(0,true);});
        command(draw,"Brush dynamics…",{},[this]{brushStudio(5);});
        command(draw,"Wet mix…",{},[this]{brushStudio(3);});
        command(draw,"Dual brush…",{},[this]{brushStudio(4);});
        command(draw,"Color studio…",QKeySequence("Ctrl+Alt+C"),[this]{openColors();});
        command(draw,"Floating color picker",{},[this]{toggleFloatingColor();})->setCheckable(true);
        command(draw,"Swap colors",Qt::Key_X,[this]{
            std::swap(canvas->color,canvas->secondary);
            chooseColor(canvas->color);
        });
        command(draw, "Pressure curve…", {}, [this] {
            prepare();
            QInputDialog pressure(this);
            pressure.setWindowTitle("Pen pressure · All brushes");
            pressure.setLabelText("Exponent · Lower values make light strokes thicker");
            pressure.setInputMode(QInputDialog::DoubleInput);
            pressure.setDoubleRange(.25,4);
            pressure.setDoubleDecimals(2);
            pressure.setDoubleStep(.05);
            pressure.setDoubleValue(canvas->pressureExponent);
            if (auto *field=pressure.findChild<QDoubleSpinBox *>()) penValue(field);
            if (pressure.exec()==QDialog::Accepted) canvas->pressureExponent=pressure.doubleValue();
            refresh();
        });
        auto *linear = command(draw, "Blend in linear light", {}, [this] {
            canvas->linearBlend = actions["Blend in linear light"]->isChecked();
        });
        linear->setCheckable(true);
        command(draw, "Decrease size", Qt::Key_BracketLeft, [this] { resizeBrush(-1); });
        command(draw, "Increase size", Qt::Key_BracketRight, [this] { resizeBrush(1); });
        auto *graphics=menuBar()->addMenu("Gra&phics");
        command(graphics,"Text",{},[this]{textTool->click();});
        command(graphics,"Paths",{},[this]{pathTool->click();});
        command(graphics,"Gradient…",QKeySequence("Ctrl+Alt+D"),[this]{openGradient();});
        command(graphics,"New vector layer",QKeySequence("Ctrl+Alt+V"),[this]{graphic(GraphicEdit::Blank);});
        command(graphics,"Draw paths…",QKeySequence("Shift+N"),[this]{graphic(GraphicEdit::Vector);});
        command(graphics,"New text…",QKeySequence("Ctrl+Shift+T"),[this]{graphic(GraphicEdit::Title);});
        graphics->addAction(actions["Import SVG…"]);
        graphics->addSeparator();
        command(graphics,"Edit graphic…",Qt::Key_Y,[this]{graphic(GraphicEdit::Edit);});
        command(graphics,"Animate reveal…",QKeySequence("Shift+Y"),[this]{graphic(GraphicEdit::Reveal);});
        command(graphics,"Morph paths…",QKeySequence("Ctrl+Shift+Y"),[this]{graphic(GraphicEdit::Morph);});
        command(graphics,"Separate paths",{},[this]{graphic(GraphicEdit::Separate);});
        command(graphics,"Combine paths",{},[this]{graphic(GraphicEdit::Combine);});
        graphics->addSeparator();
        command(graphics,"Pressure shapes",{},[this]{
            canvas->pressureShape=actions["Pressure shapes"]->isChecked();
            refresh();
        })->setCheckable(true);
        command(graphics,"Trim to intersections",{},[this]{
            if (!prepareChange()) return;
            canvas->trimEraser=actions["Trim to intersections"]->isChecked();
            if (canvas->trimEraser) {
                canvas->wholePathEraser=false;
                chooseTool(Tool::Eraser);
            }
            refresh();
        })->setCheckable(true);
        command(graphics,"Fill enclosed regions",{},[this]{
            canvas->vectorRegions=actions["Fill enclosed regions"]->isChecked();
            if (fillPanel) fillPanel->sync();
        })->setCheckable(true);
        actions["Fill enclosed regions"]->setChecked(true);
        command(graphics,"Merge adjacent fills",{},[this]{
            canvas->mergeRegions=actions["Merge adjacent fills"]->isChecked();
        })->setCheckable(true);
        command(graphics,"Recolor connected lines",{},[this]{
            canvas->recolorConnected=actions["Recolor connected lines"]->isChecked();
        })->setCheckable(true);
        command(graphics,"Lasso vector points",{},[this]{
            if (!resolveTransform()) return;
            canvas->selectVectorPoints=actions["Lasso vector points"]->isChecked();
            chooseTool(Tool::Select);
        })->setCheckable(true);
        command(graphics,"Erase whole paths",QKeySequence("Ctrl+Shift+B"),[this]{
            prepare();
            canvas->wholePathEraser=actions["Erase whole paths"]->isChecked();
            if (canvas->wholePathEraser) {
                canvas->trimEraser=false;
                actions["Trim to intersections"]->setChecked(false);
            }
            refresh();
        })->setCheckable(true);
        graphics->addSeparator();
        command(graphics,"Ruler toolbar",QKeySequence("Ctrl+Alt+R"),[this]{
            toggleRulers(actions["Ruler toolbar"]->isChecked());
        })->setCheckable(true);
        auto *rulerMenu=graphics->addMenu("Add ruler");
        for (auto kind:{RulerKind::Straight,RulerKind::Curve,RulerKind::Ellipse,RulerKind::Parallel,RulerKind::Measure,RulerKind::Rectangle}) {
            auto *item=command(rulerMenu,RulerBar::name(kind)+" ruler",{},[this,kind]{
                if (!resolveTransform()) return;
                toggleRulers(true);
                rulerBar->create(kind);
            });
            item->setIcon(RulerBar::icon(kind));
        }
        command(graphics,"Fisheye perspective…",{},[this]{guides(true);});
        command(graphics,"Symmetry…",QKeySequence("Ctrl+Alt+Y"),[this]{symmetrySettings();});
        command(graphics,"Enable symmetry",QKeySequence("Shift+R"),[this]{
            if (!prepareChange()) return;
            DrawingTools settings=s.project.doc;
            settings.symmetry.enabled=actions["Enable symmetry"]->isChecked();
            canvas->commitTools(std::move(settings));
            refresh();
        })->setCheckable(true);
        command(graphics,"Drawing guides…",QKeySequence("Ctrl+Alt+G"),[this]{guides();});
        command(graphics,"Show guides",QKeySequence("Ctrl+;"),[this]{
            if (!prepareChange()) return;
            DrawingTools settings=s.project.doc;
            settings.guide.visible=actions["Show guides"]->isChecked();
            canvas->commitTools(std::move(settings));
            refresh();
        })->setCheckable(true);
        command(graphics,"Drawing assist",{},[this]{
            if (!prepareChange()) return;
            DrawingTools settings=s.project.doc;
            settings.guide.assist=actions["Drawing assist"]->isChecked();
            canvas->commitTools(std::move(settings));
            refresh();
        })->setCheckable(true);
        auto *fxMenu=menuBar()->addMenu("&Effects");
        command(fxMenu,"Layer effects…",QKeySequence("Shift+F"),[this]{effects();});
        command(fxMenu,"Bypass effects preview",QKeySequence("Ctrl+Alt+F"),[this]{
            const bool bypass=actions["Bypass effects preview"]->isChecked();
            prepare();
            canvas->bypassEffects=bypass;
            refresh();
        })->setCheckable(true);
        auto *quality=fxMenu->addMenu("Effects preview quality");
        auto *qualityGroup=new QActionGroup(quality);
        const int savedQuality=QSettings(QSettings::IniFormat,QSettings::UserScope,"Pluto","workspace")
            .value("preview/effectsDivisor",1).toInt();
        canvas->effectDivisor=savedQuality==2 || savedQuality==4 ? savedQuality : 1;
        for (int factor:{1,2,4}) {
            auto *choice=quality->addAction(factor==1?"Full":factor==2?"Half":"Quarter");
            qualityGroup->addAction(choice);
            choice->setObjectName(QString("previewQuality%1").arg(factor));
            choice->setCheckable(true);
            choice->setChecked(canvas->effectDivisor==factor);
            choice->setToolTip("Reduce filter preview resolution without changing exports or sampled colors.");
            connect(choice,&QAction::triggered,this,[this,factor]{
                canvas->effectDivisor=factor;
                live->setPreviewQuality(factor);
                if (preferences) preferences->setValue("preview/effectsDivisor",factor);
                canvas->update();
                refresh();
            });
        }
        command(fxMenu,"Rasterize effects",{},[this]{layers->rasterizeEffects();})
            ->setToolTip("Render pixel effects on this artwork or static effects across a timeline layer. Keep motion editable.");
        command(fxMenu,"Bake frame to pixels",{},[this]{effects(true);})
            ->setToolTip("Hold this frame as a pixel layer and hide its editable source.");
        auto *rigging=menuBar()->addMenu("&Rig");
        command(rigging,"Set up bones…",QKeySequence("Ctrl+Alt+B"),[this]{rig();});
        command(rigging,"Animate bones…",Qt::Key_W,[this]{rig(RigPage::Animate);});
        command(rigging,"IK targets…",QKeySequence("Shift+J"),[this]{rig(RigPage::IK);});
        command(rigging,"Bind artwork…",QKeySequence("Ctrl+Alt+J"),[this]{rig(RigPage::Bind);});
        rigging->addSeparator();
        command(rigging,"Mesh deformation…",QKeySequence("Ctrl+Shift+M"),[this]{rig(RigPage::Setup,true);});
        command(rigging,"Show bones",QKeySequence("Shift+W"),[this]{
            canvas->showBones=actions["Show bones"]->isChecked();refresh();
        })->setCheckable(true);
        command(rigging,"Edit rest artwork",{},[this]{
            const bool value=actions["Edit rest artwork"]->isChecked();
            if (!prepareChange()) return;
            canvas->restArtwork=value;refresh();
        })->setCheckable(true);
        auto *animation = menuBar()->addMenu("&Motion");
        command(animation, "Motion mode", Qt::Key_K, [this] { setMotion(effectsOpen() || !canvas->motionMode()); })->setCheckable(true);
        command(animation,"Property keyframes",{},[this]{
            if (focusedView) toggleFocus();
            if (properties->isHidden()) {
                if (tracks->isHidden()) actions["Toggle timeline"]->trigger();
                properties->show();
                properties->sync();
            } else properties->hide();
        });
        command(animation, "New transform layer…", QKeySequence("Shift+T"), [this] { editParents(true); });
        command(animation, "Set parent…", QKeySequence("Ctrl+Shift+H"), [this] { editParents(false); });
        command(animation, "Select parent", {}, [this] {
            const int parent=transformParent(s.project.doc,s.target.row);
            if (parent<0) return;
            if (!prepareChange()) return;
            timeline->resetSelection();
            if (stackHidden(s.project.doc.layers,parent)) {
                auto next=s.project.doc;
                for (int i=stackParent(next.layers,parent);i>=0;i=stackParent(next.layers,i))
                    next.layers[i].stack.collapsed=false;
                s.commit(std::move(next),s.target);
            }
            select(parent,s.target.frame);
            timeline->revealPlayhead();
        });
        animation->addSeparator();
        command(animation, "Custom easing…", QKeySequence("Shift+E"), [this] { editTiming(false); });
        command(animation, "Property loop…", QKeySequence("Shift+L"), [this] { editTiming(true); });
        animation->addSeparator();
        command(animation, "Toggle property key", QKeySequence("Ctrl+K"), [this] { if (effectsOpen()) live->toggleKey(); else if (inspectorKeys()) activeInspector()->toggleKey(); else motion->toggleKey(); });
        command(animation, "Key pose", QKeySequence("Shift+K"), [this] { if (effectsOpen()) live->keyAll(); else if (puppet->animating()) puppet->keyPose(); else motion->keyPose(); });
        command(animation, "Previous key", QKeySequence("Alt+Left"), [this] { if (effectsOpen()) live->jump(-1); else if (inspectorKeys()) activeInspector()->jumpKey(-1); else motion->jump(-1); });
        command(animation, "Next key", QKeySequence("Alt+Right"), [this] { if (effectsOpen()) live->jump(1); else if (inspectorKeys()) activeInspector()->jumpKey(1); else motion->jump(1); });
        animation->addSeparator();
        command(animation, "Copy keys", QKeySequence::Copy, [this] { timeline->copySelectedKeys(); });
        command(animation, "Paste keys", QKeySequence::Paste, [this] { timeline->pasteKeys(true); });
        command(animation, "Delete keys", Qt::Key_Backspace, [this] { timeline->deleteSelectedKeys(); })
            ->setShortcuts({Qt::Key_Backspace,Qt::Key_Delete});
        motionMenu = timeline->keyMenu();
        motionMenu->setEnabled(false);
        animation->addMenu(motionMenu);
        auto *timing = menuBar()->addMenu("&Timeline");
        command(timing,"Exposure sheet",QKeySequence("Shift+X"),[this]{
            if (activeInspector()==sheet && dock->isVisible()) leaveInspector();
            else openSheet();
        });
        command(timing,"Timing and spacing",QKeySequence("Ctrl+Alt+T"),[this]{
            if (activeInspector()==spacing) leaveInspector();
            else openSpacing();
        });
        timing->addSeparator();
        command(timing,"Group playback…",QKeySequence("Alt+L"),[this]{groupPlayback(false);});
        command(timing,"Loop selected drawings…",{},[this]{groupPlayback(true);});
        timing->addSeparator();
        drawingMenu = timeline->editMenu();
        timing->addMenu(drawingMenu);
        timing->addSeparator();
        command(timing, "Add drawing", Qt::Key_A, [this] { edit(ExposureEdit::Add); });
        command(timing, "Duplicate drawing", Qt::Key_D, [this] { edit(ExposureEdit::Duplicate); });
        command(timing, "Extend drawing", QKeySequence("Shift+D"), [this] { edit(ExposureEdit::Extend); });
        command(timing, "Split hold", Qt::Key_S, [this] {
            if (timeline->soundSelected()) timeline->splitSound();
            else if (timelineClip(s.project.doc,s.target.row)) timeline->splitClip();
            else if (!s.row().instance.source.isEmpty()) splitSymbol();
            else edit(ExposureEdit::Split);
        });
        command(timing, "Clear artwork", QKeySequence("Shift+Backspace"), [this] { edit(ExposureEdit::Clear); });
        command(timing, "Delete drawing", Qt::Key_Backspace, [this] {
            if (timeline->soundSelected()) timeline->removeSound();
            else if (activeInspector()==spacing) spacing->removeMark();
            else edit(ExposureEdit::Delete);
        });
        timing->addSeparator();
        command(timing, "Previous frame", Qt::Key_Left, [this] { seek(s.target.frame - 1); })
            ->setShortcuts({Qt::Key_Left, Qt::Key_Comma});
        command(timing, "Next frame", Qt::Key_Right, [this] { seek(s.target.frame + 1); })
            ->setShortcuts({Qt::Key_Right, Qt::Key_Period});
        command(timing, "Previous drawing", QKeySequence("Shift+Left"), [this] { seek(s.adjacent(-1)); })
            ->setShortcuts({QKeySequence("Shift+Left"), QKeySequence("Shift+,")});
        command(timing, "Next drawing", QKeySequence("Shift+Right"), [this] { seek(s.adjacent(1)); })
            ->setShortcuts({QKeySequence("Shift+Right"), QKeySequence("Shift+.")});
        command(timing, "Go to frame…", QKeySequence("Ctrl+G"), [this] { goToFrame(); });
        command(timing, "Add one second", QKeySequence("Shift+End"), [this] {
            const auto &doc = s.project.doc;
            resizeTimeline(std::min(MaxFrames, doc.length+doc.fps), true);
        });
        command(timing, "First frame", Qt::Key_Home, [this] { seek(0); timeline->revealPlayhead(); });
        command(timing, "Last frame", Qt::Key_End, [this] { seek(s.project.doc.length - 1); timeline->revealPlayhead(); });
        command(timing, "Play or pause", Qt::Key_Space, [this] { togglePlayback(); })
            ->setShortcuts({Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter});
        auto *thumbnails=command(timing,"Drawing thumbnails",{},[this] {
            profiles.current.thumbnails=actions["Drawing thumbnails"]->isChecked();
            timeline->setThumbnails(profiles.current.thumbnails);
            saveWorkspace();
        });
        thumbnails->setCheckable(true);
        thumbnails->setChecked(true);
        timing->addAction(actions["Add frame marker…"]);
        command(timing,"Frame markers",{},[this]{markersRequested=true;showPoses(true);});
        command(timing, "Loop range…", Qt::Key_L, [this] { beginTime(TimeMode::Loop); });
        command(timing, "Onion skins", Qt::Key_O, [this] {
            prepare();
            canvas->onion = !canvas->onion;
            refresh();
        });
        command(timing, "Onion settings…", QKeySequence("Shift+O"), [this] {
            if (activeInspector()==onions && dock->isVisible()) leaveInspector();
            else openOnions();
        });
        auto *view = menuBar()->addMenu("&View");
        command(view,"Workspace…",QKeySequence("Ctrl+,"),[this]{openWorkspace(false);});
        command(view,"Keyboard shortcuts…",QKeySequence("Ctrl+Alt+K"),[this]{openWorkspace(true);});
        layoutMenu=view->addMenu("Layouts");
        command(view,"Restore standard layout",{},[this]{selectLayout("Standard");});
        command(view,"Tool strip",{},[this]{
            auto &l=profiles.current;l.tools=!l.tools;
            if (l.tools && l.hidden.size()==l.order.size()) l.hidden.clear();
            applyWorkspace();saveWorkspace();
        })->setCheckable(true);
        command(view,"Top bar",{},[this]{
            profiles.current.header=!profiles.current.header;
            applyWorkspace();saveWorkspace();
        })->setCheckable(true);
        actions["Tool strip"]->setChecked(true);
        actions["Top bar"]->setChecked(true);
        view->addSeparator();
        command(view,"Reference boards",QKeySequence("Shift+I"),[this]{
            if (pages->currentWidget()==references && dock->isVisible()) leaveInspector();
            else openReferences();
        });
        command(view,"Show or hide references",QKeySequence("Shift+Z"),[this]{
            if (!prepareChange()) return;
            references->toggleVisibility();
        });
        view->addSeparator();
        command(view,"Navigator",Qt::Key_N,[this]{toggleNavigator();})->setCheckable(true);
        command(view,"Fit once",{},[this]{canvas->fitStage();});
        command(view,"Auto fit",{},[this]{canvas->setAutoFit(!canvas->autoFit());})->setCheckable(true);
        command(view,"Actual size",{},[this]{canvas->setViewScale(1.);});
        command(view,"Reset rotation",{},[this]{canvas->rotate(-canvas->viewState().angle);});
        view->addSeparator();
        command(view, "Pan", Qt::Key_H, [this] { setHand(!canvas->navigationHand); });
        command(view, "Fit canvas", Qt::Key_0, [this] { prepare(); canvas->resetView(); refresh(); });
        command(view, "Center artwork", Qt::Key_C, [this] { canvas->focusArtwork(); });
        command(view, "Zoom in", QKeySequence::ZoomIn, [this] { canvas->zoomBy(1.25, canvas->rect().center()); });
        command(view, "Zoom out", QKeySequence::ZoomOut, [this] { canvas->zoomBy(.8, canvas->rect().center()); });
        command(view, "Rotate left", Qt::Key_Q, [this] { canvas->rotate(-15); });
        command(view, "Rotate right", Qt::Key_R, [this] { canvas->rotate(15); });
        command(view, "Flip horizontally", Qt::Key_M, [this] { canvas->flip(true); });
        command(view, "Flip vertically", QKeySequence("Shift+M"), [this] { canvas->flip(false); });
        view->addSeparator();
        command(view, "Canvas only", Qt::Key_F, [this] { toggleFocus(); });
        command(view, "Inspector", Qt::Key_Tab, [this] {
            if (focusedView) toggleFocus();
            profiles.current.inspector=!dock->isVisible();
            dock->setVisible(profiles.current.inspector);
            rememberPanels();
            canvas->setFocus();
        });
        command(view, "Toggle timeline", Qt::Key_T, [this] {
            if (focusedView) toggleFocus();
            profiles.current.timeline=!tracks->isVisible();
            tracks->setVisible(profiles.current.timeline);
            rememberPanels();
        });
        auto *help=menuBar()->addMenu("&Help");
        command(help,"About Pluto",{},[this]{aboutPluto();})->setMenuRole(QAction::AboutRole);
        connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, &Editor::cancel);
    }

    void inspector() {
        dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        auto *panel = new QWidget;
        panel->setMinimumWidth(285);
        pages->addWidget(motion);
        pages->addWidget(poses);
        masks=layers->maskPanel();
        pages->addWidget(masks);
        layers->openMasks=[this]{toggleMasks();};
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        auto *emptyTitle=new QWidget;
        emptyTitle->setFixedHeight(0);
        dock->setTitleBarWidget(emptyTitle);
        auto *host=new QWidget;
        dockBody=new QHBoxLayout(host);
        dockBody->setContentsMargins(0,0,0,0);
        dockBody->setSpacing(0);
        inspectorTabs();
        dockBody->addWidget(panel,1);
        dock->setWidget(host);
        dock->installEventFilter(this);
        canvas->installEventFilter(this);
        drawer->closeRequested=[this]{
            if (resolveTransform()) leaveInspector();
        };
        drawer->pinChanged=[this]{
            prepare();
            canvas->drawingWithDrawer=false;
            placeDrawer();
            canvas->setFocus();
            refresh();
        };
        auto *side = new QVBoxLayout(panel);
        side->setContentsMargins(12,10,12,8);
        side->setSpacing(7);
        selectionActions=new SelectionActions(*canvas,s,actions);
        selectionActions->canMask=[this]{return layers->canMaskSelection();};
        selectionActions->maskSelection=[this]{layers->maskSelection();canvas->setFocus();refresh();};
        selectionPanel=new SelectionPanel(*canvas);
        selectionPanel->choose=[this](Shape shape){chooseSelection(shape);};
        selectionPanel->invert=[this]{actions["Invert selection"]->trigger();};
        selectionPanel->deselect=[this]{actions["Deselect"]->trigger();};
        side->addWidget(selectionPanel);
        pickerPanel=new PickerPanel(*canvas);
        side->addWidget(pickerPanel);
        pickerDone=button(side,"Done","Return to the previous tool",[this]{chooseTool(beforePicker);});
        pickerDone->setObjectName("pickerDone");
        pickerDone->setMinimumHeight(36);
        auto section=[side](QWidget *&widget){
            widget=new QWidget;
            auto *box=new QVBoxLayout(widget);
            box->setContentsMargins(0,0,0,0);
            box->setSpacing(10);
            side->addWidget(widget);
            return box;
        };

        auto *brushRow=new QHBoxLayout;
        side->insertLayout(0,brushRow);
        brushRow->setSpacing(6);
        brushButton=new BrushPicker;
        brushRow->addWidget(brushButton,1);
        brushOutput=new BrushOutput(*canvas,s);
        brushRow->addWidget(brushOutput);
        brushButton->selected=[this](const Preset &preset) {
            if (!prepareChange()) return;
            canvas->nextStroke.reset();
            canvas->brush=preset.brush;
            canvas->penSize=qRound(preset.width);
            strength->setValue(qRound(preset.strength));
            saveInksSoon();
            chooseTool(canvas->tool==Tool::Figure ? Tool::Figure : Tool::Pen);
            if (canvas->brush.active() && s.graphicRow().graphic())
                tip->setText("Use a pixel drawing for textured strokes. Vector paths use solid ink.");
        };
        brushStudioButton=control(brushRow,{},"Brush studio…");
        brushStudioButton->setObjectName("brushWrench");
        iconButton(brushStudioButton,Glyph::Sliders,"Edit brushes in Brush Studio",32);
        brushStudioButton->setIcon(brushWrenchIcon());
        auto *brushBox=section(brushFields);
        brushBox->setSpacing(4);
        smudgeMode=new QLabel;
        smudgeMode->setObjectName("smudgeMode");
        smudgeMode->setStyleSheet(ui::style("color:@accent;"));
        brushBox->addWidget(smudgeMode);
        figurePanel=new FigurePanel(*canvas);
        figurePanel->selected=[this]{chooseTool(Tool::Figure);};
        brushBox->addWidget(figurePanel);
        // Keep slider models for commands and project examples. A single pen row
        // owns the gesture, with the ordinary spin editor available by keyboard.
        auto field=[brushBox](QString label,QString id,int low,int high,int initial,
                              QSpinBox *&box,QString suffix={},bool log=false) {
            auto *slider=new QSlider(Qt::Horizontal);
            slider->setRange(low,high);
            slider->setValue(initial);
            slider->setAccessibleName(label);
            box=new QSpinBox;
            box->setObjectName(id);
            box->setAccessibleName(label);
            box->setKeyboardTracking(false);
            box->setRange(low,high);
            box->setValue(initial);
            box->setSuffix(suffix);
            box->setMinimumWidth(52);
            brushBox->addWidget(penRow(label,box,slider,log));
            QObject::connect(box,&QSpinBox::valueChanged,slider,&QSlider::setValue);
            QObject::connect(slider,&QSlider::valueChanged,box,&QSpinBox::setValue);
            return slider;
        };
        fillThreshold=field("Threshold","fillThresholdValue",0,255,canvas->fillOptions.threshold,fillThresholdValue);
        fillThreshold->setObjectName("fillThreshold");
        fillThresholdValue->setAccessibleName("Fill threshold value");
        fillThresholdValue->setToolTip("0 matches the exact shade. Drag or tap to choose 0–255.");
        connect(fillThreshold,&QSlider::valueChanged,this,[this](int value){canvas->fillOptions.threshold=value;});
        sizeSlider=field("Size","canvasBrushSize",canvas->brush.minSize,canvas->brush.maxSize,
                         canvas->brushSize(),sizeValue," px",true);
        sizeValue->setAccessibleName("Brush size in pixels");
        strength=field("Strength","brushStrengthValue",1,100,canvas->strength,strengthValue,"%");
        smooth=field("Smooth","smoothValue",0,90,canvas->smoothing,smoothValue,"%");
        auto resetStroke=[this]{brushButton->sync(canvas->brush,canvas->brushSize(),canvas->strength);};
        penPreview(sizeValue,[this](double v){brushButton->sync(canvas->brush,qRound(v),canvas->strength);},resetStroke);
        penPreview(strengthValue,[this](double v){brushButton->sync(canvas->brush,canvas->brushSize(),qRound(v));},resetStroke);
        connect(sizeSlider, &QSlider::valueChanged, this, [this](int size) {
            if (canvas->tool == Tool::Eraser) canvas->eraserSize = size;
            else {
                canvas->penSize=size;
                brushButton->sync(canvas->brush,canvas->penSize,canvas->strength);
                saveInksSoon();
            }
            sizeValue->setValue(size);
            canvas->updateCursor();
        });
        connect(strength, &QSlider::valueChanged, this, [this](int value) {
            canvas->strength = value;
            brushButton->sync(canvas->brush,canvas->penSize,value);
            saveInksSoon();
        });
        connect(smooth,&QSlider::valueChanged,this,[this](int value){canvas->smoothing=value;});
        auto *assistRow=new QHBoxLayout;
        assistRow->setSpacing(6);
        brushBox->addLayout(assistRow);
        shapeToggle=control(assistRow,"Shape Assist","Shape Assist");
        shapeToggle->setObjectName("shapeAssist");
        shapeToggle->setCheckable(true);
        shapeToggle->setIcon(SelectionPanel::icon(Shape::Ellipse));
        shapeToggle->setToolTip(withKey("Hold at the end of a stroke to recognize a shape","Shape Assist"));
        shapeDelay=new QComboBox;
        shapeDelay->setObjectName("shapeDelay");
        shapeDelay->setAccessibleName("Shape Assist hold delay");
        shapeDelay->setToolTip("Pause this long without lifting the brush to fit a shape.");
        for (int ms:{250,350,500,750,1000})
            shapeDelay->addItem(QString("Hold %1 ms").arg(ms),ms);
        shapeDelay->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        shapeDelay->setStyleSheet("QComboBox{padding:5px 6px;}");
        assistRow->addWidget(shapeDelay,1);
        connect(shapeDelay,&QComboBox::currentIndexChanged,this,[this](int index){
            if (index<0) return;
            canvas->shapeHoldMs=shapeDelay->currentData().toInt();
            if (rememberInks) {
                QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
                prefs.setValue("shapeAssist/delay",canvas->shapeHoldMs);
            }
            canvas->setFocus();
        });
        auto *inkBox=section(inkFields);
        auto *palette = new QHBoxLayout;
        palette->setSpacing(3);
        inkBox->addLayout(palette);
        swatch = control(palette,"","Color studio…");
        swatch->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(swatch,&QPushButton::customContextMenuRequested,this,[this]{
            actions["Floating color picker"]->trigger();
        });
        swatch->setFixedSize(35,26);
        swatch->setStyleSheet("QPushButton{padding:0;min-height:0;}");
        auto *pin=control(palette,"","Floating color picker");
        pin->setObjectName("pinColorPicker");
        iconButton(pin,Glyph::Pin,"Pin the color picker on the canvas",26);
        pin->setCheckable(true);
        connect(actions["Floating color picker"],&QAction::toggled,pin,&QPushButton::setChecked);
        iconButton(control(palette, "", "Swap colors"),Glyph::Swap,{},26);
        palette->addStretch();
        brushMore=button(palette,"Stroke","Smoothing and Shape Assist");
        brushMore->setCheckable(true);
        brushMore->setObjectName("brushMore");
        brushMore->setFixedHeight(26);
        connect(brushMore,&QPushButton::toggled,this,[this]{syncTools();});
        inkBox->setSpacing(2);
        auto *chips=new QHBoxLayout;
        chips->setSpacing(0);
        inkBox->addLayout(chips);
        for (int i = 0; i < colors.size(); ++i) {
            auto *b = button(chips, "", colors[i], [this, i] { chooseColor(QColor(colors[i])); });
            b->setObjectName("quickSwatch"+QString::number(i));
            b->setCheckable(true);
            color_controls::paletteButton(b,QColor(colors.at(i)));
            swatches.append(b);
        }
        toolSettings = button(side, "", "Options for the active tool", [this] {
            if (canvas->tool==Tool::Fill && (fillThreshold->parentWidget()->isVisible() || s.graphicRow().vectorArt)) {
                fillExpanded=!fillExpanded;
                refresh();
            } else actions["Deselect"]->trigger();
        });
        toolSettings->setObjectName("activeToolOptions");
        fillPanel=new FillPanel(*canvas,s,{actions["Fill enclosed regions"],actions["Merge adjacent fills"],
                                          actions["Recolor connected lines"]});
        side->addWidget(fillPanel);
        auto *divider=new QWidget;
        divider->setFixedHeight(1);
        divider->setStyleSheet(ui::style("background:@line;"));
        side->addWidget(divider);
        side->addWidget(layers, 1);
        auto *insertRow=new QHBoxLayout;
        insertRow->setSpacing(2);
        side->addLayout(insertRow);
        label(insertRow, "Lock alpha", ui::style("color:@muted;padding-right:3px;"));
        rowAlpha = button(insertRow, "", "Lock alpha on the timeline layer", [this] { toggleAlpha(true); });
        artAlpha = button(insertRow, "", "Lock alpha on the current artwork layer", [this] { toggleAlpha(false); });
        iconButton(rowAlpha,Glyph::Timeline,{},28);
        iconButton(artAlpha,Glyph::Layers,{},28);
        rowAlpha->setCheckable(true);
        artAlpha->setCheckable(true);
        insertRow->addStretch();
        auto *split=new QWidget;
        split->setFixedSize(1,18);
        split->setStyleSheet(ui::style("background:@line;"));
        insertRow->addWidget(split);
        insertRow->addStretch();
        auto *create=button(insertRow,"","Graphics, text and drawing guides");
        auto *graphics=new QMenu(create);
        for (const auto &key : {"New vector layer","Gradient…","Draw paths…","New text…","Import SVG…","Edit graphic…","Animate reveal…",
                                "Morph paths…","Separate paths","Combine paths","Pressure shapes","Erase whole paths"})
            graphics->addAction(actions[key]);
        auto *guides=graphics->addMenu("Rulers and guides");
        for (const auto &key : {"Ruler toolbar","Fisheye perspective…","Symmetry…","Enable symmetry","Drawing guides…","Show guides","Drawing assist"})
            guides->addAction(actions[key]);
        create->setMenu(graphics);
        iconButton(create,Glyph::Graphic);
        auto *import = button(insertRow, "", "Import images, PSD, SVG, movies or sound");
        auto *imports = new QMenu(import);
        for (const auto &key : {"Import background…", "Import PSD…", "Import SVG…", "Import image sequence…", "Import video…", "Import sound…"})
            imports->addAction(actions[key]);
        import->setMenu(imports);
        iconButton(import,Glyph::Import);
        auto *details = button(insertRow, "", "Input monitor and stroke traces");
        details->setObjectName("inputMonitor");
        iconButton(details,Glyph::Input);
        auto *monitor = new QWidget;
        side->addWidget(monitor);
        auto *monitorLayout = new QVBoxLayout(monitor);
        monitorLayout->setContentsMargins(0,0,0,0);
        details->setCheckable(true);
        connect(details,&QPushButton::toggled,monitor,&QWidget::setVisible);
        monitor->hide();
        pressureTest=new PressureTest(*canvas);
        monitorLayout->addWidget(pressureTest);
        auto *response=new QHBoxLayout;
        monitorLayout->addLayout(response);
        button(response,"All brushes","Edit the global pressure exponent",[this]{actions["Pressure curve…"]->trigger();});
        button(response,"This brush","Edit pressure dynamics for this brush",[this]{brushStudio(5);});
        input = label(monitorLayout, "", "font-weight:600;color:#8CBDF2;");
        values = label(monitorLayout, "", "font-family:Menlo,Consolas,monospace;font-size:11px;color:#B3B8C0;");
        values->setMinimumHeight(74);
        values->setAlignment(Qt::AlignTop);
        values->setWordWrap(true);
        preview = button(monitorLayout, "Replay stroke", "Toggle an isolated replay of the last stroke", [this] {
            canvas->finish();
            stop();
            canvas->replay(preview->isChecked());
            refresh();
        });
        preview->setCheckable(true);
        auto *traceBar = new QHBoxLayout;
        monitorLayout->addLayout(traceBar);
        traceOut = button(traceBar, "Save trace", "Write JSON samples", [this] { traces(true); });
        button(traceBar, "Load trace", "Replay from JSON", [this] { traces(false); });
        addDockWidget(Qt::RightDockWidgetArea, dock);
    }

    void controls() {
        auto *center = new QWidget;
        setCentralWidget(center);
        auto *column = new QVBoxLayout(center);
        column->setSpacing(0);
        column->setContentsMargins(0, 0, 0, 0);
        const QString dim = "color:#B3B8C0;font-size:11px;";
        top = strip(column, 44);
        auto *file = box(top);
        file->setContentsMargins(8,0,8,0);
        file->setSpacing(2);
        auto divider=[](QBoxLayout *row) {
            auto *bar=new QWidget;
            bar->setFixedSize(1,18);
            bar->setStyleSheet("background:#45494F;");
            row->addSpacing(4);row->addWidget(bar);row->addSpacing(4);
        };
        auto tool=[this](QBoxLayout *row,Glyph glyph,const QString &action) {
            auto *b=control(row,{},action);
            iconButton(b,glyph);
            return b;
        };
        auto *logo=label(file,{});
        logo->setObjectName("projectLogo");
        logo->setAccessibleName("Pluto");
        auto mark=QPixmap(":/assets/brand/pluto-mark.png").scaled(72,72,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        mark.setDevicePixelRatio(2.);
        logo->setPixmap(mark);
        logo->setFixedSize(36,36);
        auto *wordmark=label(file,"Pluto",ui::style("font-weight:700;font-size:18px;color:@text;"));
        wordmark->setObjectName("projectWordmark");
        for (auto *target:{logo,wordmark}) {
            target->setCursor(Qt::PointingHandCursor);
            target->setToolTip("Home");
            target->installEventFilter(this);
        }
        wordmark->setFixedWidth(wordmark->sizeHint().width()+2);
        divider(file);
        auto *projectMenu=button(file,"","New, open, save or try the demo");
        projectMenu->setObjectName("demoProject");
        auto *projects=new QMenu(projectMenu);
        for (const auto *key:{"Home","New project…","Open project…","Open folder…","Save project"})
            projects->addAction(actions[key]);
        projects->addSeparator();
        projects->addAction(actions["Open demo"]);
        projectMenu->setMenu(projects);
        iconButton(projectMenu,Glyph::Open);
        tool(file,Glyph::Save,"Save project")->setObjectName("saveProject");
        file->addSpacing(3);
        sceneList = new SceneSelector;
        sceneList->setAccessibleName("Active scene");
        sceneList->setFocusPolicy(Qt::NoFocus);
        sceneList->setFixedWidth(135);
        file->addWidget(sceneList);
        connect(sceneList, &QComboBox::activated, this, &Editor::switchScene);
        auto *scenes = button(file, "…", "Scene actions");
        auto *manage = new QMenu(scenes);
        for (const auto &key : {"New scene…", "Duplicate scene…", "Rename scene…", "Move earlier",
                                "Move later", "Delete scene", "Scene duration…", "Project frame rate…", "Extend canvas…", "Crop canvas…"})
            manage->addAction(actions[key]);
        scenes->setMenu(manage);
        iconButton(scenes,Glyph::More);
        file->addStretch(1);
        title = label(file, "", "font-weight:600;");
        title->setTextFormat(Qt::PlainText);
        title->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        title->setMinimumWidth(46);
#ifdef PLUTO_CODEX_BRIDGE
        connectionBadge=new QPushButton;
        connectionBadge->setObjectName("codexConnection");
        connectionBadge->setFocusPolicy(Qt::TabFocus);
        connectionBadge->setStyleSheet(ui::style("QPushButton{background:@selected;color:@onSelected;border-radius:5px;padding:4px 13px 4px 6px;}"));
        auto *details=new QMenu(connectionBadge);
        connectionTarget=details->addAction(QString{});connectionTarget->setEnabled(false);
        lastAction=details->addAction(QString{});lastAction->setEnabled(false);
        details->addSeparator();
        disconnectCodex=details->addAction("Disconnect",this,[this]{
            if(codex.running()) actions["Connect to Codex"]->trigger();
        });
        connectionBadge->setMenu(details);
        connectionBadge->hide();
        file->addWidget(connectionBadge);
#endif
        file->addSpacing(4);
        status = label(file, "", dim);
        file->addStretch(1);
        undo=tool(file,Glyph::Undo,"Undo");
        redo=tool(file,Glyph::Redo,"Redo");
        divider(file);
        // Share one header with contextual actions. They are revealed only when
        // the active layer supports them, leaving the canvas a full row taller.
        caption=new QWidget;
        caption->setObjectName("contextTools");
        caption->setStyleSheet("QWidget#contextTools{background:transparent;}");
        auto *sub=new QHBoxLayout(caption);
        sub->setContentsMargins(0,0,0,0);
        sub->setSpacing(1);
        file->addWidget(caption);
        soundMenu = button(file, "", "Audio clips and scrubbing");
        auto *sound = new QMenu(soundMenu);
        for (const auto &key : {"Record voice…", "Import sound…", "Import video…", "Edit sound…", "Mute layer audio", "Reference only", "Scrub audio"})
            sound->addAction(actions[key]);
        soundMenu->setMenu(sound);
        iconButton(soundMenu,Glyph::Audio);
        divider(file);
        workspaceButton=tool(file,Glyph::Workspace,"Workspace…");
        workspaceButton->setObjectName("workspaceButton");
        workspaceButton->setCheckable(true);
        workspaceButton->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(workspaceButton,&QWidget::customContextMenuRequested,this,[this](QPoint p){
            layoutMenu->exec(workspaceButton->mapToGlobal(p));
        });
        tool(file,Glyph::Sidebar,"Inspector");
        file->addSpacing(4);
        auto *output = button(file, "", "Export GIF, MOV, WebM, MP4, PSD or images");
        output->setObjectName("accent");
        auto *exportMenu = new QMenu(output);
        exportMenu->addAction(actions["Export MP4…"]);
        exportMenu->addAction(actions["Export animated GIF…"]);
        exportMenu->addAction(actions["Export transparent video…"]);
        exportMenu->addSeparator();
        exportMenu->addAction(actions["Export layered PSD…"]);
        exportMenu->addAction(actions["Export animated PSD…"]);
        exportMenu->addAction(actions["Export compatibility copy…"]);
        exportMenu->addAction(actions["Export current PNG…"]);
        exportMenu->addAction(actions["Export image sequence…"]);
        output->setMenu(exportMenu);
        iconButton(output,Glyph::Export);
        output->setIcon(workspaceIcon(Glyph::Export,ink));
        output->setStyleSheet(ui::style("QPushButton#accent{padding:0;background:@control;border:1px solid @line;}"
                                        "QPushButton#accent:hover{background:@hover;}"
                                        "QPushButton#accent:focus{border-color:@accent;}"
                                        "QPushButton::menu-indicator{image:none;width:0;height:0;}"));
        sourceBar = strip(column,40);
        auto *sourceControls = box(sourceBar);
        crumbs=new QHBoxLayout;
        crumbs->setSpacing(4);
        sourceControls->addLayout(crumbs);
        sourceName = label(sourceControls,"","color:#8CBDF2;font-weight:600;");
        sourceName->setTextFormat(Qt::PlainText);
        sourceControls->addStretch();
        contextButton=button(sourceControls,"Context","Show the enclosing artwork at the entry frame");
        contextButton->setCheckable(true);
        connect(contextButton,&QPushButton::clicked,this,[this](bool on) {
            canvas->showContext=on;
            canvas->update();
        });
        tool(sourceControls,Glyph::Marker,"Add frame marker…");
        control(sourceControls,"Discard","Discard source edits");
        control(sourceControls,"Apply and return","Apply and return")->setObjectName("accent");
        sourceBar->hide();
        column->addWidget(splitter, 1);
        splitter->setChildrenCollapsible(false);
        splitter->setHandleWidth(5);
        auto *workspace = new QWidget;
        auto *main = new QVBoxLayout(workspace);
        main->setContentsMargins(0, 0, 0, 0);
        main->setSpacing(0);
        splitter->addWidget(workspace);
        rulerBar=new RulerBar(s,*canvas);
        rulerBar->prepare=[this]{chooseTool(Tool::Pen);};
        rulerBar->resolveTransform=[this]{return resolveTransform();};
        rulerBar->openGuides=[this]{guides();};
        rulerBar->openSymmetry=[this]{symmetrySettings();};
        rulerBar->closeBar=[this]{toggleRulers(false);};
        main->addWidget(rulerBar);
        rulerBar->hide();
        auto *body = new QHBoxLayout;
        stageRow=body;
        body->setSpacing(0);
        main->addLayout(body, 1);
        rail = new ToolRail;
        rail->setFixedWidth(52);
        rail->setObjectName("toolRail");
        rail->setAttribute(Qt::WA_StyledBackground);
        rail->setStyleSheet(ui::style(R"(
            QWidget#toolRail{background:@panel;border-right:1px solid @line;}
            QWidget#toolRail QPushButton{padding:0;background:transparent;border-radius:7px;}
            QWidget#toolRail QPushButton:hover{background:@control;}
            QWidget#toolRail QPushButton:checked{background:@selected;border-color:@edge;}
            QWidget#toolRail QPushButton:focus{border-color:@accent;}
        )"));
        body->addWidget(rail);
        auto *tools = new QVBoxLayout(rail);
        tools->setContentsMargins(8, 10, 8, 8);
        tools->setSpacing(5);
        pen = control(tools, "", "Brush");
        eraser = control(tools, "", "Eraser");
        eraser->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(eraser,&QPushButton::customContextMenuRequested,this,[this](QPoint p){
            QMenu menu;
            menu.addAction(actions["Trim to intersections"]);
            menu.addAction(actions["Erase whole paths"]);
            addShortcutEditor(menu,"Eraser");
            menu.exec(eraser->mapToGlobal(p));
        });
        smudge = control(tools, "", "Smudge");
        smudge->setIcon(workspaceIcon(Glyph::Smudge,ink));
        smudge->setAccessibleName("Smudge");
        fill = control(tools, "", "Fill");
        fill->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(fill,&QPushButton::customContextMenuRequested,this,[this](QPoint p){
            QMenu menu;
            if (!s.graphicRow().vectorArt) menu.addAction(actions["Fill settings…"]);
            else for (auto key:{"Fill enclosed regions","Merge adjacent fills","Recolor connected lines"})
                menu.addAction(actions[key]);
            addShortcutEditor(menu,"Fill");
            menu.exec(fill->mapToGlobal(p));
        });
        figureTool=control(tools,"","Shapes");
        figureTool->setObjectName("figureTool");
        figureTool->setAccessibleName("Shapes");
        figureTool->setIcon(FigurePanel::toolIcon());
        figureTool->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(figureTool,&QPushButton::customContextMenuRequested,this,[this](QPoint point){
            QMenu menu;
            figurePanel->addChoices(menu);
            addShortcutEditor(menu,"Shapes");
            menu.exec(figureTool->mapToGlobal(point));
        });
        selectTool = control(tools, "", "Select");
        selectTool->setAccessibleName("Lasso and shape selections");
        selectTool->setToolTip(withKey("Freehand lasso","Select")+"   ·   Right-click for selection tools");
        selectTool->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(selectTool,&QPushButton::customContextMenuRequested,this,[this](QPoint point){
            QMenu menu;
            for (auto shape:{Shape::Freehand,Shape::Rectangle,Shape::Ellipse,Shape::Polygon,Shape::Wand})
                menu.addAction(actions[SelectionPanel::name(shape)]);
            if (s.graphicRow().vectorArt) menu.addAction(actions["Lasso vector points"]);
            addShortcutEditor(menu,"Select");
            menu.exec(selectTool->mapToGlobal(point));
        });
        wandTool=control(tools,"","Magic wand");
        wandTool->setIcon(SelectionPanel::icon(Shape::Wand));
        transformButton = control(tools, "", "Transform pixels…");
        transformButton->setObjectName("transformTool");
        transformButton->setCheckable(true);
        transformButton->setIcon(workspaceIcon(Glyph::Transform,ink));
        transformButton->setFixedSize(36,36);
        transformButton->setIconSize({22,22});
        liquifyTool=control(tools,"","Liquify…");
        liquifyTool->setCheckable(true);
        liquifyTool->setObjectName("liquifyTool");
        liquifyTool->setIcon(workspaceIcon(Glyph::Liquify,ink));
        liquifyTool->setFixedSize(36,36);
        liquifyTool->setIconSize({22,22});
        picker = control(tools, "", "Color picker");
        hand = control(tools, "", "Pan");
        pen->setIcon(workspaceIcon(Glyph::Pen,ink));
        eraser->setIcon(workspaceIcon(Glyph::Eraser,ink));
        picker->setIcon(workspaceIcon(Glyph::Picker,ink));
        hand->setIcon(workspaceIcon(Glyph::Hand,ink));
        fill->setIcon(workspaceIcon(Glyph::Fill,ink));
        selectTool->setIcon(SelectionPanel::icon(lastLasso));
        for (auto *b : {pen, eraser, smudge, fill, figureTool, selectTool, wandTool, picker, hand}) {
            b->setCheckable(true);
            b->setFixedSize(36, 36);
            b->setIconSize({22, 22});
        }
        textTool=button(tools,{},"Text  ·  Edit or add a title",[this]{
            graphic(s.graphicRow().title?GraphicEdit::Edit:GraphicEdit::Title);
        });
        textTool->setIcon(workspaceIcon(Glyph::Text,ink));
        pathTool=button(tools,{},"Paths  ·  Edit or draw paths",[this]{
            graphic(s.graphicRow().vectorArt?GraphicEdit::Edit:GraphicEdit::Vector);
        });
        pathTool->setIcon(workspaceIcon(Glyph::Path,ink));
        meshTool=control(tools,"","Mesh deformation…");
        meshTool->setIcon(workspaceIcon(Glyph::Mesh,ink));
        for (auto *b:{pathTool,textTool,meshTool}) {
            b->setCheckable(true);b->setIconSize({22,22});b->setFixedSize(36,34);
        }
        meshTool->setObjectName("meshTool");
        pathTool->setObjectName("pathTool");textTool->setObjectName("textTool");
        rulerTool=control(tools,"","Ruler toolbar");
        rulerTool->setIcon(RulerBar::icon(RulerKind::Straight));
        rulerTool->setIconSize({22,22});
        rulerTool->setFixedSize(36,34);
        rulerTool->setCheckable(true);
        rulerTool->setObjectName("rulerTool");
        rulerTool->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(rulerTool,&QPushButton::customContextMenuRequested,this,[this](QPoint point){
            QMenu menu;
            for (auto key:{"Ruler toolbar","Drawing guides…","Fisheye perspective…","Show guides",
                           "Drawing assist","Symmetry…","Enable symmetry"}) menu.addAction(actions[key]);
            addShortcutEditor(menu,"Ruler toolbar");
            menu.exec(rulerTool->mapToGlobal(point));
        });
        auto *nav=control(tools,"","Navigator");
        nav->setCheckable(true);
        nav->setIcon(workspaceIcon(Glyph::Navigator));
        nav->setIconSize({20,20});
        nav->setFixedSize(36,32);
        tools->addStretch();
        auto *fit = control(tools, "", "Fit canvas");
        fit->setIcon(workspaceIcon(Glyph::Fit));
        fit->setIconSize({19,19});
        fit->setFixedSize(36, 30);
        textTool->setProperty("commandId","Text");
        pathTool->setProperty("commandId","Paths");
        for (auto *b:rail->findChildren<QPushButton *>()) {
            b->setFocusPolicy(Qt::TabFocus);
            const auto commandId=b->property("commandId").toString();
            toolButtons.insert(commandId,b);
            if (b->contextMenuPolicy()==Qt::CustomContextMenu || !actions.contains(commandId)) continue;
            b->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(b,&QPushButton::customContextMenuRequested,this,[this,b,commandId](QPoint point) {
                QMenu menu;
                menu.addAction(actions.value(commandId));
                addShortcutEditor(menu,commandId);
                menu.exec(b->mapToGlobal(point));
            });
        }
        stripOrder=workspaceTools();
        body->addWidget(canvas, 1);
        cameraButton = tool(sub,Glyph::Camera,"Add or select camera");
        cameraButton->setCheckable(true);
        throughCamera = tool(sub,Glyph::Preview,"Camera preview");
        throughCamera->setCheckable(true);
        assetsButton=tool(sub,Glyph::Assets,"Project assets…");
        groupButton=tool(sub,Glyph::Loop,"Group playback…");
        symbolButton = button(sub,"","Create and reuse animation clips");
        auto *symbolMenu = new QMenu(symbolButton);
        auto *placements=symbolMenu->addSection("Linked placements");
        connect(symbolMenu,&QMenu::aboutToShow,this,[this,placements]{
            const auto id=s.childTarget()?s.artwork()->instance.source:s.row().instance.source;
            placements->setVisible(!id.isEmpty());
            if (!id.isEmpty()) placements->setText(QString("%1 linked placements").arg(symbolops::uses(s.project.doc,id)));
        });
        for (const auto &key : {"Project assets…","Symbol library…","New symbol…","Convert to symbol…","Edit source",
                                "Instance settings…","Make independent…"}) symbolMenu->addAction(actions[key]);
        symbolMenu->addSeparator();
        symbolMenu->addAction(actions["Pose picker"]);
        symbolButton->setMenu(symbolMenu);
        iconButton(symbolButton,Glyph::Symbols);
        rigButton=tool(sub,Glyph::Rig,"Animate bones…");
        bonesButton=tool(sub,Glyph::Bones,"Show bones");
        bonesButton->setCheckable(true);
        meshButton=tool(sub,Glyph::Mesh,"Mesh deformation…");
        poseButton = tool(sub,Glyph::Poses,"Pose picker");
        poseButton->setCheckable(true);
        editGraphicButton=tool(sub,Glyph::Edit,"Edit graphic…");
        morphButton=tool(sub,Glyph::Morph,"Morph paths…");
        revealButton=tool(sub,Glyph::Reveal,"Animate reveal…");
        morphButton->setCheckable(true);
        revealButton->setCheckable(true);
        editSourceButton = tool(sub,Glyph::Edit,"Edit source");
        editSourceButton->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(editSourceButton,&QWidget::customContextMenuRequested,this,[this](QPoint at){
            const auto id=s.childTarget() ? s.artwork()->instance.source : s.row().instance.source;
            QMenu menu;
            menu.addSection(QString("%1 linked placements").arg(symbolops::uses(s.project.doc,id)));
            menu.addAction("Edit shared source",actions["Edit source"],&QAction::trigger);
            menu.addAction(actions["Make independent…"]);
            menu.exec(editSourceButton->mapToGlobal(at));
        });
        originalFrame=button(sub,"","Go to the original frame of this group cycle",[this]{
            const int f=layerFrame(s.project.doc,s.target.row,s.target.frame);
            if (f>=0) {seek(f); timeline->revealPlayhead();}
        });
        iconButton(originalFrame,Glyph::Back);
        tip = new CanvasNotice(canvas);
        eraseBar=new VectorEraseBar(*canvas,s);
        guideActions=new GuideActions(*canvas,s);
        timeStack->setFixedHeight(40);
        main->addWidget(poses->favoriteBar());
        main->addWidget(timeStack);
        transport = strip(nullptr, 40);
        timeStack->addWidget(transport);
        timeStack->addWidget(timeInputs);
        auto *bar = box(transport);
        bar->setContentsMargins(8,0,8,0);
        bar->setSpacing(3);
        // Equal stretch on both sides keeps Play centered as the active
        // edit mode, frame count, and zoom readout change width.
        auto *edits=new QHBoxLayout;
        bar->addLayout(edits,1);
        collapse = tool(edits,Glyph::Timeline,"Toggle timeline");
        edits->addStretch(1);
        motionButton = tool(edits,Glyph::Motion,"Motion mode");
        motionButton->setCheckable(true);
        tool(edits,Glyph::KeyList,"Property keyframes")->setObjectName("propertyKeysButton");
        properties->unit=[this]{return timeline->frameWidth();};
        properties->labelWidth=[this]{return timeline->trackLabelWidth();};
        properties->scroll=[this]{return tracks->horizontalScrollBar()->value();};
        properties->prepare=[this]{return prepareChange();};
        properties->changed=[this]{refresh();timeline->revealPlayhead();};
        properties->seek=[this](int f){seek(f);timeline->revealPlayhead();};
        properties->notice=[this](QString error){tip->setText(error);};
        connect(tracks->horizontalScrollBar(),&QScrollBar::valueChanged,properties,&PropertyKeys::alignTimeline);
        connect(tracks->horizontalScrollBar(),&QScrollBar::rangeChanged,properties,&PropertyKeys::alignTimeline);
        main->addWidget(properties);
        auto controls = [edits](QWidget *&part) {
            part = new QWidget;
            part->setStyleSheet("QWidget#controls{background:transparent;}");
            part->setObjectName("controls");
            part->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Preferred);
            auto *buttons = new QHBoxLayout(part);
            buttons->setContentsMargins(0,0,0,0);
            buttons->setSpacing(4);
            edits->addWidget(part);
            return buttons;
        };
        auto *exposures = controls(drawingControls);
        tool(exposures,Glyph::Drawing,"Add drawing")->setObjectName("exposureShortcut");
        splitExposure=tool(exposures,Glyph::Split,"Split hold");
        splitExposure->setObjectName("exposureShortcut");
        for (int n=1;n<=3;++n) {
            auto *b=button(exposures,QString("%1f").arg(n),QString("Hold for %1 frame(s)").arg(n),
                           [this,n]{timeline->setHold(n);});
            b->setFixedSize(27,26);
            b->setStyleSheet("padding:0;");
            holdPresets[n-1]=b;
        }
        compactHold=button(exposures,"Hold","Choose hold duration");
        compactHold->setObjectName("timelineCompactHold");
        compactHold->setFixedSize(46,32);
        compactHold->setStyleSheet("QPushButton{padding:0;}QPushButton::menu-indicator{width:0;}");
        compactHold->hide();
        holdExact=button(exposures,"#f","Set exact hold duration",[this]{timeline->setHold();});
        holdExact->setFixedSize(29,26);
        holdExact->setStyleSheet("padding:0;");
        reverseDrawings=button(exposures,"Reverse","Reverse selected drawings",[this]{timeline->retimeSelection(true);});
        stretchDrawings=button(exposures,"Retime","Set selected duration",[this]{timeline->retimeSelection(false);});
        clipStart=button(exposures,"Start","Move clip to frame",[this]{timeline->setClipField(false);});
        clipDuration=button(exposures,"Duration","Set clip duration",[this]{timeline->setClipField(true);});
        videoTime=button(exposures,"Time","Edit video time cues",[this]{showPoses(true);});
        // These mutually exclusive controls must not all contribute to the
        // initial dock geometry. The first resize reveals the active set.
        for (auto *b:holdPresets) b->hide();
        for (auto *b:{holdExact,reverseDrawings,stretchDrawings,clipStart,clipDuration,videoTime}) b->hide();
        tool(exposures,Glyph::Duplicate,"Duplicate drawing")->setObjectName("exposureShortcut");
        auto *more = button(exposures, "", "Drawing edits and magnetic timing");
        auto *timingMenu = new QMenu(more);
        for (const auto *name:{"Add drawing","Split hold","Duplicate drawing"}) timingMenu->addAction(actions[name]);
        auto *holds=timingMenu->addMenu("Hold duration");
        for (int n=1;n<=3;++n) holds->addAction(QString("%1f").arg(n),this,[this,n]{timeline->setHold(n);});
        holds->addAction("Exact…",this,[this]{timeline->setHold();});
        compactHold->setMenu(holds);
        timingMenu->addAction("Clear selection",this,[this]{timeline->resetSelection(true);refresh();});
        connect(timingMenu,&QMenu::aboutToShow,this,[this,holds]{
            holds->menuAction()->setVisible(timeline->selectedDrawings().size()==1 && !timeline->soundSelected());
        });
        timingMenu->addSeparator();
        timingMenu->addMenu(timeline->editMenu());
        timingMenu->addSeparator();
        for (const auto &key : {"Extend drawing", "Clear artwork", "Delete drawing",
                                "Add one second", "Scene duration…", "Exposure sheet", "Onion settings…"})
            timingMenu->addAction(actions[key]);
        more->setMenu(timingMenu);
        iconButton(more,Glyph::More);
        auto *keys = controls(keyControls);
        tool(keys,Glyph::Key,"Toggle property key")->setObjectName("togglePropertyKey");
        tool(keys,Glyph::KeyAll,"Key pose");
        auto *keyMenu = button(keys,"","Edit and filter keyframes");
        keyMenu->setMenu(timeline->keyMenu());
        iconButton(keyMenu,Glyph::KeyList);
        keyControls->hide();
        divider(edits);
        onion = tool(edits,Glyph::Onion,"Onion skins");
        onion->setCheckable(true);
        onion->setToolTip(withKey("Onion skins","Onion skins")+"\n"+
            withKey("Right-click for Shift & Trace and Inbetween Assist","Onion settings…"));
        onion->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(onion,&QWidget::customContextMenuRequested,this,[this]{openOnions();});
        loopButton = control(edits, "", "Loop range…");
        loopButton->setIcon(workspaceIcon(Glyph::Loop));
        tool(bar,Glyph::Previous,"First frame")->setObjectName("timelineFirstFrame");
        tool(bar,Glyph::Left,"Previous frame")->setIconSize({21,21});
        play = tool(bar,Glyph::Play,"Play or pause");
        play->setIcon(workspaceIcon(Glyph::Play,accent));
        play->setIconSize({21,21});
        tool(bar,Glyph::Right,"Next frame")->setIconSize({21,21});
        tool(bar,Glyph::Next,"Last frame")->setObjectName("timelineLastFrame");
        auto *timing=new QHBoxLayout;
        bar->addLayout(timing,1);
        counter = control(timing, "", "Go to frame…");
        rate = control(timing, "", "Project frame rate…");
        rate->setObjectName("timelineFps");
        rate->setIcon(workspaceIcon(Glyph::Edit,QColor(ui::accent)));
        rate->setIconSize({14,14});
        durationButton = control(timing, "", "Scene duration…");
        durationButton->setObjectName("timelineDuration");
        timing->addStretch(1);
        timeSelect=button(timing,"Select","Tap to toggle items, sweep to select a range");
        timeSelect->setCheckable(true);
        timeSelect->setObjectName("timelineSelect");
        timeSelect->setFixedSize(62,32);
        timeSelect->setStyleSheet("padding:0;");
        connect(timeSelect,&QPushButton::toggled,this,[this](bool on) {
            timeline->setPenSelect(on);
            if (on) tip->setText("Tap or sweep to select · Done keeps the selection");
        });
        timeline->penSelectChanged=[this](int count){
            const QSignalBlocker block(timeSelect);
            const bool on=timeline->penSelect();
            timeSelect->setChecked(on);
            timeSelect->setText(!on?"Select":count>99?"Done 99+":count?QString("Done %1").arg(count):"Done");
        };
        scale = control(timing,"","Extend canvas…");
        scale->setIcon(workspaceIcon(Glyph::Frame));
        for (auto *b:{counter,loopButton,rate,durationButton,scale}) {
            b->setFocusPolicy(Qt::TabFocus);
            b->setStyleSheet("QPushButton{padding:4px;background:transparent;}"
                             "QPushButton:hover{background:#383B40;}"
                             "QPushButton:focus{border-color:#8CBDF2;}");
        }
        rate->setStyleSheet(ui::style("QPushButton{padding:3px 6px;background:@bar;color:@text;border:1px solid @line;border-radius:5px;}"
                                      "QPushButton:hover,QPushButton:focus{background:@selected;border-color:@accent;}"));
        divider(timing);
        auto *zoom = new QSlider(Qt::Horizontal);
        zoom->setAccessibleName("Timeline zoom");
        zoom->setToolTip("Zoom timeline");
        zoom->setRange(100, 400);
        zoom->setMinimumWidth(40);
        zoom->setMaximumWidth(64);
        zoom->setFocusPolicy(Qt::NoFocus);
        timing->addWidget(zoom);
        connect(zoom, &QSlider::valueChanged, timeline, &Timeline::setZoom);
        timeline->zoomChanged = [zoom](int value) { zoom->setValue(value); };
        tracks->setFrameShape(QFrame::NoFrame);
        tracks->setStyleSheet(ui::style(R"(
            QScrollBar{background:@well;margin:0;}
            QScrollBar:vertical{width:10px;}
            QScrollBar:horizontal{height:10px;}
            QScrollBar::handle{background:#595E65;border-radius:5px;min-height:22px;min-width:22px;}
            QScrollBar::handle:hover{background:@dim;}
            QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;}
            QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}
            QAbstractScrollArea::corner{background:@well;}
        )"));
        tracks->installEventFilter(this);
        tracks->setWidgetResizable(true);
        tracks->setWidget(timeline);
        tracks->setMinimumHeight(100);
        tracks->setFocusPolicy(Qt::NoFocus);
        splitter->addWidget(tracks);
        splitter->setStretchFactor(0, 1);
        splitter->setStretchFactor(1, 0);
        splitter->setChildrenCollapsible(false);
        splitter->setSizes({605, 174});
    }

public:
    void startHome() {showHome(false);}

    ~Editor() override {
        if (savedVersionTask) savedVersionTask->wait();
        finishPendingBackup();
        // QMainWindow hides the dock during base destruction, after the
        // editor state and parts of its layout have already been released.
        disconnect(dock,nullptr,this,nullptr);
        dock->removeEventFilter(this);
        canvas->removeEventFilter(this);
        hide();
    }

    Editor() {
        setWindowTitle("Pluto");
        resize(1320, 850);
        setMinimumSize(1060, 700);
        setStyleSheet(ui::style(R"(
        QWidget{background:@panel;color:@text;font-size:12px;selection-color:@onSelected;selection-background-color:@selected;}
        QLabel{background:transparent;}
        QWidget#strip{background:@panel;border-bottom:1px solid @line;}
        QPushButton{border:1px solid transparent;border-radius:4px;padding:4px 8px;min-height:18px;background:@control;}
        QPushButton:hover{background:@hover;}
        QPushButton:pressed{background:@line;}
        QPushButton:checked{color:@onSelected;background:@selected;border-color:@edge;}
        QPushButton:focus{border-color:@accent;}
        QPushButton:disabled{color:@dim;background:@bar;}
        QPushButton#accent{background:@accent;color:@well;font-weight:600;}
        QPushButton#accent:hover{background:#B2D3F6;}
        QPushButton#accent:disabled{color:@dim;background:@bar;}
        QMainWindow::separator{background:@well;width:1px;height:1px;}
        QToolTip{color:@text;background:@bar;padding:4px;border:1px solid @line;}
        QSplitter::handle{background:@well;}
        QSplitter::handle:hover{background:@edge;}
        QMenu{background:@bar;color:@text;padding:4px;border:1px solid @line;}
        QMenu::item{padding:4px 22px;border-radius:3px;}
        QMenu::item:selected{background:@selected;color:@onSelected;}
        QMenu::item:disabled{color:@dim;}
        QMenu::separator{height:1px;background:@line;margin:4px 6px;}
        QLineEdit,QSpinBox,QDoubleSpinBox,QComboBox{color:@text;background:@bg;padding:4px;border:1px solid @line;border-radius:4px;}
        QLineEdit:focus,QSpinBox:focus,QDoubleSpinBox:focus,QComboBox:focus{border-color:@accent;}
        QLineEdit:disabled,QSpinBox:disabled,QDoubleSpinBox:disabled,QComboBox:disabled{color:@dim;background:@bar;}
        )")+propertySliderStyle());

        menus();
        controls();
        top->installEventFilter(this);
        transport->installEventFilter(this);
        inspector();
        connect(dock,&QDockWidget::visibilityChanged,this,[this]{placeDrawer();syncPoseShortcuts();});
        canvas->prepare = [this] { stop(); scene(); timeline->resetSelection(true); };
        canvas->changed = [this] { refresh(); };
        canvas->pixelsChanged = [this] { refresh(Refresh::Pixels); };
        canvas->monitor = [this] {
            updateMonitor();
            if (navigator) navigator->queuePreview();
        };
        canvas->importImage = [this](const QString &path) {
            if (isVideoFile(path))
                addMedia(false,path);
            else if (path.endsWith(".psd",Qt::CaseInsensitive))
                importPsd(path);
            else if (QFileInfo(path).suffix().compare("svg",Qt::CaseInsensitive)==0)
                graphic(GraphicEdit::Import,path);
            else importImage(path);
        };
        auto sampled=[this](QColor value,bool second){
            (second ? canvas->secondary : canvas->color)=value;
            inks->setColors(canvas->color,canvas->secondary,true,second);
            syncColors();
            saveInksSoon();
        };
        canvas->picked=[sampled](QColor value){sampled(value,false);};
        canvas->pickedSecondary=[sampled](QColor value){sampled(value,true);};
        layers->hierarchy = [this](bool create) { editParents(create); };
        layers->separateArtwork=[this](int id) {
            const auto version=s.version;
            if (!prepareChange() || version!=s.version || !s.drawing() || s.drawing()->id!=id) return;
            auto plan=retime(s.project.doc,{id},{TimingEdit::Separate});
            if (!plan.next) {tip->setText(plan.error);return;}
            QString why;
            if (!fitsStorage(*plan.next,why)) {tip->setText(why);return;}
            const int row=s.target.row+1+s.target.art;
            const int dest=stackHidden(plan.next->layers,row)?plan.row:row;
            if (!s.commit(std::move(*plan.next),{dest,s.target.frame,0})) return;
            s.artworkScope=false;
            timeline->resetSelection();
            layers->clearSelection();
            refresh();
            timeline->revealSelectedRow();
        };
        motion->editParent = [this] { editParents(false); };
        layers->selectionMask = [this] { return canvas->selectionMask(); };
        layers->resolveTransform = [this] { return resolveTransform(); };
        layers->prepare = [this] { prepare(); timeline->resetSelection(); };
        layers->scopeChanged=[this]{
            canvas->cancelMotion();
            canvas->cancelEffectDrag();
            if (effectsOpen()) live->cancel();
            timeline->resetSelection();
            refresh();
        };
        layers->changed = [this] { refresh(); };
        layers->notice = [this](QString text) { tip->setText(text); };
        layers->editSymbol = [this] { symbols(SymbolAction::Edit); };
        layers->newArtworkText=[this]{graphic(GraphicEdit::Title);};
        layers->newArtworkPaths=[this]{graphic(GraphicEdit::Vector);};
        layers->editArtwork=[this]{graphic(GraphicEdit::Edit);};
        layers->placeArtworkSymbol=[this](QString id){
            if (!prepareChange()) return;
            if (s.toolHistory) leaveInspector();
            const auto *source=s.project.doc.symbol(id);
            if (!source || source->video) return;
            Layer placement{0,source->scene.sceneName,true,false,{}};
            placement.instance.source=id;
            if (!s.addArtworkContent(placement)) {
                tip->setText("Choose an unlocked drawing with room for another artwork layer.");
                return;
            }
            canvas->clearSelection();
            layers->clearSelection();
            timeline->resetSelection();
            refresh();
        };
        layers->animateArtwork = [this] {
            if (activeInspector()!=puppet) {puppetWarp();return;}
            refresh();
            if (puppet->animating()) canvas->setFocus();
            else tip->setText("Apply or cancel the pixel pose before animating pins.");
        };
        layers->transformGroup = [this] {
            if (activeInspector()==transform || activeInspector()==puppet) leaveInspector();
            transformPixelsOnCanvas();
        };
        connectTimeInputs();
        layers->preview=[this](const Document *draft){
            // A transform owns its preview between drags, including while
            // the pointer is hovering over the pinned blend menu.
            if (activeInspector()!=transform && activeInspector()!=puppet) canvas->previewInspector(draft);
        };
        layers->renameTimeline=[this](int row){timeline->renameLayer(row);};
        timeline->layerMenu=[this](int row,QPoint at){layers->showTimelineMenu(row,at);};
        timeline->findLayer=[this]{actions["Find layer"]->trigger();};
        timeline->addLayer=[this]{actions["Add timeline layer"]->trigger();};
        timeline->resolveTransform = layers->resolveTransform;
        timeline->prepare = [this] { prepare(); };
        timeline->notice = [this](const QString &reason) { tip->setText(reason); };
        timeline->editKeyCurve=[this]{editTiming(false);};
        timeline->editKeyLoop=[this](int end,int prior,QVector<int> channels){
            if (!prepareChange()) return;
            pages->setCurrentWidget(motion);
            dock->show();
            refresh();
            motion->loopSelected(end,prior,channels);
        };
        motion->constraints=[this](int axis,bool snap){canvas->motionAxis=axis;canvas->motionSnap=snap;};
        motion->prepare = [this] { prepare(); timeline->resetSelection(); };
        motion->changed = [this] { refresh(); };
        motion->chooseRow = [this](int row) { timeline->resetSelection(); select(row,s.target.frame); };
        canvas->motionChildSelected=[this](int row){
            timeline->resetSelection();
            select(row,s.target.frame);
            timeline->revealPlayhead();
        };
        motion->seek = [this](int frame) { seek(frame); };
        motion->options = [this](bool automatic, bool anchor) {
            canvas->autoKey = automatic;
            canvas->anchorFirst = anchor;
            timeline->effectAnchorFirst=anchor;
            live->setAnchorFirst(anchor);
            live->setAutoKey(automatic);
            if (applyingKeyPreferences) return;
            auto &prefs=profiles.current;
            if (prefs.autoKey==automatic && prefs.anchorFirst==anchor) return;
            prefs.autoKey=automatic;
            prefs.anchorFirst=anchor;
            saveWorkspace();
            if (settingsPanel && settingsPanel->isVisible()) settingsPanel->sync();
        };
        timeline->keyFiltersChanged=[this](bool all,bool keyed) {
            profiles.current.allKeyLayers=all;
            profiles.current.keyedOnly=keyed;
            saveWorkspace();
            if (settingsPanel && settingsPanel->isVisible()) settingsPanel->sync();
        };
        motion->notice = timeline->notice;
        connectEffects();
        timeline->editGroupPlayback = [this]{ groupPlayback(false); };
        timeline->showPoses = [this]{ markersRequested=false; showPoses(true); };
        timeline->showMarkers=[this]{markersRequested=true;showPoses(true);};
        poses->previewRange=[this](int begin,int last,bool repeat) {
            if (begin==last) {
                if (begin<loop.first || begin>loop.last) loop={0,s.project.doc.length-1,loop.returnToStart,loop.mode};
                return;
            }
            loop={begin,last,loop.returnToStart,repeat ? PreviewMode::Loop : PreviewMode::Once};
        };
        poses->prepare = [this]{ prepare(); timeline->resetSelection(); };
        poses->changed = [this]{
            if (!s.before.isEmpty() && s.before.constLast().doc.length!=s.project.doc.length)
                loop = {0,s.project.doc.length-1,loop.returnToStart,loop.mode};
            canvas->setFocus();
            refresh();
        };
        poses->editSource = [this]{ symbols(SymbolAction::Edit); };
        poses->chooseRow = [this](int row){ timeline->resetSelection(); select(row,s.target.frame); };
        poses->seek = [this](int frame){ seek(frame); timeline->revealPlayhead(); };
        poses->notice = timeline->notice;
        motion->propertySelected = [this](int index) { timeline->setProperty(index); };
        timeline->propertySelected = [this](int index) { motion->setProperty(index); };
        canvas->propertySelected = [this](int index) {
            motion->setProperty(index);
            timeline->setProperty(index);
        };
        timeline->select = [this](int row, int frame) { select(row, frame); };
        timeline->toggleVisibility = [this](int row) { rowToggle(row, false); };
        timeline->toggleLock = [this](int row) { rowToggle(row, true); };
        timeline->commit = [this](Document next, int row, int frame) {
            // A late rename or similar deferred action may still be based on
            // an earlier document. Never overwrite a newly applied transform.
            const auto version=s.version;
            if (!prepareChange()) return;
            if (version!=s.version) {
                timeline->resetSelection();
                refresh();
                tip->setText("Transform applied. Repeat the timeline edit on the updated drawing.");
                return;
            }
            QString error;
            if (!fitsStorage(next, error)) {
                timeline->resetSelection();
                tip->setText(error);
                return;
            }
            layers->clearSelection();
            const int priorLength=s.project.doc.length;
            const bool ok = s.commit(std::move(next), {row, frame, s.target.art});
            if (ok && loop.last==priorLength-1 && s.project.doc.length>priorLength)
                loop.last=s.project.doc.length-1;
            refresh();
            if (!ok) tip->setText("The edit would leave an invalid layer or drawing.");
        };
        timeline->editGraphic=[this]{if (actions["Edit graphic…"]->isEnabled()) graphic(GraphicEdit::Edit);};
        timeline->editAudio = [this] { audioEdit(false); };
        timeline->editClip = [this](int index) { audioEdit(false,index); };
        timeline->soundFocusChanged = [this] { syncTools(); };
        scrub.setSingleShot(true);
        connect(&scrub, &QTimer::timeout, this, [this] { playRange(s.target.frame, s.target.frame + 1); });
        timer.setTimerType(Qt::PreciseTimer);
        connect(&timer, &QTimer::timeout, this, &Editor::tick);
        connect(&autosave, &QTimer::timeout, this, &Editor::backup);
        const auto args = QCoreApplication::arguments();
        inkSave.setSingleShot(true);
        connect(&inkSave,&QTimer::timeout,this,&Editor::saveInks);
        if (!args.contains("--self-test") && !args.contains("--check-project")) {
            autosave.start(30000);
            restoreInks();
            QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
            canvas->shapeAssist=prefs.value("shapeAssist/enabled",true).toBool();
            const int delay=prefs.value("shapeAssist/delay",500).toInt();
            if (shapeDelay->findData(delay)>=0) canvas->shapeHoldMs=delay;
            rememberInks=true;
        }
        inks=new ColorStudio;
        connectInspectors();
        setupWorkspace(rememberInks);
        inks->setColors(canvas->color,canvas->secondary);
        inks->changed=[this](QColor primary,QColor secondary) {
            canvas->color=primary;
            canvas->secondary=secondary;
            syncColors();
            canvas->update();
            saveInksSoon();
        };
        stop();
        refresh();
        canvas->setFocus();
#ifdef PLUTO_CODEX_BRIDGE
        if (args.size()==2 && args.last()=="--codex") actions["Connect to Codex"]->trigger();
#endif
        if (args.size()==2 && args.last()=="--new-brush")
            QTimer::singleShot(160,this,[this]{brushStudio(0,true);});
        const bool sprayExample=args.size()==6 && args.last()=="--scatter";
        const bool wetExample=args.size()==6 && args.last()=="--wet";
        const bool dualExample=args.size()==6 && args.last()=="--dual";
        const bool assistDemo=args.size()==6 && args.last()=="--shape-assist";
        const bool studioExample=args.size()==6 && args.last().startsWith("--") && studioView(args.last().mid(2));
        const bool gradientExample=args.size()==6 && args.last()=="--gradient";
        const bool openRulers=args.size()==6 && args.last()=="--rulers";
        const bool openCanvas=args.size()==6 && args.last()=="--canvas";
        const bool openExports=args.size()==6 && args.last()=="--exports";
        const bool openPsd=args.size()==6 && args.last()=="--psd";
        const bool openPack=args.size()==7 && args.at(5)=="--brush-pack";
        const bool openLiquify=args.size()==6 && args.last()=="--liquify";
        const bool openEffects=args.size()==6 && args.last()=="--effects";
        const bool lasso=args.size()==6 && args.last()=="--lasso";
        const bool brushDemo=assistDemo || lasso || sprayExample || wetExample || dualExample || (args.size()==6 && args.last()=="--pastel");
        if ((args.size()==3 || args.size()==5 || brushDemo || studioExample || gradientExample || openEffects || openLiquify || openPack || openPsd || openExports || openCanvas || openRulers) && args.at(1)=="--project") {
            openPath(QFileInfo(args.at(2)).absoluteFilePath());
            if ((args.size()==5 || brushDemo || studioExample || gradientExample || openEffects || openLiquify || openPack || openPsd || openExports || openCanvas || openRulers) && args.at(3)=="--frame" && !s.path.isEmpty()) {
                const int frame=args.at(4).toInt()-1;
                if (frame>=0 && frame<s.project.doc.length) {
                    setMotion(false);
                    showPoses(false);
                    int row=s.target.row;
                    for (int i=0;i<s.project.doc.layers.size();++i) {
                        const auto &l=s.project.doc.layers.at(i);
                        if (!l.effects.isEmpty() || l.skeleton || !l.morph.isEmpty() || l.title) {row=i;break;}
                    }
                    s.select({row,frame,0});
                    canvas->showBones=s.row().skeleton.has_value();
                    canvas->cameraPreview=!s.row().effects.isEmpty() && s.project.doc.cameraRow()>=0;
                    if (assistDemo) shapeExample(frame);
                    else if (brushDemo) brushExample(frame,sprayExample ? 11 : wetExample ? 7 : dualExample ? 9 : 2);
                    if (sprayExample || wetExample || dualExample) {
                        const int tab=sprayExample ? 5 : wetExample ? 3 : 4;
                        QTimer::singleShot(160,this,[this,tab]{brushStudio(tab);});
                    }
                    if (lasso) chooseSelection(Shape::Freehand);
                    if (studioExample) QTimer::singleShot(160,this,[this,view=args.last().mid(2)]{showStudioExample(view);});
                    if (gradientExample) QTimer::singleShot(160,this,[this]{showGradientExample();});
                    if (openRulers) QTimer::singleShot(160,this,[this]{toggleRulers(true);});
                    if (openCanvas) QTimer::singleShot(160,this,[this]{extendCanvas();});
                    if (openExports) QTimer::singleShot(160,this,[this]{actions["Export animated GIF…"]->trigger();});
                    if (openPsd) QTimer::singleShot(160,this,[this]{exportPsd();});
                    if (openPack) {
                        const auto pack=QFileInfo(args.last()).absoluteFilePath();
                        QTimer::singleShot(160,this,[this,pack]{brushStudio(0,false,pack);});
                    }
                    if (openLiquify) QTimer::singleShot(160,this,[this]{actions["Liquify…"]->trigger();});
                    if (openEffects) QTimer::singleShot(160,this,[this]{effects();});
                    refresh();
                    timeline->revealPlayhead(true);
                    QTimer::singleShot(0,this,[this]{timeline->revealSelectedRow();});
                }
            }
        }
    }
    bool checkNewBrush(QWidget *dialog,bool sketch) {
        auto *name=dialog->findChild<QLineEdit *>("brushName");
        auto *board=dialog->findChild<QWidget *>("brushSketch");
        auto *tip=dialog->findChild<QPushButton *>("tipSketch");
        auto *width=dialog->findChild<QDoubleSpinBox *>("brushWidth");
        auto *spacing=dialog->findChild<QDoubleSpinBox *>("brushSpacing");
        auto *shape=dialog->findChild<QComboBox *>("tipTexture");
        if (!name || !board || !tip || !width || !spacing || !shape ||
            name->text()!="My brush" || width->value()!=16 || shape->currentIndex()!=0) return false;
        if (!sketch) return true;
        name->setText("Starlight");
        const QPointF points[]={{0,-82},{21,-21},{82,0},{21,21},{0,82},{-21,21},{-82,0},{-21,-21},{0,-82}};
        for (int i=0;i<9;++i) {
            const auto pos=points[i]+board->rect().center();
            const auto type=i==0 ? QEvent::MouseButtonPress : i==8 ? QEvent::MouseButtonRelease : QEvent::MouseMove;
            QMouseEvent event(type,pos,pos,pos,Qt::LeftButton,i==8 ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(board,&event);
        }
        tip->click();
        width->setValue(60);
        spacing->setValue(115);
        return shape->currentText()=="Custom";
    }
    bool checkShapeAssist(const QString &view,const QString &path) {
        shapeExample(0);
        brushMore->setChecked(true);
        QApplication::processEvents();
        if (!shapeToggle->isChecked() || !shapeDelay->isEnabled()) return false;
        shapeToggle->click();
        if (canvas->shapeAssist || shapeDelay->isEnabled()) return false;
        actions["Shape Assist"]->trigger();
        if (!canvas->shapeAssist || !shapeDelay->isEnabled()) return false;
        const auto before=s.project.doc.image(0);
        const auto version=s.version;
        QPolygonF points;
        auto expected=AssistKind::Ellipse;
        if (view=="shape-line") {
            expected=AssistKind::Line;
            points={{953,236},{991,209},{1028,195},{1056,171},{1107,148},{1145,122}};
        } else if (view=="shape-polygon") {
            expected=AssistKind::Polygon;
            points={{75,409},{135,317},{204,232},{254,305},{315,385},{219,392},{144,399},{76,406}};
        } else {
            QTransform t;
            t.translate(664,313).rotate(-17);
            for (int i=0;i<=84;++i) {
                const double a=i*2.*std::numbers::pi/84;
                points<<t.map(QPointF(264*std::cos(a)+3*std::sin(5*a),142*std::sin(a)+3*std::cos(7*a)));
            }
        }
        auto send=[this](QEvent::Type type,QPointF point){
            const auto pos=canvas->sceneTransform().map(point);
            QMouseEvent e(type,pos,pos,pos,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(canvas,&e);
        };
        send(QEvent::MouseButtonPress,points.first());
        for (int i=1;i<points.size();++i) send(QEvent::MouseMove,points[i]);
        if (!canvas->recognizeNow() || canvas->detectedShape()!=expected) return false;
        send(QEvent::MouseButtonRelease,points.last());
        auto *bar=canvas->findChild<QWidget *>("shapeBar");
        if (!bar || !bar->isVisible()) return false;
        if (view=="shape-circle") {
            auto *equal=bar->findChild<QToolButton *>("shapeEqual");
            if (!equal || !equal->isVisible()) return false;
            equal->click();
        }
        QApplication::processEvents();
        if (view!="shape-result" && !grab().save(path)) return false;
        const bool restore=view=="shape-freehand";
        const auto freehand=s.pixels().tiles;
        QKeyEvent key(QEvent::KeyPress,restore ? Qt::Key_Escape : Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(canvas,&key);
        if (canvas->editingShape() || canvas->playing || canvas->tracing || s.version==version ||
            (s.pixels().tiles==freehand)!=restore) return false;
        const auto after=s.project.doc.image(0);
        if (before==after || (view=="shape-result" && !after.save(path))) return false;
        history(true);
        if (s.version!=version || s.project.doc.image(0)!=before) return false;
        history(false);
        return s.project.doc.image(0)==after;
    }

    bool checkSelectionTools(const QString &view,const QString &path) {
        const auto &doc=s.project.doc;
        const int frame=(doc.length-1)/2;
        brushExample(frame);
        const auto previous=doc.image(frame);
        const auto oldInk=canvas->color;
        auto send=[this,&doc](QEvent::Type type,QPointF point,bool held=true) {
            const auto p=canvas->sceneTransform().map(QPointF(point.x()*doc.size.width()/1280.,point.y()*doc.size.height()/720.));
            const auto button=type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            const auto buttons=type==QEvent::MouseButtonRelease || !held ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent e(type,p,p,p,button,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            QApplication::sendEvent(canvas,&e);
        };
        auto tap=[&](QPointF p) {
            send(QEvent::MouseButtonPress,p);
            send(QEvent::MouseButtonRelease,p);
        };
        auto key=[this](int code) {
            QKeyEvent e(QEvent::KeyPress,code,Qt::NoModifier);
            QApplication::sendEvent(canvas,&e);
        };
        const bool picking=view=="picker";
        if (picking) picker->click();
        else if (view=="wand") wandTool->click();
        else {
            actions["Select"]->trigger();
            auto shape=Shape::Freehand;
            if (view=="polygon") shape=Shape::Polygon;
            if (view=="ellipse") shape=Shape::Ellipse;
            if (view=="rectangle") shape=Shape::Rectangle;
            auto *button=selectionPanel->findChild<QPushButton *>("shape"+QString::number(int(shape)));
            if (!button) return false;
            button->click();
        }
        QApplication::processEvents();
        bool captured=false;
        if (picking) {
            if (!pickerPanel->isVisible()) return false;
            send(QEvent::MouseButtonPress,{440,280});
            send(QEvent::MouseMove,{498,167});
            if (!canvas->selectingPixels() || canvas->color!=oldInk) return false;
            captured=grab().save(path);
            send(QEvent::MouseButtonRelease,{498,167});
            if (canvas->color==oldInk || canvas->selectingPixels()) return false;
        } else {
            if (!selectionPanel->isVisible()) return false;
            if (view=="polygon") {
                for (QPointF p:QPolygonF{{191,514},{340,314},{483,213},{617,221},{691,313},{592,451},{444,478},{324,421}})
                    tap(p);
                if (canvas->polygonCorners()!=8) return false;
                key(Qt::Key_Backspace);
                if (canvas->polygonCorners()!=7 || s.dirty()) return false;
                send(QEvent::MouseMove,{351,443},false);
                captured=grab().save(path);
                key(Qt::Key_Return);
                if (canvas->polygonActive() || timer.isActive()) return false;
            } else if (view=="wand") {
                auto *slider=selectionPanel->findChild<QSlider *>("wandTolerance");
                if (!slider) return false;
                slider->setValue(46);
                tap({839,109});
            } else if (view=="lasso") {
                const QPolygonF loop{{161,523},{239,456},{285,396},{343,307},{396,259},{463,228},
                    {427,219},{475,176},{524,108},{574,81},{631,67},{679,76},{701,94},{738,146},
                    {832,167},{951,219},{856,222},{686,198},{622,232},{601,247},{687,279},{690,332},
                    {647,404},{589,460},{535,472},{457,475},{338,444},{279,481},{202,520}};
                send(QEvent::MouseButtonPress,loop.first());
                for (auto p:loop) send(QEvent::MouseMove,p);
                send(QEvent::MouseButtonRelease,loop.last());
            } else {
                send(QEvent::MouseButtonPress,{292,190});
                send(QEvent::MouseButtonRelease,{714,492});
            }
            if (!canvas->hasSelection() || canvas->selectingPixels()) return false;
            if (view!="polygon") captured=grab().save(path);
            actions["Deselect"]->trigger();
            if (canvas->hasSelection()) return false;
        }
        return captured && !s.dirty() && doc.image(frame)==previous;
    }

    // Drive the actual tool and commit only to the in-memory test document.
    bool checkLiquify(QString view,const QString &path) {
        if (view.startsWith("compact-")) {resize(1060,700);view.remove(0,8);}
        const bool smoke=view=="smoke",grid=view=="liquify-grid";
        if (!smoke) {
            if (grid) {
                auto &rows=s.project.doc.layers;
                if (rows.size()<2 || rows.at(1).name!="Test grid") return false;
                rows[0].visible=false;
                rows[1].visible=true;
            }
            select(grid ? 1 : 0,0);
        }
        QApplication::processEvents();
        auto *action=actions.value("Liquify…");
        if (!liquifyTool->isEnabled() || !s.artwork() || !action || !action->isEnabled() ||
            action->shortcut()!=QKeySequence("Ctrl+Shift+X")) return false;
        const auto original=s.pixels().tiles;
        const auto version=s.version;
        const auto fit=canvas->sceneTransform();
        if (view=="liquify-push") action->trigger();
        else liquifyTool->click();
        QApplication::processEvents();
        if (!verify(activeInspector()==liquid && liquid->isVisible() && !liquid->isWindow() &&
            !QApplication::activeModalWidget() && timeline->isVisible() && liquifyTool->isChecked() &&
            fit==canvas->sceneTransform(),"Liquify inspector")) return false;
        auto *size=liquid->findChild<QSpinBox *>("liquifySize");
        if (!size || !size->isEnabled()) return false;
        int edits=0;
        if (smoke || view=="liquify-push") {
            const auto page=s.project.doc.size;
            const QPointF start=smoke ? QRectF({},page).center() : QPointF(568,251);
            const auto finish=start+(smoke ? QPointF(60,0) : QPointF(44,67));
            size->setValue(240);
            mouse(QEvent::MouseButtonPress,start);
            mouse(QEvent::MouseMove,finish);
            if (!verify(s.version==version && s.pixels().tiles==original,"Liquify draft")) return false;
            mouse(QEvent::MouseButtonRelease,finish);
            ++edits;
        } else if (view!="liquify") {
            if (!click(liquid,"liquifyClockwise")) return false;
            size->setValue(grid ? 480 : 390);
            const QPointF point=grid ? QPointF(640,360) : QPointF(428,294);
            for (int i=0;i<5;++i) {
                mouse(QEvent::MouseButtonPress,point);
                mouse(QEvent::MouseButtonRelease,point);
                ++edits;
            }
        }
        const auto edited=s.pixels().tiles;
        if (!verify((edited!=original)==bool(edits) && (s.version!=version)==bool(edits) &&
            !QApplication::activeModalWidget() && liquid->isVisible(),"Liquify edit")) return false;
        QApplication::processEvents();
        if (!smoke && !(view=="liquify-result" ? s.project.doc.image(0).save(path) : grab().save(path)))
            return false;
        for (int i=0;i<edits;++i) history(true);
        if (!verify(s.version==version && s.pixels().tiles==original,"Liquify undo")) return false;
        for (int i=0;i<edits;++i) history(false);
        if (!verify(s.pixels().tiles==edited,"Liquify redo")) return false;
        for (int i=0;i<edits;++i) history(true);
        return click(drawer,"drawerClose") && activeInspector()!=liquid && !liquifyTool->isChecked() &&
               s.version==version && s.pixels().tiles==original;
    }

    bool checkProject(const QString &path, const QString &previewPath, const QString &view) {
        QString error;
        auto source = cel::load(path, error);
        if (!source || source->recovered) {
            qWarning() << error;
            return false;
        }
        install(std::move(*source), path, false, false);
        const auto &doc = s.project.doc;
        const int active = doc.activeScene;
        for (int i = 0; i < doc.sceneCount(); ++i) {
            switchScene(i);
            if (doc.activeScene != i || loop.last != doc.length-1) return false;
            if (doc.hasSound(true)) {
                const auto end = frameSample(doc.length,doc.fps);
                const auto count = std::min<qint64>(end,SampleRate);
                if (doc.mixRange(doc.fps,end-count,count,true).size() != count*2) return false;
            }
        }
        switchScene(active);
        selectFirstTrack((doc.length-1)/2);
        if (view=="group-transform") {
            // Exercise the same nested symbol and group menus artists use.
            auto command=[this](int row,QString id) {
                select(row,s.target.frame);
                layers->showTimelineMenu(row,timeline->mapToGlobal(QPoint(40,50)));
                auto *menu=layers->findChild<QMenu *>("timelineLayerMenu");
                auto *item=menu ? menu->findChild<QAction *>("timelineLayer"+id) : nullptr;
                if (!item || !item->isEnabled() || !item->isVisible()) return false;
                menu->close();
                item->trigger();
                QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
                QApplication::processEvents();
                return true;
            };
            auto folder=[&] {
                for (int i=0;i<doc.layers.size();++i)
                    if (!stackHidden(doc.layers,i) && canTransformGroup(s,false,i)) return i;
                return -1;
            };
            if (folder()<0) {
                int instance=-1;
                for (int i=0;i<doc.layers.size();++i)
                    if (!doc.layers[i].instance.source.isEmpty()) {instance=i;break;}
                if (instance<0 || !command(instance,"EditSymbol") || !inSource()) return false;
            }
            const int row=folder();
            if (row<0 || !command(row,"TransformGroup") || !transform->active()) return false;
            const auto original=doc.image(s.target.frame);
            auto *x=transform->findChild<QDoubleSpinBox *>("transformX");
            if (!x) return false;
            x->setValue(-26);
            QApplication::processEvents();
            if (s.dirty() || !grab().save(previewPath) || !transform->apply() ||
                !s.row().stack.group || doc.image(s.target.frame)==original) return false;
            history(true);
            return !s.dirty() && doc.image(s.target.frame)==original;
        }
        if (view=="brush-picker" || view=="compact-brush-picker") {
            if (view.startsWith("compact-")) resize(1060,700);
            setMotion(false);
            chooseTool(Tool::Pen);
            QApplication::processEvents();
            brushButton->click();
            QApplication::processEvents();
            auto *popup=brushButton->findChild<QFrame *>("brushPickerPopup");
            if (!popup || !popup->isVisible() || QApplication::activeModalWidget()) return false;
            // Qt::Popup has a native surface separate from the document window.
            QPixmap snap=grab();
            QPainter painter(&snap);
            painter.drawPixmap(mapFromGlobal(popup->mapToGlobal(QPoint())),popup->grab());
            painter.end();
            popup->close();
            return snap.save(previewPath) && !s.dirty();
        }
        if (view=="drawer-masks" || view=="drawer-motion" || view=="drawer-transform" ||
            view=="compact-drawer-transform") {
            if (view.startsWith("compact-")) resize(1060,700);
            setMotion(false);
            if (view.endsWith("transform")) {
                if (!showStudioExample("transform")) return false;
            } else if (view=="drawer-masks") {
                for (int i=0;i<doc.layers.size();++i) {
                    if (!doc.layers[i].stack.clipped && doc.layers[i].stack.mask==Mask::Show) continue;
                    select(i,s.target.frame);
                    break;
                }
                maskTab->click();
            } else {
                selectMotionTrack(s.target.frame);
                motionTab->click();
            }
            QApplication::processEvents();
            if (!drawer->isVisible() || !click(drawer,"drawerPin")) return false;
            QApplication::processEvents();
            return brushButton->isVisible() && layers->isVisible() && grab().save(previewPath) && !s.dirty();
        }
        if (view=="about") {
            bool captured=false;
            QObject interaction;
            QTimer::singleShot(250,&interaction,[&] {
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto *mark=dialog->findChild<QLabel *>("brandMark");
                captured=dialog->windowTitle()=="About Pluto" && mark && !mark->pixmap().isNull() &&
                    dialog->grab().save(previewPath);
                dialog->accept();
            });
            actions["About Pluto"]->trigger();
            return captured && !s.dirty();
        }
        if (view=="gradient" || view=="compact-gradient" || view=="guides" || view=="grid" ||
            view=="symmetry" || view=="fisheye" || view=="compact-guides" || view=="background" ||
            view=="isometric" || view=="three-point" || view=="one-point") {
            if (view.startsWith("compact-")) resize(1060,700);
            setMotion(false);
            showRulers=false;
            refresh();
            QApplication::processEvents();
            if (view.endsWith("gradient")) showGradientExample();
            else if (view=="background") setBackground(false);
            else if (view=="symmetry") {
                symmetrySettings();
                aids->findChild<QComboBox *>("symmetryMode")->setCurrentIndex(int(SymmetryMode::Kaleidoscope));
                aids->findChild<QPushButton *>("symmetryExample")->click();
            } else {
                const QMap<QString,GuideMode> modes{{"grid",GuideMode::Grid},{"isometric",GuideMode::Isometric},
                    {"one-point",GuideMode::OnePoint},{"three-point",GuideMode::ThreePoint},{"fisheye",GuideMode::Fisheye}};
                guides(view=="fisheye");
                aids->findChild<QComboBox *>("guideMode")->setCurrentIndex(int(modes.value(view,GuideMode::TwoPoint)));
            }
            QApplication::processEvents();
            return activeInspector() && activeInspector()->isVisible() && !activeInspector()->isWindow() &&
                   canvas->isVisible() && timeline->isVisible() && !QApplication::activeModalWidget() &&
                   grab().save(previewPath);
        }
        if (view=="rulers" || view=="compact-rulers" || view=="measure" || view=="ruler-settings") {
            if (doc.rulers.isEmpty()) return false;
            if (view=="compact-rulers") resize(1060,700);
            toggleRulers(true);
            if (view=="measure") {
                for (int i=0;i<doc.rulers.size();++i)
                    if (doc.rulers[i].kind==RulerKind::Measure) canvas->selectRuler(i);
            }
            refresh();
            QApplication::processEvents();
            if (view=="rulers" || view=="compact-rulers" || view=="measure") {
                for (auto *button:rail->findChildren<QPushButton *>())
                    if (!rail->rect().contains(button->geometry())) return false;
                for (auto *button:rulerBar->findChildren<QPushButton *>())
                    if (!rulerBar->rect().contains(button->geometry())) return false;
                if (!rulerBar->isVisible() || !canvas->editingRulers() || !grab().save(previewPath)) return false;
                const DrawingTools initial=doc;
                const auto snapshot=doc.image(s.target.frame);
                actions["Enable symmetry"]->trigger();
                if (doc.symmetry.enabled==initial.symmetry.enabled || !s.dirty()) return false;
                actions["Show guides"]->trigger();
                if (doc.guide.visible==initial.guide.visible || doc.image(s.target.frame)!=snapshot) return false;
                history(true);history(true);
                return !s.dirty() && initial==static_cast<const DrawingTools &>(doc);
            }
            rulerBar->findChild<QPushButton *>("rulerDimensions")->click();
            auto *panel=canvas->findChild<QFrame *>("rulerSettings");
            if (!panel || panel->isWindow()) return false;
            const bool captured=grab().save(previewPath);
            panel->findChild<QPushButton *>("rulerCancel")->click();
            return captured && !s.dirty();
        }
        if (view=="stage" || view=="camera-view" || view=="canvas-size") {
            setMotion(false);
            showPoses(false);
            canvas->cameraPreview=false;
            canvas->resetView();
            refresh();
            if (view=="camera-view") previewCamera();
            QApplication::processEvents();
            if (view!="canvas-size")
                return canvas->cameraPreview==(view=="camera-view") && grab().save(previewPath);
            const auto before=doc.size, output=doc.outputSize();
            const auto shot=doc.image(s.target.frame);
            bool captured=false;
            QObject interaction;
            QTimer::singleShot(260,&interaction,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto *wide=dialog->findChild<QPushButton *>("addFrameWidth");
                auto *apply=dialog->findChild<QPushButton *>("accent");
                if (!wide || !apply) return dialog->reject();
                wide->click();
                QTimer::singleShot(160,dialog,[&,dialog,apply]{
                    captured=apply->isEnabled() && dialog->grab().save(previewPath);
                    if (captured) apply->click();
                    else dialog->reject();
                });
            });
            actions["Extend canvas…"]->trigger();
            const QSize after(before.width()+output.width(),before.height());
            if (!captured || doc.size!=after || doc.image(s.target.frame)!=shot) return false;
            history(true);
            if (doc.size!=before || s.dirty()) return false;
            history(false);
            return doc.size==after && doc.outputSize()==output && doc.image(s.target.frame)==shot;
        }
        if (view=="gif" || view=="mov-alpha" || view=="image-sequence" || view=="drawings") {
            bool captured=false;
            QObject interaction;
            QTimer::singleShot(450,&interaction,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto *mode=dialog->findChild<QComboBox *>("imageContent");
                auto *step=dialog->findChild<QSpinBox *>("imageStep");
                if (view=="drawings" && mode) mode->setCurrentIndex(1);
                if (view=="image-sequence" && step) step->setValue(3);
                QTimer::singleShot(220,dialog,[&,dialog]{
                    auto *save=dialog->findChild<QPushButton *>("accent");
                    captured=save && save->isEnabled() && dialog->grab().save(previewPath);
                    dialog->reject();
                });
            });
            actions[view=="gif"?"Export animated GIF…":view=="mov-alpha"?"Export transparent video…":
                    "Export image sequence…"]->trigger();
            return captured && !s.dirty();
        }
        if (view=="psd-import" || view=="psd-export" || view=="psd-merged") {
            const bool importing=view!="psd-export",merged=view=="psd-merged";
            const auto psd=QFileInfo(path).dir().filePath(QFileInfo(path).completeBaseName()+".psd");
            if (importing && !QFileInfo::exists(psd)) return false;
            bool captured=false;
            const auto original=doc.layers.size();
            const auto version=s.version;
            QObject interaction;
            QTimer::singleShot(160,&interaction,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto *tree=dialog->findChild<QTreeWidget *>("psdTree");
                auto *mode=dialog->findChild<QPushButton *>("psdMerged");
                auto *where=dialog->findChild<QComboBox *>("psdDestination");
                auto *apply=dialog->findChild<QPushButton *>("accent");
                if (tree && tree->topLevelItemCount()>0 && mode && where && apply) {
                    if (merged) mode->click();
                    // The Moon tide fixture already has 16 timeline rows.
                    // Leave its alternate hidden artwork out of the import.
                    if (importing && !merged) {
                        for (QTreeWidgetItemIterator it(tree);*it;++it)
                            if ((*it)->text(1)=="Hidden") (*it)->setCheckState(0,Qt::Unchecked);
                    }
                    QTimer::singleShot(100,dialog,[&,dialog,where,apply] {
                        captured=(!importing || where->currentIndex()==1) &&
                            apply->isEnabled() && dialog->grab().save(previewPath);
                        if (captured && importing) apply->click();
                        else dialog->reject();
                    });
                    return;
                }
                dialog->reject();
            });
            if (importing) importPsd(psd);
            else actions["Export layered PSD…"]->trigger();
            if (!captured || !doc.valid()) return false;
            if (!importing) return s.version==version;
            const auto added=doc.layers.size()-original;
            return s.path==path && s.dirty() && (merged ? added==1 : added>0) &&
                s.history(true) && s.version==version && doc.layers.size()==original &&
                s.history(false) && doc.layers.size()==original+added;
        }
        if (view=="shape-ellipse" || view=="shape-polygon" || view=="shape-circle" || view=="shape-line" ||
            view=="shape-freehand" || view=="shape-result") return checkShapeAssist(view,previewPath);
        if (view=="library" || view=="favorites" || view=="abr" || view=="pack") {
            const bool abr=view=="abr",all=view=="library";
            const auto file=QFileInfo(path).dir().filePath(abr ? "Impressions.abr" : "Woodland.celbrushes");
            if (!QFileInfo::exists(file)) return false;
            bool captured=false;
            QObject interaction;
            QTimer::singleShot(180,&interaction,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                if (abr) {
                    auto *choices=dialog->findChild<QListWidget *>("brushChoices");
                    if (choices && choices->count()==6 && dialog->findChild<QLabel *>("brushCompatibility"))
                        captured=dialog->grab().save(previewPath);
                    dialog->reject();
                    return;
                }
                auto *list=dialog->findChild<QListWidget *>("brushPresets");
                auto *category=dialog->findChild<QComboBox *>("brushCategory");
                if (!category || !list || list->count()!=5 || category->currentData()!="Woodland") {
                    dialog->reject();return;
                }
                if (!all) {
                    for (int row:{0,2,3}) {
                        list->setCurrentRow(row);
                        QKeyEvent star(QEvent::KeyPress,Qt::Key_Space,Qt::NoModifier);
                        QApplication::sendEvent(list,&star);
                    }
                    if (view=="favorites") category->setCurrentIndex(1);
                } else category->setCurrentIndex(0);
                QTimer::singleShot(180,dialog,[&,dialog,list]{
                    captured=list->count()==(all ? int(brushNames().size())+5 : view=="favorites" ? 3 : 5)
                        && dialog->grab().save(previewPath);
                    dialog->reject();
                });
            });
            if (abr) QTimer::singleShot(580,&interaction,[]{
                if (auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())) dialog->reject();
            });
            brushStudio(0,false,file);
            return captured && !s.dirty();
        }
        if (view=="liquify" || view=="liquify-grid" || view=="liquify-push" ||
            view=="liquify-twirl" || view=="liquify-result" || view=="compact-liquify" ||
            view=="compact-liquify-twirl") return checkLiquify(view,previewPath);
        if (view=="lasso" || view=="rectangle" || view=="ellipse" || view=="polygon" || view=="wand" || view=="picker")
            return checkSelectionTools(view,previewPath);
        const bool wetView=view=="wet" || view=="blender";
        const bool dualView=view=="dual" || view=="ribbon";
        const bool newBrushView=view=="newbrush" || view=="sketchtip" || view=="flat-tip";
        const int section=QStringList{"scatter","size","opacity","flow","shape"}.indexOf(view);
        const bool dynamicView=section>=0;
        if (dynamicView || newBrushView || wetView || dualView || view=="study" || view=="pastel" || view=="brush" || view=="grain" || view=="dynamics" ||
            view=="colors" || view=="palette" || view=="classic" || view=="compact") {
            const int dynamicPreset=section==4 ? 12 : (section==2 || section==3) ? 13 : 11;
            brushExample((doc.length-1)/2,dynamicView ? dynamicPreset : view=="blender" ? 8 : view=="ribbon" ? 10 : dualView ? 9 :
                         (wetView || view=="study") ? 7 : 2);
            QApplication::processEvents();
            if (view=="pastel" || view=="study") return !s.dirty() && grab().save(previewPath);
            if (view=="colors" || view=="palette" || view=="classic" || view=="compact") {
                openColors();
                const auto palette=QFileInfo(path).dir().filePath(QFileInfo(path).completeBaseName()+".celpalette");
                if (view=="colors" && QFileInfo::exists(palette)) {
                    if (!inks->importPalette(palette,error)) return false;
                } else if (auto *list=inks->findChild<QComboBox *>("colorPalette")) list->setCurrentIndex(1);
                if (view!="colors") {
                    auto *button=inks->findChild<QAbstractButton *>(view=="palette" ? "colorPaletteTab" :
                                                                    view=="classic" ? "colorClassic" : "colorCompact");
                    if (!button) return false;
                    button->click();
                }
                QApplication::processEvents();
                const bool ok=pages->currentWidget()==inks && !inks->isWindow() && grab().save(previewPath);
                leaveInspector();
                return ok && !s.dirty();
            }
            bool captured=false,ready=!newBrushView && !dynamicView;
            QTimer capture;
            capture.setSingleShot(true);
            QTimer::singleShot(0,&capture,[&]{
                auto *dialog=QApplication::activeModalWidget();
                auto *tabs=dialog ? dialog->findChild<QTabWidget *>("brushTabs") : nullptr;
                if (dynamicView) {
                    auto *sections=dialog ? dialog->findChild<QComboBox *>("dynamicsSection") : nullptr;
                    if (!sections || !tabs || tabs->currentIndex()!=5) return;
                    sections->setCurrentIndex(section);
                    ready=sections->currentIndex()==section;
                    return;
                }
                if (tabs) tabs->setCurrentIndex(wetView ? 3 : dualView ? 4 : view=="grain" ? 1 : view=="dynamics" ? 2 : 0);
                if (wetView && dialog)
                    if (auto *add=dialog->findChild<QPushButton *>("brushAddPaint")) add->click();
                if (newBrushView && dialog) {
                    ready=checkNewBrush(dialog,view=="sketchtip");
                    if (ready && view=="flat-tip") {
                        auto *tip=dialog->findChild<QComboBox *>("tipTexture");
                        auto *min=dialog->findChild<QSpinBox *>("brushMinSize");
                        auto *max=dialog->findChild<QSpinBox *>("brushMaxSize");
                        auto *width=dialog->findChild<QDoubleSpinBox *>("brushWidth");
                        auto *spacing=dialog->findChild<QDoubleSpinBox *>("brushSpacing");
                        ready=false;
                        if (!min || !max || !width || !spacing || !tip) return;
                        dialog->findChild<QLineEdit *>("brushName")->setText("Flat marker");
                        tip->setCurrentText("Rectangle");
                        min->setValue(8);
                        max->setValue(2048);
                        width->setValue(336);
                        spacing->setValue(3);
                        ready=tip->currentText()=="Rectangle" && width->minimum()==8 && width->maximum()==2048;
                    }
                }
            });
            connect(&capture,&QTimer::timeout,this,[&] {
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                captured=dialog->grab().save(previewPath);
                dialog->reject();
            });
            capture.start(wetView || dualView ? 1000 : 650);
            if (dynamicView) actions["Brush dynamics…"]->trigger();
            else if (newBrushView) actions["New brush…"]->trigger();
            else brushStudio(wetView ? 3 : dualView ? 4 : 0);
            return ready && captured && !s.dirty();
        }
        if (view=="group" && std::none_of(doc.layers.cbegin(),doc.layers.cend(),[](const Layer &l){return l.playback.has_value();})) {
            for (const auto &clip : std::as_const(doc.symbols)) {
                if (!std::any_of(clip.scene.layers.cbegin(),clip.scene.layers.cend(),[](const Layer &l){return l.playback.has_value();})) continue;
                const auto id=clip.id;
                enterSource(id);
                break;
            }
        }
        if (navigatorView(view)) {
            if (!showNavigatorExample(view)) return false;
            QApplication::processEvents();
            navigator->renderNow();
            return !s.dirty() && canvas->isVisible() && navigator->isVisible() &&
                canvas->geometry().contains(navigator->geometry()) &&
                timeline->isVisible() && !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (workspaceView(view)) {
            if (!showWorkspaceExample(view)) return false;
            QApplication::processEvents();
            placeWorkspace();
            QApplication::processEvents();
            return !s.dirty() && canvas->isVisible() && !QApplication::activeModalWidget() &&
                (view.endsWith("-drawing") || settingsPanel->isVisible()) && grab().save(previewPath);
        }
        if (referenceView(view)) {
            if (!showReferenceExample(view)) return false;
            QApplication::processEvents();
            return !s.dirty() && canvas->isVisible() && timeline->isVisible() &&
                references->isVisible() && !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (sheetView(view)) {
            if (!showSheetExample(view)) return false;
            QApplication::processEvents();
            const bool ok=!s.dirty() && canvas->isVisible() && timeline->isVisible() &&
                sheet->isVisible() && !QApplication::activeModalWidget() &&
                (!view.endsWith("-hold") || sheet->previewFrame()>=0) && grab().save(previewPath);
            sheet->cancel();
            return ok;
        }
        if (onionView(view)) {
            if (!showOnionExample(view)) return false;
            QApplication::processEvents();
            return !s.dirty() && canvas->onion && canvas->isVisible() && timeline->isVisible() &&
                onions->isVisible() && !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (spacingView(view)) {
            if (!showSpacingExample(view)) return false;
            QApplication::processEvents();
            return !s.dirty() && !doc.spacing.paths.isEmpty() && canvas->isVisible() && timeline->isVisible() &&
                (view.endsWith("-ink") ? layers->isVisible() : spacing->isVisible()) &&
                !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (tracksView(view)) {
            if (!showTracksExample(view)) return false;
            QApplication::processEvents();
            return !s.dirty() && canvas->isVisible() && timeline->isVisible() && dock->isVisible() &&
                !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (view.endsWith("transform-normal") || view.endsWith("transform-free") ||
            view.endsWith("transform-skew") || view.endsWith("transform-perspective")) {
            if (!showStudioExample(view.section('-',0,-2))) return false;
            QApplication::processEvents();
            auto *width=transform->findChild<QDoubleSpinBox *>("transformWidth");
            auto *apply=transform->findChild<QPushButton *>("transformApply");
            const auto lift=PixelLift::from(s,canvas->pixelSelection());
            if (!width || !apply || !lift) return false;
            width->setValue(140);
            const QRectF bounds(lift->clip.bounds);
            const auto size=QPointF(bounds.width(),bounds.height())*1.4;
            const auto corner=bounds.center()-size*.5;
            if (view.endsWith("-free")) {
                if (!click(transform,"transformFree")) return false;
                dragArtwork(corner,corner+QPointF(-.19*size.x(),.14*size.y()));
            } else if (view.endsWith("-skew")) {
                if (!click(transform,"transformSkew")) return false;
                const auto top=corner+QPointF(size.x()*.5,0);
                dragArtwork(top,top+QPointF(.42*size.x(),0));
            } else if (view.endsWith("-perspective")) {
                if (!click(transform,"transformPerspective")) return false;
                dragArtwork(corner,corner+QPointF(.32*size.x(),.19*size.y()));
                const auto bottom=corner+QPointF(0,size.y());
                dragArtwork(bottom,bottom+QPointF(-.18*size.x(),.08*size.y()));
            }
            return !s.dirty() && apply->isEnabled() && transform->isVisible() &&
                   transform->window()==canvas->window() && timeline->isVisible() &&
                   !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (view=="transform-preview" || view=="compact-transform-preview") {
            if (!showStudioExample(view.chopped(8))) return false;
            QApplication::processEvents();
            auto *angle=transform->findChild<QDoubleSpinBox *>("transformAngle");
            auto *width=transform->findChild<QDoubleSpinBox *>("transformWidth");
            if (!angle || !width) return false;
            angle->setValue(-24);
            width->setValue(125);
            QApplication::processEvents();
            return !s.dirty() && transform->isVisible() && timeline->isVisible() &&
                   !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        if (studioView(view)) {
            if (!showStudioExample(view)) return false;
            QApplication::processEvents();
            timeline->revealSelectedRow();
            timeline->revealPlayhead();
            QApplication::processEvents();
            return !s.dirty() && activeInspector() && activeInspector()->isVisible() &&
                !activeInspector()->isWindow() && canvas->isVisible() && timeline->isVisible() &&
                !QApplication::activeModalWidget() && grab().save(previewPath);
        }
        const QMap<QString,Fx> fxViews{{"shadow",Fx::Shadow},{"depth",Fx::Parallax},{"stroke",Fx::Stroke},
                                       {"turbulence",Fx::Turbulence},{"line-boil",Fx::LineBoil},
                                       {"blur",Fx::Blur},{"spin",Fx::Spin},
                                       {"grade",Fx::Adjustments},{"compact-fx",Fx::Blur}};
        const bool fxView=view=="fx" || view=="splitfx" || fxViews.contains(view);
        if (fxView || view=="library-fx" || view=="perspective-fx") {
            if (view=="compact-fx") resize(1060,700);
            for (int i=0;i<doc.layers.size();++i) {
                const auto &list=doc.layers[i].effects;
                if (list.isEmpty() || stackHidden(doc.layers,i)) continue;
                int index=0;
                if (fxViews.contains(view)) {
                    while (index<list.size() && list[index].type!=fxViews.value(view)) ++index;
                    if (index==list.size()) continue;
                }
                select(i,s.target.frame);
                canvas->cameraPreview=doc.cameraRow()>=0;
                effects();
                live->setProperty(index,0);
                if (view=="line-boil" && !drawer->pinned() && !click(drawer,"drawerPin")) return false;
                if (view=="splitfx") {
                    auto *compare=live->findChild<QComboBox *>("fxCompare");
                    if (!compare) return false;
                    compare->setCurrentIndex(1);
                }
                if (view=="library-fx" || view=="perspective-fx") live->showLibrary(true);
                if (view=="perspective-fx") {
                    auto *b=live->findChild<QPushButton *>("fxTilePerspective");
                    if (!b) return false;
                    b->click();
                }
                refresh();
                QApplication::processEvents();
                timeline->revealFocusedProperty();
                timeline->revealPlayhead();
                QApplication::processEvents();
                return effectsOpen() && canvas->isVisible() && timeline->isVisible() &&
                    !QApplication::activeModalWidget() && grab().save(previewPath);
            }
            return false;
        }
        if (view=="parents" || view=="transform-layer" || view=="compact-transform-layer") {
            if (view.startsWith("compact-")) resize(1060,700);
            editParents(view!="parents");
            QApplication::processEvents();
            return activeInspector()==parentPanel && parentPanel->isVisible() && !parentPanel->isWindow() &&
                   !QApplication::activeModalWidget() && !s.dirty() && grab().save(previewPath);
        }
        if (view=="instance" || view=="record" || view=="sound" || view=="video" || view=="curve" || view=="loop" || view=="assets" || view=="group") {
            setMotion(true);
            pages->setCurrentWidget(motion);
            if (view=="loop") motion->setProperty(Rotation);
            refresh();
            bool captured=false;
            QTimer capture;
            capture.setSingleShot(true);
            connect(&capture,&QTimer::timeout,this,[&] {
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                captured=dialog->grab().save(previewPath);
                dialog->reject();
            });
            capture.start(view=="video" ? 1200 : 220);
            if (view=="instance") {
                for (int i=0;i<doc.layers.size();++i) if (doc.layers[i].referenceOnly) {
                    select(i,doc.layers[i].instance.first()+15);
                    symbols(SymbolAction::Settings);
                    break;
                }
            } else if (view=="record") addMedia(true);
            else if (view=="video") addMedia(false,QFileInfo(path).dir().filePath("Wave.mov"));
            else if (view=="sound") audioEdit(false);
            else if (view=="assets") assets();
            else if (view=="group") {
                for (int i=0;i<doc.layers.size();++i) if (doc.layers[i].playback) {
                    select(i,s.target.frame);
                    groupPlayback(false);
                    break;
                }
            }
            else editTiming(view=="loop");
            return captured && !s.dirty();
        }
        if (view=="motion") {
            setMotion(true);
            pages->setCurrentWidget(motion);
        } else if (view=="camera") {
            if (doc.cameraRow()<0) return false;
            selectCamera();
        } else if (view=="preview") {
            if (doc.cameraRow()<0) return false;
            previewCamera();
        } else if (view=="nested" || view=="groupTimeline") {
            for (int n=0;n<(view=="nested" ? 2 : 1);++n) {
                bool found=false;
                for (int i=0;i<doc.layers.size();++i) {
                    const auto id=doc.layers[i].instance.source;
                    const auto *clip=doc.symbol(id);
                    if (!clip || stackHidden(doc.layers,i) || clip->image) continue;
                    if (!std::any_of(clip->scene.layers.cbegin(),clip->scene.layers.cend(),
                        [](const Layer &l){return !l.instance.source.isEmpty();})) continue;
                    select(i,s.target.frame);
                    enterSource(id);
                    found=true;
                    break;
                }
                if (!found) return false;
            }
            setMotion(false);
            showPoses(false);
            if (view=="groupTimeline") {
                for (int i=0;i<doc.layers.size();++i) if (doc.layers[i].playback) {
                    select(i,doc.layers[i].playback->begin+5);
                    timeline->revealPlayhead();
                    tracks->verticalScrollBar()->setValue(i*30);
                    break;
                }
            }
        } else if (view=="source") {
            if (doc.symbols.isEmpty()) return false;
            enterSource(doc.symbols.first().id);
            if (!inSource()) return false;
        } else if (view=="reference") {
            auto &rows=s.project.doc.layers;
            int row=0;
            while (row<rows.size() && !rows[row].referenceOnly) ++row;
            if (row==rows.size()) return false;
            rows[row].visible=true;
            select(row,rows[row].instance.first()+18);
            setMotion(false);
            showPoses(false);
        } else if (view=="timeline" || view=="bones") {
            canvas->showBones=view=="bones";
            for (int i=0;i<doc.layers.size();++i) if (!doc.layers[i].effects.isEmpty() || doc.layers[i].skeleton || !doc.layers[i].morph.isEmpty() || doc.layers[i].title) {
                select(i,s.target.frame);
                break;
            }
            setMotion(false);
            showPoses(false);
            canvas->cameraPreview=!s.row().effects.isEmpty() && doc.cameraRow()>=0;
        } else if (view=="poses") {
            if (!selectTimeTrack(s.target.frame,true)) return false;
            showPoses(true);
        }
        else if (!view.isEmpty()) return false;
        refresh();
        QApplication::processEvents();
        if (view=="timeline" || view=="bones") timeline->revealSelectedRow();
        return !s.dirty() && grab().save(previewPath);
    }
    bool nestedSmoke() {
        auto shot=Document::create(false,{128,96},24,"Walk",96);
        auto wrap=[](Scene &scene,QString id) {
            auto &row=scene.layers[0];
            row.drawings.clear();
            row.instance.source=id;
            row.instance.mode=Playback::Loop;
        };
        Symbol eyes{"eyes",Document::create(false,{64,48},12,"Eyes",6),{64,48},12};
        eyes.scene.sceneName="Eyes";
        Symbol head{"head",Document::create(false,{96,64},24,"Head",48),{96,64},24};
        head.scene.sceneName="Head";
        wrap(head.scene,eyes.id);
        Symbol body{"body",shot,shot.size,24};
        body.scene.sceneName="Body";
        wrap(body.scene,head.id);
        wrap(shot,body.id);
        shot.symbols={body,head,eyes};
        if (!shot.valid()) return false;
        install({shot,{},0},{},false,false);
        select(0,71);
        timeline->setZoom(160);
        canvas->zoomBy(1.5,canvas->rect().center());
        canvas->rotate(15);
        const auto saved=canvas->viewState();
        const int scale=timeline->zoom();
        for (const auto &id : {"body","head","eyes"}) {
            if (s.row().instance.source!=id || !actions["Edit source"]->isEnabled()) return false;
            actions["Edit source"]->trigger();
            if (s.project.doc.symbol(id) || canvas->context.isNull()) return false;
        }
        if (parents.size()!=3 || s.target.frame!=5 || !s.drawing() || crumbs->count()!=3) return false;
        const auto original=s.project.doc.image(5);
        contextButton->click();
        if (canvas->showContext || original!=s.project.doc.image(5)) return false;
        contextButton->click();
        auto next=s.project.doc;
        next.background=QColor("#ff7541");
        if (!s.commit(next,s.target)) return false;
        auto backupDoc=updatedHost();
        if (!backupDoc.valid() || backupDoc.image(71).pixelColor(64,48)!=next.background) return false;
        if (!leaveSource(false) || s.project.doc.symbol("eyes")->scene.background==next.background) return false;
        actions["Edit source"]->trigger();
        if (parents.size()!=3 || !s.commit(next,s.target)) return false;
        auto *root=qobject_cast<QPushButton *>(crumbs->itemAt(0)->widget());
        if (!root) return false;
        root->click();
        const auto restored=canvas->viewState();
        if (inSource() || s.target.frame!=71 || s.target.row!=0 || timeline->zoom()!=scale ||
            restored.zoom!=saved.zoom || restored.pan!=saved.pan || restored.angle!=saved.angle ||
            !restored.context.isNull() || s.project.doc.image(71)!=backupDoc.image(71)) return false;
        history(true);
        if (s.project.doc.image(71)!=shot.image(71)) return false;
        history(false);
        return s.project.doc.image(71)==backupDoc.image(71);
    }
    bool click(QWidget *owner,const char *id) {
        auto *b=owner->findChild<QAbstractButton *>(id);
        if (!b || !b->isEnabled() || !b->isVisible()) {
            qWarning()<<"Missing inspector control"<<id;
            return false;
        }
        b->click();
        QApplication::processEvents();
        return !QApplication::activeModalWidget() && timeline->isVisible() && canvas->isVisible();
    }
    void mouse(QEvent::Type type,QPointF stage) {
        const auto at=canvas->sceneTransform().map(stage);
        QMouseEvent e(type,at,at,at,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
            type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&e);
    }
    void dragArtwork(QPointF from,QPointF to) {
        const auto stage=canvas->artworkTransform()*canvas->sceneTransform().inverted();
        mouse(QEvent::MouseButtonPress,stage.map(from));
        mouse(QEvent::MouseMove,stage.map(to));
        mouse(QEvent::MouseButtonRelease,stage.map(to));
        QApplication::processEvents();
    }
    static bool verify(bool ok,const char *part){
        if (!ok) qWarning()<<"Canvas workspace failed at"<<part;
        return ok;
    }

    bool testHome(const QString &profile,const QString &pictures,const QString &samples) {
        auto settle=[] {QApplication::processEvents();QApplication::processEvents();};
        auto button=[this](const char *id){return home->findChild<QPushButton *>(id);};
        auto click=[&](const char *id){button(id)->click();settle();};
        auto capture=[&](const QString &name) {
            settle();
            return pictures.isEmpty() || grab().save(QDir(pictures).filePath(name+".png"));
        };
        QString error;
        const auto storage=QFileInfo(profile).canonicalFilePath()+"/Documents/Pluto Projects";
        if (!capture("choose-library")) return false;
        if (!verify(atHome() && !home->canResume() && !canvas->isEnabled() &&
            !actions["Undo"]->isVisible() && actions["New project…"]->isVisible() &&
            library.recent().isEmpty() && button("homeChange")->isVisible() &&
            QDir().mkpath(storage) && home->changeRoot(storage,error) &&
            ProjectFolders().root()==storage,"startup and project folder")) return false;
        const auto root=projectFolders.top();
        click("homeRecent");
        if (!capture("empty")) return false;
        auto *rows=home->findChild<QListWidget *>("homeEntries");
        auto *search=home->findChild<QLineEdit *>("homeSearch");
        if (!rows || !search) return false;
        if (!samples.isEmpty()) {
            for (QString slug:{"field-notes","long-swim","moon-tide","lanterns","alpine-crossing","stride",
                               "kingfisher","golden-hour"}) {
                QImage photo(QDir(samples).filePath(slug+".jpg"));
                if (photo.isNull()) return false;
                QString label=slug.replace('-',' ');
                label[0]=label[0].toUpper();
                auto doc=Document::create(false,{1280,720},24,label,72);
                doc.layers[0].drawings[0].artwork[0].pixels.importImage(
                    photo.scaled(1280,720,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
                Project project{std::move(doc),{},0};
                const auto path=projectFolders.createProject(root,project,error);
                if (path.isEmpty()) return false;
                library.remember(path,project);
            }
            click("homeRefresh");
            if (!capture("recent")) return false;
            click("homeList");
            if (!capture("list")) return false;
            click("homeGrid");
        }
        click("homeSettings");
        if (!capture("settings")) return false;
        click("homeProjects");
        resize(1060,700);
        settle();
        for (const auto &name:{"Sequence 01","Rough animation"}) {
            QTimer::singleShot(0,this,[name]{
                if (auto *dialog=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                    dialog->setTextValue(name);
                    dialog->accept();
                }
            });
            click("homeNewFolder");
        }
        const auto folder=home->destination(),sequence=projectFolders.parentFolder(folder);
        if (!verify(projectFolders.displayFolder(folder)=="Projects / Sequence 01 / Rough animation" &&
                    !QDir(storage).exists("Sequence 01") && !rows->count(),"virtual nested folders")) return false;
        if (!capture("nested")) return false;
        resize(1320,850);
        settle();
        QTimer::singleShot(0,this,[]{
            if (auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                if (auto *name=dialog->findChild<QLineEdit *>("projectName")) name->setText("Walk cycle");
                dialog->accept();
            }
        });
        click("homeNew");
        const auto path=s.path;
        if (!verify(projectFolders.folderForProject(path)==folder,"managed destination")) return false;
        if (!verify(!atHome() && s.path==path && !s.dirty() && cel::load(path,error).has_value() &&
                    canvas->isEnabled() && dock->isVisible() && actions["Undo"]->isVisible(),"initial save")) return false;
        auto next=s.project.doc;
        next.background=QColor("#B1D0ED");
        if (!s.commit(std::move(next),s.target)) return false;
        refresh();
        const auto version=s.version;
        auto *mark=top->findChild<QLabel *>("projectLogo");
        if (!mark) return false;
        auto tap=[&](QWidget *target,QPointF pt) {
            for (const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,pt,target->mapToGlobal(pt),Qt::LeftButton,
                                  type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(target,&event);
            }
            settle();
        };
        tap(mark,mark->rect().center());
        if (!verify(home->canResume() && !actions["Undo"]->isVisible() && !timer.isActive(),"suspend")) return false;
        click("homeList");
        search->setFocus();
        for (auto key:{Qt::Key_1,Qt::Key_Space,Qt::Key_Backspace,Qt::Key_Z}) {
            QKeyEvent event(QEvent::KeyPress,key,key==Qt::Key_Z?Qt::ControlModifier:Qt::NoModifier);
            QApplication::sendEvent(search,&event);
        }
        search->setText("unmatched");
        if (rows->count()) return false;
        search->setText("wAlK");
        if (!verify(s.version==version && s.dirty() && !timer.isActive() && rows->count()==1 &&
            rows->viewMode()==QListView::ListMode,"search and shortcuts")) return false;
        bool cancelledRename=false;
        const auto renameShot=[&](bool cancelSave) {
            QObject lifetime;
            rows->setCurrentRow(0);
            QTimer::singleShot(0,&lifetime,[&]{
                if (auto *d=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                    d->setTextValue("Walk revised");
                    d->accept();
                    if (cancelSave) QTimer::singleShot(0,&lifetime,[&]{
                        if (auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                            cancelledRename=box->standardButtons().testFlag(QMessageBox::Save);
                            box->reject();
                        }
                    });
                }
            });
            QKeyEvent key(QEvent::KeyPress,Qt::Key_F2,Qt::NoModifier);
            QApplication::sendEvent(rows,&key);
            settle();
        };
        const auto undoCount=s.before.size();
        renameShot(true);
        if (!verify(cancelledRename && atHome() && home->canResume() && s.path==path &&
                s.project.doc.name=="Walk cycle" && s.project.doc.background==QColor("#B1D0ED") &&
                s.version==version && s.before.size()==undoCount && QFileInfo::exists(path) &&
                library.recent().first().path==path && search->text()=="wAlK","cancel active rename")) return false;
        auto chooseFirst=[&] {
            rows->setCurrentRow(0);
            QKeyEvent key(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(rows,&key);
            settle();
        };
        chooseFirst();
        if (!verify(!atHome() && s.dirty() && s.version==version && !s.before.isEmpty(),"resume same shot")) return false;
        actions["Home"]->trigger();
        QTimer::singleShot(0,this,[]{
            if (auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(QMessageBox::Cancel)->click();
        });
        click("homeDemo");
        if (!verify(atHome() && s.dirty() && s.path==path,"cancel switching")) return false;
        click("homeResume");
        actions["Undo"]->trigger();
        if (!verify(!s.dirty() && s.version!=version,"undo after returning")) return false;
        actions["Home"]->trigger();
        click("homeDemo");
        if (atHome() || !s.path.isEmpty()) return false;
        actions["Home"]->trigger();
        click("homeProjects");
        click("homeGrid");
        if (!capture("folder") || !verify(home->destination()==folder && rows->count()==1,"resume folder")) return false;
        auto crumbs=home->findChildren<QPushButton *>("homeCrumb");
        if (crumbs.isEmpty()) return false;
        crumbs.first()->click();
        settle();
        if (!verify(home->destination()==root && capture("projects"),"breadcrumb")) return false;
        for (auto expected:{sequence,folder}) {
            if (!rows->count()) return false;
            tap(rows->viewport(),rows->visualItemRect(rows->item(0)).center());
            if (!verify(atHome() && home->destination()==expected,"enter existing folder")) return false;
        }
        if (!rows->count()) return false;
        tap(rows->viewport(),rows->visualItemRect(rows->item(0)).center());
        if (!verify(!atHome() && s.path==path && !s.dirty() && s.project.doc.name=="Walk cycle","open saved shot")) return false;
        ProjectLibrary interrupted;
        if (!interrupted.backup(s.project.doc,error)) return false;
        actions["Home"]->trigger();
        search->setText("Walk cycle");
        renameShot(false);
        const auto renamed=path;
        const auto savedShot=cel::load(renamed,error);
        if (!verify(savedShot && savedShot->doc.name=="Walk revised" && projectFolders.folderForProject(path)==folder &&
                    atHome() && !home->canResume() && library.recent().first().path==renamed,
                    "close and rename saved project")) return false;
        // Copying from an existing package and saving under a new name must
        // not overwrite the import source or continue in its original folder.
        const auto acceptDestination=[&](QString token,QString label) {
            QTimer::singleShot(0,this,[token,label]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog || dialog->objectName()!="libraryDestination") return;
                auto *picker=dialog->findChild<QComboBox *>("projectDestination");
                picker->setCurrentIndex(picker->findData(token));
                dialog->findChild<QLineEdit *>("projectName")->setText(label);
                dialog->accept();
            });
        };
        acceptDestination(sequence,"Study");
        importPackage(path);
        const auto imported=s.path,importHash=s.project.manifestHash;
        if (!verify(!atHome() && projectFolders.folderForProject(imported)==sequence &&
                    s.project.id!=savedShot->id && s.project.doc.name=="Study" &&
                    matchesSavedManifest(path,savedShot->manifestHash),"import separate editable copy")) return false;
        acceptDestination(root,"Study two");
        if (!verify(saveAs(true) && projectFolders.folderForProject(s.path)==root && s.path!=imported &&
                    s.project.doc.name=="Study two" && matchesSavedManifest(imported,importHash) &&
                    saveAs(false) && s.project.revision==2,"virtual Save as and ordinary save")) return false;
        actions["Home"]->trigger();
        click("homeRecovery");
        if (!verify(rows->count()==1,"recovery listing")) return false;
        QTimer::singleShot(0,this,[]{
            if (auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->accept();
        });
        chooseFirst();
        return verify(!atHome() && s.dirty() && s.path.isEmpty() && interrupted.hasBackup(),"open separate recovery copy");
    }

    bool testFigureWorkspace(const QString &screenshot,const QString &project) {
        auto doc=Document::create(false,{1000,600},24,"Sunset · Shape study",24);
        doc.background=QColor("#ffcf9d");
        auto &layer=doc.layers[0];
        layer.name="Sunset";
        layer.drawings.clear();
        layer.vectorArt=VectorArt{};
        install({std::move(doc),{},0},{},false,false);
        return figureStudy(*this,*canvas,s,screenshot,project);
    }

    bool testStrokeLoad(const QStringList &args) {
        auto options=args.mid(9);
        const bool overlap=options.removeOne("--overlap");
        const auto scene=options.removeOne("--studio-4k") ? StrokeScene::Studio4K :
            options.removeOne("--brushes-4k") ? StrokeScene::Brushes4K : StrokeScene::HD;
        if (args.size()<9 || !options.isEmpty()) {
            qWarning("Usage: --self-test strokes NEW_DIR FRAMES STROKES GHOSTS STRIDE BACKUP_EVERY "
                     "[--overlap] [--studio-4k|--brushes-4k]");
            return false;
        }
        const int frames=args[4].toInt(),strokes=args[5].toInt(),stride=args[7].toInt();
        bool validGhosts=false,validPeriod=false;
        const int ghosts=args[6].toInt(&validGhosts),period=args[8].toInt(&validPeriod);
        if (frames<1 || frames>30 || strokes<1 || strokes>10000 || !validGhosts || ghosts<0 || ghosts>8 ||
            stride<1 || stride>strokes || !validPeriod || period<0 || period>frames ||
            (overlap && (!period || strokes<2))) return false;
        resize(1440,960);
        auto doc=strokeProject(scene,frames);
        for (int t=1;t<frames;++t)
            if (!doc.layers.first().split(t,doc.nextId++)) return false;
        install({std::move(doc),{},0},{},false,false);
        quint64 captured=0;
        StrokeBench bench{*canvas,s,[this](int f){select(0,f);timeline->revealPlayhead();},
            [&]{captured=s.version;backup();},[&]{finishPendingBackup();return backupVersion==captured && library.hasBackup();}};
        const bool success=bench.run(frames,strokes,ghosts,stride,period,overlap,scene);
        clearBackup();
        return success;
    }

    bool testRecovery() {
        const auto app=QCoreApplication::applicationName();
        const bool testMode=QStandardPaths::isTestModeEnabled();
        const auto profile="PlutoRecovery-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(profile);
        const auto restore=qScopeGuard([&] {
            QCoreApplication::setApplicationName(app);
            QStandardPaths::setTestModeEnabled(testMode);
        });
        QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        if (!verify(data.isAbsolute() && !data.exists() && data.dirName()==profile,
                    "isolated recovery profile")) return false;
        const auto cleanup=qScopeGuard([&] {clearBackup();data.removeRecursively();});
        const QDir recovery(data.filePath("Recovery"));
        const auto entries=[&] {
            return recovery.entryList({"*.celproj"},QDir::Dirs | QDir::NoDotAndDotDot);
        };
        auto doc=Document::create(false,{128,96},24,"Ink");
        install({doc,{},0},{},false,false);
        if (!s.startStroke()) return false;
        QImage red(doc.size,QImage::Format_ARGB32_Premultiplied);
        red.fill(Qt::red);
        s.pixels().importImage(red);
        const auto revision=s.version;
        backup();
        auto *first=pendingBackup;
        if (!first || !s.startStroke()) return false;
        s.pixels().tiles[0].fill(Qt::blue);
        backup();
        if (!verify(first==pendingBackup && !backupVersion,"one asynchronous checkpoint")) return false;
        refresh();
        finishPendingBackup();
        if (!verify(entries().size()==1 && backupVersion==revision && status->text()=="Unsaved",
                    "newer ink stays unsaved")) return false;
        const auto path=recovery.filePath(entries().first());
        QString error;
        const auto saved=cel::load(path,error);
        if (!verify(saved && saved->doc.image(0).pixelColor(0,0)==Qt::red &&
                    s.project.doc.image(0).pixelColor(0,0)==Qt::blue,"immutable stroke snapshot")) return false;
        history(true);
        if (!verify(status->text()=="Backed up","undo to backed up ink")) return false;
        history(false);
        {
            QLockFile lock(path+"/writer.lock");
            if (!lock.tryLock(0)) return false;
            backup();
            finishPendingBackup();
            if (!verify(!backupVersion && library.hasBackup() && status->text()=="Backup failed",
                        "busy writer preserves previous checkpoint")) return false;
        }
        backup();
        history(true);
        history(true);
        if (!verify(!s.dirty() && !pendingBackup && entries().isEmpty(),"undo to clean project")) return false;
        history(false);
        backup();
        Symbol part{"part",Document::create(false,{64,48},12,"Part",6),{64,48},12};
        part.scene.sceneName="Part";
        doc.symbols.append(part);
        install({doc,{},0},{},false,false);
        enterSource(part.id);
        if (!inSource()) return false;
        auto draft=s.project.doc;
        draft.background=Qt::green;
        if (!s.commit(std::move(draft),s.target)) return false;
        backup();
        if (!pendingBackup || !pendingBackup->wait(10000)) return false;
        QCoreApplication::sendPostedEvents(this,QEvent::MetaCall);
        if (!verify(!pendingBackup && entries().size()==1 && backupVersion==s.version,
                    "queued completion after project replacement")) return false;
        const auto host=cel::load(recovery.filePath(entries().first()),error);
        if (!verify(host && host->doc.name==doc.name && host->doc.symbol(part.id) &&
                    host->doc.symbol(part.id)->scene.background==Qt::green,"symbol recovered inside host")) return false;
        if (!leaveSource(false) || !entries().isEmpty()) return false;
        if (!s.startStroke()) return false;
        s.pixels().importImage(red);
        backup();
        auto project=s.project;
        const auto target=data.filePath("Saved.celproj");
        if (!cel::save(target,project,error)) return false;
        finishSave(std::move(project),target);
        QCoreApplication::sendPostedEvents(this,QEvent::MetaCall);
        return verify(!pendingBackup && !backupVersion && !s.dirty() && entries().isEmpty(),
                      "explicit save retires pending recovery");
    }

    bool testProduction() {
        auto doc=Document::create(false,{640,360},24,"Loop test",24);
        doc.background=QColor("#faf0dc");
        auto &ink=doc.layers.first();
        QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter(&image).fillRect(165,135,100,80,QColor("#643fc0"));
        ink.drawings[0].artwork[0].pixels.importImage(image);
        ink.effects.append(makeEffect(Fx::Shadow));
        ink.motion.tracks[PositionX].keys={{0,{0.}},{23,{140.}}};
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,0);
        showNavigator(true);
        QApplication::processEvents();
        const auto hash=[this] {
            const auto pixels=canvas->grab().toImage();
            return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(pixels.constBits()),
                                               pixels.sizeInBytes()),QCryptographicHash::Sha256);
        };
        togglePlayback();
        if (!verify(canvas->playing && !playingWithAudio && timer.interval()==42,"silent playback deadline"))
            return false;
        // Exercise the same frame updates in a deterministic order regardless
        // of CPU load, display refresh rate or the test runner's event loop.
        timer.setInterval(60000);
        QList<QByteArray> firstPass;
        qint64 previous=0;
        for (int pass=0;pass<2;++pass) {
            for (int frame=0;frame<12;++frame) {
                presentFrame(frame);
                QApplication::processEvents();
                const auto pixels=hash();
                navigator->renderNow();
                const auto bytes=canvas->previewBytes();
                if (!verify(bytes<=PreviewCache::LoopLimit && (pass ? bytes==previous : bytes>previous),
                            "shared canvas and navigator preview memory")) return false;
                if (pass==0) firstPass.append(pixels);
                else if (!verify(pixels==firstPass.at(frame),"repeat playback pixels")) return false;
                previous=bytes;
            }
        }
        togglePlayback();
        if (!verify(!timer.isActive() && !canvas->playing && !canvas->previewBytes() &&
                    !s.dirty() && s.before.isEmpty() && firstPass.first()!=firstPass.last(),
                    "stop releases playback frames")) return false;
        doc.background=QColor("#4d8067");
        install({doc,{},0},{},false,false);
        select(0,0);
        if (!verify(hash()!=firstPass.first() && !s.dirty() && !QApplication::activeModalWidget(),
                    "new project cannot inherit a frame")) return false;
        if (!verify(testRecovery(),"background recovery")) return false;
        qInfo()<<"Editor playback loop, Navigator, project replacement and background recovery passed";
        return true;
    }

#ifdef PLUTO_CODEX_BRIDGE
    bool testConnection() {
        // Only executed by the isolated socket test with a disposable HOME.
        if (!qEnvironmentVariableIsSet("PLUTO_TEST_CONNECTION") || codex.running() ||
            connectionBadge->isVisible()) return false;
        auto doc=Document::create(false,{320,180},24,"Link test",24);
        if (!doc.addScene("Side view") || !doc.switchScene(0)) return false;
        install({doc,{},0},{},false,false);
        actions["Connect to Codex"]->trigger();
        if (!codex.running() || !connectionBadge->isVisible() || !lastEdit.isEmpty()) return false;
        switchScene(1);
        codex.changed();
        if (!connectionTarget->text().contains("Side view") || !lastAction->text().contains("Side view"))
            return false;
        disconnectCodex->trigger();
        return !codex.running() && !connectionBadge->isVisible() &&
            !actions["Connect to Codex"]->isChecked();
    }
#endif
    bool testNavigator(const QString &file) {
        if (preferences) return false;
        auto doc=Document::create(false,{640,360},24,"Navigation",24);
        doc.frameRect={160,90,320,180};
        doc.layers.first().drawings.first().end=1;
        install({doc,{},0},{},false,false);
        select(0,0);
        QApplication::processEvents();
        auto *tool=toolButtons.value("Navigator");
        auto *map=navigator->findChild<QWidget *>("navigatorMap");
        auto *zoom=navigator->findChild<QSlider *>("navZoom");
        auto *angle=navigator->findChild<QSlider *>("navAngle");
        auto *percent=navigator->findChild<QDoubleSpinBox *>("navPercent");
        auto *degrees=navigator->findChild<QSpinBox *>("navDegrees");
        auto button=[this](const char *id){return click(navigator,id);};
        auto within=[this]{return canvas->geometry().contains(navigator->geometry());};
        auto near=[](double a,double b){return std::abs(a-b)<.00001;};
        auto clean=[&]{return !s.dirty() && s.before.isEmpty() && s.after.isEmpty() &&
            s.project.doc.image(0)==doc.image(0) && !QApplication::activeModalWidget();};
        auto press=[](QWidget *w,Qt::Key key){
            QKeyEvent down(QEvent::KeyPress,key,Qt::NoModifier),up(QEvent::KeyRelease,key,Qt::NoModifier);
            QApplication::sendEvent(w,&down);
            QApplication::sendEvent(w,&up);
            QApplication::processEvents();
        };
        auto pointer=[](QWidget *w,QPointF point,QEvent::Type type){
            QMouseEvent e(type,point,w->mapToGlobal(point),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                          type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(w,&e);
        };
        auto drag=[&](QPoint start,QPoint delta){
            auto *child=navigator->childAt(start);
            if (!child) child=navigator;
            pointer(child,child->mapFrom(navigator,start),QEvent::MouseButtonPress);
            pointer(navigator,start+delta,QEvent::MouseMove);
            pointer(navigator,start,QEvent::MouseButtonRelease);
            QApplication::processEvents();
        };
        if (!verify(tool && map && zoom && angle && percent && degrees && !navigator->isWindow() &&
            !navigator->isVisible() && actions["Navigator"]->shortcut()==Qt::Key_N,"navigator defaults")) return false;
        const auto originalTool=canvas->tool;
        hand->click();
        if (!verify(canvas->navigationHand && handBar && handBar->isVisible(),"temporary hand")) return false;
        pointer(canvas,{80,90},QEvent::MouseButtonPress);
        pointer(canvas,{120,90},QEvent::MouseMove);
        pointer(canvas,{130,90},QEvent::MouseButtonRelease);
        if (!verify(!canvas->autoFit() && clean() && click(handBar,"handRight") && canvas->viewState().angle==15 &&
            click(handBar,"handReset") && click(handBar,"handDone") && !canvas->navigationHand &&
            canvas->tool==originalTool && clean(),"hand return preserves artwork and tool")) return false;
        tool->click();
        QApplication::processEvents();
        if (!verify(tool->isChecked() && actions["Navigator"]->isChecked() && map->isVisible() &&
            within() && canvas->autoFit() && clean(),"navigator over canvas")) return false;
        if (!button("navActual") || !near(canvas->viewScale(),1.) || canvas->autoFit()) return false;
        zoom->setValue(zoom->value()+80);
        const auto enlarged=canvas->viewScale();
        if (!verify(enlarged>1. && std::abs(percent->value()-enlarged*100)<.006,"zoom slider")) return false;
        angle->setValue(37);
        if (!button("navFlipX") || !button("navFlipY") || !button("navLeft") ||
            !verify(degrees->value()==22 && canvas->viewState().mirrorX && canvas->viewState().mirrorY &&
                near(canvas->viewScale(),enlarged),"rotate and mirror")) return false;
        actions["Rotate right"]->trigger();
        if (!verify(angle->value()==37 && degrees->value()==37,"menu rotation sync")) return false;
        percent->setFocus();
        percent->findChild<QLineEdit *>()->setText("250%");
        press(percent,Qt::Key_Return);
        if (!verify(near(canvas->viewScale(),2.5) && !timer.isActive(),"numeric zoom without playback")) return false;
        degrees->setFocus();
        degrees->findChild<QLineEdit *>()->setText("-63°");
        press(degrees,Qt::Key_Escape);
        if (!verify(canvas->viewState().angle==37 && !timer.isActive(),"escape in rotation field")) return false;

        const auto center=QRectF(map->rect()).center();
        canvas->centerOnStage({112,126});
        const auto before=canvas->sceneTransform();
        if (!button("navFit") || !verify(before!=canvas->sceneTransform(),"navigator peek") ||
            !button("navBack") || !verify(before==canvas->sceneTransform(),"restore mirrored view")) return false;
        auto *fitButton=navigator->findChild<QPushButton *>("navFit");
        pointer(fitButton,fitButton->rect().center(),QEvent::MouseButtonPress);
        if (before==canvas->sceneTransform()) return false;
        QThread::msleep(280);
        pointer(fitButton,fitButton->rect().center(),QEvent::MouseButtonRelease);
        if (!verify(before==canvas->sceneTransform(),"hold to fit")) return false;
        pointer(map,center,QEvent::MouseButtonPress);
        pointer(map,center+QPointF(15,12),QEvent::MouseMove);
        if (!verify(canvas->sceneTransform()!=before,"drag over map pans view")) return false;
        cancel();
        if (!verify(QLineF(before.map(QPointF{}),canvas->sceneTransform().map(QPointF{})).length()<.001 &&
            clean(),"cancel map pan")) return false;
        if (!button("navFit") || !verify(!canvas->autoFit() && canvas->viewState().angle==37 &&
            canvas->viewState().mirrorX && near(canvas->viewScale(),canvas->fitScale()),"one-time fit")) return false;
        const auto fixed=canvas->viewScale();
        resize(1060,700);
        QApplication::processEvents();
        if (!verify(near(fixed,canvas->viewScale()) && within(),"manual resize") ||
            !button("navAuto") || !verify(canvas->autoFit() && near(canvas->viewScale(),canvas->fitScale()),
            "automatic fit")) return false;
        if (!button("navLevel") || !verify(canvas->viewState().mirrorY && angle->value()==0,"level") ||
            !button("navReset") || !verify(!canvas->viewState().mirrorX && !canvas->viewState().mirrorY &&
            canvas->autoFit(),"reset view")) return false;
        const auto oldWidth=navigator->width();
        drag({7,navigator->height()-7},{-40,0});
        if (!verify(navigator->width()==oldWidth+40 && within(),"resize panel")) return false;
        drag({70,14},{-1400,1200});
        if (!verify(within() && profiles.current.navigatorPosition==QPointF(0,1),"clamp dragged panel")) return false;
        if (!button("navFold") || !verify(navigator->height()<45 && !map->isVisible() &&
            profiles.current.navigatorFolded && profiles.store("Tablet"),"collapse and save layout")) return false;
        selectLayout("Standard");
        if (!verify(!navigator->isVisible() && !tool->isChecked(),"hide with layout")) return false;
        selectLayout("Tablet");
        QApplication::processEvents();
        if (!verify(navigator->isVisible() && tool->isChecked() && !map->isVisible() &&
            navigator->width()==oldWidth+40 && within(),"recall saved layout") || !button("navFold")) return false;
        toggleFocus();
        if (navigator->isVisible()) return false;
        actions["Navigator"]->trigger();
        QApplication::processEvents();
        if (!verify(!focusedView && map->isVisible() && within() && clean(),"canvas-only round trip")) return false;
        if (!button("navClose") || tool->isChecked()) return false;
        if (QGuiApplication::platformName()=="offscreen") press(canvas,Qt::Key_N);
        else actions["Navigator"]->trigger();
        if (!verify(navigator->isVisible() && tool->isChecked(),"reopen with command")) return false;
        previewCamera();
        if (!verify(canvas->fitOutput() && !zoom->isEnabled() && !angle->isEnabled(),"camera read-only")) return false;
        previewCamera();
        togglePlayback();
        if (!verify(canvas->playing && !zoom->isEnabled(),"playback read-only")) return false;
        togglePlayback();
        if (!verify(!canvas->playing && zoom->isEnabled(),"resume navigation")) return false;
        navigator->renderNow();
        const auto empty=map->grab().toImage();
        mouse(QEvent::MouseButtonPress,{140,160});
        mouse(QEvent::MouseMove,{350,250});
        mouse(QEvent::MouseButtonRelease,{480,200});
        auto previewImage=[&]{
            QEventLoop events;
            QTimer::singleShot(140,&events,&QEventLoop::quit);
            events.exec();
            return map->grab().toImage();
        };
        if (!verify(previewImage()!=empty && s.before.size()==1,"stroke updates miniature")) return false;
        seek(1);
        if (!verify(previewImage()==empty,"frame change updates miniature")) return false;
        seek(0);
        if (!verify(previewImage()!=empty && s.before.size()==1,"scrub back with history intact")) return false;
        qInfo()<<"Navigator controls, fit, placement, playback guards and artwork previews passed";
        return grab().save(file);
    }

    bool testCustomization(const QString &file) {
        QTemporaryDir temp;
        if (!temp.isValid() || preferences) return false;
        const auto path=temp.filePath("workspace.ini");
        preferences=std::make_unique<QSettings>(path,QSettings::IniFormat);
        auto doc=Document::create(false,{640,360},24,"Studio",24);
        install({doc,{},0},{},false,false);
        select(0,0);
        QApplication::processEvents();
        const auto pristine=[&]{
            return !s.dirty() && s.before.isEmpty() && s.after.isEmpty() &&
                s.project.doc.image(0)==doc.image(0) && !QApplication::activeModalWidget();
        };
        const auto clickButton=[this](const char *id) {
            auto *b=settingsPanel->findChild<QAbstractButton *>(id);
            if (!b || !b->isEnabled() || !b->isVisible()) {
                qWarning()<<"Unavailable workspace control"<<id;
                return false;
            }
            b->click();QApplication::processEvents();
            return true;
        };
        qInfo()<<"Customizable commands"<<shortcuts.entries().size();
        if (!verify(shortcuts.entries().size()==actions.size() && actions.size()>100 &&
                    toolButtons.size()==workspaceTools().size(),"all commands available")) return false;
        for (const auto &id:workspaceTools()) if (!toolButtons.value(id)) return false;
        workspaceButton->click();
        QApplication::processEvents();
        auto *presets=settingsPanel->findChild<QComboBox *>("workspacePresets");
        auto *name=settingsPanel->findChild<QLineEdit *>("workspaceName");
        auto *tools=settingsPanel->findChild<QListWidget *>("workspaceToolList");
        const auto preset=[&](QString key){
            presets->activated(presets->findData(key));
            QApplication::processEvents();
        };
        if (!verify(settingsPanel->isVisible() && !settingsPanel->isWindow() && presets && name && tools &&
            actions["Workspace…"]->shortcut()==QKeySequence("Ctrl+,") && pristine(),"inline settings")) return false;
        preset("Left-handed");
        if (!verify(dockWidgetArea(dock)==Qt::LeftDockWidgetArea && rail->x()>canvas->x() &&
                    sizeValue->alignment().testFlag(Qt::AlignLeft) &&
                    static_cast<QHBoxLayout *>(selectionActions->layout())->direction()==QBoxLayout::RightToLeft,
                    "left-handed preset")) return false;
        preset("Drawing");
        if (!verify(!tracks->isVisible() && pen->isVisible() && !meshTool->isVisible() &&
            picker->y()<fill->y() && dockWidgetArea(dock)==Qt::RightDockWidgetArea &&
            sizeValue->alignment().testFlag(Qt::AlignRight),"drawing preset")) return false;
        openReferences();
        if (!verify(!tracks->isVisible(),"drawing layout keeps references above hidden timeline")) return false;
        leaveInspector();
        setMotion(true);
        if (!verify(tracks->isVisible(),"temporary motion tracks")) return false;
        setMotion(false);
        if (!verify(!tracks->isVisible() && !profiles.modified(),"restore after motion")) return false;
        preset("Animation");
        if (!verify(tracks->isVisible() && meshTool->isVisible() && rail->x()<canvas->x(),"animation preset")) return false;
        if (!clickButton("workspaceToolsRight") || !clickButton("workspaceInspectorLeft") ||
            !clickButton("workspaceEditTools")) return false;
        tools->setCurrentRow(1);
        if (!clickButton("workspaceEarlier")) return false;
        tools->item(profiles.current.order.indexOf("Fill"))->setCheckState(Qt::Unchecked);
        QApplication::processEvents();
        if (!verify(!fill->isVisible() && actions["Fill"]->isEnabled() && eraser->y()<pen->y() &&
            profiles.current.order.first()=="Eraser","tool visibility and order")) return false;
        if (!clickButton("workspaceBack")) return false;
        auto *width=settingsPanel->findChild<QSlider *>("workspaceInspectorWidth");
        auto *height=settingsPanel->findChild<QSlider *>("workspaceTimelineHeight");
        width->setValue(319);height->setValue(176);
        QApplication::processEvents();
        if (!verify(profiles.current.inspectorWidth==319 && profiles.current.timelineHeight==176 &&
                    dock->width()>=310 && tracks->height()>=160,"live resize")) return false;
        if (!clickButton("workspaceSaveAs")) return false;
        name->setText("Inking");
        QKeyEvent acceptName(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(name,&acceptName);
        QApplication::processEvents();
        if (!verify(!timer.isActive() && profiles.active=="Inking" && !profiles.modified(),
            "save custom layout")) return false;
        const auto saved=profiles.current;
        if (!clickButton("workspaceInspector") || !clickButton("workspaceHeader") ||
            !clickButton("workspaceTimeline") || !clickButton("workspaceTools") ||
            !verify(!top->isVisible() && !tracks->isVisible() && !rail->isVisible() && !dock->isVisible() &&
                    canvas->isVisible(),"hide panels")) return false;
        cancel();
        toggleFocus();toggleFocus();
        if (!verify(!rail->isVisible() && !top->isVisible() && !tracks->isVisible() && !dock->isVisible(),
                    "canvas-only restores hidden panels")) return false;
        actions["Workspace…"]->trigger();
        if (!clickButton("workspaceRestore") || !verify(profiles.current==saved && top->isVisible() &&
            rail->isVisible() && dock->isVisible() && tracks->isVisible(),"restore preset")) return false;
        preset("Standard");preset("Inking");
        if (!verify(profiles.current==saved && eraser->isVisible() && !fill->isVisible() && pristine(),
                    "reapply layout without editing animation")) return false;
        if (!clickButton("workspaceShortcuts")) return false;
        auto *search=settingsPanel->findChild<QLineEdit *>("shortcutSearch");
        auto *record=settingsPanel->findChild<QPushButton *>("shortcutRecord");
        auto *results=settingsPanel->findChild<QListWidget *>("shortcutList");
        auto *confirm=settingsPanel->findChild<QPushButton *>("shortcutConfirm");
        if (!search || !results || !record || !confirm) return false;
        const auto press=[](QWidget *target,int key,Qt::KeyboardModifiers mods=Qt::NoModifier) {
            QKeyEvent down(QEvent::KeyPress,key,mods),up(QEvent::KeyRelease,key,mods);
            QApplication::sendEvent(target,&down);QApplication::sendEvent(target,&up);
            QApplication::processEvents();
        };
        search->setText("Eraser");
        if (!verify(results->currentItem() && results->currentItem()->text()=="Eraser","command search")) return false;
        if (!clickButton("shortcutRecord")) return false;
        press(record,Qt::Key_B);
        if (!verify(confirm->isVisible() && canvas->tool==Tool::Pen && actions["Brush"]->shortcut()==Qt::Key_B,
                    "no changes until conflict accepted")) return false;
        if (!clickButton("shortcutConfirm") || !verify(actions["Brush"]->shortcuts().isEmpty() &&
            actions["Eraser"]->shortcut()==Qt::Key_B && eraser->toolTip().contains(binding("Eraser")),
            "transfer shortcut and refresh hints")) return false;
        if (!clickButton("shortcutRecord")) return false;
        press(record,Qt::Key_Escape);
        if (!verify(settingsPanel->isVisible() && actions["Eraser"]->shortcut()==Qt::Key_B,
                    "escape cancels capture")) return false;
        closeWorkspace();
        if (QGuiApplication::platformName()=="offscreen") {
            press(canvas,Qt::Key_B);
            if (!verify(canvas->tool==Tool::Eraser,"dispatch remapped shortcut")) return false;
        }
        if (!shortcuts.assign(shortcuts.indexOf("Split hold"),QKeySequence("Ctrl+Alt+9"))) return false;
        preferences->sync();
        WorkspaceProfiles loaded;
        QSettings fromDisk(path,QSettings::IniFormat);
        loaded.load(fromDisk);
        if (!verify(loaded.active=="Inking" && loaded.current==saved && !loaded.modified(),"layout round trip")) return false;
        ShortcutMap restored;
        QList<QAction *> copies;
        for (const auto &entry:shortcuts.entries()) {
            auto *a=new QAction(this);
            a->setShortcuts(entry.defaults);
            restored.add(entry.id,entry.category,a);
            copies.append(a);
        }
        restored.load(fromDisk);
        for (int i=0;i<restored.entries().size();++i)
            if (!verify(copies.at(i)->shortcuts()==shortcuts.entries().at(i).keys,"shortcut round trip")) return false;
        qDeleteAll(copies);
        if (!verify(pristine(),"workspace separate from document")) return false;
        QMenu overflow;
        addShortcutEditor(overflow,"Select");
        if (overflow.actions().isEmpty()) return false;
        overflow.actions().first()->trigger();
        if (!verify(results->currentItem() && results->currentItem()->text()=="Select",
                    "tool shortcut opens exact command")) return false;
        if (!clickButton("shortcutRecord")) return false;
        press(record,Qt::Key_Z);
        QMenu remapped;
        addShortcutEditor(remapped,"Select");
        if (!verify(actions["Select"]->shortcut()==Qt::Key_Z &&
                    selectTool->toolTip().contains(binding("Select")) &&
                    remapped.actions().first()->text().contains(binding("Select")),
                    "selection menu and button reflect active binding")) return false;
        closeWorkspace();
        chooseTool(Tool::Pen);
        openSheet();
        sheet->selectCell(0,4,false);
        auto *grid=sheet->findChild<QAbstractScrollArea *>("sheetGrid");
        grid->setFocus();
        QApplication::processEvents();
        press(grid,Qt::Key_S);
        if (!verify(s.before.isEmpty(),"released sheet shortcut")) return false;
        press(grid,Qt::Key_9,Qt::ControlModifier|Qt::AltModifier);
        if (!verify(s.before.size()==1 && s.row().drawings.size()==2,"custom sheet shortcut")) return false;
        history(true);
        leaveInspector();
        actions["Keyboard shortcuts…"]->trigger();
        if (!clickButton("shortcutResetAll") || !clickButton("shortcutConfirm") ||
            !verify(actions["Eraser"]->shortcut()==Qt::Key_E && actions["Brush"]->shortcut()==Qt::Key_B &&
                actions["Split hold"]->shortcut()==Qt::Key_S,"reset shortcuts")) return false;
        if (!clickButton("workspaceLayout") || !clickButton("workspaceDelete") ||
            !clickButton("workspaceConfirmDelete")) return false;
        return verify(profiles.active=="Standard" && !profiles.names().contains("Inking") &&
            fill->isVisible() && dockWidgetArea(dock)==Qt::RightDockWidgetArea && grab().save(file),
            "remove custom layout and recover standard");
    }

    bool testReferenceWorkspace(const QString &file) {
        auto doc=Document::create(false,{640,360},24,"References",24);
        doc.background=QColor("#132438");
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,0);
        QApplication::processEvents();
        const auto fit=canvas->sceneTransform();
        const auto &d=s.project.doc;
        const auto &state=d.references;
        auto *floating=canvas->findChild<QWidget *>("referenceOverlay");
        auto *opacity=references->findChild<QSlider *>("refOpacity");
        auto *boards=references->findChild<QComboBox *>("referenceBoardList");
        auto *name=references->findChild<QLineEdit *>("refBoardName");
        const auto button=[this](const char *id){return click(references,id);};
        if (!click(dock,"inspectorReferences") ||
            !verify(floating && opacity && boards && name && references->isVisible() &&
                !references->isWindow() && !floating->isVisible() && !s.dirty() &&
                fit==canvas->sceneTransform(),"reference inspector")) return false;
        QTemporaryDir temp;
        const auto path=temp.filePath("Rose.png");
        QImage swatch(260,175,QImage::Format_ARGB32_Premultiplied);
        const QColor rose("#f08088");
        swatch.fill(rose);
        if (!temp.isValid() || !swatch.save(path)) return false;
        if (!verify(!references->importFiles({path,path+".missing"}) && !s.dirty() &&
                    state.boards.isEmpty(),"abort broken batch")) return false;

        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(path)});
        using DragPosition=std::conditional_t<(QT_VERSION>=QT_VERSION_CHECK(6,12,0)),QPointF,QPoint>;
        QDragEnterEvent enter(DragPosition(20,20),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&enter);
        QDropEvent drop({20,20},Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&drop);
        QApplication::processEvents();
        const auto images=[&]() -> const QVector<ReferenceImage> & {return state.boards.at(state.active).images;};
        if (!verify(enter.isAccepted() && drop.isAccepted() && state.boards.size()==1 && images().size()==1 &&
            images().first().name=="Rose" && floating->isVisible() && d.layers.size()==doc.layers.size() &&
            s.before.size()==1 && d.image(0)==doc.image(0),"canvas drop on board")) return false;
        QFile::remove(path);
        // Only write to the test platform's private clipboard.
        if (QGuiApplication::platformName()=="offscreen") {
            QApplication::clipboard()->setImage(swatch);
            QKeyEvent paste(QEvent::KeyPress,Qt::Key_V,Qt::ControlModifier);
            QApplication::sendEvent(canvas,&paste);
            if (!verify(images().size()==2 && images().last().name=="Clipboard" && s.before.size()==2,
                        "paste as reference")) return false;
            history(true);
        }
        auto send=[this](QEvent::Type type,QPointF at){
            mouse(type,canvas->sceneTransform().inverted().map(at));
        };
        const auto center=[&]{
            const auto p=images().first().center;
            return QPointF(p.x()*canvas->width(),p.y()*canvas->height());
        };
        const auto from=center(),to=QPointF(canvas->rect().center());
        const auto original=canvas->grab().toImage();
        send(QEvent::MouseButtonPress,from);
        send(QEvent::MouseMove,to);
        if (!verify(canvas->grab().toImage()!=original && s.before.size()==1 &&
            center()==from,"live reference move")) return false;
        cancel();
        send(QEvent::MouseButtonRelease,to);
        if (!verify(canvas->grab().toImage()==original && s.before.size()==1,"cancel reference move")) return false;
        send(QEvent::MouseButtonPress,from);
        send(QEvent::MouseMove,to);
        send(QEvent::MouseButtonRelease,to);
        if (!verify(QLineF(center(),to).length()<1 && s.before.size()==2 && !canvas->tracing,"place reference")) return false;
        history(true);
        if (!verify(center()==from,"undo placement")) return false;
        history(false);
        opacity->setSliderDown(true);opacity->setValue(47);opacity->setValue(22);
        if (!verify(images().first().opacity==100 && s.before.size()==2,"live opacity preview")) return false;
        cancel();opacity->setSliderDown(false);
        if (!verify(opacity->value()==100 && s.before.size()==2,"cancel opacity")) return false;
        opacity->setSliderDown(true);opacity->setValue(76);opacity->setValue(36);opacity->setSliderDown(false);
        if (!verify(images().first().opacity==36 && s.before.size()==3,"single opacity edit")) return false;
        if (!button("refPick")) return false;
        send(QEvent::MouseButtonPress,to);send(QEvent::MouseButtonRelease,to);
        if (!verify(canvas->color==rose && s.before.size()==3,"sample underlying color")) return false;
        if (!button("refMirror") || !button("refGray") || !button("refLock") ||
            !verify(images().first().locked && images().first().gray && images().first().mirror &&
                    d.image(0)==doc.image(0),"reference only appearance")) return false;
        const auto placed=state;
        send(QEvent::MouseButtonPress,to);send(QEvent::MouseMove,to+QPointF(48,12));
        send(QEvent::MouseButtonRelease,to+QPointF(48,12));
        if (!verify(state==placed && d.image(0)!=doc.image(0) && s.before.size()==7,"draw through lock")) return false;
        history(true);
        if (!button("refLock") || !button("refDraw")) return false;
        send(QEvent::MouseButtonPress,to);send(QEvent::MouseMove,to-QPointF(40,10));
        send(QEvent::MouseButtonRelease,to-QPointF(40,10));
        if (!verify(!images().first().locked && d.image(0)!=doc.image(0),"draw through image body")) return false;
        history(true);
        if (!button("refCapture") || !verify(images().size()==2 && images().last().pixels==doc.image(0),
                                            "clean frame capture")) return false;
        if (!button("refBack") || !verify(images().first().name=="Frame 1","arrange stacking") ||
            !button("refShow") || !verify(!images().first().visible,"thumbnail only") ||
            !button("refRemove") || !verify(images().size()==1,"remove selected reference")) return false;
        if (!button("refNew")) return false;
        name->setText("Palette");name->editingFinished();
        if (!verify(state.boards.size()==2 && state.active==1 && state.boards.last().name=="Palette" &&
                    !floating->isVisible(),"new and rename board")) return false;
        boards->activated(0);
        if (!verify(state.active==0 && floating->isVisible(),"swap boards")) return false;
        if (!button("refDelete") || !verify(state.boards.size()==1 && images().isEmpty(),"remove board")) return false;
        history(true);
        if (!button("refClose") || !verify(!references->isVisible() && floating->isVisible(),"keep floating")) return false;
        const auto persisted=state;
        canvas->zoomBy(1.4,{80,60});
        select(0,3);
        if (!verify(state==persisted && floating->isVisible() && fit!=canvas->sceneTransform(),"reference stays on screen")) return false;
        actions["Show or hide references"]->trigger();
        if (!verify(!floating->isVisible(),"hide all")) return false;
        history(true);
        togglePlayback();
        if (!verify(!floating->isVisible(),"clean playback")) return false;
        togglePlayback();
        if (!verify(floating->isVisible() && state==persisted,"restore after playback")) return false;
        QString error;
        auto project=s.project;
        const auto output=temp.filePath("Study.celproj");
        if (!cel::save(output,project,error)) return false;
        auto loaded=cel::load(output,error);
        if (!verify(loaded && loaded->doc.references==persisted && loaded->doc.image(0)==doc.image(0),
                    "embedded reference round trip")) return false;
        install(std::move(*loaded),output,false,false);
        if (!verify(!s.dirty() && floating->isVisible() && state==persisted,"restore reference workspace")) return false;
        openReferences();
        if (!grab().save(file)) return false;
        install({doc,{},0},{},false,false);
        return verify(!floating->isVisible() && !s.dirty(),"new project clears floating images");
    }

    bool testSheetWorkspace(const QString &file) {
        auto doc=Document::create(false,{640,360},24,"Exposure study",24);
        doc.background=QColor("#283153");
        doc.layers.first().drawings.clear();
        const auto ink=[&](int from,int end,QPoint at,QColor color) {
            auto pose=doc.blankDrawing(from,end);
            QImage art(doc.size,QImage::Format_ARGB32_Premultiplied);
            art.fill(Qt::transparent);
            QPainter(&art).fillRect(QRect(at,QSize(66,54)),color);
            pose.artwork.first().pixels.importImage(art);
            return pose;
        };
        for (int i=0;i<3;++i)
            doc.layers.first().drawings.append(ink(i*3,i*3+3,{90+150*i,110},QColor("#83e9cd")));
        doc.layers.append({doc.nextId++,"Beat",true,true,
            {ink(0,3,{80,210},Qt::red),ink(3,24,{455,210},Qt::yellow)}});
        doc.spacing.paths.append({0,8,{{70,90},{400,170}},{{0,0,SpacingKind::Key},
            {2,.4,SpacingKind::Breakdown},{7,1,SpacingKind::Key}}});
        if (!verify(doc.valid(),"sheet test scene")) return false;
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,0);
        QApplication::processEvents();
        const auto fit=canvas->sceneTransform();
        if (!click(dock,"inspectorSheet") ||
            !verify(activeInspector()==sheet && sheet->allowsDrawing() && !s.dirty() &&
                fit==canvas->sceneTransform(),"sheet alongside canvas")) return false;
        auto *grid=static_cast<ExposureGrid *>(sheet->findChild<QAbstractScrollArea *>("sheetGrid"));
        auto *hold=sheet->findChild<QSpinBox *>("sheetHold");
        if (!grid || !hold || actions["Exposure sheet"]->shortcut()!=QKeySequence("Shift+X")) return false;
        const auto &d=s.project.doc;
        const auto poses=[&]() -> const QVector<Drawing>& {return d.layers.at(0).drawings;};
        const auto button=[this](const char *name){return click(sheet,name);};
        const auto pointer=[&](QEvent::Type type,QPoint point,Qt::KeyboardModifiers mods=Qt::NoModifier) {
            QMouseEvent e(type,point,point,grid->viewport()->mapToGlobal(point),
                type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
            QApplication::sendEvent(grid->viewport(),&e);
        };
        const auto tap=[&](int row,int f,Qt::KeyboardModifiers mods=Qt::NoModifier) {
            const auto point=grid->cellRect(row,f).center();
            pointer(QEvent::MouseButtonPress,point,mods);
            pointer(QEvent::MouseButtonRelease,point,mods);
            QApplication::processEvents();
        };
        const auto key=[&](int code,Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
            grid->setFocus();
            QKeyEvent e(QEvent::KeyPress,code,modifiers);
            QApplication::sendEvent(grid,&e);
            QApplication::processEvents();
        };
        tap(1,2);
        if (!verify(s.target.row==1 && s.target.frame==2 && !hold->isEnabled(),"read-only column")) return false;
        tap(0,0);
        tap(0,4,Qt::ShiftModifier);
        if (!button("sheet2") || !verify(poses()[0].end==2 && poses()[1].begin==2 &&
            poses()[1].end==4 && poses()[2].begin==4 && d.spacing==doc.spacing &&
            s.before.size()==1,"two cels on twos")) return false;
        history(true);
        if (!verify(poses()[2].begin==6 && s.target.frame==4 && !s.dirty(),"undo range")) return false;
        history(false);
        if (!verify(poses()[2].begin==4 && s.target.frame==3,"redo range")) return false;
        history(true);
        tap(0,0);
        if (!button("sheetRipple") || !button("sheet4") ||
            !verify(!s.dirty() && poses()[0].end==3,"protect overlap") || !button("sheetRipple")) return false;
        const auto cell=grid->cellRect(0,2);
        const QPoint grip(cell.center().x(),cell.bottom()-1),dest=grip+QPoint(0,2*cell.height());
        const auto before=canvas->grab().toImage();
        pointer(QEvent::MouseButtonPress,grip);
        pointer(QEvent::MouseMove,dest);
        if (!verify(sheet->previewFrame()==4 && hold->value()==5 && !s.dirty() && poses()[0].end==3 &&
            canvas->grab().toImage()!=before && d.image(4)==doc.image(4),"live hold preview")) return false;
        cancel();
        pointer(QEvent::MouseButtonRelease,dest);
        if (!verify(sheet->previewFrame()==-1 && canvas->grab().toImage()==before && !s.dirty() &&
            hold->value()==3 && activeInspector()==sheet,"cancel hold preview")) return false;
        pointer(QEvent::MouseButtonPress,grip);
        pointer(QEvent::MouseMove,dest);
        pointer(QEvent::MouseButtonRelease,dest);
        if (!verify(s.before.size()==1 && poses()[0].end==5 && poses()[2].begin==8 &&
            sheet->previewFrame()<0 && s.target.frame==4,"commit hold drag")) return false;
        history(true);
        key(Qt::Key_Down);
        if (!verify(s.target.frame==1,"vertical arrow")) return false;
        key(Qt::Key_S);
        if (!verify(poses().size()==4 && poses()[1].begin==1 && d.image(1)==doc.image(1),"split via sheet")) return false;
        history(true);
        tap(0,1);
        if (!button("sheetAdd") || !verify(poses().size()==4 && d.image(1)!=doc.image(1),"add blank tail")) return false;
        mouse(QEvent::MouseButtonPress,{340,220});
        mouse(QEvent::MouseMove,{445,180});
        mouse(QEvent::MouseButtonRelease,{445,180});
        if (!verify(!poses().at(1).artwork.first().pixels.tiles.isEmpty() && s.before.size()==2 &&
            activeInspector()==sheet && d.image(0)==doc.image(0),"draw through sheet")) return false;
        history(true);history(true);
        tap(0,0);
        if (!button("sheetDuplicate") || !verify(poses().size()==4 && d.image(3)!=doc.image(3) &&
            poses().at(1).id!=poses().at(0).id,"duplicate hold")) return false;
        if (!button("sheetDelete") || !verify(poses().size()==3 && d.image(3)==doc.image(3),"delete ripple")) return false;
        history(true);history(true);
        tap(0,4);
        const QPoint gutter(12,grid->cellRect(0,1).center().y());
        pointer(QEvent::MouseButtonPress,gutter,Qt::AltModifier);
        pointer(QEvent::MouseButtonRelease,gutter,Qt::AltModifier);
        if (!verify(canvas->onion && canvas->onions.before.pinned==1 && activeInspector()==sheet &&
            s.target.frame==4 && !s.dirty(),"pin without switching inspectors")) return false;
        actions["Onion skins"]->trigger();
        const auto acceptMatch=[]{
            QTimer::singleShot(0,[]{
                auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
                if (!menu || menu->objectName()!="sheetTimingPreview") return;
                menu->setActiveAction(menu->actions().at(menu->actions().size()-2));
                QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                QApplication::sendEvent(menu,&enter);
            });
        };
        if (!button("sheetAll")) return false;
        acceptMatch();
        if (!button("sheetMatch") ||
            !verify(poses()[1].begin==2 && poses()[2].begin==7 && poses()[2].end==9 &&
            s.before.size()==1 && d.spacing==doc.spacing && d.image(2)!=doc.image(2),"match timing marks")) return false;
        QTemporaryDir temp;
        auto project=s.project;
        QString error;
        const auto path=temp.filePath("Sheet.celproj");
        if (!temp.isValid() || !cel::save(path,project,error)) return false;
        const auto loaded=cel::load(path,error);
        if (!verify(loaded && loaded->doc.image(2)==d.image(2) && loaded->doc.spacing==d.spacing &&
            loaded->doc.layers[0].drawings[2].begin==7,"sheet round trip")) return false;
        history(true);
        tap(0,0);
        hold->setValue(8);
        if (!verify(poses().first().end==8 && s.target.frame==7 && s.before.size()==1,"exact hold")) return false;
        history(true);
        select(0,3);
        togglePlayback();togglePlayback();
        if (!verify(activeInspector()==sheet && !s.dirty() && canvas->sceneTransform()==fit &&
            !QApplication::activeModalWidget() && timeline->isVisible() && grab().save(file),"same workspace")) return false;
        return button("sheetClose") && activeInspector()!=sheet;
    }

    bool testOnionWorkspace(const QString &file) {
        auto doc=Document::create(false,{640,360},24,"Light table",24);
        doc.layers.append(Layer{doc.nextId++,"Poses",true,true,{}});
        const QPointF a(120,180),b(520,180),mid(320,180);
        for (int f:{0,4,8,12,16}) {
            auto pose=doc.blankDrawing(f,f+4);
            if (!f || f==16) {
                QImage art(doc.size,QImage::Format_ARGB32_Premultiplied);
                art.fill(Qt::transparent);
                QPainter(&art).fillRect(QRect(f?500:100,160,40,40),Qt::red);
                pose.artwork.first().pixels.importImage(art);
            }
            doc.layers[1].drawings.append(pose);
        }
        doc.spacing.paths.append({0,19,{a,{320,80},b},{{0,0,SpacingKind::Key},
            {8,.5,SpacingKind::Breakdown},{16,1,SpacingKind::Key}}});
        if (!verify(doc.valid(),"onion test scene")) return false;
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,8);
        QApplication::processEvents();
        const auto &v=canvas->onions;
        const auto fit=canvas->sceneTransform();
        const auto &d=s.project.doc;
        const auto button=[this](const char *id){return click(onions,id);};
        const auto choose=[this](const char *id,int value) {
            auto *box=onions->findChild<QComboBox *>(id);
            if (!box || value<0 || value>=box->count()) return false;
            box->setCurrentIndex(value);box->activated(value);
            return true;
        };
        const auto drag=[this](QPointF from,QPointF to) {
            mouse(QEvent::MouseButtonPress,from);
            mouse(QEvent::MouseMove,to);
            mouse(QEvent::MouseButtonRelease,to);
            QApplication::processEvents();
        };
        const auto near=[](QPointF p,QPointF q){return QLineF(p,q).length()<.5;};
        const auto at=[&](QPointF p) {
            return near(v.before.registration.map(a),p) && near(v.after.registration.map(b),p);
        };
        if (!click(dock,"inspectorOnion") || !verify(activeInspector()==onions &&
            canvas->onion && fit==canvas->sceneTransform() && !s.dirty(),"open light table")) return false;
        auto *layers=onions->findChild<QComboBox *>("onionLayer");
        if (!choose("onionLayer",layers->findData(doc.layers[1].id)) || !button("onionPainted") ||
            !verify(v.before.pinned==3 && v.after.pinned==16 && canvas->onionRow()==1 &&
                s.target.frame==8,"find painted drawings through blank exposures")) return false;
        timeline->pinOnion(0);
        if (!verify(v.before.pinned==0 && canvas->onionFrames(-1).first()==0,"pin on ruler")) return false;
        auto *opacity=onions->findChild<QSlider *>("onionBeforeOpacity");
        const auto normal=canvas->grab().toImage();
        opacity->setValue(85);
        if (!verify(canvas->grab().toImage()!=normal && canvas->previous.opacity==.85,"onion opacity") ||
            !button("onionOriginal") || !button("onionFade") ||
            !verify(v.original && !v.fade,"original colors and fade") ||
            !button("onionBeforeColor") || !button("onionBeforeColor") || !button("onionOriginal")) return false;
        if (!button("onionShift") || !button("onionTraceBefore")) return false;
        drag({75,132},{135,152});
        const auto shifted=v.before.registration;
        if (!verify(near(shifted.map(a),a+QPointF(60,20)) && v.after.registration.isIdentity(),
                    "translate only earlier pose")) return false;
        mouse(QEvent::MouseButtonPress,{90,125});
        mouse(QEvent::MouseMove,{120,140});
        cancel();
        mouse(QEvent::MouseButtonRelease,{120,140});
        if (!verify(shifted==v.before.registration,"cancel Shift and Trace")) return false;
        if (!button("onionPrecision") || !onions->findChild<QDoubleSpinBox *>("onionAngle")->isVisible()) return false;
        onions->findChild<QDoubleSpinBox *>("onionAngle")->setValue(45);
        onions->findChild<QDoubleSpinBox *>("onionScale")->setValue(150);
        if (!verify(qAbs(v.before.registration.determinant()-2.25)<.001 &&
            v.before.registration.isRotating(),"exact rotation and scale") || !click(canvas,"onionQuickReset") ||
            !verify(v.before.registration.isIdentity(),"reset shift")) return false;
        if (!button("onionAssist")) return false;
        drag(a,a);drag(b,b);
        if (!verify(at(mid),"one point alignment")) return false;
        onions->findChild<QSlider *>("onionMix")->setValue(25);
        if (!verify(at({220,180}),"favor previous pose") || !button("onionAuto")) return false;
        drag(mid,{320,120});
        if (!verify(at({320,120}),"arc bend") || !button("onionClear") || !button("onionTwo")) return false;
        const auto a2=a+QPointF(40,0),b2=b+QPointF(0,60);
        drag(a,a);drag(a2,a2);drag(b,b);
        if (!click(canvas,"onionQuickBack")) return false;
        drag(b,b);drag(b2,b2);
        if (!verify(at(mid) && near(v.before.registration.map(a2),v.after.registration.map(b2)),
                    "two point alignment") || !button("onionClear")) return false;
        drag(a,a);drag(a,a);
        if (!verify(onions->findChild<QPushButton *>("onionAlign")->isChecked(),"stationary feature") ||
            !button("onionClear") || !choose("onionPath",1) || !verify(at({320,80}),"spacing target") ||
            !click(canvas,"onionQuickDraw") || !verify(at({320,80}) && onions->allowsDrawing(),"trace alignment")) return false;
        for (int slot=0;slot<3;++slot) {
            QKeyEvent down(QEvent::KeyPress,Qt::Key_1+slot,Qt::NoModifier);
            QKeyEvent up(QEvent::KeyRelease,Qt::Key_1+slot,Qt::NoModifier);
            QApplication::sendEvent(canvas,&down);
            if (!verify(v.flipFrame==8*slot,"preview original frame")) return false;
            drag({80,120},{220,120});
            QApplication::sendEvent(canvas,&up);
            if (!verify(v.flipFrame<0 && s.target.frame==8 && !s.dirty() && s.before.isEmpty() &&
                at({320,80}) && d.image(8)==doc.image(8),"restore after read-only flip")) return false;
        }
        const QPointF panAt(120,120);
        QMouseEvent panDown(QEvent::MouseButtonPress,panAt,panAt,panAt,Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QMouseEvent panUp(QEvent::MouseButtonRelease,panAt,panAt,panAt,Qt::MiddleButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&panDown);
        onions->flip(0);
        if (!verify(v.flipFrame<0,"finish panning before flip")) return false;
        QApplication::sendEvent(canvas,&panUp);
        onions->flip(0);
        if (!verify(v.flipFrame==0,"flip after pan")) return false;
        toggleFocus();
        if (!verify(v.flipFrame<0 && canvas->canFlip(),"release on canvas-only view")) return false;
        toggleFocus();
        if (!button("onionShift")) return false;
        toggleFocus();
        actions["Onion skins"]->trigger();
        if (!verify(onions->allowsDrawing() && !canvas->onion,"resume ink with inspector hidden")) return false;
        toggleFocus();
        actions["Onion skins"]->trigger();
        drag({280,270},{430,268});
        if (!verify(d.image(8)!=doc.image(8) && s.before.size()==1 && at({320,80}) &&
            d.layers.at(1).at(0)->artwork.first().pixels.tiles==doc.layers.at(1).at(0)->artwork.first().pixels.tiles &&
            d.layers.at(1).at(16)->artwork.first().pixels.tiles==doc.layers.at(1).at(16)->artwork.first().pixels.tiles &&
            d.spacing==doc.spacing,"ink on current drawing only")) return false;
        history(true);
        if (!verify(d.image(8)==doc.image(8) && at({320,80}) && fit==canvas->sceneTransform(),
                    "undo ink in the same view") || !grab().save(file) ||
            !button("onionClose")) return false;
        seek(9);
        return verify(v.before.registration.isIdentity() && v.after.registration.isIdentity() &&
            v.before.pinned==0 && v.after.pinned==16 && !s.dirty(),"clear registration on seek");
    }

    bool testSpacingWorkspace(const QString &file) {
        auto doc=Document::create(false,{640,360},24,"Timing study",48);
        doc.background=QColor("#233053");
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,0);
        QApplication::processEvents();
        const auto &d=s.project.doc;
        const auto &g=d.spacing;
        const auto draw=[this](QPointF a,QPointF b) {
            mouse(QEvent::MouseButtonPress,a);
            mouse(QEvent::MouseMove,b);
            mouse(QEvent::MouseButtonRelease,b);
            QApplication::processEvents();
        };
        const auto button=[this](const char *id){return click(spacing,id);};
        const auto field=[this](const char *id){return spacing->findChild<QSpinBox *>(id);};
        if (!click(dock,"inspectorSpacing") || !verify(activeInspector()==spacing &&
            g.paths.isEmpty() && !s.dirty(),"open timing inspector")) return false;
        if (!click(canvas,"spacingLine")) return false;
        field("spacingStep")->setValue(2);
        draw({60,160},{580,160});
        if (!verify(g.paths.size()==1 && g.paths.first().points.size()==12 && g.paths[0].last==23 &&
            g.paths[0].points.last().frame==22 && s.before.size()==1,"1 s on twos")) return false;
        const auto original=g;
        bool prompted=false;
        QObject stepGuard;
        QTimer::singleShot(0,&stepGuard,[&]{
            if(auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                prompted=menu->objectName()=="stepPreview";
                menu->close();
            }
        });
        field("spacingStep")->setValue(3);
        if (!verify(prompted && original==g && field("spacingStep")->value()==2,"Keep spacing marks on cancel")) return false;
        const auto pos=[&](int i){return SpacingCurve(g.paths[0].line).position(g.paths[0].points[i]);};
        draw(pos(4),{266,160});
        if (!verify(s.target.frame==8 && qAbs(pos(4).x()-266)<1 && s.before.size()==2 &&
            d.image(8)==doc.image(8),"slide point without painting")) return false;
        history(true);
        if (!verify(g==original,"undo point")) return false;
        history(false);
        mouse(QEvent::MouseButtonPress,pos(4));
        mouse(QEvent::MouseMove,{401,160});
        cancel();
        mouse(QEvent::MouseButtonRelease,{401,160});
        if (!verify(qAbs(pos(4).x()-266)<1 && s.before.size()==2 && activeInspector()==spacing,"cancel move"))
            return false;
        const auto freeMove=[this](QEvent::Type type,QPointF stage) {
            const auto at=canvas->sceneTransform().map(stage);
            QMouseEvent e(type,at,at,at,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::AltModifier);
            QApplication::sendEvent(canvas,&e);
        };
        freeMove(QEvent::MouseButtonPress,pos(4));
        freeMove(QEvent::MouseMove,{266,118});
        freeMove(QEvent::MouseButtonRelease,{266,118});
        if (!verify(qAbs(pos(4).y()-118)<1 && s.before.size()==3,"move point off path")) return false;
        history(true);
        if (!button("spacingBreakdown")) return false;
        field("spacingHold")->setValue(4);
        if (!verify(g.paths[0].points[4].kind==SpacingKind::Breakdown && g.paths[0].points[5].frame==12 &&
            g.paths[0].last==25 && d.length==48,"breakdown and hold")) return false;
        select(0,10);
        draw({285,160},{285,160});
        if (!verify(g.paths[0].points.size()==13 && g.paths[0].points[5].frame==10,"add between")) return false;
        if (!button("spacingRemove") || !verify(g.paths[0].points.size()==12,"remove point")) return false;
        const auto before=s.before.size();
        auto *opacity=spacing->findChild<QSlider *>("spacingOpacity");
        const auto normal=canvas->grab().toImage();
        opacity->setSliderDown(true);
        opacity->setValue(28);
        if (!verify(normal!=canvas->grab().toImage() && s.before.size()==before,"live opacity")) return false;
        opacity->setValue(76);
        opacity->setSliderDown(false);
        if (!verify(g.opacity==76 && s.before.size()==before+1,"commit opacity")) return false;
        if (!button("spacingLock")) return false;
        const auto locked=g;
        draw({70,160},{210,160});
        if (!verify(g==locked && d.image(10)==doc.image(10),"protect locked path")) return false;
        if (!button("spacingLock") || !button("spacingNew")) return false;
        auto *ease=spacing->findChild<QComboBox *>("spacingEase");
        ease->setCurrentIndex(4);
        mouse(QEvent::MouseButtonPress,{80,250});
        mouse(QEvent::MouseMove,{180,210});
        mouse(QEvent::MouseMove,{230,205});
        mouse(QEvent::MouseButtonRelease,{420,245});
        if (!verify(g.paths.size()==2 && g.paths[1].line.size()>=3 &&
                    g.paths[1].points.isEmpty(),"manual freehand path")) return false;
        draw({186,208},{186,208});
        if (!verify(g.paths[1].points.size()==1 && g.paths[1].points[0].frame==10,"manual point")) return false;
        if (!button("spacingDone") || !verify(!activeInspector() && layers->isVisible() &&
            canvas->tool==Tool::Pen,"return to drawing")) return false;
        const auto ready=g;
        const auto guided=canvas->grab().toImage();
        actions["Timing and spacing"]->trigger();
        if (!button("spacingVisible") || !button("spacingDone")) return false;
        if (!verify(!g.visible && guided!=canvas->grab().toImage() && d.image(10)==doc.image(10),
            "visible on art layer only in editor")) return false;
        history(true);
        if (!verify(g==ready,"restore guide")) return false;
        draw({80,285},{506,285});
        if (!verify(g==ready && d.image(10)!=doc.image(10),"draw independently")) return false;
        history(true);
        if (!verify(g==ready && d.image(10)==doc.image(10),"undo artwork only")) return false;
        openSpacing(0,4);
        const int oldSize=int(d.layers.size());
        if (!button("spacingCreate") || !verify(!activeInspector() && g==ready &&
            d.layers.size()==oldSize+1 && d.layers[0].drawings.size()==12 && s.target.row==0 &&
            d.layers[0].drawings[4].begin==8 && d.layers[0].drawings[4].end==12 &&
            d.image(10)==doc.image(10),"blank timed exposures")) return false;
        history(true);
        if (!verify(d.layers.size()==oldSize && g==ready,"undo generated exposures")) return false;
        openSpacing(0,4);
        QApplication::processEvents();
        auto *bar=canvas->findChild<QWidget *>("spacingBar");
        if (!verify(bar && bar->isVisible() && canvas->rect().contains(bar->geometry()) &&
            !drawer->geometry().intersects(QRect(canvas->mapTo(this,QPoint()),canvas->size())),
            "spacing controls clear of the drawer")) return false;
        if (!verify(activeInspector()==spacing && s.target.frame==8 && !QApplication::activeModalWidget() &&
            canvas->isVisible() && timeline->isVisible() && grab().save(file),"spacing layout")) return false;
        draw({128,120},{226,187});
        if (!click(canvas,"spacingAssign") || !verify(g.paths[0].points[2].frame==8 &&
            g.paths[0].points[3].frame==8 && g.paths[0].points[4].frame==8 &&
            g.paths[0].points.size()==12,"box select and share a frame")) return false;
        const auto group=g;
        ease->setCurrentIndex(int(SpacingEase::SlowIn));
        if (!verify(g.paths[0].points[5].distance<.25 && g.paths[0].points[2].frame==8,
                    "ease spacing and preserve assignments")) return false;
        ease->setCurrentIndex(int(SpacingEase::Custom));
        auto *graph=spacing->findChild<QWidget *>("spacingCurve");
        if (!verify(graph && graph->isVisible(),"spacing graph visible")) return false;
        const auto curve=g;
        const auto dragCurve=[&](QEvent::Type type,QPointF at){
            QMouseEvent event(type,at,at,at,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                              type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(graph,&event);
        };
        const auto &c=g.paths[0].curve;
        const QPointF handle{9+(graph->width()-18)*c.x1,graph->height()-9-(graph->height()-18)*c.y1};
        const auto screen=canvas->grab().toImage();
        dragCurve(QEvent::MouseButtonPress,handle);
        dragCurve(QEvent::MouseMove,handle+QPointF(38,-38));
        if (!verify(g==curve && canvas->grab().toImage()!=screen,"live spacing curve preview")) return false;
        dragCurve(QEvent::MouseButtonRelease,handle+QPointF(38,-38));
        if (!verify(g.paths[0].curve!=curve.paths[0].curve && g.paths[0].points!=curve.paths[0].points,
                    "custom spacing curve")) return false;
        history(true);
        if (!verify(g==curve,"single undo for curve gesture")) return false;
        history(true);
        history(true);
        if (!verify(g==group && button("spacingCreate") && d.layers.first().drawings.size()==10,
                    "one exposure per shared frame")) return false;
        history(true);
        if (!verify(g==group && d.layers.size()==oldSize,"undo grouped drawings")) return false;
        chooseTool(Tool::Pen);
        canvas->cameraPreview=true;
        const auto patch=[this] {
            const auto at=canvas->sceneTransform().map(QPointF(60,160));
            const auto shot=canvas->grab().toImage();
            const auto center=(at*shot.devicePixelRatio()).toPoint();
            return shot.copy(QRect(center-QPoint(10,10),QSize(20,20)));
        };
        const auto originalPatch=patch();
        auto expanded=s.project.doc;
        QString error;
        if (!expandCanvas(expanded,{40,60,12,30},error) || !s.commit(std::move(expanded),s.target))
            return false;
        return verify(patch()==originalPatch,"camera guide alignment after canvas expansion");
    }

    bool testTimelineWorkspace(const QString &path) {
        // A crowded timeline requires an explicit choice before sampling.
        auto dense=Document::create(false,{360,240},24,"Drawings on ones",24);
        for (int t=1;t<24;++t)
            if (!dense.layers.first().split(t,dense.nextId++)) return false;
        install({dense,{},0},{},false,false);
        for (auto choice:{QMessageBox::Cancel,QMessageBox::Ok}) {
            rate->click();
            auto *field=timeInputs->findChild<QSpinBox *>("timelineFrame");
            if (!field || !timeEditing()) return false;
            field->setValue(12);
            bool warned=false;
            QObject guard;
            QTimer::singleShot(0,&guard,[&]{
                if (auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    warned=dialog->text().contains("12 drawings") && dialog->defaultButton()==dialog->button(QMessageBox::Cancel);
                    if (auto *button=dialog->button(choice)) button->click();
                    else dialog->reject();
                }
            });
            if (!click(timeInputs,"timelineApply") || !verify(warned,"warn on crowded FPS conversion")) return false;
            if (choice==QMessageBox::Ok) {
                if (!verify(s.project.doc.fps==12 && s.row().drawings.size()==12 && s.before.size()==1,
                            "sample crowded drawings")) return false;
                history(true);
            }
            if (!verify(s.project.doc.fps==24 && s.row().drawings.size()==24 && !s.dirty(),
                        "preserve original crowded drawings")) return false;
        }
        auto doc=Document::create(false,{360,240},24,"Timeline",48);
        doc.layers[0].name="Lines";
        QImage sheet(doc.size,QImage::Format_ARGB32_Premultiplied);
        sheet.fill(QColor("#3587bd"));
        doc.layers[0].drawings[0].artwork[0].pixels.importImage(sheet);
        for (const auto *name:{"Fill","Shade","Background"})
            doc.layers.append(Layer{doc.nextId++,name,true,false,{doc.blankDrawing(0,doc.length)}});
        sheet.fill(QColor("#DCD3C9"));
        doc.layers.last().drawings[0].artwork[0].pixels.importImage(sheet);
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,4);
        QApplication::processEvents();
        const auto &current=s.project.doc;
        const auto mouse=[this](QEvent::Type type,QPointF at,Qt::KeyboardModifiers mods=Qt::NoModifier) {
            QMouseEvent e(type,at,at,timeline->mapToGlobal(at),type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
            QApplication::sendEvent(timeline,&e);
        };
        const auto drag=[&](QPointF a,QPointF b,Qt::KeyboardModifiers mods=Qt::NoModifier) {
            mouse(QEvent::MouseButtonPress,a,mods);
            mouse(QEvent::MouseMove,b,mods);
            mouse(QEvent::MouseButtonRelease,b,mods);
            QApplication::processEvents();
        };
        const auto key=[](QWidget *field,int k) {
            QKeyEvent event(QEvent::KeyPress,k,Qt::NoModifier);
            QApplication::sendEvent(field,&event);
            QApplication::processEvents();
        };
        // Check the real canvas while the layer menu is open and after dismissal.
        auto *blend=layers->findChild<QPushButton *>("layerBlend");
        auto *menu=layers->findChild<QMenu *>("layerBlendMenu");
        auto *percent=layers->findChild<QSpinBox *>("layerOpacityValue");
        if (!verify(blend && menu && percent && blend->isVisible() && percent->isVisible(),
                    "visible layer controls")) return false;
        const auto clean=canvas->grab().toImage();
        blend->click();
        for (auto *action:menu->actions())
            if (action->text()==blendName(Blend::Multiply)) menu->setActiveAction(action);
        QEventLoop wait;
        QTimer::singleShot(190,&wait,&QEventLoop::quit);
        wait.exec();
        if (!verify(clean!=canvas->grab().toImage() && !s.dirty() && menu->isVisible(),
                    "live blend preview")) return false;
        key(menu,Qt::Key_Escape);
        if (!verify(clean==canvas->grab().toImage() && !s.dirty(),"cancel blend preview")) return false;
        percent->setFocus();
        percent->findChild<QLineEdit *>()->setText("43%");
        key(percent,Qt::Key_Return);
        if (!verify(clean!=canvas->grab().toImage() && s.before.size()==1 && s.row().opacity==.43,
                    "exact opacity")) return false;
        history(true);
        if (!verify(clean==canvas->grab().toImage() && !s.dirty() && percent->value()==100,
                    "undo exact opacity")) return false;
        const int w=timeline->trackLabelWidth();
        drag({double(w),14},{double(w+58),14});
        if (!verify(timeline->trackLabelWidth()==w+58 && !s.dirty(),"resize names")) return false;
        const auto at=[&](int frame) {
            int labels=timeline->trackLabelWidth();
            return QPointF(labels+(frame+.5)*(timeline->width()-labels-12)/current.extent(),12);
        };
        drag(at(16),at(5),Qt::ShiftModifier);
        if (!verify(loop.first==5 && loop.last==16 && s.target.frame==4 && !s.dirty(),"draw loop")) return false;
        const auto edge=[&](int frame) {
            return QPointF((at(frame).x()+at(frame-1).x())*.5,24);
        };
        drag(edge(17),edge(18));
        if (!verify(loop.first==5 && loop.last==17,"adjust loop end by one")) return false;
        drag(edge(5),edge(0));
        drag(edge(0),edge(4));
        if (!verify(loop.first==4 && loop.last==17 && timeline->trackLabelWidth()==w+58,"loop start grip")) return false;
        mouse(QEvent::MouseButtonDblClick,at(10));
        if (!verify(loop.first==0 && loop.last==47,"clear loop")) return false;
        loopButton->click();
        auto *number=timeInputs->findChild<QSpinBox *>("timelineFrame");
        auto *last=timeInputs->findChild<QSpinBox *>("timelineLast");
        if (!verify(timeEditing() && number && last && !QApplication::activeModalWidget(),"inline timing")) return false;
        number->setValue(6);
        last->setValue(23);
        if (!click(timeInputs,"timelineApply") || !verify(loop.first==5 && loop.last==22 &&
            !timeEditing() && !s.dirty(),"exact loop")) return false;
        // Jump to the scene boundaries even with a shorter playback loop.
        // Seeking also pauses playback without recording an edit.
        play->click();
        if (!verify(timer.isActive(),"play loop before jump") ||
            !click(transport,"timelineLastFrame") ||
            !verify(s.target.frame==current.length-1 && !timer.isActive() && !canvas->playing &&
                    !s.dirty(),"jump to scene end") ||
            !click(transport,"timelineFirstFrame") ||
            !verify(s.target.frame==0 && loop.first==5 && loop.last==22 && !s.dirty(),
                    "jump to start without changing loop")) return false;
        counter->click();
        number->setValue(13);
        key(number,Qt::Key_Return);
        if (!verify(s.target.frame==12 && !timer.isActive() && !timeEditing(),"jump")) return false;
        rate->click();
        auto *keep=timeInputs->findChild<QCheckBox *>("timelineKeepDuration");
        if (!verify(timeEditing() && timeInputs->mode()==TimeMode::Rate && keep && keep->isChecked() &&
                    number->value()==24 && !QApplication::activeModalWidget(),"edit rate inline")) return false;
        number->setValue(12);
        key(number,Qt::Key_Escape);
        if (!verify(current.fps==24 && !timeEditing() && !s.dirty(),"cancel rate")) return false;
        rate->click();
        number->setValue(12);
        key(number,Qt::Key_Return);
        if (!verify(current.fps==12 && current.length==24 && s.target.frame==6 && loop.first==3 && loop.last==11 &&
                    current.layers[0].drawings.first().end==24 && s.before.size()==1 &&
                    rate->text()=="12 fps","retime at constant duration")) return false;
        history(true);
        if (!verify(current.fps==24 && current.length==48 && s.target.frame==12 && !s.dirty(),"undo rate")) return false;
        history(false);
        if (!verify(current.fps==12 && current.length==24 && s.target.frame==6,"redo rate")) return false;
        history(true);
        actions["Project frame rate…"]->trigger();
        keep->setChecked(false);
        number->setValue(36);
        if (!click(timeInputs,"timelineApply") || !verify(current.length==48 && current.fps==36 &&
                    s.target.frame==12 && !timeEditing() && s.before.size()==1,"keep frame numbers")) return false;
        history(true);
        durationButton->click();
        number->setValue(60);
        key(number,Qt::Key_Escape);
        if (!verify(current.length==48 && !timeEditing() && !s.dirty(),"cancel duration")) return false;
        durationButton->click();
        number->setValue(72);
        if (!click(timeInputs,"timelineApply") || !verify(current.length==72 && s.before.size()==1,"change duration"))
            return false;
        history(true);
        if (!verify(current.length==48 && !s.dirty(),"undo duration")) return false;

        mouse(QEvent::MouseButtonDblClick,{85,43});
        auto *rename=timeline->findChild<QLineEdit *>("trackRename");
        if (!verify(rename && rename->isVisible(),"inline rename")) return false;
        rename->setText("Ink outline");
        key(rename,Qt::Key_Return);
        if (!verify(current.layers[0].name=="Ink outline" && s.before.size()==1 && !timer.isActive(),"rename")) return false;
        drag({85,43},{85,84});
        if (!verify(current.layers[1].name=="Ink outline" && s.target.row==1 && s.before.size()==2,"drop row"))
            return false;
        history(true);
        history(true);
        if (!verify(current.layers[0].name=="Lines" && !s.dirty(),"undo row and name")) return false;
        history(false);
        history(false);
        if (!verify(current.layers[1].name=="Ink outline" && s.target.row==1,"redo row and name")) return false;
        mouse(QEvent::MouseButtonPress,{85,73});
        mouse(QEvent::MouseMove,{85,30});
        cancel();
        mouse(QEvent::MouseButtonRelease,{85,30});
        if (!verify(current.layers[1].name=="Ink outline" && s.before.size()==2,"cancel move")) return false;
        drag({85,73},{85,double(timeline->height()+60)});
        if (!verify(current.layers[1].name=="Ink outline" && s.before.size()==2,"drop outside timeline")) return false;
        actions["Find layer"]->trigger();
        auto *search=layers->findChild<QLineEdit *>("layerSearch");
        if (!verify(search && search->isVisible(),"layer search")) return false;
        search->setText("sHaDe");
        key(search,Qt::Key_Return);
        if (!verify(s.target.row==2 && !timer.isActive(),"select layer match")) return false;
        search->clear();
        select(1,12);
        QApplication::processEvents();
        auto *alpha=layers->findChild<QSlider *>("layerOpacity");
        if (!verify(alpha && alpha->isEnabled(),"opacity control")) return false;
        const auto original=canvas->grab().toImage();
        alpha->setSliderDown(true);
        alpha->setValue(27);
        if (!verify(original!=canvas->grab().toImage() && s.before.size()==2,"live layer preview")) return false;
        cancel();
        if (!verify(original==canvas->grab().toImage() && s.before.size()==2,"cancel opacity")) return false;
        alpha->setSliderDown(true);
        alpha->setValue(36);
        alpha->setValue(68);
        alpha->setSliderDown(false);
        if (!verify(original!=canvas->grab().toImage() && s.before.size()==3,"single opacity commit")) return false;
        history(true);
        for (auto *action:timeline->editMenu()->actions())
            if (action->text()=="Retime selection…") action->trigger();
        if (!verify(timeEditing() && timeInputs->mode()==TimeMode::Number,"inline retime")) return false;
        number->setValue(24);
        if (!click(timeInputs,"timelineApply") || !verify(current.layers[1].drawings.first().end==24,"retime hold"))
            return false;
        history(true);
        setMotion(true);
        QApplication::processEvents();
        const int f=s.target.frame;
        const auto hasKey=[&]{return current.layers[1].motion.tracks[PositionX].keys.contains(f);};
        drag({14,64},{14,64});
        if (!verify(hasKey(),"add transform key on lane")) return false;
        drag({14,64},{14,64});
        if (!verify(!hasKey(),"remove transform key on lane")) return false;
        setMotion(false);
        QApplication::processEvents();
        timeSelect->click();
        if (!verify(timeline->penSelect(),"timeline pen selection mode")) return false;
        timeSelect->click();
        if (!verify(!timeline->penSelect(),"leave timeline pen selection mode")) return false;
        if (!verify(qAbs(play->geometry().center().x()-transport->width()/2)<12 &&
                    onion->geometry().left()-drawingControls->geometry().right()<36,
                    "centered playback and adjacent drawing tools")) return false;
        return current.layers[1].drawings.first().end==48 && !QApplication::activeModalWidget() &&
            timeline->isVisible() && canvas->isVisible() && grab().save(path);
    }

    bool testFillWorkspace(const QString &path) {
        auto doc=Document::create(false,{360,240},24,"Fill",48);
        // The two halves differ by 32 on the largest channel.
        QImage art(doc.size,QImage::Format_ARGB32_Premultiplied);
        art.fill(QColor("#222e48"));
        const QColor near("#ffb070"),ink("#68daca");
        QPainter p(&art);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#ffd090"));
        p.drawEllipse(96,36,168,168);
        p.setClipRect(180,0,180,240);
        p.setBrush(near);
        p.drawEllipse(96,36,168,168);
        p.end();
        doc.layers[0].drawings[0].artwork[0].pixels.importImage(art);
        Layer paths{doc.nextId++,"Paths",true,false,{}};
        VectorShape disc;
        disc.path.addEllipse(QPointF(180,120),40.,40.);
        disc.fill=Qt::white;
        paths.vectorArt=VectorArt{{disc}};
        doc.layers.append(paths);
        install({doc,{},0},{},false,false);
        select(0,0);
        actions["Fill"]->trigger();
        chooseColor(ink);
        QApplication::processEvents();
        auto synced=[&](int n) {
            return fillThreshold->value()==n && fillThresholdValue->value()==n && canvas->fillOptions.threshold==n;
        };
        if (!verify(fillThreshold->parentWidget()->isVisible() && fillThresholdValue->isVisible() &&
                    strengthValue->isVisible() && !smoothValue->isVisible() && !sizeValue->isVisible() &&
                    fillThreshold->minimum()==0 && fillThreshold->maximum()==255 &&
                    synced(FillOptions{}.threshold),"inline fill controls")) return false;
        fillThresholdValue->setValue(255);
        if (!verify(synced(255),"fill threshold entry")) return false;
        fillThreshold->setValue(31);
        if (!verify(synced(31) && !s.dirty(),"fill threshold slider")) return false;
        const QPointF seed(145,120),next(157,120);
        mouse(QEvent::MouseButtonPress,seed);
        mouse(QEvent::MouseButtonRelease,seed);
        const auto low=s.project.doc.image(0);
        if (!verify(low.pixelColor(145,120)==ink && low.pixelColor(215,120)==near,"bounded fill")) return false;
        history(true);
        mouse(QEvent::MouseButtonPress,seed);
        mouse(QEvent::MouseMove,next);
        const int dragged=fillThreshold->value();
        if (!verify(dragged>31 && fillThresholdValue->value()==dragged &&
                    canvas->fillOptions.threshold==31 && !s.dirty(),"pending fill threshold")) return false;
        cancel();
        mouse(QEvent::MouseButtonRelease,next);
        if (!verify(synced(31) && !s.dirty(),"restore fill threshold on cancel")) return false;
        dragArtwork(seed,next);
        if (!verify(synced(dragged) && s.project.doc.image(0).pixelColor(215,120)==ink,
                    "apply dragged fill threshold")) return false;
        toolSettings->click();
        auto *blend=fillPanel->findChild<QComboBox *>("fillMode");
        auto *reference=fillPanel->findChild<QComboBox *>("fillReference");
        auto *gap=fillPanel->findChild<QSpinBox *>("fillCloseGap");
        auto *smart=fillPanel->findChild<QPushButton *>("fillSmart");
        if (!verify(!QApplication::activeModalWidget() && fillPanel->isVisible() &&
            canvas->isVisible() && blend && reference && smart && gap && synced(dragged),
            "live fill options")) return false;
        auto *more=fillPanel->findChild<QPushButton *>("fillMore");
        auto *expand=fillPanel->findChild<QSpinBox *>("fillExpand");
        auto *feather=fillPanel->findChild<QSpinBox *>("fillSoften");
        if (!more || !expand || !feather || expand->isVisible()) return false;
        more->click();
        if (!verify(expand->isVisible() && feather->isVisible(),"pen fill edge controls")) return false;
        more->click();
        fillThresholdValue->setValue(32);
        gap->setValue(3);reference->setCurrentIndex(1);
        blend->setCurrentIndex(int(PaintMode::Automatic));
        smart->click();
        if (!verify(synced(32) && canvas->fillOptions.mode==PaintMode::Automatic &&
            canvas->fillOptions.reference==FillOptions::Reference::Visible &&
            canvas->fillOptions.closeGap==3 && canvas->fillOptions.smartRecolor,"fill settings sync")) return false;
        blend->setCurrentIndex(int(PaintMode::Behind));
        if (!verify(!smart->isEnabled(),"smart recolor disabled behind")) return false;
        blend->setCurrentIndex(int(PaintMode::Automatic));
        actions["Selection settings…"]->trigger();
        auto *soften=selectionPanel->findChild<QSpinBox *>("selectionFeatherValue");
        if (!verify(!QApplication::activeModalWidget() && selectionPanel->isVisible() &&
            !fillPanel->isVisible() && soften,"live selection options")) return false;
        soften->setValue(6);
        if (!verify(canvas->selectionOptions.feather==6,"selection settings sync")) return false;
        actions["Fill settings…"]->trigger();
        if (!verify(fillPanel->isVisible() && gap->value()==3 && smart->isChecked() &&
            reference->currentIndex()==1 && !QApplication::activeModalWidget(),"restore live fill options")) return false;
        select(1,0);
        if (!verify(!fillThreshold->parentWidget()->isVisible() && strengthValue->isVisible(),"vector fill controls")) return false;
        select(0,0);
        chooseTool(Tool::Pen);
        if (!verify(!fillThreshold->parentWidget()->isVisible() && !smoothValue->isVisible() && brushMore->isVisible() && sizeValue->isVisible(),
                    "restore brush controls")) return false;
        brushMore->click();
        if (!verify(smoothValue->isVisible() && shapeToggle->isVisible(),"expand stroke options")) return false;
        brushMore->click();
        chooseTool(Tool::Picker);
        if (!verify(pickerDone->isVisible(),"color return")) return false;
        pickerDone->click();
        if (!verify(canvas->tool==Tool::Pen && !pickerDone->isVisible(),"resume brush")) return false;
        chooseTool(Tool::Fill);
        QApplication::processEvents();
        return verify(fillThreshold->parentWidget()->isVisible() && synced(32) && grab().save(path),"return to fill");
    }

    bool testDrawers(const QString &path) {
        auto doc=Document::create(false,{480,320},24,"Drawers",48);
        QImage paint(doc.size,QImage::Format_ARGB32_Premultiplied);
        paint.fill(Qt::transparent);
        QPainter p(&paint);
        p.fillRect(160,100,120,100,QColor("#cf854b"));
        p.end();
        doc.layers[0].drawings[0].artwork[0].pixels.importImage(paint);
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,4);
        chooseTool(Tool::Pen);
        QApplication::processEvents();
        auto fixed=[&] {
            return brushButton->isVisible() && brushStudioButton->isVisible() &&
                layers->isVisible() && !QApplication::activeModalWidget();
        };
        if (!verify(fixed() && !drawer->isVisible(),"fixed dock")) return false;
        const auto library=BrushLibrary::defaults();
        const auto preset=library.entries.at(4).preset;
        brushButton->click();
        QApplication::processEvents();
        auto *popup=brushButton->findChild<QFrame *>("brushPickerPopup");
        auto *list=brushButton->findChild<QListWidget *>("brushPickerList");
        auto *search=brushButton->findChild<QLineEdit *>("brushPickerSearch");
        if (!verify(popup && popup->isVisible() && list && search && fixed() &&
                    list->count()==library.entries.size(),"inline brush picker")) return false;
        search->setText(preset.brush.name);
        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(search,&enter);
        QApplication::processEvents();
        if (!verify(!popup->isVisible() && fixed() && !s.dirty() && canvas->brush==preset.brush &&
                    brushButton->text()==preset.brush.name && canvas->penSize==qRound(preset.width) &&
                    strength->value()==qRound(preset.strength),"apply brush preset")) return false;
        auto show=[&](const char *name,QWidget *page) {
            return verify(click(dock,name) && fixed() && drawer->isVisible() && !drawer->isWindow() &&
                pages->currentWidget()==page && drawer->geometry().right()<dock->x(),name);
        };
        if (!show("inspectorTransform",transform) || !show("boneTool",bones) ||
            !show("inspectorMasks",masks) || !show("liveFxButton",live) ||
            !show("puppetTool",puppet) || !timeline->motionMode() || canvas->motionMode() ||
            !show("liveFxButton",live) ||
            !show("inspectorMotion",motion)) return false;
        if (!verify(click(dock,"inspectorMotion") && !drawer->isVisible() && fixed(),"toggle drawer")) return false;
        const int widthBefore=canvas->width();
        if (!show("liveFxButton",live) || !click(drawer,"drawerPin")) return false;
        chooseTool(Tool::Pen);
        QApplication::processEvents();
        const auto before=s.project.doc.image(4);
        dragArtwork({80,60},{126,76});
        if (!verify(drawer->pinned() && drawer->isVisible() && canvas->width()<widthBefore &&
                    fixed() && canvas->drawingWithDrawer && effectsOpen() &&
                    s.before.size()==1 && s.project.doc.image(4)!=before,"draw with pinned effects")) return false;
        history(true);
        if (!verify(s.project.doc.image(4)==before && click(drawer,"drawerClose") &&
                    !drawer->isVisible() && !canvas->drawingWithDrawer && fixed(),"undo and dismiss")) return false;
        selectLayout("Left-handed");
        if (!verify(click(dock,"inspectorMasks") && fixed() && drawer->x()>dock->geometry().right(),
                    "left-handed drawer")) return false;
        toggleFocus();
        QApplication::processEvents();
        if (!verify(!drawer->isVisible() && !dock->isVisible(),"hide dock in focus view")) return false;
        toggleFocus();
        QApplication::processEvents();
        return verify(drawer->isVisible() && fixed() && grab().save(path),"restore dock");
    }

    bool testProductionTools(const QString &path) {
        QTemporaryDir temporary;
        if (!temporary.isValid()) return false;
        auto large=Document::create(false,{64,64},24,"Large stacks",5);
        auto &parts=large.layers.first().drawings.first().artwork;
        const auto ink=parts.first();
        while (parts.size()<MaxLayers) parts.append(ink);
        while (large.layers.size()<MaxLayers)
            large.layers.append(Layer{large.nextId++,"Row",true,false,{}});
        Project full{large,{},0};
        QString why;
        const auto wide=temporary.filePath("Wide.celproj");
        if (!verify(large.valid() && save(wide,full,why),"large stacks")) {qWarning()<<why;return false;}
        const auto loaded=load(wide,why);
        if (!verify(loaded && loaded->doc.layers.size()==128 &&
             loaded->doc.layers.first().drawings.first().artwork.size()==128,"large stacks reopen")) return false;
        large.layers.append(Layer{large.nextId++,"Overflow",true,false,{}});
        if (!verify(!large.valid(),"reject over-limit stacks")) return false;

        auto doc=Document::create(false,{480,320},24,"Signal",48);
        doc.background=QColor("#14233d");
        Layer row{doc.nextId++,"Pulse",true,false,{}};
        row.vectorArt=VectorArt{};
        for (int i=0;i<5;++i) {
            VectorShape ring;
            ring.stroke=QColor::fromHsv(200-i*32,164,250).toRgb();
            ring.width=13;
            const double r=50+i*20;
            ring.path.arcMoveTo(240-r,160-r,2*r,2*r,35+i*24);
            ring.path.arcTo(240-r,160-r,2*r,2*r,35+i*24,291);
            ring.trimEnd.keys={{0,{double(24+i*11)}},{36,{100}}};
            row.vectorArt->shapes.append(ring);
        }
        doc.layers.prepend(row);
        install({doc,{},0},{},false,false);
        select(0,0);
        profiles.current.light=true;
        applyWorkspace();
        actions["Property keyframes"]->trigger();
        QApplication::processEvents();
        auto *target=properties->findChild<QComboBox *>("propertyTarget");
        auto *mode=properties->findChild<QComboBox *>("propertyEase");
        if (!verify(target && mode && properties->isVisible() && ui::lightMode &&
            QColor(ui::bg).lightness()>200 && !QApplication::activeModalWidget(),"inline light timeline")) return false;
        const auto icon=workspaceIcon(Glyph::Pen).pixmap(24,24).toImage();
        if (!verify(!icon.isNull() && !icon.pixelColor(0,0).alpha(),"transparent icon backgrounds")) return false;
        target->setCurrentText("Path 1 · Trim end");
        const auto track=[&]{return s.row().vectorArt->shapes.first().trimEnd;};
        if (!verify(target->currentText()=="Path 1 · Trim end" && mode->isEnabled(),"choose trim track")) return false;
        mode->activated(int(Ease::Elastic));
        if (!click(properties,"propertyCurve")) return false;
        auto *period=properties->findChild<QDoubleSpinBox *>("propertyCurvePeriod");
        if (!verify(period && period->isVisible(),"advanced trim tuning")) return false;
        period->setValue(.53);
        if (!verify(track().keys.value(0).curve.period==.53,"elastic trim period")) return false;
        mode->activated(int(Ease::Custom));
        auto *x=properties->findChild<QDoubleSpinBox *>("propertyCurveX1");
        if (!verify(x && x->isVisible(),"inline numeric controls")) return false;
        x->setValue(.61);
        if (!verify(track().keys.value(0).curve.x1==.61 && track().keys.value(0).ease==Ease::Custom,
                    "custom trim easing")) return false;
        if (!click(properties,"propertyCurve") || !click(properties,"propertyCopy")) return false;
        seek(12);
        if (!click(properties,"propertyPaste") || !verify(track().keys.value(12)==track().keys.value(0),
                                                          "copy trim key")) return false;
        auto *strip=properties->findChild<QWidget *>("propertyLane");
        auto pointer=[&](QEvent::Type type,int frame) {
            QPointF at((frame+.5)*timeline->frameWidth()-tracks->horizontalScrollBar()->value(),12);
            QMouseEvent e(type,at,at,at,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                         type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(strip,&e);
        };
        pointer(QEvent::MouseButtonPress,12);
        pointer(QEvent::MouseMove,17);
        pointer(QEvent::MouseButtonRelease,17);
        if (!verify(!track().keys.contains(12) && track().keys.contains(17) && s.target.frame==17,
                    "drag trim key")) return false;
        history(true);
        if (!verify(track().keys.contains(12) && !track().keys.contains(17),"undo key move")) return false;
        history(true);
        if (!verify(track().keys.size()==2,"undo duplicate key")) return false;
        auto p=s.project;
        const auto master=temporary.filePath("Master.celproj");
        if (!save(master,p,why)) {qWarning()<<why;return false;}
        auto reopened=load(master,why);
        if (!verify(reopened && reopened->doc.layers.first().vectorArt &&
                    reopened->doc.layers.first().vectorArt->shapes.first().trimEnd==track() &&
                    reopened->doc.image(21)==p.doc.image(21),"reopen eased styles and rendered frame")) {
            qWarning()<<why;return false;
        }
        const auto folder=qEnvironmentVariable("PLUTO_TEST_COMPAT",temporary.filePath("Flat.celproj"));
        auto result=compatibilityCopy(p.doc,folder);
        if (!verify(result.status==SequenceStatus::Completed,"compatibility copy")) {
            qWarning()<<result.message;return false;
        }
        auto flat=load(folder,why);
        if (!verify(flat && flat->doc.layers.size()==1 && flat->doc.length==48 &&
                    flat->doc.image(21)==p.doc.image(21) && s.row().vectorArt &&
                    compatibilityCopy(p.doc,folder).status==SequenceStatus::Failed,"safe legacy rendering")) return false;
        seek(23);
        canvas->resetView();
        QApplication::processEvents();
        if (!verify(grab().save(path),"capture light tools")) return false;
        profiles.current.light=false;
        applyWorkspace();
        return verify(!ui::lightMode && s.project.doc.image(21)==p.doc.image(21),"theme leaves paint untouched");
    }

    bool testDrawingTools(const QString &path) {
        auto doc=Document::create(false,{480,320},24,"Daybreak",36);
        doc.background=QColor("#13213b");
        QImage sky(doc.size,QImage::Format_ARGB32_Premultiplied);
        sky.fill(Qt::transparent);
        QPainter stars(&sky);
        stars.setRenderHint(QPainter::Antialiasing);
        stars.setPen(Qt::NoPen);
        for (int i=1;i<=84;++i) {
            const auto radius=i%7==0 ? 1.55 : .7;
            stars.setBrush(QColor(220,235,255,80+(i*29)%150));
            stars.drawEllipse(QPointF((i*133)%470+5,(i*i*19)%311+5),radius,radius);
        }
        stars.end();
        doc.layers[0].name="Stars";
        doc.layers[0].drawings[0].artwork[0].pixels.importImage(sky);
        Layer paint{doc.nextId++,"Sunlight",true,false,{}};
        paint.vectorArt=VectorArt{};
        doc.layers.prepend(paint);
        VectorShape upper,lower;
        upper.path.moveTo(128,160);
        upper.path.cubicTo(128,11,352,11,352,160);
        lower.path.moveTo(352,160);
        lower.path.cubicTo(352,309,128,309,128,168);
        for (auto *half:{&upper,&lower}) {
            half->width=3;
            half->stroke=QColor("#ffe8b7");
            Layer edge{doc.nextId++,half==&upper?"Sunrise":"Sunset",true,true,{}};
            edge.vectorArt=VectorArt{{*half}};
            doc.layers.prepend(edge);
        }
        install({doc,{},0},{},false,false);
        select(2,0);
        actions["Fill settings…"]->trigger();
        QApplication::processEvents();
        auto *source=fillPanel->findChild<QComboBox *>("vectorBoundary");
        auto *gap=fillPanel->findChild<QSpinBox *>("vectorCloseGap");
        if (!verify(source && gap && source->isVisible() && gap->isVisible() && source->isEnabled(),
                    "vector fill controls")) return false;
        source->setCurrentIndex(1);
        auto tap=[&]{
            mouse(QEvent::MouseButtonPress,{240,160});
            mouse(QEvent::MouseButtonRelease,{240,160});
        };
        tap();
        if (!verify(canvas->vectorGaps.size()==1 && s.row().vectorArt->shapes.isEmpty(),
                    "locate an opening across two reference layers")) return false;
        gap->setValue(8);
        tap();
        if (!verify(s.row().vectorArt->shapes.size()==1 && canvas->vectorGaps.isEmpty() &&
                    s.project.doc.layers[0].vectorArt==doc.layers[0].vectorArt &&
                    s.project.doc.layers[1].vectorArt==doc.layers[1].vectorArt,
                    "fill only the active vector")) return false;
        openGradient(0);
        Gradient light{true,{195,106},{309,235},QColor("#fff1ad"),QColor("#803a79")};
        light.stops={{.42,QColor("#ffb455")},{.77,QColor("#eb5e58")}};
        auto *library=gradients->findChild<QComboBox *>("gradientLibrary");
        if (!verify(library && gradients->useGradient(light),"gradient edit")) return false;
        const auto count=library->count();
        if (!click(gradients,"gradientSave") || !verify(library->count()==count+1 &&
            inks->paints().last().gradient==light,"shared gradient palette")) return false;
        if (!click(gradients,"gradientReverse") || s.row().vectorArt->shapes.first().gradient==light ||
            !click(gradients,"gradientUse")) return false;
        canvas->resetView();
        canvas->centerOnStage({308,160});
        QApplication::processEvents();
        return verify(s.row().vectorArt->shapes.first().gradient==light &&
                      s.project.doc.valid() && grab().save(path),"restore all stops on the canvas");
    }

    bool testMixedArtwork(const QString &path) {
        auto doc=Document::create(false,{480,320},24,"Mixed drawing",36);
        doc.background=QColor("#192c45");
        auto &drawing=doc.layers.first().drawings.first();
        drawing.end=36;
        Artwork folder;
        folder.stack.group=true;
        folder.name="Orbit";
        folder.pixels.size=doc.size;
        auto &paint=drawing.artwork.first();
        paint.stack.depth=1;
        paint.name="Planet";
        QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
        ink.fill(Qt::transparent);
        QPainter p(&ink);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#516b98"));
        p.drawEllipse(QPoint(198,160),122,122);
        p.setBrush(QColor("#638ec3"));
        p.drawEllipse(QPoint(183,148),103,100);
        p.end();
        paint.pixels.importImage(ink);
        drawing.artwork.prepend(folder);
        Symbol sun{"sun",Document::create(false,doc.size,24,"Sun",36),doc.size,24};
        VectorShape disc;
        disc.path.addEllipse(QPointF(362,91),35,35);
        disc.fill=QColor("#ffca75");
        sun.scene.sceneName="Sun";
        auto &sunRow=sun.scene.layers.first();
        sunRow.drawings.clear();
        sunRow.vectorArt=VectorArt{{disc}};
        doc.symbols.append(sun);
        install({doc,{},0},{},false,false);
        select(0,0);
        setMotion(false);
        if (!click(layers,"layerArtwork")) return false;
        chooseColor(QColor("#f2f5ff"));
        actions["New text…"]->trigger();
        QApplication::processEvents();
        auto *input=letters->findChild<QPlainTextEdit *>("titleText");
        if (!verify(input && input->isVisible() && s.graphicChild() && s.artwork()->title &&
                    s.artwork()->stack.depth==1 && s.project.doc.layers.size()==1,"Title in artwork folder")) return false;
        input->setPlainText("PLUTO");
        if (!verify(s.artwork()->title->text=="PLUTO","Edit child text")) return false;
        history(true);
        if (!verify(s.artwork()->title->text=="Your title","Undo child text")) return false;
        history(false);
        actions["Draw paths…"]->trigger();
        if (!verify(s.graphicChild() && s.artwork()->vectorArt && click(paths,"pathBox"),"Vector child")) return false;
        mouse(QEvent::MouseButtonPress,{88,224});
        mouse(QEvent::MouseMove,{302,228});
        mouse(QEvent::MouseButtonRelease,{302,228});
        if (!verify(s.artwork()->vectorArt->shapes.size()==1,"Draw on vector child")) return false;
        layers->placeArtworkSymbol("sun");
        if (!verify(s.childTarget() && s.artwork()->instance.source=="sun" && actions["Edit source"]->isEnabled() &&
                    s.drawing()->artwork.size()==5 && s.project.doc.image(0).pixelColor(362,91)==disc.fill,
                    "Linked artwork source")) return false;
        actions["Edit source"]->trigger();
        if (!verify(inSource() && s.row().vectorArt && !canvas->context.isNull(),"Open linked child source")) return false;
        auto edited=s.project.doc;
        disc.fill=QColor("#ffe2a4");
        edited.layers.first().vectorArt->shapes.first().fill=disc.fill;
        if (!verify(s.commit(std::move(edited),s.target) && leaveSource(true) && s.childTarget() &&
                    s.artwork()->instance.source=="sun" && s.project.doc.image(0).pixelColor(362,91)==disc.fill,
                    "Update symbol and restore artwork scope")) return false;
        s.select({0,16,0});
        refresh();
        setMotion(true);
        motion->setAutoKey(true);
        motion->setAnchorFirst(true);
        auto *x=motion->findChild<QDoubleSpinBox *>("motionChannel0");
        if (!verify(x && timeline->keyArtwork() && s.artwork()->stack.group,"Group motion controls")) return false;
        x->setValue(52);
        const auto &shot=s.project.doc;
        if (!verify(s.propertyMotion().keyed() && shot.image(16).pixelColor(414,91)==disc.fill &&
                    shot.image(0).pixelColor(414,91)!=disc.fill && s.row().motion.empty(),"Group motion moves symbol")) return false;
        actions["Layer effects…"]->trigger();
        if (!verify(effectsOpen() && click(live,"fxTileBlur") && s.propertyEffects().size()==1 &&
                    s.row().effects.isEmpty() && s.drawing()->artwork.at(1).effects.isEmpty(),
                    "Group-only effect")) return false;
        QTemporaryDir dir;
        auto *slider=live->findChild<QSlider *>("fxSlider0");
        if (!verify(slider,"Artwork group effect slider")) return false;
        slider->setSliderDown(true);
        slider->setValue(8);
        slider->setSliderDown(false);
        if (!verify(s.propertyEffects().first().params[0].keys.contains(16),"Artwork group effect key")) return false;
        const auto file=dir.filePath("Mixed.celproj");
        auto snapshot=s.project;
        QString error;
        if (!verify(dir.isValid() && cel::save(file,snapshot,error),"Save mixed artwork")) return false;
        const auto loaded=cel::load(file,error);
        if (!verify(loaded && loaded->doc.image(0)==shot.image(0) && loaded->doc.image(16)==shot.image(16),
                    "Reopen mixed group with motion and effects")) return false;
        const auto &children=loaded->doc.layers.first().drawings.first().artwork;
        if (!verify(children.size()==5 && children[1].instance.source=="sun" &&
                    children[2].vectorArt && children[2].vectorArt->shapes.size()==1 &&
                    children[3].title && children[3].title->text=="PLUTO" &&
                    !children[4].pixels.tiles.isEmpty(),"Reopen editable sources")) return false;
        QApplication::processEvents();
        canvas->setViewScale(canvas->fitScale()*.78);
        canvas->centerOnStage({365,160});
        QApplication::processEvents();
        return grab().save(path);
    }

    bool testArtworkAnimation(const QString &path) {
        auto doc=Document::create(false,{480,320},24,"Artwork animation",48);
        doc.background=QColor("#192c45");
        auto &row=doc.layers.first();
        row.name="Actor";
        auto &hold=row.drawings.first();
        hold.begin=4;
        hold.end=48;
        hold.artwork.append(hold.artwork.first());
        for (int i=0;i<2;++i) {
            auto &a=hold.artwork[i];
            a.name=i?"Face":"Arm";
            QImage pixels(doc.size,QImage::Format_ARGB32_Premultiplied);
            pixels.fill(Qt::transparent);
            QPainter p(&pixels);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            if (i) {
                p.setBrush(QColor("#ffbd77"));
                p.drawEllipse(QPointF(228,132),62,62);
                p.setBrush(QColor("#273348"));
                for (int x:{210,248}) p.drawEllipse(QPointF(x,125),6,8);
                p.setPen(QPen(QColor("#273348"),4,Qt::SolidLine,Qt::RoundCap));
                p.drawArc(207,129,44,30,210*16,120*16);
            } else {
                p.setBrush(QColor("#6dc8d1"));
                p.drawRoundedRect(QRectF(77,166,95,32),16,16);
                p.setBrush(QColor("#ffbd77"));
                p.drawEllipse(QPointF(78,182),18,18);
            }
            p.end();
            a.pixels.importImage(pixels);
        }
        install({doc,{},0},{},false,false);
        select(0,20);
        if (!click(layers,"layerArtwork")) return false;
        setMotion(true);
        motion->setAutoKey(true);
        motion->setAnchorFirst(true);
        const auto fields=motion->findChildren<QDoubleSpinBox*>(QRegularExpression("^motionChannel[0-9]+$"));
        if (!verify(s.childTarget() && timeline->keyArtwork() && fields.size()==ChannelCount,
                    "Artwork Motion inspector")) return false;
        fields[PositionX]->setValue(24);
        const auto &shot=s.project.doc;
        const auto &keys=s.propertyMotion().tracks[PositionX].keys;
        if (!verify(keys.contains(4) && keys.contains(20) && keys.size()==2 &&
                    s.row().motion.empty() && shot.image(4)==doc.image(4) && shot.image(20)!=doc.image(20),
                    "Anchor at start of hold")) return false;
        const auto moved=shot.image(20);
        s.select({0,20,1});
        refresh();
        actions["Layer effects…"]->trigger();
        if (!verify(effectsOpen() && s.target.art==1 && click(live,"fxTileBlur") &&
                    s.propertyEffects().size()==1 && s.row().effects.isEmpty() &&
                    s.drawing()->artwork.first().effects.isEmpty() && actions["Rasterize effects"]->isEnabled(),
                    "Target a sibling with Effects")) return false;
        auto *slider=live->findChild<QSlider *>("fxSlider0");
        if (!slider) return false;
        slider->setSliderDown(true);
        slider->setValue(180);
        slider->setSliderDown(false);
        const auto output=shot.image(20);
        actions["Floating color picker"]->trigger();
        auto *alpha=floatingColor->findChild<QSpinBox *>("inlineAlpha");
        const auto version=s.version;
        if (!verify(alpha && floatingColor->isVisible() && !floatingColor->isWindow() &&
                    click(floatingColor,"floatingSecondary"),"Floating picker alongside Effects")) return false;
        alpha->setValue(98);
        if (!verify(canvas->secondary.alpha()==98 && canvas->color.alpha()==255 &&
                    click(floatingColor,"floatingClose") && !floatingColor->isVisible() &&
                    effectsOpen() && s.version==version,"Floating color target")) return false;
        auto *draft=findChild<QAction *>("previewQuality4");
        auto *full=findChild<QAction *>("previewQuality1");
        if (!verify(output!=moved && timeline->keyArtwork() && s.target.art==1 &&
                    s.propertyEffects().first().params[0].keys.contains(20) && draft && full,
                    "Independent child keys")) return false;
        draft->trigger();
        if (!verify(!canvas->grab().isNull() && canvas->effectDivisor==4 && output==shot.image(20),
                    "Quarter preview retains full export")) return false;
        full->trigger();
        QApplication::processEvents();
        if (!verify(grab().save(path) && click(layers,"layerTimeline") && !timeline->keyArtwork() &&
                    s.propertyEffects().isEmpty() && shot.image(20)==output,"Timeline target")) return false;
        if (!verify(click(layers,"layerArtwork") && s.target.art==1 &&
                    s.propertyEffects().size()==1 && shot.valid(),"Restore child target")) return false;
        return verify(click(live,"fxRasterize") && s.childTarget() && s.target.art==1 &&
                      s.propertyEffects().isEmpty() && s.drawing()->artwork.first().motion.keyed() &&
                      shot.valid() && shot.image(20)==output,"Rasterize only the selected artwork effects");
    }

    bool testLayerWorkflow() {
        QTemporaryDir folder;
        QString error;
        if (!folder.isValid()) return false;
        const auto base=Document::create(false,{320,200},24,"Shot",48);
        const auto project=folder.filePath("Shot.celproj");
        install({base,{},0},project,false,false);
        select(0,8);
        QImage patch(80,54,QImage::Format_ARGB32_Premultiplied);
        patch.fill(QColor("#ffac53"));
        auto other=patch;
        other.fill(Qt::cyan);
        PsdFile file;
        file.size=base.size;
        file.layers={{"Hat",patch,{70,30}},{"Scarf",other,{135,122}}};
        file.composite=base.image(8);
        {
            QPainter painter(&file.composite);
            for (const auto &part:file.layers) painter.drawImage(part.offset,part.image);
        }
        const auto psd=folder.filePath("Costume.psd");
        if (!writePsd(psd,file,error)) {qWarning()<<error;return false;}
        QObject interaction;
        QTimer::singleShot(0,&interaction,[]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto *tree=dialog->findChild<QTreeWidget *>("psdTree");
            auto *where=dialog->findChild<QComboBox *>("psdDestination");
            auto *add=dialog->findChild<QPushButton *>("accent");
            if (!tree || tree->topLevelItemCount()!=2 || !where || where->currentIndex()!=1 || !add) {
                dialog->reject();
                return;
            }
            tree->topLevelItem(0)->setCheckState(0,Qt::Unchecked);
            if (add->isEnabled()) add->click();
            else dialog->reject();
        });
        importPsd(psd);
        const auto &doc=s.project.doc;
        if (!verify(s.path==project && s.target.frame==8 && doc.layers.size()==base.layers.size()+1 &&
                    s.row().name=="Scarf" && s.drawing() && s.drawing()->begin==8 &&
                    s.drawing()->end==base.length && doc.image(7)==base.image(7) &&
                    doc.image(8).pixelColor(150,130)==Qt::cyan,"Import checked PSD layer at playhead")) return false;
        const auto imported=doc.image(8);
        const auto first=s.version;
        actions["Layer effects…"]->trigger();
        if (!verify(effectsOpen() && !actions["Undo"]->isEnabled() && !actions["Redo"]->isEnabled(),
                    "Effects history begins empty")) return false;
        history(true);
        if (!verify(s.version==first && click(live,"fxTileBlur"),"Preserve PSD at Undo boundary")) return false;
        const auto filtered=doc.image(8);
        if (!verify(filtered!=imported && actions["Rasterize effects"]->isEnabled() &&
                    click(live,"fxRasterize") && s.row().effects.isEmpty() && doc.image(8)==filtered,
                    "Rasterize static blur in place")) return false;
        history(true);
        if (!verify(s.row().effects.size()==1,"Undo only rasterization")) return false;
        history(false);
        if (!click(drawer,"drawerClose") || !verify(s.before.size()==2,"One effects session")) return false;
        actions["Transform pixels…"]->trigger();
        auto *x=transform->findChild<QDoubleSpinBox *>("transformX");
        if (!verify(transform->active() && x && !actions["Undo"]->isEnabled(),"Transform filtered pixels"))
            return false;
        x->setValue(13);
        x->setValue(27);
        actions["Undo"]->trigger();
        if (!verify(x->value()==13 && transform->active() && doc.image(8)==filtered,"Undo one pose")) return false;
        actions["Undo"]->trigger();
        if (!verify(x->value()==0 && !actions["Undo"]->isEnabled() && actions["Redo"]->isEnabled(),
                    "Transform history boundary")) return false;
        actions["Redo"]->trigger();
        if (!verify(x->value()==13 && transform->apply() && !transform->active() &&
                    !actions["Redo"]->isEnabled() && doc.image(8)!=filtered,"Apply after local redo")) return false;
        history(true);
        if (!verify(doc.image(8)==filtered,"Undo applied transform")) return false;
        actions["Transform pixels…"]->trigger();
        if (!verify(!actions["Redo"]->isEnabled(),"Hide main redo in new preview")) return false;
        x->setValue(12);
        cancel();
        if (!verify(actions["Redo"]->isEnabled() && doc.image(8)==filtered,"Cancel restores project redo")) return false;
        history(true);
        if (!verify(doc.image(8)==imported && s.version==first,"Undo entire effects session")) return false;
        history(true);
        if (!verify(s.path==project && !s.dirty() && doc.layers.size()==base.layers.size(),"Undo layer import")) return false;
        history(false);
        history(false);
        return verify(doc.image(8)==filtered && s.row().effects.isEmpty(),"Redo layer workflow");
    }

    bool testTransformWorkspace(const QString &path) {
        auto doc=Document::create(false,{480,320},24,"Transform",48);
        doc.background=QColor("#203755");
        auto &row=doc.layers[0];
        row.name="Paint";
        QImage paint(doc.size,QImage::Format_ARGB32_Premultiplied);
        paint.fill(Qt::transparent);
        QPainter brush(&paint);
        brush.fillRect(138,108,120,86,QColor("#FADAA6"));
        brush.fillRect(210,153,80,55,QColor("#70B0DB"));
        brush.end();
        row.drawings[0].artwork[0].pixels.importImage(paint);
        if (!row.split(24,doc.nextId++)) return false;
        row.motion.tracks[Rotation].base=12;
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,4);
        chooseSelection(Shape::Ellipse);
        auto state=canvas->viewState();
        state.zoom=1.12;
        state.mirrorX=true;
        state.pan={8,3};
        QPainterPath region;
        region.addEllipse(QRectF(126,80,196,148));
        state.selection.apply(doc.size,region,SelectionOptions::Operation::Replace,3);
        canvas->restoreView(state);
        QApplication::processEvents();
        const auto original=s.project.doc.image(4);
        const auto mask=canvas->selectionMask();
        const auto previewSize=QSize(480,320);
        const auto clean=canvas->navigatorPreview(previewSize);
        refresh();
        auto *duplicate=selectionActions->findChild<QPushButton *>("selectionDuplicate");
        auto *maskButton=selectionActions->findChild<QPushButton *>("selectionMask");
        if (!verify(duplicate && duplicate->isVisible() && duplicate->isEnabled() &&
                    maskButton && maskButton->isEnabled(),"Completed lasso shortcuts")) return false;
        // Send the same tablet contact that precedes a Qt button click. A
        // programmatic click alone cannot detect input leaking into the lasso.
        const auto strip=selectionActions->geometry();
        QPointingDevice shortcutPen("Selection pen",783,QInputDevice::DeviceType::Stylus,
            QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1);
        for (QWidget *w:QList<QWidget *>{selectionActions,duplicate}) {
            const auto pos=w==selectionActions ? QPoint(2,2) : w->rect().center();
            for (auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
                const bool up=type==QEvent::TabletRelease;
                QTabletEvent event(type,&shortcutPen,pos,w->mapToGlobal(pos),up?0.:.6,0,0,0,0,0,Qt::NoModifier,
                    type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,up?Qt::NoButton:Qt::LeftButton);
                QApplication::sendEvent(w,&event);
                if (!verify(!event.isAccepted() && selectionActions->isVisible() && strip==selectionActions->geometry() &&
                            !canvas->selectingPixels() && canvas->selectionMask()==mask,
                            "Pen on lasso menu preserves bounds and selection")) return false;
            }
            // sendEvent bypasses the platform's tablet-to-mouse fallback.
            for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,pos,w->mapTo(window(),pos),w->mapToGlobal(pos),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier,
                    Qt::MouseEventSynthesizedByQt);
                QApplication::sendEvent(w,&event);
            }
        }
        if (!verify(transform->active() && !selectionActions->isVisible() && !s.dirty() &&
                    s.drawing()->artwork.size()==1 && !canvas->hasPixelClipboard(),"Duplicate preview")) return false;
        transform->keyPress(Qt::Key_Escape,{});
        if (!verify(!transform->active() && !s.dirty() && s.drawing()->artwork.size()==1 &&
                    canvas->selectionMask()==mask,"Cancel duplicate")) return false;
        duplicate->click();
        transform->keyPress(Qt::Key_Right,{});
        if (!verify(transform->apply() && s.drawing()->artwork.size()==2 && s.before.size()==1 &&
                    !canvas->hasPixelClipboard(),"Duplicate in one edit")) return false;
        history(true);
        if (!verify(!s.dirty() && s.drawing()->artwork.size()==1 && s.project.doc.image(4)==original &&
                    canvas->selectionMask()==mask,"Restore source and selection")) return false;
        maskButton->click();
        if (!verify(s.drawing()->artwork.size()==2 && s.before.size()==1,"Make mask from selection")) return false;
        history(true);
        layers->findChild<QPushButton *>("layerTimeline")->click();
        auto *action=actions["Transform pixels…"];
        if (!verify(action->shortcut()==QKeySequence("Ctrl+T") && action->isEnabled(),"transform shortcut")) return false;
        action->trigger();
        QApplication::processEvents();
        auto *x=transform->findChild<QDoubleSpinBox *>("transformX");
        auto *apply=transform->findChild<QPushButton *>("transformApply");
        if (!verify(x && apply && !apply->isEnabled() && activeInspector()==transform &&
                    transform->isVisible() && transform->window()==canvas->window() && transformButton->isChecked() &&
                    !QApplication::activeModalWidget() && timeline->isVisible() &&
                    !canvas->rect().intersects(QRect(canvas->mapFromGlobal(drawer->mapToGlobal(QPoint())),drawer->size())),"inline transform inspector")) return false;
        dragArtwork({175,128},{239,156});
        if (!verify(!s.dirty() && s.project.doc.image(4)==original && x->value()==64 &&
                    apply->isEnabled() && canvas->navigatorPreview(previewSize)!=clean &&
                    canvas->selectionMask()==mask,"live pixel draft")) return false;
        cancel();
        if (!verify(!transform->active() && !activeInspector() && !s.dirty() &&
                    canvas->navigatorPreview(previewSize)==clean && canvas->selectionMask()==mask,
                    "discard pixel draft")) return false;
        transformButton->click();
        const auto key=[this](int key,Qt::KeyboardModifiers mods={}) {
            QKeyEvent press(QEvent::KeyPress,key,mods);
            QApplication::sendEvent(canvas,&press);
            QApplication::processEvents();
        };
        x->setFocus();
        x->findChild<QLineEdit *>()->setText("X  12.50 px");
        QKeyEvent numeric(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(x,&numeric);
        if (!verify(x->value()==12.5 && !timer.isActive() && !s.dirty(),"confirm number without playback")) return false;
        x->setFocus();
        x->findChild<QLineEdit *>()->setText("X  37.50 px");
        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(x,&escape);
        if (!verify(x->value()==12.5 && transform->active(),"escape number without closing transform")) return false;
        x->setValue(0);
        key(Qt::Key_Right,Qt::ShiftModifier);
        if (!verify(s.target.frame==4 && x->value()==10 && !s.dirty() && !timer.isActive() &&
                    transform->isVisible() && grab().save(path),"nudge without scrubbing")) return false;
        const auto expected=canvas->navigatorPreview(previewSize);
        key(Qt::Key_Return);
        if (!verify(!activeInspector() && !transformButton->isChecked() && !timer.isActive() &&
                    s.before.size()==1 && canvas->selectionMask()!=mask &&
                    canvas->navigatorPreview(previewSize)==expected && s.project.doc.image(24)==original,
                    "apply one transform")) return false;
        history(true);
        if (!verify(!s.dirty() && s.project.doc.image(4)==original && canvas->selectionMask()==mask,
                    "undo pixels and mask")) return false;
        history(false);
        if (!verify(canvas->navigatorPreview(previewSize)==expected && canvas->selectionMask()!=mask,
                    "redo pixels and mask")) return false;
        history(true);
        // Compose a shear and a perspective change in the mirrored, rotated
        // view. Check that the committed selection matches the live edit.
        action->trigger();
        const auto lift=PixelLift::from(s,canvas->pixelSelection());
        if (!lift || !click(transform,"transformSkew")) return false;
        const QRectF bounds(lift->clip.bounds);
        const QPointF top(bounds.center().x(),bounds.top());
        dragArtwork(top,top+QPointF(36,0));
        const auto skew=canvas->navigatorPreview(previewSize);
        if (!verify(skew!=clean && !s.dirty() && apply->isEnabled(),"live skew")) return false;
        if (!click(transform,"transformPerspective") || canvas->navigatorPreview(previewSize)!=skew) return false;
        dragArtwork(bounds.bottomLeft(),bounds.bottomLeft()+QPointF(35,-32));
        const auto projected=canvas->navigatorPreview(previewSize);
        if (!verify(projected!=skew && !s.dirty() && canvas->selectionMask()==mask &&
                    !QApplication::activeModalWidget(),"live perspective")) return false;
        if (!click(transform,"transformFree") || !click(transform,"transformNormal") ||
            !verify(canvas->navigatorPreview(previewSize)==projected,"preserve warp across modes")) return false;
        key(Qt::Key_Return);
        const auto projectedMask=canvas->selectionMask();
        if (!verify(!activeInspector() && s.before.size()==1 && projectedMask!=mask &&
                    canvas->navigatorPreview(previewSize)==projected && s.project.doc.image(24)==original,
                    "commit combined transform")) return false;
        history(true);
        if (!verify(!s.dirty() && s.project.doc.image(4)==original && canvas->selectionMask()==mask,
                    "undo combined transform")) return false;
        history(false);
        if (!verify(canvas->navigatorPreview(previewSize)==projected && canvas->selectionMask()==projectedMask,
                    "redo combined transform")) return false;
        history(true);
        action->trigger();
        // A second tap selects the complete ink footprint, even when a
        // narrower pixel selection is already active. Stay preserves the draft.
        action->trigger();
        const auto ink=canvas->selectionMask();
        if (!verify(transform->active() && !ink.isNull() && ink!=mask &&
                    ink.pixelColor(150,120).alpha()==255 && ink.pixelColor(10,10).alpha()==0,
                    "second tap selects ink")) return false;
        x->setValue(50);
        auto answer=[](QMessageBox::StandardButton button) {
            QTimer::singleShot(0,qApp,[button]{
                if (auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    if (auto *b=box->button(button)) b->click();
            });
        };
        answer(QMessageBox::Cancel);
        seek(26);
        if (!verify(transform->active() && x->value()==50 && s.target.frame==4 && !s.dirty(),
                    "stay keeps the transform")) return false;
        answer(QMessageBox::Cancel);
        effects();
        if (!verify(activeInspector()==transform && transform->active() && x->value()==50 &&
                    !canvas->motionMode() && !canvas->fx.active && !s.toolHistory,
                    "Stay aborts the whole effects transition")) return false;
        answer(QMessageBox::Cancel);
        graphic(GraphicEdit::Title);
        if (!verify(activeInspector()==transform && x->value()==50 && !s.dirty() &&
                    s.project.doc.layers.size()==1,"Stay prevents text layer insertion")) return false;
        answer(QMessageBox::Discard);
        seek(26);
        if (!verify(!activeInspector() && !s.dirty() && canvas->navigatorPreview(previewSize)==clean,
                    "discard before another drawing")) return false;
        action->trigger();
        x->setValue(40);
        answer(QMessageBox::Discard);
        chooseTool(Tool::Pen);
        if (!verify(!transform->active() && !s.dirty() && canvas->navigatorPreview(previewSize)==clean,
                    "switch tools without committing")) return false;
        actions["New transform layer…"]->trigger();
        if (!verify(activeInspector()==parentPanel && !parentPanel->isWindow() &&
                    !QApplication::activeModalWidget(),"inline transform layer")) return false;
        if (!click(parentPanel,"hierarchyApply") || !verify(s.row().transformOnly &&
                    canvas->motionMode() && s.toolHistory && s.toolHistory->before.size()==1 &&
                    s.before.isEmpty(),"create transform layer outside Motion undo")) return false;
        actions["Set parent…"]->trigger();
        if (!verify(activeInspector()==parentPanel && !QApplication::activeModalWidget(),
                    "inline transform parent")) return false;
        if (!click(parentPanel,"hierarchyCancel") || !canvas->motionMode() ||
            !s.toolHistory || !s.before.isEmpty()) return false;
        history(true);
        if (!verify(s.row().transformOnly && !actions["Undo"]->isEnabled(),
                    "empty Motion history protects project edits")) return false;
        auto *position=motion->findChild<QDoubleSpinBox *>("motionChannel"+QString::number(PositionX));
        if (!position) return false;
        const auto start=s.row().motion;
        position->setValue(18);
        position->setValue(37);
        const auto moved=s.row().motion;
        history(true);
        if (!verify(s.row().motion.value(PositionX,s.target.frame)==18,"Motion step undo")) return false;
        history(false);
        if (!verify(s.row().motion==moved && moved!=start,"Motion step redo")) return false;
        leaveInspector();
        if (!verify(!s.toolHistory && s.before.size()==2,"Motion closes as one edit")) return false;
        history(true);
        if (!verify(s.row().transformOnly && s.row().motion==start,"undo whole Motion session")) return false;
        setMotion(true);
        history(false);
        if (!verify(s.row().motion==start && s.after.isEmpty(),"Motion cannot consume project redo")) return false;
        leaveInspector();
        history(false);
        if (!verify(s.row().motion==moved,"empty Motion session preserves project redo")) return false;

        // Exercise the real Layers signal. Qt highlights its destination
        // before the editor has resolved a pending transform.
        auto layered=doc;
        auto empty=layered.blankDrawing(0,layered.length);
        layered.layers[0].drawings[0].artwork.append(empty.artwork.first());
        layered.layers.append(Layer{layered.nextId++,"Other",true,false,{empty}});
        install({layered,{},0},{},false,false);
        setMotion(false);
        select(0,4);
        auto *tree=layers->findChild<QTreeWidget *>("layerTree");
        if (!tree || tree->topLevelItemCount()!=2) return false;
        auto switchLayer=[&](QMessageBox::StandardButton choice) {
            auto *item=tree->topLevelItem(1);
            tree->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect);
            answer(choice);
            tree->itemClicked(item,0);
        };
        action->trigger();
        x->setValue(32);
        switchLayer(QMessageBox::Cancel);
        if (!verify(transform->active() && x->value()==32 && !s.dirty() &&
                    s.target.row==0 && tree->currentItem()==tree->topLevelItem(0),
                    "Stay restores the selected timeline layer")) return false;
        switchLayer(QMessageBox::Apply);
        if (!verify(!transform->active() && s.before.size()==1 && s.target.row==1 &&
                    tree->currentItem()==tree->topLevelItem(1) && s.project.doc.image(4)!=original &&
                    s.project.doc.image(24)==original,"Apply commits on the original layer before selecting")) return false;
        history(true);
        if (!verify(!s.dirty() && s.target.row==0 && s.project.doc.image(4)==original,
                    "undo applied transform after layer navigation")) return false;
        if (!click(layers,"layerArtwork") || tree->topLevelItemCount()!=2) return false;
        action->trigger();
        x->setValue(24);
        switchLayer(QMessageBox::Cancel);
        if (!verify(s.target.art==0 && s.artworkScope && x->value()==24 && transform->active() &&
                    tree->currentItem()==tree->topLevelItem(0),"Stay restores artwork selection")) return false;
        switchLayer(QMessageBox::Discard);
        return verify(!transform->active() && !s.dirty() && s.target.art==1 &&
                      s.project.doc.image(4)==original,"Discard moves to the chosen artwork without an edit");
    }

    bool testPuppetAnimation(const QString &path,const QString &study) {
        auto doc=puppetStudy();
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,0);
        canvas->autoKey=true;
        canvas->anchorFirst=true;
        const auto clean=doc.image(0);
        const auto original=s.artwork()->pixels.tiles;
        const auto open=[&] {
            puppetTool->click();
            QApplication::processEvents();
            return puppet->animating() && timeline->isVisible() && timeline->motionMode() &&
                   !canvas->motionMode() && keyControls->isVisible() && !QApplication::activeModalWidget() &&
                   puppetTool->parentWidget()->objectName()=="inspectorTabs";
        };
        if (!verify(open(),"Animated Puppet entry")) return false;
        if (!drawer->pinned() && !click(drawer,"drawerPin")) return false;
        auto *angle=puppet->findChild<QDoubleSpinBox *>("puppetRotation");
        auto *automatic=puppet->findChild<QPushButton *>("puppetAuto");
        auto *poseButton=puppet->findChild<QPushButton *>("puppetKeyAll");
        auto *modePixels=puppet->findChild<QPushButton *>("puppetPixels");
        if (!verify(modePixels && modePixels->isVisible() && modePixels->isEnabled() &&
                    poseButton && poseButton->isVisible() && poseButton->text()=="Key pose" && !poseButton->isEnabled(),
                    "Puppet mode and output visible before adding a pin")) return false;
        auto *pinPicker=puppet->findChild<QComboBox *>("puppetPin");
        QApplication::processEvents();
        int previousRight=-1;
        for (auto *control : QList<QWidget *>{pinPicker,puppet->findChild<QPushButton *>("puppetSelect"),
            puppet->findChild<QPushButton *>("puppetRestorePin"),puppet->findChild<QPushButton *>("puppetDelete")}) {
            if (!verify(control && control->isVisible() && control->mapTo(puppet,QPoint{}).x()>previousRight,
                        "Separate pin selection, restore and delete targets")) return false;
            previousRight=control->mapTo(puppet,QPoint{}).x()+control->width()-1;
        }
        auto *x=puppet->findChild<QDoubleSpinBox *>("puppetX");
        auto *ease=puppet->findChild<QComboBox *>("puppetEase");
        auto *x1=puppet->findChild<QDoubleSpinBox *>("puppetCurveX1");
        auto *y1=puppet->findChild<QDoubleSpinBox *>("puppetCurveY1");
        auto *x2=puppet->findChild<QDoubleSpinBox *>("puppetCurveX2");
        auto *y2=puppet->findChild<QDoubleSpinBox *>("puppetCurveY2");
        if (!verify(angle && pinPicker && automatic && automatic->isChecked() && x && ease && x1 && y1 && x2 && y2 &&
                    !puppet->findChild<QWidget *>("puppetKeyStrip"),
                    "Animated Puppet controls")) return false;
        const auto motion=[&]{return s.artwork()->puppet.value_or(PuppetAnimation{});};
        const QPointF wrist(808,350),wave(750,218);
        for (auto point:{QPointF(403,196),QPointF(417,391),QPointF(513,350),QPointF(660,350),wrist})
            dragArtwork(point,point);
        if (!verify(motion().pins.size()==5 && s.dirty() && s.before.size()==5 && s.project.doc.image(0)==clean,
                    "Persistent anchors")) return false;
        const auto unkeyed=motion();
        QKeyEvent poseReturn(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(canvas,&poseReturn);
        if (!verify(!modePixels->isEnabled() && poseButton->isEnabled() &&
                    motion().pins.first().rotation.keys.contains(0) && motion().pins.last().x.keys.contains(0) &&
                    s.before.size()==6 && s.artwork()->pixels.tiles==original,
                    "Return keys the entire editable pose")) return false;
        history(true);
        if (!verify(motion().pins==unkeyed.pins && puppet->animating(),"Undo just the pose keys")) return false;
        seek(14);
        pinPicker->setCurrentIndex(3);
        if (!verify(puppet->focusPin()==3 && x->value()==660,"Pin picker targets the elbow")) return false;
        pinPicker->setCurrentIndex(4);
        automatic->click();
        x->setValue(825);
        if (!verify(!canvas->autoKey && motion().pins.last().x.keys.isEmpty() && motion().pins.last().x.base==825,
                    "Auto key off edits the pin base")) return false;
        history(true);
        automatic->click();
        if (!verify(canvas->autoKey && x->value()==808,"Undo restores the pin base")) return false;
        if (!verify(s.target.frame==14 && puppet->animating() && angle->isEnabled(),"Scrub held drawing")) return false;
        dragArtwork(wrist,wave);
        auto track=motion().pins.last();
        if (!verify(track.x.keys.keys()==QList<int>{0,14} && track.y.keys.keys()==track.x.keys.keys() &&
                    track.rotation.keys.isEmpty() && s.project.doc.image(0)==clean &&
                    s.artwork()->pixels.tiles==original,"Position auto-key only")) return false;
        angle->setValue(-18);
        if (!verify(motion().pins.last().rotation.keys.keys()==QList<int>{0,14},"Rotation auto-key")) return false;
        const auto linear=s.project.doc.image(7);
        for (auto id:{"puppetLabelX","puppetLabelY","puppetLabelRotation"}) {
            if (!click(puppet,id)) return false;
            ease->setCurrentIndex(int(Ease::Custom));
            x1->setValue(.28);y1->setValue(.04);x2->setValue(.36);y2->setValue(1.);
        }
        track=motion().pins.last();
        const auto raised=s.project.doc.image(14),middle=s.project.doc.image(7);
        if (!verify(track.x.keys[0].ease==Ease::Custom && track.rotation.keys[0].curve==track.x.keys[0].curve &&
                    track.y.keys[0].curve.x2==.36 && middle!=linear && middle!=clean && middle!=raised,
                    "Custom position and rotation interpolation")) return false;
        if (!click(puppet,"puppetPreviousKey") || s.target.frame!=0 ||
            !click(puppet,"puppetNextKey") || s.target.frame!=14) return false;
        if (!click(puppet,"puppetRotationKey") || !verify(!motion().pins.last().rotation.keys.contains(14)
             && motion().pins.last().x.keys.contains(14),"Independent rotation delete")) return false;
        history(true);
        if (!verify(puppet->animating() && s.project.doc.image(14)==raised,"Animated pose undo")) return false;
        history(false);
        if (!verify(s.project.doc.image(14)!=raised,"Animated pose redo")) return false;
        history(true);
        for (auto [frame,value]:std::array<std::pair<int,int>,3>{{{21,22},{27,-18},{33,16}}}) {
            seek(frame);
            angle->setValue(value);
        }
        seek(47);
        dragArtwork(wave,wrist);
        angle->setValue(0);
        if (!verify(s.project.doc.image(47)==clean && s.artwork()->pixels.tiles==original &&
                    motion().pins.last().rotation.keys.size()==6,"Looped animated pose")) return false;
        seek(0);
        const auto version=s.version;
        play->click();
        timer.setInterval(60000);
        presentFrame(7);
        const auto firstHalf=canvas->navigatorPreview(doc.size);
        presentFrame(14);
        const auto secondHalf=canvas->navigatorPreview(doc.size);
        if (!verify(canvas->playing && puppet->animating() && firstHalf!=secondHalf &&
                    s.target.frame==14 && !angle->isEnabled(),"Main canvas pin playback")) return false;
        togglePlayback();
        seek(7);
        if (!verify(!timer.isActive() && s.version==version && puppet->animating() &&
                    angle->isEnabled() && canvas->navigatorPreview(doc.size)==firstHalf,"Pause keeps live pose")) return false;
        if (!click(puppet,"puppetLabelRotation")) return false;
        QApplication::processEvents();
        if (!verify(grab().save(path),"Save animated workspace screenshot")) return false;
        auto *graph=puppet->findChild<QWidget *>("puppetCurve");
        if (!graph || !graph->isVisible()) return false;
        auto handle=[&](QEvent::Type type,double x,double y){
            const auto area=QRectF(graph->rect()).adjusted(9,9,-9,-9);
            const auto at=QPointF(area.left()+x*area.width(),area.bottom()-y*area.height());
            QMouseEvent event(type,at,at,at,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(graph,&event);
        };
        const auto prior=s.before.size();
        for (bool abort:{true,false}) {
            handle(QEvent::MouseButtonPress,.28,.04);
            handle(QEvent::MouseMove,.68,.9);
            if (!verify(canvas->navigatorPreview(doc.size)!=firstHalf && s.version==version &&
                        s.project.doc.image(7)==middle,"Bézier draft before release")) return false;
            if (abort) cancel();
            handle(QEvent::MouseButtonRelease,.68,.9);
            if (!abort) {
                if (!verify(s.before.size()==prior+1 && s.project.doc.image(7)!=middle,
                            "Bézier commit once")) return false;
                history(true);
            }
            if (!verify(puppet->animating() && canvas->navigatorPreview(doc.size)==firstHalf &&
                        s.version==version,"Restore curve preview")) return false;
        }
        leaveInspector();
        if (!verify(!timeline->motionMode() && !keyControls->isVisible(),"Closing Puppet restores drawing lanes")) return false;
        if (!verify(open() && motion().pins.size()==5 && s.project.doc.image(7)==middle,
                    "Reopen tool and preserve curves")) return false;
        const auto expected=motion();
        leaveInspector();
        QTemporaryDir folder;
        const auto destination=study.isEmpty()?folder.filePath("Wave.celproj"):study;
        Project project=s.project;
        QString error;
        if (!folder.isValid() || QFileInfo::exists(destination) || !cel::save(destination,project,error)) return false;
        auto loaded=cel::load(destination,error);
        if (!verify(loaded && !loaded->recovered && loaded->doc.image(7)==middle &&
                    loaded->doc.image(14)==raised,"Reopen puppet animation")) return false;
        install(*loaded,{},false,false);
        seek(14);
        if (!verify(open() && motion()==expected,"Loaded pins editable")) return false;
        dragArtwork(wave,wave+QPointF(20,15));
        if (!verify(s.project.doc.image(14)!=raised && s.project.doc.image(0)==clean,
                    "Edit a saved wrist key")) return false;
        history(true);
        if (!verify(s.project.doc.image(14)==raised,"Restore saved pose")) return false;
        const auto layerMotion=s.row().motion;
        const auto mouse=[&](QEvent::Type type,int frame){
            const auto label=timeline->trackLabelWidth();
            const auto width=(timeline->width()-label-12)/double(doc.extent());
            const QPointF at(label+(frame+.5)*width,112); // Rotation lane
            QMouseEvent e(type,at,at,timeline->mapToGlobal(at),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                          type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(timeline,&e);
        };
        mouse(QEvent::MouseButtonPress,14);
        mouse(QEvent::MouseMove,16);
        mouse(QEvent::MouseButtonRelease,16);
        if (!verify(puppet->property()==Rotation && puppet->focusPin()==4 && timeline->hasSelectedKeys() &&
                    motion().pins.last().rotation.keys.contains(16) && !motion().pins.last().rotation.keys.contains(14) &&
                    motion().pins.last().x==expected.pins.last().x && layerMotion==s.row().motion,
                    "Retime one pin channel on the main timeline")) return false;
        actions["Delete keys"]->trigger();
        if (!verify(motion().pins.size()==5 && !motion().pins.last().rotation.keys.contains(16),
                    "Delete timeline diamond without deleting pin")) return false;
        history(true);
        history(true);
        if (!verify(motion()==expected && s.row().motion==layerMotion,"Undo pin timeline edits")) return false;
        seek(14);
        dragArtwork(wave,wave);
        QKeyEvent erase(QEvent::KeyPress,Qt::Key_Backspace,Qt::NoModifier);
        QApplication::sendEvent(canvas,&erase);
        if (!verify(motion().pins.size()==4,"Backspace with canvas focus removes pin")) return false;
        history(true);
        if (!verify(motion()==expected,"Undo pin removal restores its keys")) return false;
        if (!study.isEmpty()) {
            GifOptions gif;
            gif.path=path+".gif";gif.size={700,455};gif.last=48;gif.fps=24;gif.dither=false;
            if (QFileInfo::exists(gif.path) ||
                writeGif(loaded->doc,gif).status!=SequenceStatus::Completed) return false;
        }
        leaveInspector();
        auto parts=doc;
        auto &artwork=parts.layers[0].drawings.first().artwork;
        QImage flag(parts.size,QImage::Format_ARGB32_Premultiplied);
        flag.fill(Qt::transparent);
        {
            QPainter paint(&flag);
            paint.fillRect(90,230,85,108,QColor("#ffc24d"));
        }
        auto extra=artwork.first();
        extra.name="Flag";
        extra.pixels.importImage(flag);
        artwork.append(extra);
        extra.name="Locked";
        extra.locked=true;
        extra.visible=false;
        artwork.append(extra);
        install({parts,{},0},{},false,false);
        auto view=canvas->viewState();
        QPainterPath region;
        region.addEllipse(QRectF(742,279,181,144));
        view.selection.apply(doc.size,region,SelectionOptions::Operation::Replace,3);
        canvas->restoreView(view);
        if (!open()) return false;
        dragArtwork(wrist,wrist);
        seek(18);
        dragArtwork(wrist,wrist+QPointF(0,-34));
        const auto masked=s.project.doc.image(18);
        if (!verify(!motion().mask.isNull() && masked!=parts.image(18) &&
                    masked.copy(0,0,650,650)==parts.image(18).copy(0,0,650,650),"Animate selection only")) return false;
        const auto sleeve=motion();
        auto *target=puppet->findChild<QComboBox *>("puppetArtwork");
        if (!verify(target && target->count()==3 && target->isEnabled() &&
                    !(target->model()->index(2,0).flags()&Qt::ItemIsEnabled),
                    "Puppet lists artwork and protects locked layers")) return false;
        target->setCurrentIndex(1);
        if (!verify(s.target.art==1 && puppet->animating() && puppet->focusPin()==-1 &&
                    motion().pins.isEmpty() && !timeline->hasSelectedKeys(),"Switch to independent artwork")) return false;
        const QPointF center(133,280);
        dragArtwork(center,center);
        dragArtwork(center,center+QPointF(30,0));
        const auto raisedFlag=motion();
        const auto both=s.project.doc.image(18);
        if (!verify(raisedFlag.pins.size()==1 && raisedFlag.mask.isNull() &&
                    raisedFlag.pins.first().x.keys.contains(18) && s.drawing()->artwork[0].puppet==sleeve &&
                    both!=masked && both.copy(400,0,600,650)==masked.copy(400,0,600,650) &&
                    s.project.doc.image(0)==parts.image(0),"Key a second layer without inheriting the lasso")) return false;
        if (!click(layers,"layerArtwork")) return false;
        auto *tree=layers->findChild<QTreeWidget *>("layerTree");
        if (!tree || tree->topLevelItemCount()!=3) return false;
        auto *first=tree->topLevelItem(0);
        tree->setCurrentItem(first,0,QItemSelectionModel::ClearAndSelect);
        tree->itemClicked(first,0);
        if (!verify(puppet->animating() && target->currentIndex()==0 && motion()==sleeve &&
                    puppet->focusPin()==0 && s.project.doc.image(18)==both,"Select puppet using Artwork panel"))
            return false;
        history(true);
        if (!verify(s.target.art==1 && target->currentIndex()==1 && s.project.doc.image(18)==masked &&
                    s.drawing()->artwork[0].puppet==sleeve,"Undo one artwork pose")) return false;
        history(false);
        if (!verify(s.project.doc.image(18)==both && s.row().motion==parts.layers[0].motion,
                    "Redo both poses without moving timeline layer")) return false;
        leaveInspector();
        if (!verify(s.before.size()==1,"One project edit for the Puppet session")) return false;
        auto layered=s.project;
        const auto layersPath=folder.filePath("Layers.celproj");
        if (!cel::save(layersPath,layered,error)) return false;
        auto reopened=cel::load(layersPath,error);
        if (!verify(reopened && reopened->doc.image(18)==both &&
                    reopened->doc.layers[0].drawings[0].artwork[1].puppet==raisedFlag,
                    "Save and reopen independent artwork rigs")) return false;
        view.selection={};
        canvas->restoreView(view);
        s.select({0,18,0});
        refresh();
        if (!click(layers,"layerMore")) return false;
        auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!verify(menu,"Open artwork actions")) return false;
        auto *edit=menu->findChild<QAction *>("layerAnimateArtwork");
        if (!verify(edit && edit->isVisible() && edit->isEnabled(),"Puppet action on artwork")) return false;
        menu->close();
        edit->trigger();
        return verify(puppet->animating() && !motion().mask.isNull() && s.project.doc.image(18)==both,
                      "Open from Artwork and restore stored selection without active lasso");
    }

    bool testPuppetWorkspace(const QString &path,const QString &study) {
        auto doc=puppetStudy();
        if (!doc.layers[0].split(24,doc.nextId++)) return false;
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(0,4);
        const auto clean=s.project.doc.image(4);
        const auto preview=[this]{return canvas->navigatorPreview({500,325});};
        const auto original=preview();
        auto settle=[] {QApplication::processEvents();};
        auto button=[this](const char *id){return puppet->findChild<QPushButton *>(id);};
        auto key=[this](int k,Qt::KeyboardModifiers mods={}) {
            QKeyEvent press(QEvent::KeyPress,k,mods);
            QApplication::sendEvent(canvas,&press);
            QApplication::processEvents();
        };
        auto pointer=[this](QEvent::Type type,QPointF at,Qt::KeyboardModifiers mods={}) {
            const bool release=type==QEvent::MouseButtonRelease;
            QMouseEvent sample(type,at,at,at,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                               release?Qt::NoButton:Qt::LeftButton,mods);
            QApplication::sendEvent(canvas,&sample);
        };
        auto tap=[&](QPointF pt,Qt::KeyboardModifiers mods={}) {
            const auto at=canvas->artworkTransform().map(pt);
            pointer(QEvent::MouseButtonPress,at,mods);
            pointer(QEvent::MouseButtonRelease,at,mods);
            settle();
        };
        auto *action=actions["Puppet Warp…"];
        puppetTool->click();
        settle();
        if (!verify(action && action->isEnabled() && puppet->active() && activeInspector()==puppet &&
                    puppetTool->isChecked() && puppet->isVisible() && !puppet->isWindow() &&
                    timeline->isVisible() && !QApplication::activeModalWidget(),"Puppet entry")) return false;
        if (!drawer->pinned() && !click(drawer,"drawerPin")) return false;
        if (!puppet->animating() || !button("puppetPixels") || !button("puppetPixels")->isVisible()) return false;
        button("puppetPixels")->click();
        if (!verify(button("puppetApply")->isVisible() && button("puppetCancel")->isVisible() &&
                    !button("puppetKeyAll")->isVisible(),"Pixels exposes Apply and Cancel")) return false;
        if (!click(puppet,"puppetSettings")) return false;
        if (!verify(!timeline->motionMode(),"Pixels uses the drawing timeline")) return false;
        settle();
        auto *density=puppet->findChild<QSpinBox *>("puppetDensity");
        auto *expand=puppet->findChild<QSpinBox *>("puppetExpansion");
        auto *rotation=puppet->findChild<QDoubleSpinBox *>("puppetAngle");
        auto *count=puppet->findChild<QLabel *>("puppetPinCount");
        auto *apply=button("puppetApply");
        if (!verify(density && expand && rotation && count && apply && !apply->isEnabled() &&
            !button("puppetSelection")->isEnabled() && button("puppetLayer")->isChecked(),"Puppet settings")) return false;
        density->setValue(18);
        expand->setValue(4);
        button("puppetRectangles")->click();
        button("puppetMesh")->click();
        button("puppetMesh")->click();
        button("puppetTriangles")->click();
        const QPointF wrist(808,350),wave(750,218);
        for (auto location:{QPointF(403,196),QPointF(417,391),QPointF(513,350),QPointF(660,350),wrist}) tap(location);
        if (!verify(count->text()=="5 pins" && !apply->isEnabled() && !s.dirty() && preview()==original,
                    "Puppet pin placement")) return false;
        pointer(QEvent::MouseButtonPress,canvas->artworkTransform().map(wrist));
        pointer(QEvent::MouseMove,canvas->artworkTransform().map(wave));
        QElapsedTimer wait;
        wait.start();
        while (wait.elapsed()<2500 && preview()==original) {
            settle();
            QThread::msleep(5);
        }
        if (!verify(preview()!=original && !s.dirty(),"Puppet drag preview before release")) return false;
        pointer(QEvent::MouseButtonRelease,canvas->artworkTransform().map(wave));
        settle();
        const auto raised=preview();
        if (!verify(apply->isEnabled() && !s.dirty() && s.before.isEmpty() && raised!=original &&
            s.project.doc.image(4)==clean && grab().save(path),"Puppet live preview")) return false;
        if (!study.isEmpty() && !raised.save(path+".pose.png")) return false;
        tap({422,447});
        if (!verify(count->text()=="6 pins" && preview()==raised,"Puppet insert without disturbing pose")) return false;
        actions["Undo"]->trigger();
        if (!verify(count->text()=="5 pins" && preview()==raised,"Puppet undo pin insertion")) return false;
        actions["Undo"]->trigger();
        if (!verify(preview()==original && !apply->isEnabled() && !s.dirty(),"Puppet undo drag")) return false;
        actions["Redo"]->trigger();
        if (!verify(preview()==raised,"Puppet redo drag")) return false;
        const auto screen=canvas->artworkTransform().map(wave);
        pointer(QEvent::MouseButtonPress,screen+QPointF(0,-23));
        pointer(QEvent::MouseButtonRelease,screen+QPointF(23,0));
        if (!verify(std::abs(rotation->value()-90)<.1 && preview()!=raised,"Puppet rotation ring")) return false;
        rotation->setValue(0);
        tap({660,350},Qt::ShiftModifier);
        key(Qt::Key_Right,Qt::ShiftModifier);
        if (!verify(s.target.frame==4 && !rotation->isEnabled() && preview()!=raised,"Puppet multiple pins")) return false;
        key(Qt::Key_Backspace);
        if (!verify(count->text()=="3 pins" && !s.dirty(),"Puppet delete pins")) return false;
        history(true);
        history(true);
        tap(wave,Qt::AltModifier);
        if (!verify(count->text()=="4 pins","Puppet Option delete")) return false;
        history(true);
        button("puppetReset")->click();
        if (!verify(preview()==original && !apply->isEnabled(),"Puppet reset")) return false;
        history(true);
        if (!verify(preview()==raised,"Puppet restore pins")) return false;
        key(Qt::Key_Return);
        const auto applied=s.project.doc.image(4);
        if (!verify(!puppet->active() && !timer.isActive() && s.before.size()==1 && preview()==raised &&
            applied==s.project.doc.image(20) && s.project.doc.image(24)==clean,"Puppet apply and hold")) return false;
        if (!study.isEmpty()) {
            Project sample{doc,{},0};
            auto &drawings=sample.doc.layers[0].drawings;
            drawings[1].artwork[0].pixels=s.artwork()->pixels;
            QString message;
            if (QFileInfo::exists(study) || !cel::save(study,sample,message) ||
                !clean.save(path+".before.png") || !applied.save(path+".after.png")) return false;
        }
        QTemporaryDir folder;
        auto project=s.project;
        QString error;
        if (!folder.isValid() || !cel::save(folder.path(),project,error)) return false;
        const auto loaded=cel::load(folder.path(),error);
        if (!verify(loaded && loaded->doc.image(4)==applied,"Puppet saved drawing")) return false;
        history(true);
        if (!verify(!s.dirty() && preview()==original,"Puppet document undo")) return false;
        history(false);
        if (!verify(preview()==raised,"Puppet document redo")) return false;
        history(true);

        auto view=canvas->viewState();
        view.mirrorX=true;
        view.angle=15;
        view.zoom=1.15;
        QPainterPath shape;
        shape.addEllipse(QRectF(742,279,181,144));
        view.selection.apply(doc.size,shape,SelectionOptions::Operation::Replace,3);
        canvas->restoreView(view);
        settle();
        const auto mask=canvas->selectionMask();
        action->trigger();
        settle();
        button("puppetPixels")->click();
        if (!verify(puppet->active() && button("puppetSelection")->isChecked(),"Puppet selected pixels")) return false;
        button("puppetLayer")->click();
        button("puppetSelection")->click();
        button("puppetRectangles")->click();
        using Caps=QInputDevice::Capability;
        QPointingDevice stylus("Test stylus",707,QInputDevice::DeviceType::Stylus,
                               QPointingDevice::PointerType::Pen,Caps::Position|Caps::Pressure,1,1);
        for (auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
            const auto pt=canvas->artworkTransform().map(type==QEvent::TabletPress?wrist:wrist+QPointF(-15,-48));
            const bool up=type==QEvent::TabletRelease;
            QTabletEvent e(type,&stylus,pt,pt,up?0.:.55,0,0,0,0,0,Qt::NoModifier,
                           type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,up?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(canvas,&e);
        }
        if (!verify(apply->isEnabled() && !s.dirty() && canvas->selectionMask()==mask,"Puppet stylus preview")) return false;
        apply->click();
        if (!verify(!puppet->active() && s.dirty() && canvas->selectionMask()!=mask &&
            s.project.doc.image(4).copy(0,0,650,650)==clean.copy(0,0,650,650),"Puppet selection commit")) return false;
        history(true);
        if (!verify(!s.dirty() && canvas->selectionMask()==mask,"Puppet selection undo")) return false;
        action->trigger();
        settle();
        button("puppetPixels")->click();
        dragArtwork(wrist,wave);
        cancel();
        if (!verify(!puppet->active() && !s.dirty() && canvas->selectionMask()==mask &&
            s.project.doc.image(4)==clean,"Puppet cancel")) return false;
        action->trigger();
        settle();
        button("puppetPixels")->click();
        dragArtwork(wrist,wave);
        seek(25);
        return verify(!puppet->active() && !s.dirty() && s.project.doc.image(25)==clean,
                      "Puppet discard on playhead change");
    }

    bool testLiquifyWorkspace(const QString &path) {
        auto doc=Document::create(false,{360,240},24,"Liquify",48);
        doc.background=QColor("#203755");
        auto &row=doc.layers[0];
        QImage sheet(doc.size,QImage::Format_ARGB32_Premultiplied);
        sheet.fill(Qt::transparent);
        QPainter brush(&sheet);
        for (int i=0;i<18;++i) {
            brush.setPen(QPen(QColor::fromHsv(174+i*6,115,245),6));
            brush.drawEllipse(QPointF(180,120),14+i*12,9+i*9);
        }
        brush.end();
        row.drawings[0].artwork[0].pixels.importImage(sheet);
        if (!row.split(24,doc.nextId++)) return false;
        row.motion.tracks[Rotation].base=12;
        doc.layers.append(Layer{doc.nextId++,"Empty",true,false,{doc.blankDrawing(0,doc.length)}});
        install({doc,{},0},{},false,false);
        setMotion(false);
        select(1,4);
        liquifyTool->click();
        auto *push=liquid->findChild<QAbstractButton *>("liquifyPush");
        if (!verify(push && !push->isEnabled() && activeInspector()==liquid && !s.dirty(),
                    "Liquify empty layer")) return false;
        select(0,4);
        if (!verify(push->isEnabled() && activeInspector()==liquid,"Liquify layer switch")) return false;
        liquifyTool->click();
        auto state=canvas->viewState();
        state.zoom=1.12;
        state.mirrorX=true;
        state.pan={8,3};
        QPainterPath region;
        region.addEllipse(QRectF(60,36,240,168));
        state.selection.apply(doc.size,region,SelectionOptions::Operation::Replace,4);
        canvas->restoreView(state);
        QApplication::processEvents();
        const auto fit=canvas->sceneTransform();
        const auto stage=canvas->artworkTransform()*fit.inverted();
        const QPointF left(118,105),right(183,136);
        const auto original=s.project.doc.image(4);
        const auto sizeBefore=canvas->brushSize();
        actions["Liquify…"]->trigger();
        QApplication::processEvents();
        auto *size=liquid->findChild<QSpinBox *>("liquifySize");
        auto *compare=liquid->findChild<QPushButton *>("liquifyOriginal");
        if (!verify(size && compare && !compare->isEnabled() && timeline->isVisible() &&
            activeInspector()==liquid && liquifyTool->isChecked() && !liquid->isWindow() &&
            !QApplication::activeModalWidget() && fit==canvas->sceneTransform() && s.target.frame==4,
            "Liquify entry")) return false;
        size->setValue(100);
        actions["Increase size"]->trigger();
        if (!verify(size->value()==110 && canvas->brushSize()==sizeBefore,"Liquify shortcut")) return false;
        const auto drag=[&](bool finish) {
            mouse(QEvent::MouseButtonPress,stage.map(left));
            mouse(QEvent::MouseMove,stage.map(right));
            if (finish) mouse(QEvent::MouseButtonRelease,stage.map(right));
        };
        const auto canvasImage=[this]{return canvas->grab().toImage();};
        // Moving to the Compare button hides the brush ring. Compare clean
        // renders with the same selection, separate from gesture previews.
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(canvas,&leave);
        const auto originalView=canvasImage();
        mouse(QEvent::MouseMove,stage.map(right));
        const auto plain=canvasImage();
        drag(false);
        if (!verify(!s.dirty() && canvasImage()!=plain && s.project.doc.image(4)==original,
                    "Liquify live preview")) return false;
        cancel();
        if (!verify(!s.dirty() && canvasImage()==plain && liquid->isVisible(),"Liquify Escape")) return false;
        drag(false);
        seek(25);
        mouse(QEvent::MouseButtonRelease,stage.map(right));
        if (!verify(!s.dirty() && s.project.doc.image(25)==original && liquid->isVisible(),
                    "Liquify scrub during stroke")) return false;
        seek(4);
        using Caps=QInputDevice::Capability;
        QPointingDevice stylus("Test stylus",723,QInputDevice::DeviceType::Stylus,
                                QPointingDevice::PointerType::Pen,Caps::Position|Caps::Pressure,1,1);
        for (auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
            const auto pos=canvas->artworkTransform().map(type==QEvent::TabletPress?left:right);
            const bool lift=type==QEvent::TabletRelease;
            QTabletEvent e(type,&stylus,pos,pos,lift?0.:.25,0,0,0,0,0,Qt::NoModifier,
                           type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,lift?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(canvas,&e);
        }
        const auto light=s.project.doc.image(4);
        if (!verify(light!=original && s.before.size()==1,"Liquify tablet")) return false;
        history(true);
        drag(true);
        const auto edited=s.project.doc.image(4);
        if (!verify(s.before.size()==1 && edited!=light && edited!=original &&
            s.project.doc.image(25)==original && canvas->selectionMask()==state.selection.mask,
            "Liquify mouse pressure")) return false;
        seek(9);
        if (!verify(compare->isEnabled() && s.project.doc.image(9)==edited,"Liquify hold")) return false;
        QApplication::sendEvent(canvas,&leave);
        const auto changedView=canvasImage();
        compare->pressed();
        if (!verify(changedView!=originalView && canvasImage()==originalView &&
            s.project.doc.image(9)==edited,"Liquify compare")) return false;
        compare->released();
        if (!verify(canvasImage()==changedView,"Liquify compare release")) return false;
        if (!click(liquid,"liquifyReset") || !verify(s.project.doc.image(9)==original &&
                s.before.size()==2,"Liquify reset")) return false;
        history(true);
        if (!click(liquid,"liquifyGrid") || !verify(s.project.doc.image(9)==edited &&
                !QApplication::activeModalWidget() && grab().save(path),"Liquify overlay")) return false;
        QTemporaryDir temp;
        auto project=s.project;
        QString error;
        const auto folder=temp.filePath("Bent.celproj");
        if (!temp.isValid() || !cel::save(folder,project,error)) {qWarning()<<error;return false;}
        const auto loaded=cel::load(folder,error);
        if (!verify(loaded && loaded->doc.image(9)==edited && loaded->doc.image(25)==original,
                    "Liquify round trip")) return false;
        drag(false);
        actions["Brush"]->trigger();
        return verify(!activeInspector() && !liquifyTool->isChecked() && s.before.size()==1 &&
            s.project.doc.image(9)==edited && canvas->sceneTransform()==fit,"Liquify switch tool");
    }

    bool testSvgPreview() {
        QTemporaryDir temp;
        QFile svg(temp.filePath("Logo.svg"));
        if (!svg.open(QIODevice::WriteOnly)) return false;
        svg.write(R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24"><rect width="10" height="9"/><circle cx="18" cy="18" r="5"/></svg>)");
        svg.close();
        const auto before=s.project.doc;
        const auto steps=s.before.size();
        for (bool accept:{false,true}) {
            bool available=false;
            QObject guard;
            QTimer::singleShot(0,&guard,[&]{
                auto *review=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!review) return;
                auto *split=review->findChild<QCheckBox *>("svgSeparate");
                available=split && split->isEnabled();
                if (available) split->click();
                if (accept) review->accept(); else review->reject();
            });
            graphic(GraphicEdit::Import,svg.fileName());
            if (!available || (!accept && (s.before.size()!=steps || s.project.doc.layers.size()!=before.layers.size())))
                return false;
        }
        if (s.before.size()!=steps+1 || s.project.doc.layers.size()!=before.layers.size()+3 || !s.row().stack.group) return false;
        history(true);
        return s.project.doc.layers.size()==before.layers.size() && s.before.size()==steps;
    }

    bool testStudioWorkspace(const QString &path) {
        if (!verify(testSvgPreview(),"SVG placement, cancel and Undo")) return false;
        auto doc=Document::create(false,{360,240},24,"Studio",48);
        doc.background=QColor("#17243b");
        install({doc,{},0},{},false,false);
        setMotion(false);
        showRulers=false;
        select(0,0);
        canvas->shapeAssist=false;
        QApplication::processEvents();
        const auto fit=canvas->sceneTransform();
        const auto canvasSize=canvas->size();
        const auto &current=s.project.doc;
        const auto drag=[this](QPointF a,QPointF b) {
            mouse(QEvent::MouseButtonPress,a);
            mouse(QEvent::MouseMove,b);
            mouse(QEvent::MouseButtonRelease,b);
            QApplication::processEvents();
        };
        actions["New text…"]->trigger();
        QApplication::processEvents();
        auto *input=letters->findChild<QPlainTextEdit *>("titleText");
        if (!verify(input && input->isVisible() && !letters->isWindow() && s.row().title &&
                    input->textCursor().hasSelection(),"new text")) return false;
        const auto initial=*s.row().title;
        const auto before=s.before.size();
        if (!verify(s.toolHistory && before==0 && s.toolHistory->before.size()==1 &&
                    !actions["Undo"]->isEnabled(),"Text starts after layer insertion")) return false;
        for (const auto c:QString("Moon")) {
            const auto mods=c.isUpper()?Qt::ShiftModifier:Qt::NoModifier;
            QKeyEvent typed(QEvent::KeyPress,c.toUpper().unicode(),mods,QString(c));
            QApplication::sendEvent(input,&typed);
        }
        if (!verify(s.row().title->text=="Moon" && s.before.size()==before+1,"typing")) return false;
        const auto doUndo=actions["Undo"]->shortcut()[0];
        QKeyEvent undoKey(QEvent::KeyPress,doUndo.key(),doUndo.keyboardModifiers());
        QApplication::sendEvent(input,&undoKey);
        if (!verify(s.row().title==initial && input->toPlainText()==initial.text,"undo typing")) return false;
        history(true);
        if (!verify(s.row().title==initial && s.before.isEmpty() && s.after.size()==1,
                    "Text cannot undo layer insertion")) return false;
        const auto doRedo=actions["Redo"]->shortcut()[0];
        QKeyEvent redoKey(QEvent::KeyPress,doRedo.key(),doRedo.keyboardModifiers());
        QApplication::sendEvent(input,&redoKey);
        if (!verify(input->toPlainText()=="Moon","redo typing")) return false;
        const auto box=initial.box;
        const QPointF delta(15,-9);
        const auto carets=titleCarets(*s.row().title);
        if (!verify(carets.size()==5 && !carets[2].isNull(),"title carets")) return false;
        drag(carets[2].center(),carets[2].center());
        if (!verify(input->textCursor().position()==2,"canvas insertion point")) return false;
        drag(carets[1].center(),carets[3].center());
        if (!verify(input->textCursor().selectedText()=="oo" && s.row().title->box==box,
                    "select title characters without moving box")) return false;
        const auto image=canvas->grab().toImage();
        if (!verify(!letters->moveGrip().isEmpty(),"title grip")) return false;
        const auto grip=canvas->sceneTransform().inverted().map(letters->moveGrip().center());
        mouse(QEvent::MouseButtonPress,grip);
        mouse(QEvent::MouseMove,grip+delta);
        if (!verify(s.row().title->box==box && image!=canvas->grab().toImage(),"box preview")) return false;
        cancel();
        mouse(QEvent::MouseButtonRelease,grip+delta);
        QApplication::processEvents();
        if (!verify(letters->moveGrip().contains(canvas->sceneTransform().map(grip)),"restore title grip") ||
            !verify(letters->isVisible() && s.row().title->box==box && s.before.size()==before+1,
                    "cancel box move")) return false;
        drag(grip,grip+delta);
        const auto moved=box.translated(delta);
        if (!verify(QLineF(moved.topLeft(),s.row().title->box.topLeft()).length()<.01,"move title")) return false;
        drag(moved.bottomRight(),moved.bottomRight()+delta);
        if (!verify(QLineF(moved.bottomRight()+delta,s.row().title->box.bottomRight()).length()<.01 &&
                    s.before.size()==before+3,"resize title")) return false;
        if (!click(letters,"titleBold") || !verify(s.row().title->bold!=initial.bold,"text style"))
            return false;
        if (!click(letters,"titleReveal")) return false;
        auto *direction=letters->findChild<QComboBox *>("revealDirection");
        if (!direction) return false;
        direction->setCurrentIndex(1);
        if (!verify(s.row().reveal.duration==24 && current.image(0)!=current.image(23),"live reveal") ||
            !click(letters,"revealLast") || !verify(s.target.frame==23,"reveal seek") ||
            !click(letters,"titleEdit")) return false;
        seek(0);
        actions["Draw paths…"]->trigger();
        if (!verify(s.toolHistory && s.before.isEmpty() && s.after.isEmpty() &&
                    s.toolHistory->before.size()==3 && current.layers.size()==3,
                    "Text groups before new Paths layer and fresh local history")) return false;
        if (!click(paths,"pathBox")) return false;
        drag({52,50},{200,160});
        if (!verify(s.row().vectorArt && s.row().vectorArt->shapes.size()==1,"create path")) return false;
        history(true);
        history(true);
        if (!verify(s.row().vectorArt && s.row().vectorArt->shapes.isEmpty() &&
                    current.layers.size()==3 && s.after.size()==1,
                    "Paths undo leaves the layer and the previous tool intact")) return false;
        history(false);
        if (!verify(s.row().vectorArt && s.row().vectorArt->shapes.size()==1,"Paths redo")) return false;
        const QPointF first=s.row().vectorArt->shapes.first().path.elementAt(0);
        if (!click(paths,"pathMorph") || !verify(actions["Next key"]->isEnabled(),"morph shortcuts")) return false;
        seek(11);
        drag(first,first+delta);
        if (!verify(morphFrames(s.row().morph)==QVector<int>{0,11},"morph drag")) return false;
        actions["Previous key"]->trigger();
        if (!verify(s.target.frame==0,"previous morph key")) return false;
        actions["Next key"]->trigger();
        if (!verify(s.target.frame==11,"next morph key")) return false;

        openGradient();
        if (!verify(!s.toolHistory && s.before.size()==4,"Paths and Morph close as one project edit")) return false;
        history(true);
        if (!verify(s.row().vectorArt && s.row().vectorArt->shapes.isEmpty() && s.row().morph.isEmpty(),
                    "undo whole Paths session")) return false;
        history(false);
        if (!verify(morphFrames(s.row().morph)==QVector<int>{0,11},"redo whole Paths session")) return false;
        if (!click(gradients,"gradientNewLayer")) return false;
        rig(RigPage::Setup);
        drag({50,90},{100,90});
        drag({102,91},{142,108});
        if (!verify(s.row().skeleton && s.row().skeleton->bones.size()==2 && bones->restRig()==s.target.row,
                    "bone setup") || !click(bones,"rigIK") || !click(bones,"rigPin") ||
            !click(bones,"rigAnimate")) return false;
        drag({142,108},{104,146});
        if (!verify(bones->restRig()==-1 && s.row().skeleton->chains.size()==1 &&
            s.row().skeleton->chains.first().keys.contains(11),"IK drag")) return false;
        actions["Toggle property key"]->trigger();
        if (!verify(!s.row().skeleton->chains.first().keys.contains(11),"IK key toggle")) return false;
        history(true);

        openGradient();
        if (!click(gradients,"gradientNewLayer")) return false;
        rig(RigPage::Setup,true);
        auto *cols=meshPanel->findChild<QSpinBox *>("meshColumns");
        auto *rows=meshPanel->findChild<QSpinBox *>("meshRows");
        if (!cols || !rows) return false;
        cols->setValue(2);rows->setValue(2);
        if (!click(meshPanel,"meshGenerate") || !click(meshPanel,"meshAnimate")) return false;
        drag({180,120},{200,96});
        if (!verify(s.row().mesh && meshFrames(*s.row().mesh)==QVector<int>{0,11} &&
            QLineF(meshPose(*s.row().mesh,11)[4],{200,96}).length()<.01,"mesh key")) return false;
        QTemporaryDir temp;
        auto copy=s.project;
        QString error;
        const auto folder=temp.filePath("Live.celproj");
        if (!temp.isValid() || !cel::save(folder,copy,error)) {qWarning()<<error;return false;}
        const auto loaded=cel::load(folder,error);
        if (!verify(loaded && loaded->doc.layers.size()==current.layers.size() &&
                loaded->doc.image(11)==current.image(11),"studio round trip")) return false;
        for (int i=0;i<current.layers.size();++i) {
            const auto &a=current.layers[i], &b=loaded->doc.layers[i];
            if (!verify(a.title==b.title && a.reveal==b.reveal && a.vectorArt==b.vectorArt &&
                        a.morph==b.morph && a.skeleton==b.skeleton && a.mesh==b.mesh,"saved tools")) return false;
        }
        if (!verify(!QApplication::activeModalWidget() && timeline->isVisible() && meshPanel->isVisible() &&
                    !canvas->rect().intersects(QRect(canvas->mapFromGlobal(drawer->mapToGlobal(QPoint())),drawer->size())) &&
                    canvas->rect().contains(canvas->sceneTransform().map(QPoint(180,120))) &&
                    grab().save(path),"shared canvas and accessible mesh handles")) return false;
        if (!click(drawer,"drawerClose")) return false;
        return verify(fit==canvas->sceneTransform() && canvasSize==canvas->size(),"restore canvas after mesh");
    }

    bool testCanvasInspectors(const QString &path) {
        auto doc=Document::create(false,{360,240},24,"Studio",48);
        doc.background=QColor("#17243b");
        install({doc,{},0},{},false,false);
        setMotion(false);
        showRulers=false;
        select(0,11);
        canvas->shapeAssist=false;
        canvas->zoomBy(1.12,canvas->rect().center());
        QApplication::processEvents();
        const auto fit=canvas->sceneTransform();
        const auto &current=s.project.doc;
        if (!click(dock,"inspectorGradient") || !verify(!s.dirty() && gradients->isVisible() &&
            fit==canvas->sceneTransform() && s.target.frame==11,"entry")) return false;
        if (!click(gradients,"gradientNewLayer") || !verify(s.row().vectorArt &&
            s.row().vectorArt->shapes.first().gradient && s.before.size()==1,"new layer")) return false;
        const auto gradient=[&]{return *s.row().vectorArt->shapes.first().gradient;};
        const auto initial=gradient();
        const auto pixels=canvas->grab().toImage();
        mouse(QEvent::MouseButtonPress,initial.end);
        mouse(QEvent::MouseMove,{230,80});
        if (!verify(gradient()==initial && s.before.size()==1 &&
            canvas->grab().toImage()!=pixels,"axis preview")) return false;
        cancel();
        if (!verify(gradient()==initial && canvas->grab().toImage()==pixels &&
            gradients->isVisible() && s.before.size()==1,"cancel gradient")) return false;
        mouse(QEvent::MouseButtonPress,initial.end);
        mouse(QEvent::MouseMove,{270,85});
        mouse(QEvent::MouseButtonRelease,{220,78});
        if (!verify(QLineF(gradient().end,{220,78}).length()<.01 && s.before.size()==2,
                    "gradient release")) return false;
        history(true);
        if (!verify(gradient()==initial,"undo gradient")) return false;
        history(false);
        const QPointF middle=(gradient().start+gradient().end)/2;
        mouse(QEvent::MouseButtonPress,middle);
        mouse(QEvent::MouseButtonRelease,middle);
        if (!verify(gradient().stops.size()==1,"insert stop")) return false;
        const QPoint samplePixel(84,135);
        // Sample inside the requested pixel. At its top-left boundary a
        // fractional view scale can round the inverse map into a neighbor.
        const auto sampleAt=QPointF(samplePixel)+QPointF(.5,.5);
        const auto sampled=current.stageImage(11,true).pixelColor(samplePixel);
        if (!click(gradients,"inlinePick")) return false;
        mouse(QEvent::MouseButtonPress,sampleAt);
        mouse(QEvent::MouseButtonRelease,sampleAt);
        if (!verify(gradient().stops.first().second.rgba()==sampled.rgba(),"gradient picker")) return false;

        const auto render=current.image(11);
        const auto count=s.before.size();
        if (!click(dock,"inspectorGuides") ||
            !verify(!current.guide.visible && s.before.size()==count,"clean guide preview")) return false;
        const auto clean=canvas->grab().toImage();
        mouse(QEvent::MouseButtonPress,{180,120});
        mouse(QEvent::MouseMove,{144,96});
        if (!verify(s.before.size()==count && canvas->grab().toImage()!=clean,"grid preview")) return false;
        cancel();
        if (!verify(clean==canvas->grab().toImage() && s.before.size()==count,"cancel grid")) return false;
        mouse(QEvent::MouseButtonPress,{180,120});
        mouse(QEvent::MouseMove,{156,90});
        mouse(QEvent::MouseButtonRelease,{144,96});
        if (!verify(current.guide.visible && QLineF(current.guide.origin,{.4,.4}).length()<.001 &&
            s.before.size()==count+1,"move grid origin")) return false;
        actions["Fisheye perspective…"]->trigger();
        if (!verify(current.guide.mode==GuideMode::Fisheye && current.guide.assist &&
            current.image(11)==render,"guide export")) return false;
        if (!click(dock,"inspectorSymmetry")) return false;
        mouse(QEvent::MouseButtonPress,{180,120});
        mouse(QEvent::MouseButtonRelease,{216,144});
        if (!verify(current.symmetry.enabled && QLineF(current.symmetry.center,{.6,.6}).length()<.001 &&
            current.image(11)==render,"symmetry center")) return false;
        if (!click(aids,"guideDraw") || !verify(aids->allowsDrawing() && pen->isChecked(),"draw")) return false;
        const auto priorStroke=s.before.size();
        const auto paths=s.row().vectorArt->shapes.size();
        mouse(QEvent::MouseButtonPress,{140,84});
        mouse(QEvent::MouseMove,{119,81});
        mouse(QEvent::MouseButtonRelease,{93,78});
        if (!verify(aids->isVisible() && s.row().vectorArt->shapes.size()==paths+2 &&
            s.before.size()==priorStroke+1,"draw mirrored paths")) return false;
        history(true);
        if (!verify(current.image(11)==render && s.row().vectorArt->shapes.size()==paths,
            "undo mirrored stroke")) return false;
        const auto beforeColor=s.before.size();
        if (!click(dock,"inspectorColor") || !click(inks,"colorPrimary") || !click(inks,"colorPick")) return false;
        const auto sceneColor=current.stageImage(11,true).pixelColor(samplePixel);
        mouse(QEvent::MouseButtonPress,sampleAt);
        mouse(QEvent::MouseButtonRelease,sampleAt);
        if (!verify(canvas->color.rgba()==sceneColor.rgba() && s.before.size()==beforeColor &&
            !inks->isWindow(),"primary picker")) return false;
        if (!click(dock,"inspectorBackground")) return false;
        auto *bar=background->findChild<QSlider *>("inlineRedBar");
        if (!bar) return false;
        bar->setSliderDown(true);bar->setValue(101);bar->setValue(162);
        cancel();
        if (!verify(current.background==doc.background && s.before.size()==beforeColor,"cancel color")) return false;
        bar->setSliderDown(true);bar->setValue(84);bar->setValue(225);bar->setSliderDown(false);
        if (!verify(current.background.red()==225 && s.before.size()==beforeColor+1,"background")) return false;
        if (!click(dock,"inspectorLayers") || !verify(pages->currentIndex()==0 && s.target.frame==11 &&
            canvas->sceneTransform()==fit,"back to drawing")) return false;
        QTemporaryDir temp;
        auto copy=s.project;
        QString error;
        const auto folder=temp.filePath("Studio.celproj");
        if (!temp.isValid() || !cel::save(folder,copy,error)) {qWarning()<<error;return false;}
        const auto loaded=cel::load(folder,error);
        if (!verify(loaded && loaded->doc.guide==current.guide && loaded->doc.symmetry==current.symmetry &&
            loaded->doc.background==current.background && loaded->doc.layers[s.target.row].vectorArt==s.row().vectorArt &&
            loaded->doc.image(11)==current.image(11),"project round trip")) return false;
        openGradient();
        return !QApplication::activeModalWidget() && grab().save(path);
    }

    bool testLiveWorkspace(const QString &path) {
        const auto verify=[](bool ok,const char *step){
            if (!ok) qWarning()<<"Live effects failed at"<<step;
            return ok;
        };
        auto doc=Document::create(false,{320,200},24,"Live workspace",48);
        doc.background=QColor("#173141");
        Layer art{doc.nextId++,"Light",true,false,{}};
        VectorShape disc;
        disc.path.addEllipse(QPointF(145,85),48.,48.);
        disc.fill=QColor("#feac74");
        disc.stroke=Qt::transparent;
        art.vectorArt=VectorArt{{disc}};
        doc.layers.prepend(art);
        install({doc,{},0},{},false,false);
        select(0,0);
        QApplication::processEvents();
        const auto *surface=canvas;
        const auto fit=canvas->sceneTransform();
        const auto layer=art.id;
        auto press=[this](QString name) {
            auto *control=live->findChild<QPushButton *>(name);
            if (!control || !control->isEnabled() || !control->isVisible()) {
                qWarning()<<"Missing or hidden button"<<name;
                return false;
            }
            control->click();
            QApplication::processEvents();
            return !QApplication::activeModalWidget();
        };
        fxButton->click();
        QApplication::processEvents();
        if (!verify(effectsOpen() && timeline->isVisible() && live->isVisible() &&
            canvas->sceneTransform()==fit && press("fxTileBlur"),"entry")) return false;
        if (!verify(s.row().effects.size()==1 && s.row().effects.first().type==Fx::Blur &&
            timeline->motionMode() && canvas->fx.active && s.row().id==layer,"add blur")) return false;
        auto *slider=live->findChild<QSlider *>("fxSlider0");
        auto *value=live->findChild<QDoubleSpinBox *>("fxValue0");
        if (!verify(slider && value && value->isVisible() && !slider->isVisible(),"radius controls")) return false;
        value->setValue(0);
        const auto keys=[this]{return s.row().effects.first().params.first().keys;};
        if (!verify(keys().contains(0) && keys().value(0).value==0,"first key")) return false;
        seek(23);
        const auto before=s.before.size();
        const auto frame=canvas->grab().toImage();
        slider->setSliderDown(true);
        slider->setValue(80);
        slider->setValue(250);
        if (!verify(canvas->fx.preview && live->dragging() && frame!=canvas->grab().toImage() &&
             s.before.size()==before && !keys().contains(23),"live draft")) return false;
        actions["Undo"]->trigger();
        if (!verify(!live->dragging() && !canvas->fx.preview && effectsOpen() &&
             s.before.size()==before && !keys().contains(23) && frame==canvas->grab().toImage(),
             "Undo cancels only the unfinished slider adjustment")) return false;
        slider->setSliderDown(true);
        slider->setValue(75);
        slider->setValue(150);
        slider->setSliderDown(false);
        if (!verify(s.before.size()==before+1 && keys().value(23).value==18 &&
             !actions["Rasterize effects"]->isEnabled() &&
             !canvas->fx.preview && frame!=canvas->grab().toImage(),"single undo step")) return false;
        actions["Undo"]->trigger();
        if (!verify(!keys().contains(23) && canvas->grab().toImage()==frame,"undo")) return false;
        actions["Redo"]->trigger();
        if (!verify(keys().value(23).value==18 && s.target.frame==23,"redo")) return false;
        seek(11);
        if (!verify(value->value()>0 && value->value()<18,"scrub")) return false;
        actions["Toggle property key"]->trigger();
        if (!verify(keys().contains(11),"shortcut add")) return false;
        if (!press("fxKey0") || !verify(!keys().contains(11),"remove")) return false;
        actions["Next key"]->trigger();
        if (!verify(s.target.frame==23,"next")) return false;
        actions["Previous key"]->trigger();
        if (!verify(s.target.frame==0,"previous")) return false;
        seek(11);
        togglePlayback();
        value->setValue(4.);
        if (!verify(!timer.isActive() && !canvas->playing && keys().value(11).value==4 &&
            s.target.frame==11,"edit during playback")) return false;
        const auto output=s.project.doc.image(11);
        actions["Bypass effects preview"]->trigger();
        if (!verify(canvas->bypassEffects && output==s.project.doc.image(11),"editor bypass")) return false;
        actions["Bypass effects preview"]->trigger();
        if (!press("fxBrowse") || !press("fxTilePerspective")) return false;
        const int index=live->index();
        if (!verify(index>=0 && s.row().effects.at(index).type==Fx::Perspective,"perspective")) return false;
        const auto point=canvas->sceneTransform().map(QPointF(160,0));
        const auto mouse=[this](QEvent::Type type,QPointF at) {
            QMouseEvent event(type,at,at,at,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                             type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(canvas,&event);
        };
        auto *compare=live->findChild<QComboBox *>("fxCompare");
        if (!compare) return false;
        const auto count=s.before.size();
        compare->setCurrentIndex(1);
        const auto split=canvas->sceneTransform().map(QPointF(80,90));
        mouse(QEvent::MouseButtonPress,split);
        mouse(QEvent::MouseButtonRelease,split);
        if (!verify(std::abs(canvas->fx.split-.25)<.001 && s.before.size()==count,"compare slider")) return false;
        compare->setCurrentIndex(2);
        if (!verify(canvas->fx.comparison==2 && !canvas->grab().isNull(),"original stack")) return false;
        compare->setCurrentIndex(0);
        if (!press("fxDraft") || !verify(canvas->fx.draft && !canvas->grab().isNull(),"draft") ||
            !press("fxDraft") || canvas->fx.draft) return false;
        mouse(QEvent::MouseButtonPress,point);
        mouse(QEvent::MouseMove,point+QPointF(4,16));
        if (!verify(canvas->fx.preview.has_value(),"handle preview")) return false;
        mouse(QEvent::MouseButtonRelease,point+QPointF(8,22));
        const auto &effect=s.row().effects.at(index);
        if (!verify(!canvas->fx.preview && s.before.size()==count+1 &&
            effect.value(1,11)>0 && effect.value(1,11)==effect.value(3,11),"edge gesture")) return false;
        QTemporaryDir folder;
        auto copy=s.project;
        QString error;
        const auto dir=folder.filePath("Focus.celproj");
        if (!folder.isValid() || !cel::save(dir,copy,error)) {qWarning()<<error;return false;}
        const auto opened=cel::load(dir,error);
        if (!verify(opened && opened->doc.layers[0].effects==s.row().effects &&
             opened->doc.image(11)==s.project.doc.image(11),"save, reopen and render")) return false;
        if (!press("fxBrowse") || !press("fxTileWarp")) return false;
        const auto warp=canvas->sceneTransform().map(QPointF(320./3,200./3));
        const auto prior=s.before.size();
        mouse(QEvent::MouseButtonPress,warp);
        mouse(QEvent::MouseMove,warp+QPointF(16,2));
        if (!verify(canvas->fx.preview && live->property()==10,"warp preview")) return false;
        mouse(QEvent::MouseButtonRelease,warp+QPointF(22,0));
        if (!verify(!canvas->fx.preview && s.before.size()==prior+1 &&
            s.row().effects.last().value(10,11)>0,"warp gesture")) return false;
        if (!press("fxBrowse") || !press("fxTileShadow") || !press("fxPick")) return false;
        const auto sample=canvas->sceneTransform().map(QPointF(145,85));
        mouse(QEvent::MouseButtonPress,sample);
        mouse(QEvent::MouseButtonRelease,sample);
        if (!verify(!live->picking() && live->property()==-1 &&
            s.row().effects.last().colorAt(11)==disc.fill,"canvas eyedropper")) return false;
        if (!click(drawer,"drawerClose")) return false;
        if (!verify(!effectsOpen() && !canvas->fx.active && !canvas->motionMode() &&
            !timeline->motionMode() && s.target.frame==11 && canvas==surface,"return to drawing")) return false;
        actions["Layer effects…"]->trigger();
        actions["Motion mode"]->trigger();
        if (!verify(!effectsOpen() && canvas->motionMode() && !canvas->fx.active,"return to motion")) return false;
        actions["Layer effects…"]->trigger();
        return verify(effectsOpen() && !QApplication::activeModalWidget() && grab().save(path),"final capture");
    }

    bool smoke(const QString &path) {
        const auto *logo=top->findChild<QLabel *>("projectLogo");
        const auto *title=top->findChild<QLabel *>("projectWordmark");
        if (windowTitle()!="Pluto" || qApp->applicationName()!="Pluto" ||
            qApp->applicationDisplayName()!="Pluto" || windowIcon().pixmap(32).isNull() ||
            !logo || logo->pixmap().isNull() || !title || title->text()!="Pluto") return false;
        if(s.project.doc.layers.size()!=3 || !s.project.doc.valid() || !grab().save(path)) return false;
        auto paint=[this](bool synthetic) {
            auto pos=QPointF(canvas->rect().center());
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
                QMouseEvent e(type,pos,pos,pos,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier,
                    synthetic?Qt::MouseEventSynthesizedBySystem:Qt::MouseEventNotSynthesized);
                QApplication::sendEvent(canvas,&e);pos+=QPointF(5,6);
            }
        };
        // Exercise the same inspector controls a painter uses. No preferences
        // are loaded or written by this command.
        actions["Color studio…"]->trigger();
        auto *slot=inks->findChild<QAbstractButton *>("colorSecondary");
        auto *opacity=inks->findChild<QSpinBox *>("colorOpacity");
        if (!slot || !opacity || !inks->isVisible() || inks->isWindow()) return false;
        slot->click();
        opacity->setValue(50);
        leaveInspector();
        if (canvas->secondary.alpha()!=128 || canvas->color.alpha()!=255) return false;
        actions["Swap colors"]->trigger();
        if (canvas->color.alpha()!=128 || canvas->secondary.alpha()!=255) return false;
        QTimer::singleShot(0,this,[] {
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto *list=dialog->findChild<QListWidget *>("brushPresets");
            auto *apply=dialog->findChild<QPushButton *>("accent");
            if (!list || !apply) {dialog->reject();return;}
            list->setCurrentRow(2);
            apply->click();
        });
        brushStudioButton->click();
        if (canvas->brush!=defaultBrush(2) || s.dirty()) return false;
        paint(false);
        auto trace=Stroke::parse(s.trace.toJson());
        if (!trace || !trace->brush.active() || trace->color.alpha()!=128) return false;
        Surface textured;
        textured.replay(*trace);
        if (textured.tiles.isEmpty() || textured.tiles!=s.pixels().tiles) return false;
        history(true);
        if (!s.pixels().tiles.isEmpty()) return false;
        // Exercise the brush menu actions and compare the live artwork
        // to a replay of the recorded stroke on the same base.
        for (int id:{7,9,-1,11,12,13}) {
            const int tab=id==7 ? 3 : id==9 ? 4 : id<0 ? 0 : 5;
            bool inspected=false;
            QObject interaction;
            QTimer::singleShot(0,&interaction,[&]{
                auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto *tabs=dialog->findChild<QTabWidget *>("brushTabs");
                auto *list=dialog->findChild<QListWidget *>("brushPresets");
                auto *apply=dialog->findChild<QPushButton *>("accent");
                if (!tabs || !list || !apply || tabs->currentIndex()!=tab) {
                    dialog->reject();return;
                }
                if (id>=0) list->setCurrentRow(id);
                else {
                    auto *low=dialog->findChild<QSpinBox *>("brushMinSize");
                    auto *high=dialog->findChild<QSpinBox *>("brushMaxSize");
                    if (!low || !high || !checkNewBrush(dialog,true)) {dialog->reject();return;}
                    low->setValue(32);
                    high->setValue(2048);
                }
                if (id>=11) {
                    auto *section=dialog->findChild<QComboBox *>("dynamicsSection");
                    if (!section || section->currentIndex()!=(id==11 ? 0 : id==12 ? 4 : 3)) {
                        dialog->reject();return;
                    }
                }
                inspected=true;
                apply->click();
            });
            actions[id>=11 ? "Brush dynamics…" : id==7 ? "Wet mix…" : id==9 ? "Dual brush…" : "New brush…"]->trigger();
            if (!inspected || s.dirty()) return false;
            if (id>=0 && canvas->brush!=defaultBrush(id)) return false;
            if (id<0 && (canvas->brush.name!="Starlight" || canvas->brush.tip.isNull() ||
                         canvas->penSize!=60 || canvas->brush.spacing!=115)) return false;
            if (id<0) {
                sizeSlider->setValue(4096);
                actions["Increase size"]->trigger();
                if (canvas->penSize!=2048 || sizeValue->value()!=2048) return false;
                sizeSlider->setValue(1);
                actions["Decrease size"]->trigger();
                if (canvas->penSize!=32) return false;
                chooseTool(Tool::Eraser);
                if (sizeSlider->minimum()!=1 || sizeSlider->maximum()!=128) return false;
                chooseTool(Tool::Pen);
                if (sizeSlider->minimum()!=32 || sizeSlider->maximum()!=2048) return false;
                sizeValue->setValue(333);
                actions["Increase size"]->trigger();
                if (canvas->penSize!=334 || sizeSlider->value()!=334 || sizeValue->value()!=334) return false;
            } else if (sizeSlider->minimum()!=1 || sizeSlider->maximum()!=128) return false;
            paint(false);
            auto captured=Stroke::parse(s.trace.toJson());
            if (!captured || captured->brush!=canvas->brush) return false;
            Surface expected;
            expected.replay(*captured);
            if (expected.tiles.isEmpty() || expected.tiles!=s.pixels().tiles) return false;
            history(true);
            if (!s.pixels().tiles.isEmpty()) return false;
        }
        canvas->brush=Brush{};
        canvas->penSize=16;
        canvas->secondary=QColor("#fdf8ed");
        chooseColor(QColor("#26243c"));
        paint(false);
        Surface replay;
        replay.replay(s.trace);
        if(s.before.size()!=1 || s.trace.points.size()!=3 || replay.tiles!=s.pixels().tiles) return false;
        history(true);
        if(!s.pixels().tiles.isEmpty()) return false;
        history(false);seek(24);edit(ExposureEdit::Split);
        if(s.drawing()->begin!=24 || s.project.doc.layers[0].drawings.size()!=2) return false;
        edit(ExposureEdit::Clear);
        using C=QInputDevice::Capability;
        QPointingDevice penDevice("Test pen",555,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
                       C::Position|C::Pressure|C::XTilt|C::YTilt|C::Rotation,1,1);
        auto pt=QPointF(canvas->rect().center());
        for(auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
            QTabletEvent e(type,&penDevice,pt,pt,.67,10,-15,0,48,0,Qt::NoModifier,
               type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,
               type==QEvent::TabletRelease?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(canvas,&e);pt+=QPointF(3,7);
            if(type==QEvent::TabletPress) paint(true);
        }
        paint(true);
        if(s.trace.points.size()!=3 || s.before.size()!=4 || s.trace.device!="pen" ||
           s.trace.points[0].rotation!=48 || s.trace.points[1].tiltY!=-15) return false;
        Surface tablet;
        tablet.replay(s.trace);
        if(tablet.tiles!=s.pixels().tiles) return false;
        const auto beforeView = s.project.doc.image(24);
        canvas->onion = true;
        canvas->rotate(30);
        canvas->flip(true);
        canvas->zoomBy(1.5, canvas->rect().center());
        if (canvas->grab().isNull() || s.project.doc.image(24) != beforeView) return false;
        canvas->resetView();
        canvas->onion = false;
        chooseTool(Tool::Eraser);
        sizeSlider->setValue(48);
        chooseTool(Tool::Pen);
        if (canvas->brushSize() != 16 || canvas->eraserSize != 48) return false;
        QTemporaryDir folder;
        if(!folder.isValid()) return false;
        QString msg;
        if(!cel::save(folder.path(),s.project,msg)) return false;
        auto reloaded=cel::load(folder.path(),msg);
        if(!reloaded) return false;
        togglePlayback();
        QEventLoop wait;
        QTimer::singleShot(250,&wait,&QEventLoop::quit);
        wait.exec();
        stop();
        if(s.target.frame==24) return false;
        for(int i=0;i<s.project.doc.length;++i) if(reloaded->doc.image(i)!=s.project.doc.image(i)) return false;

        // Scene-local selections and paint settings must never affect another shot.
        auto next = s.project.doc;
        if (!next.addScene("Copy", true)) return false;
        next.length = 15;
        next.audio.append(AudioClip{"Silent", QByteArray(SampleRate * 2, 0), 0, 0, SampleRate});
        if (!s.commit(std::move(next), {})) return false;
        resetSceneView();
        refresh();
        if (loop.last != 14 || s.project.doc.mix(Rate).size() != frameSample(15, Rate) * 2) return false;
        actions["Rectangle"]->trigger();
        paint(false);
        if (!canvas->hasSelection() || !actions["Deselect"]->isEnabled()) return false;
        auto *list = layers->findChild<QTreeWidget*>();
        if (!list || list->topLevelItemCount() != 3) return false;
        list->topLevelItem(1)->setSelected(true);
        if (list->selectedItems().size() != 2) return false;
        switchScene(0);
        if (canvas->hasSelection() || list->selectedItems().size() != 1 ||
            !s.project.doc.audio.isEmpty() || loop.last != Frames - 1) return false;
        actions["Fill"]->trigger();
        chooseColor(Qt::cyan);
        if (canvas->tool != Tool::Fill) return false;
        artAlpha->click();
        if (!s.artwork()->alphaLocked) return false;
        actions["Undo"]->trigger();
        if (s.artwork()->alphaLocked) return false;
        actions["Delete scene"]->trigger();
        if (s.project.doc.sceneCount()!=1 || s.project.doc.sceneName!="Copy") return false;
        actions["Undo"]->trigger();
        if (s.project.doc.sceneCount()!=2 || s.project.doc.activeScene!=0) return false;

        // Returning to the canvas must end a timeline batch. A subsequent
        // Backspace should remove only the drawing the user just edited.
        install({Document::create(false),{},0},{},false,false);
        if (!s.addRow("Upper")) return false;
        refresh();
        QApplication::processEvents();
        auto box = [this](QEvent::Type type, QPointF point) {
            QMouseEvent event(type,point,point,point,type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::ShiftModifier);
            QApplication::sendEvent(timeline,&event);
        };
        box(QEvent::MouseButtonPress,{178,42});
        box(QEvent::MouseMove,{225,72});
        box(QEvent::MouseButtonRelease,{225,72});
        const int frame = s.target.frame;
        edit(ExposureEdit::Delete);
        if (s.project.doc.layers[0].at(frame) || s.project.doc.layers[1].at(frame)) return false;
        history(true);
        box(QEvent::MouseButtonPress,{178,42});
        box(QEvent::MouseButtonRelease,{225,72});
        actions["Brush"]->trigger();
        paint(false);
        if (!s.drawing() || !transformButton->isEnabled() || !checkLiquify("smoke",{})) return false;
        edit(ExposureEdit::Delete);
        if (s.drawing() || !s.project.doc.layers[1].at(frame)) return false;
        history(true);
        actions["Copy pixels"]->trigger();
        actions["Paste as artwork"]->trigger();
        if (!s.drawing() || s.drawing()->artwork.size()!=2) return false;
        history(true);
        if (s.drawing()->artwork.size()!=1) return false;

        seek(12);
        actions["Motion mode"]->trigger();
        if (!canvas->motionMode() || !timeline->motionMode() || pages->currentWidget()!=motion ||
            actions["Delete drawing"]->isEnabled() || actions["Copy pixels"]->isEnabled()) return false;
        const auto fields = motion->findChildren<QDoubleSpinBox*>(QRegularExpression("^motionChannel[0-9]+$"));
        if (fields.size()!=ChannelCount) return false;
        fields[PositionX]->setValue(72);
        if (s.row().motion.value(PositionX,6)!=36 || !s.row().motion.keyed()) return false;
        actions["Previous key"]->trigger();
        if (s.target.frame!=0) return false;
        actions["Next key"]->trigger();
        if (s.target.frame!=12) return false;
        actions["Key pose"]->trigger();
        for (const auto &track : s.row().motion.tracks) if (!track.keys.contains(12)) return false;
        actions["Undo"]->trigger();
        actions["Undo"]->trigger();
        if (!s.row().motion.empty()) return false;
        actions["Redo"]->trigger();
        actions["Brush"]->trigger();
        if (canvas->motionMode() || timeline->motionMode() || !actions["Delete drawing"]->isEnabled() ||
            s.row().motion.value(PositionX,12)!=72) return false;

        // Check the entire round trip from a drawing to a shared source,
        // back through a camera and across an undo after editing the source.
        install({Document::create(false,{240,160}),{},0},{},false,false);
        paint(false);
        const auto original = s.project.doc.image(0);
        const auto clip = symbolops::convert(s,"Test symbol");
        if (!clip || !symbolops::place(s,clip.id)) return false;
        refresh();
        actions["Edit source"]->trigger();
        if (!inSource() || !s.project.doc.symbols.isEmpty() || !s.drawing() ||
            !actions["Import sound…"]->isEnabled() || !actions["Record voice…"]->isEnabled() || actions["New scene…"]->isEnabled()) return false;
        edit(ExposureEdit::Clear);
        actions["Apply and return"]->trigger();
        if (inSource() || s.project.doc.layers.size()!=2 || s.project.doc.image(0)==original) return false;
        history(true);
        if (s.project.doc.image(0).pixelColor(120,80).alpha()==0 ||
            symbolops::uses(s.project.doc,clip.id)!=2) return false;
        actions["Add or select camera"]->trigger();
        actions["Add or select camera"]->trigger();
        if (s.project.doc.cameraRow()!=0 || !s.row().camera || s.project.doc.layers.size()!=3 ||
            !canvas->motionMode() || actions["Edit source"]->isEnabled()) return false;
        seek(12);
        fields[PositionX]->setValue(40);
        if (s.row().motion.value(PositionX,6)!=20) return false;
        const auto through = s.project.doc.image(12);
        if (through==s.project.doc.stageImage(12)) return false;
        auto *mini=motion->findChild<QPushButton *>("cameraMini");
        if (!verify(mini && mini->isVisible(),"Frame camera from Motion")) return false;
        mini->click();
        const auto cameraThumb=canvas->framingPreview({212,110});
        if (!verify(!cameraThumb.isNull() && cameraThumb.width()<=212 && cameraThumb.height()<=110 &&
                    s.target.frame==12 && !canvas->cameraPreview,"Camera thumbnail keeps stage and playhead")) return false;
        mini->click();
        actions["Camera guide"]->trigger();
        actions["Camera preview"]->trigger();
        if (!canvas->cameraPreview || s.row().visible || through!=s.project.doc.image(12) ||
            canvas->grab().isNull()) return false;
        cancel();
        if (canvas->cameraPreview || !s.project.doc.valid()) return false;
        auto depth=s.project.doc;
        depth.layers[1].effects.append(makeEffect(Fx::Parallax));
        depth.layers[2].effects.append(makeEffect(Fx::Parallax));
        depth.layers[2].locked=true;
        if (!s.commit(std::move(depth),s.target)) return false;
        for (bool accept:{false,true}) {
            QObject guard;
            bool listed=false;
            QTimer::singleShot(0,&guard,[&]{
                if (auto *review=qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                    auto *rows=review->findChild<QListWidget *>();
                    listed=rows && rows->count()==1;
                    if (auto *pan=review->findChild<QSlider *>()) pan->setValue(0);
                    if (!accept) {review->close();return;}
                    review->setActiveAction(review->actions().last());
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(review,&enter);
                }
            });
            actions["Reset parallax origin"]->trigger();
            if (!listed || s.target.frame!=12 || (!accept && s.project.doc.layers.at(1).effects.last().value(1,12)!=1)) return false;
        }
        if (s.project.doc.layers.at(1).effects.last().value(1,12)!=13 ||
            s.project.doc.layers.at(2).effects.last().value(1,12)!=1) return false;
        history(true);
        if (s.project.doc.layers.at(1).effects.last().value(1,12)!=1) return false;

        install({Document::create(false,{240,160},24,"Timing",2400),{},0},{},false,false);
        seek(35);
        togglePlayback();
        QTimer::singleShot(200,&wait,&QEventLoop::quit);
        wait.exec();
        stop();
        if (s.target.frame <= 35) return false;
        seek(2050);
        edit(ExposureEdit::Split);
        if (!s.drawing() || s.drawing()->begin != 2050) return false;
        actions["Last frame"]->trigger();
        if (s.target.frame != 2399 || counter->text() != "2400 / 2400") return false;
        edit(ExposureEdit::Extend);
        if (loop.last != 2400 || s.project.doc.length != 2401) return false;
        history(true);
        if (loop.last != 2399 || s.project.doc.length != 2400) return false;
        actions["Add one second"]->trigger();
        if (s.project.doc.length != 2424) return false;
        resizeTimeline(2400,false);
        history(true);
        if (s.target.frame != 2399 || tracks->horizontalScrollBar()->value() <= 0) return false;
        resizeTimeline(MaxFrames,true,MaxFrames-1);
        QApplication::processEvents();
        if (s.target.frame != MaxFrames-1 || loop.last != MaxFrames-1 ||
            counter->text() != "100000 / 100000" || tracks->horizontalScrollBar()->value() <= 0) return false;
        actions["Next frame"]->trigger();
        if (s.target.frame != 0) return false;
        actions["Previous frame"]->trigger();
        if (s.target.frame != MaxFrames-1 || !s.project.doc.valid()) return false;

        install({Document::create(false,{240,160},24,"Poses",96),{},0},{},false,false);
        const auto mouth=symbolops::create(s,"Mouth",{80,40},24,8);
        if (!mouth) return false;
        refresh();
        actions["Pose picker"]->trigger();
        if (!posesOpen()) return false;
        actions["Edit source"]->trigger();
        if (!inSource() || !posesOpen() || !actions["Add frame marker…"]->isEnabled()) return false;
        auto source=s.project.doc;
        source.markers={{"Closed",0,1,false},{"Call",1,6,true}};
        if (!s.commit(std::move(source),s.target)) return false;
        actions["Apply and return"]->trigger();
        if (inSource() || !posesOpen() || !actions["Add frame marker…"]->isEnabled()) return false;
        if (!poseShortcuts[0]->isEnabled() || poseShortcuts[2]->isEnabled()) return false;
        dock->hide();
        if (poseShortcuts[0]->isEnabled()) return false;
        dock->show();
        if (!poseShortcuts[0]->isEnabled()) return false;
        seek(48);
        poses->applyMarker(1);
        if (s.row().instance.time.size()!=2 || actionFrame(s.row().instance,54)!=2) return false;
        seek(54);
        actions["Split hold"]->trigger();
        if (s.row().instance.first()!=54 || symbolops::uses(s.project.doc,mouth.id)!=2 ||
            symbolFrame(*s.project.doc.symbol(mouth.id),s.row().instance,54,24)!=2) return false;
        poses->applyMarker(0);
        if (actionFrame(s.row().instance,55)!=0) return false;
        poses->removeTime();
        if (actionFrame(s.row().instance,55)!=3) return false;
        history(true);
        if (actionFrame(s.row().instance,55)!=0 || !s.project.doc.valid()) return false;
        const int child=s.row().id;
        actions["New transform layer…"]->trigger();
        if (activeInspector()!=parentPanel || parentPanel->isWindow() || QApplication::activeModalWidget() ||
            !click(parentPanel,"hierarchyApply")) return false;
        if (!s.row().transformOnly || !canvas->motionMode() || pages->currentWidget()!=motion) return false;
        const int control=s.row().id;
        for (int i=0;i<s.project.doc.layers.size();++i) {
            if (s.project.doc.layers[i].id!=child) continue;
            select(i,s.target.frame);
            if (s.row().parentId!=control) return false;
            actions["Select parent"]->trigger();
            return s.row().id==control && s.project.doc.valid() && nestedSmoke();
        }
        return false;
    }
};
} // namespace
int runEditor(QApplication &app) {
    if(!QGuiApplication::primaryScreen()) {
        qWarning("Pluto requires a desktop session. For tests, use QT_QPA_PLATFORM=offscreen.");
        return 2;
    }
    const auto args=app.arguments();
    const bool strokeLoad=args.size()>=3 && args[1]=="--self-test" && args[2]=="strokes";
    if (strokeLoad) app.setApplicationName("PlutoStrokeBench");
    const bool homeTest=args.size()>=3 && args[1]=="--self-test" && args[2]=="home";
    std::unique_ptr<QTemporaryDir> profile;
    if (homeTest) {
        profile=std::make_unique<QTemporaryDir>();
        if (!profile->isValid()) return 1;
        qputenv("HOME",QFile::encodeName(QFileInfo(profile->path()).canonicalFilePath()));
        QStandardPaths::setTestModeEnabled(true);
        app.setApplicationName("PlutoHome-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,profile->path());
    }
    Editor window;
    if (args.size()==1 || homeTest) window.startHome();
    window.show();
    if (homeTest) {
        app.processEvents();
        const bool ok=window.testHome(profile->path(),args.value(3),args.value(4));
        const auto data=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (QFileInfo(data).fileName()==app.applicationName()) QDir(data).removeRecursively();
        return ok ? 0 : 1;
    }
    if (strokeLoad) {
        app.processEvents();
        return window.testStrokeLoad(args) ? 0 : 1;
    }
    if ((args.size()==4 || args.size()==5) && args[1]=="--self-test" && args[2]=="figures") {
        app.processEvents();
        return window.testFigureWorkspace(args[3],args.value(4)) ? 0 : 1;
    }
    if(args.size()==3 && args[1]=="--self-test" && args[2]=="production") {
        app.processEvents();
        return window.testProduction() ? 0 : 1;
    }
#ifdef PLUTO_CODEX_BRIDGE
    if(args.size()==3 && args[1]=="--self-test" && args[2]=="connection")
        return window.testConnection()?0:1;
#endif
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="navigator") {
        app.processEvents();
        return window.testNavigator(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="customize") {
        app.processEvents();
        return window.testCustomization(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="references") {
        app.processEvents();
        return window.testReferenceWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="sheet") {
        app.processEvents();
        return window.testSheetWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="onions") {
        app.processEvents();
        return window.testOnionWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="spacing") {
        app.processEvents();
        return window.testSpacingWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="timeline") {
        app.processEvents();
        return window.testTimelineWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="fill") {
        app.processEvents();
        return window.testFillWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="drawers") {
        app.processEvents();
        return window.testDrawers(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="production-tools") {
        app.processEvents();
        return window.testProductionTools(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="drawing-tools") {
        app.processEvents();
        return window.testDrawingTools(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="mixed-artwork") {
        app.processEvents();
        return window.testMixedArtwork(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="artwork-animation") {
        app.processEvents();
        return window.testArtworkAnimation(args[3]) ? 0 : 1;
    }
    if(args.size()==3 && args[1]=="--self-test" && args[2]=="layer-workflow") {
        app.processEvents();
        return window.testLayerWorkflow() ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="transform") {
        app.processEvents();
        return window.testTransformWorkspace(args[3]) ? 0 : 1;
    }
    if ((args.size()==4 || args.size()==5) && args[1]=="--self-test" && args[2]=="puppet-keys") {
        app.processEvents();
        return window.testPuppetAnimation(args[3],args.value(4)) ? 0 : 1;
    }
    if ((args.size()==4 || args.size()==5) && args[1]=="--self-test" && args[2]=="puppet") {
        app.processEvents();
        return window.testPuppetWorkspace(args[3],args.value(4)) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="liquify") {
        app.processEvents();
        return window.testLiquifyWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="studio") {
        QApplication::processEvents();
        return window.testStudioWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="inspectors") {
        QApplication::processEvents();
        return window.testCanvasInspectors(args[3]) ? 0 : 1;
    }
    if(args.size()==4 && args[1]=="--self-test" && args[2]=="effects") {
        app.processEvents();
        return window.testLiveWorkspace(args[3]) ? 0 : 1;
    }
    if(args.size()==3 && args[1]=="--self-test") {
        app.processEvents();
        return window.smoke(args[2])?0:1;
    }
    if((args.size()==4 || args.size()==5) && args[1]=="--check-project") {
        app.processEvents();
        return window.checkProject(args[2], args[3], args.value(4)) ? 0 : 1;
    }
    return app.exec();
}
