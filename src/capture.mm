#import <AVFoundation/AVFoundation.h>
#include "capture.h"
#include "model.h"

using cel::recording::Take;

// AVFoundation configures the hardware on a serial queue. A separate
// delegate queue keeps sample delivery independent of start/stopRunning.
@interface CelAudioCapture : NSObject <AVCaptureAudioDataOutputSampleBufferDelegate> {
@public
    std::shared_ptr<Take> take;
    dispatch_queue_t queue;
    AVCaptureSession *session;
}
- (void)openInput:(NSString *)identifier;
@end

@implementation CelAudioCapture
- (void)openInput:(NSString *)identifier {
    if (!take->active()) return;
    AVCaptureDevice *device = identifier.length ? [AVCaptureDevice deviceWithUniqueID:identifier]
                                               : [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeAudio];
    if (!device || !device.connected || ![device hasMediaType:AVMediaTypeAudio]) {
        take->fail("Microphone unavailable. Connect a microphone or choose another input.");
        return;
    }
    NSError *error = nil;
    AVCaptureDeviceInput *input = [AVCaptureDeviceInput deviceInputWithDevice:device error:&error];
    session = [AVCaptureSession new];
    if (!input || ![session canAddInput:input]) {
        take->fail(error ? QString::fromNSString(error.localizedDescription) : QString("Cannot open this microphone."));
        return;
    }
    [session addInput:input];
    AVCaptureAudioDataOutput *output = [AVCaptureAudioDataOutput new];
    if (![session canAddOutput:output]) {
        take->fail("Cannot connect this microphone. Try another input.");
        return;
    }
    [session addOutput:output];
    output.audioSettings = @{AVFormatIDKey: @(kAudioFormatLinearPCM),
                             AVSampleRateKey: @(cel::SampleRate), AVNumberOfChannelsKey: @1,
                             AVLinearPCMBitDepthKey: @16, AVLinearPCMIsFloatKey: @NO,
                             AVLinearPCMIsBigEndianKey: @NO, AVLinearPCMIsNonInterleaved: @NO};
    [output setSampleBufferDelegate:self queue:dispatch_queue_create("cel.audio.samples", DISPATCH_QUEUE_SERIAL)];
    if (!take->active()) return;
    [session startRunning];
    if (session.running) take->started();
    else take->fail("Could not start recording. Check the microphone and try again.");
}

- (void)captureOutput:(AVCaptureOutput *)output didOutputSampleBuffer:(CMSampleBufferRef)sample
       fromConnection:(AVCaptureConnection *)connection {
    cel::recording::appendAudio(*take, sample);
}
@end

namespace cel::recording {
void appendAudio(Take &take, CMSampleBufferRef sample) {
    if (!take.active()) return;
    const auto format = CMSampleBufferGetFormatDescription(sample);
    const auto *asbd = format ? CMAudioFormatDescriptionGetStreamBasicDescription(format) : nullptr;
    if (!asbd || asbd->mFormatID != kAudioFormatLinearPCM || asbd->mSampleRate != cel::SampleRate ||
        asbd->mChannelsPerFrame != 1 || asbd->mBitsPerChannel != 16 || asbd->mBytesPerFrame != 2 ||
        !(asbd->mFormatFlags & kAudioFormatFlagIsSignedInteger) ||
        (asbd->mFormatFlags & (kAudioFormatFlagIsBigEndian | kAudioFormatFlagIsFloat))) {
        take.fail("Cannot record 44.1 kHz mono audio with this input.");
        return;
    }
    const auto block = CMSampleBufferGetDataBuffer(sample);
    const size_t bytes = block ? CMBlockBufferGetDataLength(block) : 0;
    if (!bytes || bytes > 2 * MaxClipSamples || bytes % 2 || CMSampleBufferGetNumSamples(sample) != qint64(bytes / 2)) {
        take.fail("The microphone returned an invalid audio buffer.");
        return;
    }
    char *data = nullptr;
    size_t contiguous = 0;
    if (CMBlockBufferGetDataPointer(block, 0, &contiguous, nullptr, &data) == noErr && contiguous == bytes) {
        take.append(data, int(bytes));
    } else {
        QByteArray copy(qsizetype(bytes), Qt::Uninitialized);
        if (CMBlockBufferCopyDataBytes(block, 0, bytes, copy.data()) == noErr)
            take.append(copy.constData(), int(bytes));
        else take.fail("The microphone could not deliver audio.");
    }
}

namespace {
class MacMicrophone final : public Microphone {
    CelAudioCapture *capture = nil;
    dispatch_queue_t queue = dispatch_queue_create("cel.audio.session", DISPATCH_QUEUE_SERIAL);

public:
    ~MacMicrophone() override { stop(); }

    QList<Input> inputs() override {
#if __MAC_OS_X_VERSION_MIN_REQUIRED >= 140000
        auto *types = @[AVCaptureDeviceTypeMicrophone, AVCaptureDeviceTypeExternal];
#else
        auto *types = @[AVCaptureDeviceTypeBuiltInMicrophone, AVCaptureDeviceTypeExternalUnknown];
#endif
        const auto discovery = [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes:types
            mediaType:AVMediaTypeAudio position:AVCaptureDevicePositionUnspecified];
        QList<Input> result;
        for (AVCaptureDevice *input in discovery.devices)
            result.append({QString::fromNSString(input.uniqueID), QString::fromNSString(input.localizedName)});
        return result;
    }

    void start(const QString &id, std::shared_ptr<Take> take) override {
        if (![NSBundle.mainBundle objectForInfoDictionaryKey:@"NSMicrophoneUsageDescription"]) {
            take->fail("Open the Pluto app bundle to record audio.");
            return;
        }
        auto *current = [CelAudioCapture new];
        capture = current;
        current->take = take;
        current->queue = queue;
        auto *identifier = id.toNSString();
        // Invoked only by the Record button. Never request permission on
        // launch, device discovery, or when opening a recording dialog.
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted) {
            if (!granted) {
                take->fail("Allow Pluto in System Settings → Privacy & Security → Microphone, then try again.");
                return;
            }
            dispatch_async(current->queue, ^{
                @autoreleasepool {
                    @try {
                        [current openInput:identifier];
                    } @catch (NSException *exception) {
                        take->fail(QString::fromNSString(exception.reason));
                    }
                }
            });
        }];
    }

    void stop() override {
        auto *current = capture;
        capture = nil;
        if (!current) return;
        dispatch_async(queue, ^{
            [current->session stopRunning];
            current->session = nil;
        });
    }
};
}

std::unique_ptr<Microphone> systemMicrophone() {
    return std::make_unique<MacMicrophone>();
}
} // namespace cel::recording
