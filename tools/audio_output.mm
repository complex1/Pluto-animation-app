// clang++ -std=c++20 -O2 -fobjc-arc tools/audio_output.mm -framework CoreAudio -framework Foundation -o /tmp/cel-audio
#import <CoreAudio/CoreAudio.h>
#import <Foundation/Foundation.h>
#include <mach/mach_time.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

static void check(OSStatus error, const char *operation) {
    if (error != noErr) {
        std::fprintf(stderr, "%s failed (OSStatus %d)\n", operation, int(error));
        std::exit(1);
    }
}

template<typename T>
static T readProperty(AudioObjectID object, AudioObjectPropertySelector selector,
                      AudioObjectPropertyScope scope = kAudioObjectPropertyScopeGlobal) {
    AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
    T value{};
    UInt32 length = sizeof(value);
    check(AudioObjectGetPropertyData(object, &address, 0, nullptr, &length, &value), "Read audio property");
    return value;
}

struct Timing {
    UInt64 entry;
    UInt64 handoff;
};

struct Run {
    std::array<Timing, 256> timestamps{};
    std::atomic<unsigned> count{0};
};

static OSStatus silence(AudioObjectID, const AudioTimeStamp *, const AudioBufferList *,
                        const AudioTimeStamp *, AudioBufferList *output,
                        const AudioTimeStamp *presentation, void *context) {
    const auto entry = mach_absolute_time();
    // HAL supplies zeroed output buffers. Leave the silent samples untouched.
    auto &run = *static_cast<Run *>(context);
    const unsigned i = run.count.load(std::memory_order_relaxed);
    if (i < run.timestamps.size()) {
        const bool valid = output->mNumberBuffers && output->mBuffers[0].mData &&
                           (presentation->mFlags & kAudioTimeStampHostTimeValid);
        run.timestamps[i] = {entry, valid ? presentation->mHostTime : 0};
        run.count.store(i + 1, std::memory_order_release);
    }
    return noErr;
}

static NSDictionary *stats(std::vector<double> &values) {
    std::sort(values.begin(), values.end());
    const auto percentile = [&](double fraction) {
        return values[std::size_t(std::ceil(fraction * values.size())) - 1];
    };
    return @{@"n": @(values.size()), @"min": @(values.front()), @"p50": @(percentile(0.5)),
             @"p95": @(percentile(0.95)), @"max": @(values.back())};
}

int main() {
    @autoreleasepool {
        const auto defaultOutput = [] {
            return readProperty<AudioDeviceID>(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice);
        };
        const auto device = defaultOutput();
        if (device == kAudioObjectUnknown) {
            std::fprintf(stderr, "No default audio output\n");
            return 1;
        }
        AudioObjectPropertyAddress inputs{kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput,
                                          kAudioObjectPropertyElementMain};
        UInt32 inputBytes = 0;
        check(AudioObjectGetPropertyDataSize(device, &inputs, 0, nullptr, &inputBytes), "Check output-only device");
        if (inputBytes) {
            std::fprintf(stderr, "This probe requires an output-only device\n");
            return 1;
        }

        NSString *name = CFBridgingRelease(readProperty<CFStringRef>(device, kAudioObjectPropertyName));
        const auto rate = readProperty<Float64>(device, kAudioDevicePropertyNominalSampleRate);
        const auto frames = readProperty<UInt32>(device, kAudioDevicePropertyBufferFrameSize);
        const auto scope = kAudioObjectPropertyScopeOutput;
        const auto safety = readProperty<UInt32>(device, kAudioDevicePropertySafetyOffset, scope);
        const auto latency = readProperty<UInt32>(device, kAudioDevicePropertyLatency, scope);
        Run run;
        AudioDeviceIOProcID callback = nullptr;
        check(AudioDeviceCreateIOProcID(device, silence, &run, &callback), "Register output callback");
        const auto started = AudioDeviceStart(device, callback);
        if (started != noErr) {
            AudioDeviceDestroyIOProcID(device, callback);
            check(started, "Start output");
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (run.count.load(std::memory_order_acquire) < run.timestamps.size() &&
               std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const auto stopped = AudioDeviceStop(device, callback);
        check(AudioDeviceDestroyIOProcID(device, callback), "Release output callback");
        check(stopped, "Stop output");
        if (run.count.load() != run.timestamps.size() || device != defaultOutput() ||
            rate != readProperty<Float64>(device, kAudioDevicePropertyNominalSampleRate) ||
            frames != readProperty<UInt32>(device, kAudioDevicePropertyBufferFrameSize)) {
            std::fprintf(stderr, "Incomplete sample or changed output configuration\n");
            return 1;
        }

        mach_timebase_info_data_t clock{};
        check(mach_timebase_info(&clock), "Read clock timebase");
        const double tickMs = double(clock.numer) / clock.denom / 1e6;
        std::vector<double> lead, spacing;
        UInt64 previous = 0;
        for (const auto [entry, handoff] : run.timestamps) {
            if (!handoff || handoff <= previous) {
                std::fprintf(stderr, "Missing or non-increasing hardware timestamps\n");
                return 1;
            }
            lead.push_back((SInt64(handoff) - SInt64(entry)) * tickMs);
            if (previous) spacing.push_back((handoff - previous) * tickMs);
            previous = handoff;
        }
        NSDictionary *report = @{
            @"output": name, @"sampleRate": @(rate), @"bufferFrames": @(frames),
            @"safetyFrames": @(safety), @"deviceLatencyFrames": @(latency),
            @"source": @"Core Audio HAL silent output, first frame of each buffer",
            @"callbackEntryToScheduledHardwareHandoffMs": stats(lead),
            @"scheduledHandoffSpacingMs": stats(spacing),
            @"acousticLatencyMeasured": @NO
        };
        NSData *json = [NSJSONSerialization dataWithJSONObject:report
            options:NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys error:nil];
        if (!json || std::fwrite(json.bytes, 1, json.length, stdout) != json.length) return 1;
        std::putchar('\n');
    }
}
