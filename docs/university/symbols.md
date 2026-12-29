<!-- Generated from website/data by node tools/handbook.cjs -->

# Symbols lessons

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Turn one fish into a school](#turn-one-fish-into-a-school) · Beginner · 11 min
- [Time a blink inside a walk cycle](#time-a-blink-inside-a-walk-cycle) · Intermediate · 13 min

Extract your practice ZIP. In Pluto, use **Home → Projects → Import copy…** to select the whole `.celproj` folder. Choose a name and destination for your practice copy.

## Turn one fish into a school

Place a linked fish, change its playback and make a single spot appear on every copy of the shared drawing.

**Beginner** · 11 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/reusable-symbols)

Practice with [Tidal lights](https://complex1.github.io/Pluto-animation-app/#/projects/tidal-lights) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/tidal-lights.zip) · [Repository copy](../../website/media/projects/tidal-lights.zip)

![Pluto editor · Turn one fish into a school](../../website/media/ui/docs/p3.1/CelStudio_P3.1.webp)

### 1. Find the shared source

Open Tidal lights and pause at frame 18. Select Sunfin · Lead. Press U to enter the source. Its eight frames animate the fins while the longer swim is handled by each placement in the scene.

![Pluto editor · Find the shared source](../../website/media/ui/docs/p3.1/source.webp)

### 2. Mark one pose

On a drawing in Fin cycle, press B and add a small contrasting spot. Click Apply and return. Play the scene and watch for the spot on the other fish as each reaches that pose. Undo once in the main scene to remove the mark.

### 3. Place a sixth fish

Go to frame 1. Press Cmd+L on Mac or Ctrl+L on Windows to open the symbol library. Select Sunfin and insert it. Open Motion if needed and move the new fish into an empty part of the water.

![Pluto editor · Place a sixth fish](../../website/media/ui/docs/p3.1/timeline.webp)

### 4. Vary the playback

With that placement selected, press Shift+U. Choose Loop and give it a different starting pose. Play the scene. The new fish now cycles its fins at a different phase. To draw a unique marking on only this fish, use Symbols → Make independent before editing it with U.

### 5. Make your own source

Try the same workflow with your own artwork. Select a drawing track or group, press Shift+B and name the new symbol. Insert a linked copy from the library. Edit the source once and check both placements after you return.

> [!TIP]
> Keep a character’s repeating action inside the symbol. Put its travel across the scene on the placement so each copy can take a different route.

**Tool guides** · [Reusable symbols](../handbook/motion.md#reusable-symbols) · [Bézier motion paths](../handbook/motion.md#bézier-motion-paths)

[Back to chapter contents](#in-this-chapter)

## Time a blink inside a walk cycle

Enter a character’s nested head symbol and cue an extra blink while the boots continue their own repeating cycle.

**Intermediate** · 13 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/nested-symbols)

Practice with [Stroll](https://complex1.github.io/Pluto-animation-app/#/projects/stroll) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/stroll.zip) · [Repository copy](../../website/media/projects/stroll.zip)

![Pluto editor · Time a blink inside a walk cycle](../../website/media/ui/docs/p3.4/nested.webp)

### 1. Enter the character

Open Stroll at frame 96. Select June · Walk and press U. Inside the walk, select June · Head and press U again. The breadcrumb bar shows how far you have stepped into the character.

### 2. Read the face poses

Select Eyes · Poses and press P. The picker contains Look, Blink and Joy. Go to frame 18 in the head timeline and step forward to see the four-frame blink. Compare the eyelids to the movement of the head.

### 3. Place a second blink

In the head timeline go to frame 96, between the Look cue at frame 74 and Joy at frame 114. Click Blink. Go to frame 100 and click Look to reopen the eyes after the four-frame blink. Scrub through both cues.

### 4. Check the walk clock

Click June · Walk in the breadcrumb bar to apply the head edit and go up one level. In the drawing timeline double-click Steps · 24 frames. The step group repeats its source poses. Close the settings and compare Right · Boot on frames 1 and 25.

![Pluto editor · Check the walk clock](../../website/media/ui/docs/p3.4/group.webp)

### 5. Review the performance

Click the scene name to return to the full shot. Play through the new blink. The eyes should close once at the chosen cue while the feet continue their regular steps. Save the result under a fresh name.

![Pluto editor · Review the performance](../../website/media/ui/docs/p3.4/motion.webp)

> [!TIP]
> Context shows a frozen view of the surroundings from the frame where you entered. Return to the scene to judge moving elements together.

**Tool guides** · [Reusable symbols](../handbook/motion.md#reusable-symbols) · [Pose picker and markers](../handbook/motion.md#pose-picker-and-markers) · [Group playback](../handbook/motion.md#group-playback)

[Back to chapter contents](#in-this-chapter)
