<!-- Generated from website/data by node tools/handbook.cjs -->

# Audio lessons

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Sync a sound to a frame](#sync-a-sound-to-a-frame) · Beginner · 8 min
- [Duck music beneath chimes](#duck-music-beneath-chimes) · Intermediate · 13 min

Extract your practice ZIP. In Pluto, use **Home → Projects → Import copy…** to select the whole `.celproj` folder. Choose a name and destination for your practice copy.

## Sync a sound to a frame

Record or import a short sound for a balloon’s dip, place it on the timeline and check the sync one frame at a time.

**Beginner** · 8 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/add-audio)

Practice with [Night drift](https://complex1.github.io/Pluto-animation-app/#/projects/night-drift) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/night-drift.zip) · [Repository copy](../../website/media/projects/night-drift.zip)

> Recording in Pluto is available on macOS. On Windows and Linux, record separately and choose **Sound → Import sound**. See [media setup](../SETUP.md#media-support).

![Pluto editor · Sync a sound to a frame](../../website/media/ui/docs/p3.5/record.webp)

### 1. Pick the visual cue

Open Night drift, a silent three-second scene at 12 fps. Watch the balloon descend, then pause on frame 25. That frame begins exactly two seconds into the shot. Use the change of direction as the cue for a short bell or a spoken “pop.”

![Pluto editor · Pick the visual cue](../../website/media/ui/docs/p3/CelStudio_P3.webp)

### 2. Option A · Record a take

Choose Sound → Record voice. Select your microphone and name the take Pop. Press Record, allow microphone access if prompted and make a short sound. Click Stop, review with Play and choose Add take. The clip starts at your original playhead.

### 3. Option B · Import a file

If you already have the sound, skip recording and choose Sound → Import sound on frame 25. Pick a short WAV, AIFF or MP3. File import requires FFmpeg. Use one take for this exercise so two clips do not play on top of each other.

### 4. Align the attack

Choose Sound → Edit sound and select your clip. Confirm Timeline start is 2 seconds. If the recording starts with silence, increase Source offset a little at a time. Use Preview clip to check the start and Apply to commit.

### 5. Check against the picture

Enable Sound → Scrub audio and drag across the waveform near frame 25. The first clear sound should coincide with the low point of the balloon. Press Space from frame 1 to hear it in motion. Save your practice copy.

> [!TIP]
> Frame 1 starts at zero seconds. To convert a frame number to clip time, subtract one and divide by the project frame rate. The recording panel shown here uses the Airtime example.

**Tool guides** · [Import and mix audio](../handbook/media-export.md#import-and-mix-audio) · [Record a voice take](../handbook/media-export.md#record-a-voice-take)

[Back to chapter contents](#in-this-chapter)

## Duck music beneath chimes

Find a radio jingle inside Pip’s symbol and shape the music around it. The same technique helps dialogue stand out.

**Intermediate** · 13 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/mix-dialogue)

Practice with [Airtime](https://complex1.github.io/Pluto-animation-app/#/projects/airtime) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/airtime.zip) · [Repository copy](../../website/media/projects/airtime.zip)

![Pluto editor · Duck music beneath chimes](../../website/media/ui/docs/p3.5/sound.webp)

### 1. Listen for three melodies

Open Airtime and play the eight-second radio show. The chimes start on frames 15, 67 and 127. Scrub the waveform near frame 15. Listen for the music dropping just before the first note.

![Pluto editor · Listen for three melodies](../../website/media/ui/docs/p3.5/CelStudio_P3.5.webp)

### 2. Find the chimes

Select Pip · Dialogue and press U. Choose Sound → Edit sound. The three clips inside this symbol are Welcome, Call sign and Wish. Click Cancel, then choose Apply and return to go back to the main scene.

### 3. Inspect the music curve

In the main scene choose Sound → Edit sound and select Moonbeam · Station ident. Preview clip isolates the music. The first dip has a pair of low points around 0.58 and 2.21 seconds. The graph uses seconds measured from the start of this clip.

### 4. Remix the first phrase

Drag each of those two low dots vertically from about −14 dB to −10 dB. Leave the outer dots around −2 dB. Listen with Preview clip. To add a control point between the low dots, enter 1.40 seconds and −12 dB, then choose Set key.

### 5. Compare the full mix

Click Apply and play from frame 1. Compare the first melody with the second. If the last notes get lost under the louder music, return to Edit sound and lower the first dip again. Save your preferred mix using Save as.

> [!TIP]
> A clip with volume keys follows its graph. The Base gain control applies when there are no keys. Each fade replaces keys inside its edge duration.

**Tool guides** · [Import and mix audio](../handbook/media-export.md#import-and-mix-audio) · [Reusable symbols](../handbook/motion.md#reusable-symbols)

[Back to chapter contents](#in-this-chapter)
