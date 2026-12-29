#include "capture.h"
#include "session.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
using namespace cel::recording;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

struct FakeMic final : Microphone {
    int starts = 0, stops = 0, enumerations = 0;
    QString requested;
    std::shared_ptr<Take> current;
    QList<Input> inputs() override {
        ++enumerations;
        return {{"external", "USB microphone"}};
    }
    void start(const QString &id, std::shared_ptr<Take> take) override {
        ++starts;
        requested = id;
        current = std::move(take);
    }
    void stop() override { ++stops; }
};

QPushButton *button(QWidget *window, const QString &label) {
    for (auto *button : window->findChildren<QPushButton *>())
        if (button->isVisible() && button->text() == label) return button;
    throw std::runtime_error(label.toStdString());
}

void waitFor(auto ready) {
    QElapsedTimer timer;
    timer.start();
    while (!ready()) {
        CHECK(timer.elapsed() < 3000);
        QApplication::processEvents();
        QThread::msleep(2);
    }
}

bool exercise(Session &s, FakeMic &mic, auto run) {
    std::exception_ptr failure;
    QTimer::singleShot(0, [&] {
        auto *window = QApplication::activeModalWidget();
        try {
            CHECK(window);
            run(window);
        } catch (...) {
            failure = std::current_exception();
            if (window) window->close();
        }
    });
    const bool accepted = recording::dialog(nullptr, s, mic);
    if (failure) std::rethrow_exception(failure);
    return accepted;
}

