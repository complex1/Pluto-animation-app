<!-- Generated from website/data by node tools/handbook.cjs -->

# Rigging lessons

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Draw a two-bone arm rig](#draw-a-two-bone-arm-rig) · Beginner · 14 min
- [Bind a soft sleeve and a rigid hand](#bind-a-soft-sleeve-and-a-rigid-hand) · Intermediate · 12 min
- [Plant a foot with inverse kinematics](#plant-a-foot-with-inverse-kinematics) · Intermediate · 15 min
- [Send a ripple down a scarf](#send-a-ripple-down-a-scarf) · Advanced · 16 min

Extract your practice ZIP. In Pluto, use **Home → Projects → Import copy…** to select the whole `.celproj` folder. Choose a name and destination for your practice copy.

## Draw a two-bone arm rig

Draw a sleeve, join a shoulder to a wrist and turn the elbow into a working hinge. Then pose the arm at two points in time.

**Beginner** · 14 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/draw-bones)

Practice with [Stride](https://complex1.github.io/Pluto-animation-app/#/projects/stride) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/stride.zip) · [Repository copy](../../website/media/projects/stride.zip)

![Pluto editor · Draw a two-bone arm rig](../../website/media/ui/docs/p7.2/setup.webp)

### 1. Study a working skeleton

Open Stride and select Mira · Rig. Press W to show Animate. Select Near upper arm, then Near forearm in the bone list. Notice the shared elbow. Switch to Setup to see how the bones line up with the original artwork.

### 2. Sketch your own sleeve

Choose File → New project for a separate arm study. Keep the default 12 fps. On frame 1, choose Graphics → New vector layer, press B and draw a thick line from shoulder to elbow, then from elbow to wrist. Give the elbow a small bend so its direction is visible.

### 3. Create the first bone

With the vector layer still selected, choose Rig → Set up bones. Drag from the center of the shoulder to the elbow, then release. A bone starts at the shoulder joint and ends at the elbow tip.

### 4. Connect the forearm

Start your next drag directly on that tip and pull to the wrist. Press Return to finish the chain. Name the first bone Upper arm and the second Forearm. Select Forearm and verify that its Parent is Upper arm. Drag the elbow in Setup to check that both bones meet.

### 5. Pose the bend

Click Animate. On frame 7 drag the middle of Forearm around the elbow. Pluto records the rotation at frame 7 and anchors the starting pose. Move to frame 13 and swing the forearm partway back. Watch the diamonds appear on the timeline.

![Pluto editor · Pose the bend](../../website/media/ui/docs/p7.2/rig.webp)

### 6. Review the hinge

Play frames 1–13 with Space. The shoulder should stay in place while the wrist sweeps an arc. If the whole arm moves, check which bone is selected and grab its shaft away from the joint. Save this study for the IK exercise.

> [!TIP]
> Setup defines how a skeleton fits its artwork. Animate records changes over time. Switch back to Setup only when you want to change the underlying rig.

**Tool guides** · [Bone setup](../handbook/rigging.md#bone-setup) · [Animate bones](../handbook/rigging.md#animate-bones)

[Back to chapter contents](#in-this-chapter)

## Bind a soft sleeve and a rigid hand

Assign two arm bones to fabric and one to a hand so the elbow flexes while the fingers keep their shape.

**Intermediate** · 12 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/bind-artwork)

Practice with [Stride](https://complex1.github.io/Pluto-animation-app/#/projects/stride) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/stride.zip) · [Repository copy](../../website/media/projects/stride.zip)

![Pluto editor · Bind a soft sleeve and a rigid hand](../../website/media/ui/docs/p7.2/bind.webp)

### 1. Find the near arm

Open a practice copy of Stride at frame 72. Expand Mira · Rig in Layers and select Near · Sleeve. Choose Rig → Bind artwork. Check that the artwork selector names the sleeve.

### 2. See what rigid binding does

Choose Rigid in the binding menu. Scrub the next few steps while watching the elbow. The sleeve now follows its strongest bone as one piece. Look for the point where its outline pulls away from the wrist.

### 3. Share the bend

Choose Smooth vectors. In Bone influences, leave only Near upper arm and Near forearm checked. This lets both bones influence the sleeve and keeps each curve handle moving with its anchor. Scrub through the bend again.

### 4. Attach the hand

Choose Near · Hand in the artwork menu. Select Near forearm in the bone list, choose Rigid and click Only selected. Check that Near forearm is the sole influence. The entire hand should now turn around the elbow along with that bone.

### 5. Test the seam

Switch to Animate and watch the wrist in a short playback loop. Check that the sleeve meets the hand on both the forward swing and the backswing. If it separates, verify the sleeve’s two influences and the hand’s single influence.

![Pluto editor · Test the seam](../../website/media/ui/docs/p7.2/rig.webp)

> [!TIP]
> An empty influence list allows all bones to contribute. Choose Off when a layer should stay outside the skeleton’s movement.

**Tool guides** · [Bone setup](../handbook/rigging.md#bone-setup) · [Bind artwork](../handbook/rigging.md#bind-artwork)

[Back to chapter contents](#in-this-chapter)

## Plant a foot with inverse kinematics

Pin an ankle to the bridge, lower the hips and shape the next step by moving one target instead of rotating each joint.

**Intermediate** · 15 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/inverse-kinematics)

Practice with [Stride](https://complex1.github.io/Pluto-animation-app/#/projects/stride) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/stride.zip) · [Repository copy](../../website/media/projects/stride.zip)

![Pluto editor · Plant a foot with inverse kinematics](../../website/media/ui/docs/p8.4/ik.webp)

### 1. Locate the foot controls

In Stride select Mira · Rig and go to frame 72, where the boots meet the planks. Press Shift+J. Select Near shin in the bone list and locate its pink ring at the ankle.

### 2. Read the chain

Choose Setup → IK. Near shin already has Pin tip with IK enabled. Verify that Bones is 2 and Stretch is 100%. The ankle target controls the shin and thigh. The boot keeps its own rotation.

### 3. Try the same setup on a new chain

To create this control from scratch on your arm study, select Forearm in Setup → IK. Enable Pin tip with IK and set Bones to 2. A ring appears at the wrist. Use Reverse bend if the elbow folds the wrong way. Return to the Stride copy for the walk.

### 4. Lower the hips

In Animate choose Joint, select Hips and Shift-drag the joint a small distance downward. The knees bend while the pink ankle targets stay planted. Scrub a few frames, then undo that test so the original hip rhythm returns.

![Pluto editor · Lower the hips](../../website/media/ui/docs/p7.2/rig.webp)

### 5. Lead with the ankle

On frame 72 choose IK and Near shin again. Drag the pink ring slightly upward and forward and release to record a target key. Scrub through the nearby frames. If the drawer reports remaining distance, bring the ring closer to the hip until the leg can reach it.

![Pluto editor · Lead with the ankle](../../website/media/ui/docs/p7.2/ik.webp)

### 6. Check the contact

Play the step once with Space, then pause and inspect each contact frame. The foot should lift only during the swing. Undo the test lift if you want to preserve the original plant.

> [!TIP]
> If both chains reach the hips, give the planted leg Priority 1. Scrub the shot to check the shared joints. Pinning an ancestor gives that pin control of its own tip.

**Tool guides** · [Inverse kinematics](../handbook/rigging.md#inverse-kinematics) · [Animate bones](../handbook/rigging.md#animate-bones)

[Back to chapter contents](#in-this-chapter)

## Send a ripple down a scarf

Shape a cloth wave with mesh vertices, protect the collar and let the loose end follow a few frames behind.

**Advanced** · 16 min · [Follow online](https://complex1.github.io/Pluto-animation-app/#/university/mesh-deformation)

Practice with [Stride](https://complex1.github.io/Pluto-animation-app/#/projects/stride) · [Project ZIP](https://complex1.github.io/Pluto-animation-app/media/projects/stride.zip) · [Repository copy](../../website/media/projects/stride.zip)

![Pluto editor · Send a ripple down a scarf](../../website/media/ui/docs/p7.2/mesh.webp)

### 1. Open the scarf mesh

Open Stride at frame 72. Select Scarf · Mesh inside Mira · Rig and choose Rig → Mesh deformation. Switch to Setup to see the triangular grid that carries the scarf.

### 2. Check coverage

Click Check coverage. Red patches indicate source pixels outside the mesh. Stride already has a fitted grid and animated vertices, so keep this grid. On fresh artwork, start with Artwork bounds and Create mesh, then check coverage before animating.

### 3. Protect the knot

Switch to Animate and choose Move. Click one point and Shift-click the points nearest the collar to select them. Click the lock icon to protect those points from Push. Leave the middle and loose end free.

### 4. Lift the middle

Choose Push. Set the radius wide enough to include a few adjacent points and drag the middle of the scarf gently upward. Release to key that deformation. A broad, short pull gives a smoother curve than a hard tug on one point.

### 5. Let the tip follow

Advance three frames to frame 75. Make the radius smaller and lift the forked tip in the same direction. Scrub from frame 69 to 81. The change in direction should reach the tip after it reaches the middle.

### 6. Polish the silhouette

Switch to Move and select a vertex where the curve looks sharp. Nudge it with the arrow keys. Check the scarf at playback speed and look for any gap near the collar.

![Pluto editor · Polish the silhouette](../../website/media/ui/docs/p7.2/compact-mesh.webp)

> [!TIP]
> Try Replace grid with a slightly denser grid. Compare the original keyed points with the interpolated motion of new vertices. If the new grid exceeds the key budget, reduce its density.

**Tool guides** · [Mesh deformation](../handbook/rigging.md#mesh-deformation) · [Motion and keyframes](../handbook/motion.md#motion-and-keyframes)

[Back to chapter contents](#in-this-chapter)
