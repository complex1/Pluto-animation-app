#include "capture.h"
#include "pen_text.h"
#include "pen_value.h"
#include "ui_theme.h"
#include "session.h"
#include "sound.h"
#include <QtEndian>
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace recording {
bool Take::active() const {
    std::lock_guard lock(mutex);
    return !closed;
}

void Take::started() {
    std::lock_guard lock(mutex);
    if (!closed) status.started = true;
}

void Take::fail(const QString &message) {
    std::lock_guard lock(mutex);
    if (closed) return;
    status.error = message.isEmpty() ? "Recording interrupted." : message;
    closed = true;
}

void Take::append(const char *pcm, int bytes) {
    if (!pcm || bytes <= 0 || bytes % 2) return fail("Invalid audio samples.");
    std::lock_guard lock(mutex);
    if (closed) return;
    const int count = std::min(bytes / 2, MaxClipSamples - status.samples);
    for (int i = 0; i < count; ++i)
        status.peak = std::max(status.peak, std::abs(int(qFromLittleEndian<qint16>(pcm + 2*i))));
    data.append(pcm, count * 2);
    status.started = true;
    status.samples += count;
    if (status.samples == MaxClipSamples) closed = true;
}

Take::Status Take::poll() {
    std::lock_guard lock(mutex);
    auto result = status;
    status.peak = 0;
    return result;
}

QByteArray Take::finish() {
    std::lock_guard lock(mutex);
    closed = true;
    return std::move(data);
}

namespace {
class InputList final : public QComboBox {
    Microphone &mic;
public:
    explicit InputList(Microphone &mic) : mic(mic) {
        addItem("System default", QString());
        setSizeAdjustPolicy(AdjustToMinimumContentsLengthWithIcon);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMinimumContentsLength(20);
    }

    // Refresh on demand to pick up newly connected microphones. Do not
    // silently substitute the default device if the chosen one disappears.
    void showPopup() override {
        const auto id = currentData().toString();
        const auto label = currentText();
        while (count() > 1) removeItem(1);
        for (const auto &input : mic.inputs()) addItem(input.name, input.id);
        if (!id.isEmpty()) {
            if (findData(id) < 0) addItem(label, id);
            setCurrentIndex(findData(id));
        }
        QComboBox::showPopup();
    }
};

QString timeLabel(int samples) {
    const int ms = int(qint64(samples) * 1000 / SampleRate);
    return QString("%1:%2.%3").arg(ms / 60000, 2, 10, QChar('0'))
        .arg(ms / 1000 % 60, 2, 10, QChar('0')).arg(ms / 10 % 100, 2, 10, QChar('0'));
}
}

bool dialog(QWidget *parent, Session &s, Microphone &mic) {
    const auto &doc = s.project.doc;
    const auto start = frameSample(s.target.frame, doc.fps);
    if (doc.audio.size() >= 32) {
        QMessageBox::warning(parent, "Record sound", "A scene supports up to 32 audio clips.");
        return false;
    }

    QDialog window(parent);
    window.setWindowTitle("Record sound");
    window.setMinimumWidth(440);
    auto *layout = new QVBoxLayout(&window);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    auto *header = new QHBoxLayout;
    header->addWidget(new QLabel(QString("Insert at frame %1").arg(s.target.frame + 1)));
    header->addStretch();
    header->addWidget(new QLabel("Mono  ·  44.1 kHz  ·  10 min max"));
    layout->addLayout(header);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    auto *inputs = new InputList(mic);
    auto *name = new QLineEdit;
    name->setObjectName("recordTakeName");
    penText(name);
    name->setMaxLength(96);
    QSet<QString> names;
    for (const auto &clip : doc.audio) names.insert(clip.name.toCaseFolded());
    int suffix = 1;
    while (names.contains(QString("take %1").arg(suffix))) ++suffix;
    name->setText(QString("Take %1").arg(suffix));
    form->addRow("Input", inputs);
    form->addRow("Take name", name);
    layout->addLayout(form);

    auto *readout = new QHBoxLayout;
    auto *counter = new QLabel(timeLabel(0));
    counter->setObjectName("elapsed");
    counter->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    counter->setStyleSheet("font-size:24px;font-weight:600;");
    readout->addWidget(counter);
    readout->addStretch();
    auto *level = new QLabel;
    level->setObjectName("level");
    level->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    level->setMinimumWidth(level->fontMetrics().horizontalAdvance("Peak   −100.0 dBFS") + 8);
    readout->addWidget(level);
    layout->addLayout(readout);
    auto *meter = new QProgressBar;
    meter->setAccessibleName("Input peak level");
    meter->setTextVisible(false);
    meter->setRange(0, 60);
    meter->setFixedHeight(10);
    meter->setStyleSheet(ui::style("QProgressBar{background:@bar;border:0;border-radius:4px;}"
                                   "QProgressBar::chunk{background:@waveform;border-radius:4px;}"));
    layout->addWidget(meter);
    bool showingClip = false;
    auto showPeak = [&](int peak) {
        const auto db = peak ? 20 * std::log10(double(peak) / 32768) : -100;
        meter->setValue(std::clamp(qRound(db) + 60, 0, 60));
        const bool clipped = peak >= 32767;
        if (clipped != showingClip) {
            level->setStyleSheet(ui::style(clipped ? "color:@danger;" : ""));
            showingClip = clipped;
        }
        level->setText(peak ? QString("Peak   %1 dBFS").arg(db, 0, 'f', 1) : QString("Peak   −∞ dBFS"));
    };
    showPeak(0);

    auto *status = new QLabel;
    status->setObjectName("status");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setMinimumHeight(status->fontMetrics().height() * 2);
    layout->addWidget(status);
    auto *extend = new QCheckBox;
    extend->setChecked(true);
    extend->hide();
    layout->addWidget(extend);
    auto *transport=new QHBoxLayout;
    auto *countIn=new QSpinBox;
    countIn->setObjectName("recordCountIn");
    countIn->setRange(0,10);
    countIn->setSuffix(" s");
    countIn->setSpecialValueText("Off");
    countIn->setAccessibleName("Count-in before capture");
    penValue(countIn);
    auto *review=new QCheckBox("Review with picture");
    review->setObjectName("reviewPicture");
    review->setChecked(true);
    auto *rehearse=new QPushButton("Rehearse");
    rehearse->setAutoDefault(false);
    rehearse->setToolTip("Play the shot from the insertion frame without recording.");
    transport->addWidget(rehearse);
    transport->addWidget(review);
    transport->addStretch();
    transport->addWidget(new QLabel("Count-in"));
    transport->addWidget(countIn);
    layout->addLayout(transport);
    auto *picture=new QLabel;
    picture->setObjectName("takePicture");
    picture->setAlignment(Qt::AlignCenter);
    picture->setFixedHeight(176);
    picture->setStyleSheet(ui::style("background:@well;border-radius:5px"));
    layout->insertWidget(1,picture);
    auto *frameTitle=new QLabel;
    frameTitle->setAlignment(Qt::AlignCenter);
    layout->insertWidget(2,frameTitle);
    int pictured=-1;
    auto showFrame=[&](qint64 sample){
        const int frame=std::min(doc.length-1,int(((start+sample+1)*doc.fps-1)/SampleRate));
        if (pictured==frame) return;
        pictured=frame;
        picture->setProperty("frame",frame);
        frameTitle->setText(QString("Frame %1 / %2").arg(frame+1).arg(doc.length));
        const auto size=doc.outputSize().scaled({400,176},Qt::KeepAspectRatio).expandedTo({1,1});
        QPixmap image(size*picture->devicePixelRatioF());
        image.setDevicePixelRatio(picture->devicePixelRatioF());
        image.fill(QColor(ui::well));
        QPainter p(&image);
        p.scale(double(size.width())/doc.outputSize().width(),double(size.height())/doc.outputSize().height());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        doc.render(p,frame,true);
        p.end();
        picture->setPixmap(image);
    };
    auto *actions = new QHBoxLayout;
    auto makeButton = [&](const QString &label) {
        auto *button = new QPushButton(label);
        button->setAutoDefault(false);
        actions->addWidget(button);
        return button;
    };
    auto *record = makeButton("Record");
    record->setStyleSheet(ui::style("QPushButton{color:@danger;background:@control;border-radius:5px;padding:5px 14px;}"
                                    "QPushButton:hover{color:@well;background:@danger;}"));
    auto *preview = makeButton("Play");
    auto *discard = makeButton("Discard");
    actions->addStretch();
    auto *cancel = makeButton("Cancel");
    auto *add = makeButton("Add take");
    add->setObjectName("accent");
    layout->addLayout(actions);

    SoundPlayer player;
    QTimer timer;
    QElapsedTimer lastData;
    QElapsedTimer clock;
    bool counting=false,rehearsing=false;
    qint64 transportLength=0;
    int samples = 0, peak = 0, endFrame = 0;
    std::shared_ptr<Take> take;
    QByteArray pcm;
    auto updateAdd = [&] { add->setEnabled(!pcm.isEmpty() && !name->text().trimmed().isEmpty()); };
    auto reset = [&] {
        player.stop();
        timer.stop();
        rehearsing=counting=false;
        rehearse->setText("Rehearse");
        rehearse->setEnabled(true);
        countIn->setEnabled(true);
        review->setEnabled(true);
        record->setEnabled(true);
        preview->setEnabled(true);
        picture->setVisible(review->isChecked());
        frameTitle->setVisible(review->isChecked());
        showFrame(0);
        pcm.clear();
        samples = peak = 0;
        lastData.invalidate();
        status->setText("Choose Record to start the microphone.");
        counter->setText(timeLabel(0));
        showPeak(0);
        extend->hide();
        discard->hide();
        preview->hide();
        inputs->setEnabled(true);
        record->setText("Record");
        record->show();
        updateAdd();
    };
    reset();

    auto finish = [&](QString message) {
        timer.stop();
        pcm = take->finish();
        const auto last = take->poll();
        if (!last.error.isEmpty()) message = last.error;
        peak = std::max(peak, last.peak);
        take.reset();
        mic.stop();
        if (pcm.isEmpty()) {
            reset();
            status->setText(message.isEmpty() ? "No audio captured. Check the input and try again." : message);
            return;
        }
        samples = int(pcm.size() / 2);
        counter->setText(timeLabel(samples));
        showPeak(peak);
        record->hide();
        countIn->setEnabled(true);
        review->setEnabled(true);
        rehearse->setEnabled(true);
        picture->setVisible(review->isChecked());
        frameTitle->setVisible(review->isChecked());
        showFrame(0);
        discard->show();
        preview->setText("Play");
        preview->show();
        if (message.isEmpty())
            message = samples == MaxClipSamples ? "Reached the ten-minute limit." : "Take ready.";
        else message += " You can keep the partial take.";
        endFrame = int(((start + samples) * doc.fps + SampleRate - 1) / SampleRate);
        if (endFrame > doc.length) {
            extend->setText(QString("Extend playback to frame %1").arg(std::min(endFrame, MaxFrames)));
            extend->setVisible(doc.length < MaxFrames);
            if (endFrame > MaxFrames) message += " Audio after the last possible frame will be outside playback.";
        }
        status->setText(message);
        updateAdd();
    };

    auto beginCapture=[&] {
        counting=false;
        take = std::make_shared<Take>();
        inputs->setEnabled(false);
        record->setText("Stop");
        status->setText("Waiting for microphone access…");
        mic.start(inputs->currentData().toString(), take);
        timer.start(25);
    };
    auto stopPlayback=[&]{
        player.stop();
        timer.stop();
        rehearsing=false;
        rehearse->setText("Rehearse");
        preview->setText("Play");
        rehearse->setEnabled(true);
        record->setEnabled(true);
        preview->setEnabled(true);
        review->setEnabled(true);
        picture->setVisible(review->isChecked());
        frameTitle->setVisible(review->isChecked());
        counter->setText(timeLabel(samples));
        showFrame(0);
    };
    QObject::connect(review,&QCheckBox::toggled,&window,[&](bool on){
        picture->setVisible(on);
        frameTitle->setVisible(on);
        if (on) showFrame(0);
    });
    QObject::connect(rehearse,&QPushButton::clicked,&window,[&]{
        if (rehearsing) return stopPlayback();
        transportLength=frameSample(doc.length,doc.fps)-start;
        if (transportLength<=0) return status->setText("Place the playhead inside the shot to rehearse.");
        rehearsing=true;
        record->setEnabled(false);
        preview->setEnabled(false);
        review->setEnabled(false);
        rehearse->setText("Stop rehearsal");
        picture->show();frameTitle->show();
        showFrame(0);
        if (doc.hasSound(true)) player.playRange(doc,doc.fps,start,transportLength,doc.symbols);
        clock.start();timer.start(25);
    });
    QObject::connect(record, &QPushButton::clicked, &window, [&] {
        if (take) return finish({});
        if (counting) return reset();
        rehearse->setEnabled(false);
        countIn->setEnabled(false);
        inputs->setEnabled(false);
        review->setEnabled(false);
        if (!countIn->value()) return beginCapture();
        counting=true;
        record->setText("Stop");
        status->setText("Count-in · Microphone off");
        counter->setText(QString::number(countIn->value()));
        clock.start();timer.start(25);
    });
    QObject::connect(&timer, &QTimer::timeout, &window, [&] {
        if (counting) {
            const int remaining=countIn->value()-int(clock.elapsed()/1000);
            if (remaining<=0) {counter->setText(timeLabel(0));beginCapture();}
            else counter->setText(QString::number(remaining));
            return;
        }
        if (!take) {
            const auto audio = player.positionSamples();
            const auto position=audio>=0 ? audio : clock.elapsed()*SampleRate/1000;
            if (position>=transportLength) return stopPlayback();
            counter->setText(timeLabel(int(position)));
            if (rehearsing || review->isChecked()) showFrame(position);
            return;
        }
        const auto state = take->poll();
        peak = std::max(peak, state.peak);
        if (!state.error.isEmpty() || state.samples == MaxClipSamples) return finish(state.error);
        if (!state.started) return;
        if (!lastData.isValid() || samples != state.samples) lastData.start();
        if (lastData.elapsed() > 4000) return finish("Audio input stopped. Check the microphone connection.");
        samples = state.samples;
        if (review->isChecked()) showFrame(samples);
        showPeak(state.peak);
        counter->setText(timeLabel(samples));
        status->setText("Recording…");
    });
    QObject::connect(preview, &QPushButton::clicked, &window, [&] {
        if (timer.isActive()) return stopPlayback();
        transportLength=samples;
        if (review->isChecked()) showFrame(0);
        player.play(pcm);
        clock.start();
        rehearse->setEnabled(false);
        review->setEnabled(false);
        preview->setText("Stop");
        timer.start(25);
    });
    QObject::connect(name, &QLineEdit::textChanged, &window, updateAdd);
    QObject::connect(discard, &QPushButton::clicked, &window, reset);
    QObject::connect(cancel, &QPushButton::clicked, &window, &QDialog::reject);
    QObject::connect(add, &QPushButton::clicked, &window, [&] {
        auto next = doc;
        next.audio.append({name->text().trimmed(), pcm, start, 0, samples});
        if (extend->isVisible() && extend->isChecked()) next.length = std::min(endFrame, MaxFrames);
        QString error;
        if (!fitsStorage(next, error)) return status->setText(error);
        if (!s.commit(std::move(next), s.target)) return status->setText("Unable to add this take.");
        add->setEnabled(false);
        window.accept();
    });
    const bool accepted = window.exec() == QDialog::Accepted;
    if (take) {
        take->finish();
        mic.stop();
    }
    return accepted;
}
} // namespace recording

bool recordDialog(QWidget *parent, Session &session) {
#ifdef Q_OS_MACOS
    auto microphone = recording::systemMicrophone();
    return recording::dialog(parent, session, *microphone);
#else
    Q_UNUSED(session);
    QMessageBox::information(parent, "Record sound", "Microphone recording is available on macOS.");
    return false;
#endif
}
} // namespace cel