#ifdef Q_OS_MACOS
// Exercise the actual AVFoundation delegate's conversion without opening a device.
void verifyCoreMedia() {
    QByteArray pcm = QByteArray::fromHex("ff7f01000080");
    CMBlockBufferRef block = nullptr;
    CHECK(CMBlockBufferCreateWithMemoryBlock(nullptr, pcm.data(), pcm.size(), kCFAllocatorNull, nullptr,
                                             0, pcm.size(), 0, &block) == noErr);
    for (int rate : {SampleRate, 48000}) {
        const AudioStreamBasicDescription format{double(rate), kAudioFormatLinearPCM,
            kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
        CMAudioFormatDescriptionRef desc = nullptr;
        CHECK(CMAudioFormatDescriptionCreate(nullptr, &format, 0, nullptr, 0, nullptr, nullptr, &desc) == noErr);
        CMSampleBufferRef sample = nullptr;
        CHECK(CMAudioSampleBufferCreateReadyWithPacketDescriptions(nullptr, block, desc, pcm.size() / 2,
                                                                   kCMTimeZero, nullptr, &sample) == noErr);
        Take take;
        appendAudio(take, sample);
        CFRelease(sample);
        CFRelease(desc);
        if (rate == SampleRate) CHECK(take.poll().peak == 32768 && take.finish() == pcm);
        else CHECK(!take.poll().error.isEmpty() && take.finish().isEmpty());
    }
    CFRelease(block);
}
#endif

void verifyBuffer() {
    Take take;
    CHECK(take.active() && !take.poll().started);
    take.append("\x00\x80\x01\x00", 4);
    CHECK(take.poll().peak == 32768);
    CHECK(take.poll().peak == 0);
    take.fail("Disconnected");
    take.append("\x01\x00", 2);
    CHECK(!take.active() && take.poll().error == "Disconnected");
    CHECK(take.finish() == QByteArray::fromHex("00800100"));
    Take invalid;
    invalid.append("x", 1);
    CHECK(!invalid.active() && invalid.finish().isEmpty());
}

void pictureReview() {
    Session s{Project{Document::create(false,{128,80},24,"Shot",48),{},0},{0,4,0},{},{},{},{}};
    FakeMic mic;
    CHECK(exercise(s,mic,[&](QWidget *w){
        auto *picture=w->findChild<QLabel *>("takePicture");
        auto *count=w->findChild<QSpinBox *>("recordCountIn");
        CHECK(picture && !picture->pixmap().isNull() && count && !count->value());
        button(w,"Rehearse")->click();
        waitFor([&]{return picture->property("frame").toInt()>4;});
        button(w,"Stop rehearsal")->click();
        CHECK(!mic.starts && picture->property("frame").toInt()==4);
        count->setValue(1);
        button(w,"Record")->click();
        CHECK(!mic.starts);
        button(w,"Stop")->click();
        CHECK(!mic.starts && !mic.stops);
        button(w,"Record")->click();
        waitFor([&]{return mic.starts==1;});
        const QByteArray silence(SampleRate,0);
        mic.current->append(silence.constData(),silence.size());
        button(w,"Stop")->click();
        button(w,"Discard")->click();
        CHECK(s.before.isEmpty());
        count->setValue(0);
        button(w,"Record")->click();
        mic.current->append(silence.constData(),silence.size());
        button(w,"Stop")->click();
        button(w,"Play")->click();
        waitFor([&]{return picture->property("frame").toInt()>4;});
        button(w,"Stop")->click();
        CHECK(s.project.doc.audio.isEmpty());
        button(w,"Add take")->click();
    }));
    CHECK(mic.starts==2 && mic.stops==2 && s.before.size()==1 && s.project.doc.audio.size()==1);
    CHECK(s.history(true) && s.project.doc.audio.isEmpty());
}

void verifyDialog() {
    Session s{Project{Document::create(false, {128,80}, 24, "Sound", 8), {}, 0}, {0,7,0}, {}, {}, {}, {}};
    FakeMic mic;
    CHECK(!exercise(s, mic, [&](QWidget *w) {
        CHECK(mic.starts == 0 && mic.enumerations == 0);
        CHECK(!button(w, "Add take")->isEnabled());
        button(w, "Cancel")->click();
    }));
    CHECK(!exercise(s, mic, [&](QWidget *w) {
        button(w, "Record")->click();
        button(w, "Cancel")->click();
    }));
    CHECK(!s.dirty() && mic.starts == 1 && mic.stops == 1);
    auto stale = mic.current;
    const QByteArray pcm(SampleRate, '\x40'); // Half a second at 44.1 kHz.
    CHECK(exercise(s, mic, [&](QWidget *w) {
        auto *inputs = w->findChild<QComboBox *>();
        inputs->showPopup();
        inputs->hidePopup();
        CHECK(inputs->count() == 2 && mic.enumerations == 1);
        inputs->setCurrentIndex(1);
        auto *add = button(w, "Add take");
        auto *status = w->findChild<QLabel *>("status");
        for (const auto failure : {"Permission denied", "No microphone"}) {
            button(w, "Record")->click();
            CHECK(!add->isEnabled() && !inputs->isEnabled() && mic.requested == "external");
            mic.current->fail(failure);
            waitFor([&] { return status->text() == failure; });
            CHECK(!add->isEnabled() && inputs->isEnabled());
        }

        button(w, "Record")->click();
        stale->append("xx", 2);
        CHECK(!stale->active() && !stale->poll().samples);
        mic.current->append(pcm.constData(), pcm.size());
        waitFor([&] { return w->findChild<QProgressBar *>()->value() > 0; });
        CHECK(w->findChild<QLabel *>("elapsed")->text() == "00:00.50");
        CHECK(!add->isEnabled());
        button(w, "Stop")->click();
        CHECK(add->isEnabled() && button(w, "Play"));
        button(w, "Discard")->click();
        CHECK(!add->isEnabled() && s.before.isEmpty());
        button(w, "Record")->click();
        mic.current->append(pcm.constData(), pcm.size());
        mic.current->fail("Input disconnected");
        waitFor([&] { return status->text().startsWith("Input disconnected"); });
        CHECK(status->text().contains("partial take"));
        auto *name = w->findChild<QLineEdit *>();
        name->setText("    ");
        CHECK(!add->isEnabled());
        name->setText("  Dialogue  ");
        CHECK(add->isEnabled() && w->findChild<QCheckBox *>()->isChecked());
        CHECK(!s.dirty() && s.project.doc.audio.isEmpty());
        add->click();
        add->click();
    }));
    CHECK(mic.starts == mic.stops && s.before.size() == 1 && s.dirty());
    const auto &doc = s.project.doc;
    CHECK(doc.audio.size() == 1 && doc.length == 19 && s.target.frame == 7);
    const auto clip = doc.audio.first();
    CHECK(clip.name == "Dialogue" && clip.pcm == pcm && clip.count == SampleRate/2);
    CHECK(clip.start == frameSample(7, 24) && clip.offset == 0 && doc.valid());
    CHECK(s.history(true) && doc.length == 8 && doc.audio.isEmpty() && !s.dirty());
    CHECK(s.history(false) && doc.audio.first() == clip && doc.length == 19);

    // A recorded source must survive embedding and saving in the host project.
    Project host{Document::create(false, {128,80}, 24), {}, 0};
    host.doc.symbols.append({"voice", doc, doc.size, doc.fps});
    QTemporaryDir folder;
    QString error;
    CHECK(folder.isValid() && save(folder.path(), host, error));
    auto reopened = load(folder.path(), error);
    CHECK(reopened && reopened->doc.symbol("voice") && reopened->doc.symbol("voice")->scene.audio == doc.audio);
    CHECK(exercise(s, mic, [&](QWidget *w) {
        button(w, "Record")->click();
        const QByteArray oversized(MaxClipSamples * 2 + 128, 1);
        mic.current->append(oversized.constData(), oversized.size());
        CHECK(!mic.current->active());
        auto *add = button(w, "Add take");
        waitFor([&] { return add->isEnabled(); });
        CHECK(w->findChild<QLabel *>("elapsed")->text() == "10:00.00");
        w->findChild<QCheckBox *>()->setChecked(false);
        add->click();
    }));
    CHECK(doc.audio.size() == 2 && doc.length == 19 && doc.audio.last().count == MaxClipSamples);
    CHECK(doc.audio.last().pcm.size() == MaxClipSamples * 2 && doc.valid());
    const auto version = s.version;
    CHECK(!exercise(s, mic, [&](QWidget *w) {
        button(w, "Record")->click();
        mic.current->append(pcm.constData(), pcm.size());
        w->close();
    }));
    CHECK(!mic.current->active() && mic.stops == mic.starts && s.version == version && doc.audio.size() == 2);
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
#ifdef Q_OS_MACOS
        verifyCoreMedia();
#endif
        verifyBuffer();
        pictureReview();
        verifyDialog();
        std::cout << "Recording workflow passed with injected audio.\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
