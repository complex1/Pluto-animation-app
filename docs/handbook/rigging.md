<!-- Generated from website/data by node tools/handbook.cjs -->

# Rigging

[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)

## In this chapter

- [Bone setup](#bone-setup)
- [Bind artwork](#bind-artwork)
- [Animate bones](#animate-bones)
- [Inverse kinematics](#inverse-kinematics)
- [Mesh deformation](#mesh-deformation)

## Bone setup

Build a joint hierarchy in a character’s resting pose and set the range of each joint.

Shortcut `⌘ + ⌥ + B / Ctrl + Alt + B` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/bones)

![Pluto editor · Bone setup](../../website/media/ui/docs/p7.2/setup.webp)

### Build the chain

Select a drawing, graphic or group of separate character parts. Open the Bones drawer and choose Setup. This mode defines the rest pose without adding animation keys. Use Extend by the tip to continue a chain, Finish to adjust the joint or New root to start an independent chain.

1. Drag from shoulder to elbow. Start the next bone near the elbow tip and drag to the wrist. The joined ends form a chain.
2. Press Return to finish, then drag joints into place. Choose Root to begin another chain. Name the bones and check their parent links.

### Limit motion

Select a bone and set its angle limits. Independent rotation lets the joint follow its parent’s pivot while keeping its own orientation.

1. Give elbows and knees a slight bend to establish their preferred direction. Bind artwork to the bones and switch to Animate to test.
2. Use Shift+W to show or hide the overlay. Rig → Edit rest artwork lets you paint the undeformed source. Toggle it off to review the pose.

> [!TIP]
> Place shoulders, elbows and knees over the intended centers of rotation. Small pivot errors are easiest to spot when you test an extreme bend.

**Practice** · [Draw a two-bone arm rig](../university/rigging.md#draw-a-two-bone-arm-rig) · [Bind a soft sleeve and a rigid hand](../university/rigging.md#bind-a-soft-sleeve-and-a-rigid-hand)

[Back to chapter contents](#in-this-chapter)

## Bind artwork

Control which bones influence each layer and how the surface bends at a joint.

Shortcut `⌘ + ⌥ + J / Ctrl + Alt + J` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/binding)

![Pluto editor · Bind artwork](../../website/media/ui/docs/p7.2/bind.webp)

### Assign influences

Select a part within a rig. Open Rig → Bind artwork. Automatic weights depend on distance, radius and the influence weight of each bone.

1. Choose Selected bones and check the influences for that part. All bones removes the restriction. Off excludes the part from animation. Removing the last bone requires an explicit choice.
2. Reduce an unwanted influence or set its weight to zero. Scrub through a bend to inspect the result.

### Choose a binding method

Rigid follows the strongest bone. Smooth vectors moves each point and its two Bézier handles together. Local weights each point individually.

1. In Stride, select Near · Sleeve. Compare Smooth vectors with Rigid at a bent elbow.
2. For a pixel layer, text or a symbol that needs to bend, add a mesh. These layers otherwise move as rigid pieces.

> [!TIP]
> Use a single rigid influence for a button or badge. Give cloth on both sides of an elbow access to both arm bones.

**Practice** · [Bind a soft sleeve and a rigid hand](../university/rigging.md#bind-a-soft-sleeve-and-a-rigid-hand)

[Back to chapter contents](#in-this-chapter)

## Animate bones

Pose limbs with forward rotation and animate joint offsets directly over the scene.

Shortcut `W` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/animate-bones)

![Pluto editor · Animate bones](../../website/media/ui/docs/p7.2/rig.webp)

### Pose a character

Select a rig or its bound artwork. Press W to enter Animate and Shift+W if you need to reveal the bones.

1. Move to a later frame and rotate a free bone by dragging. Tap Rotate or Offset at the joint to choose the action for the next drag. Shift-drag to offset its joint. The first later edit anchors the starting pose.
2. Release to set the key. Press Escape during a drag to cancel. Use Cmd/Ctrl+K to toggle the selected channel’s key.

### Check transitions

Use the drawer arrows or Option/Alt+Left and Right to move between keys. Adjust outgoing easing on the earlier key.

1. In Stride at frame 72, select Hips and Shift-drag downward a short distance. Watch the knees respond to the pinned feet.
2. Play the shot without overlays. If you selected a repeated frame, use Edit frame to work on its underlying source.

> [!TIP]
> Animate the hips before refining feet and hands. It helps you judge weight and catches limbs reaching past their natural limits.

**Practice** · [Draw a two-bone arm rig](../university/rigging.md#draw-a-two-bone-arm-rig) · [Plant a foot with inverse kinematics](../university/rigging.md#plant-a-foot-with-inverse-kinematics)

[Back to chapter contents](#in-this-chapter)

## Inverse kinematics

Drive several bones from a single target and keep a hand or foot planted while the body moves.

Shortcut `Shift + J` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/ik)

![Pluto editor · Inverse kinematics](../../website/media/ui/docs/p8.4/ik.webp)

### Pin a tip

In Bones → Setup → IK, select the final bone of a chain. Enable Pin tip with IK to create its target.

1. Set Chain to include the required bones up the parent hierarchy. Try two bones for a thigh and shin. Two chains can share joints. Set Priority to 1 on the chain that should control the shared joints first. The other chain solves from the resulting pose. A pinned ancestor always controls its own tip.
2. Set a slight bend at the knee or choose Reverse bend. Stretch at 100% keeps the ordinary reach. Raise the limit for deliberate exaggeration.

### Animate the target

Press Shift+J and choose Animate → IK. A pink ring represents the position the chain is trying to reach.

1. Drag the ring upward and forward, then release to set a target key. If the tip falls short, check the remaining distance and joint limits.
2. Move to the next contact frame, reposition the target and scrub back through the step.

### Follow another bone

Choose Target bone tip to drive a chain from a separate bone. Its animated tip replaces the free goal while linked. A target can follow the result of another IK chain. Avoid circular links, such as two hands targeting each other. Check both targets after changing priority.

1. On an ancestor choose Stop IK before this joint to keep the rest of the hierarchy independent. Leave the pinned tip in the chain.
2. Limit stretch on each bone as well as on the chain. A link with a 100% limit keeps its length. Check the pose at maximum reach before adding more keys.

> [!TIP]
> Targets use the rig’s local coordinates. Moving the whole rig also moves its targets. Move the hips within the rig to bend the knees over stationary feet.

**Practice** · [Plant a foot with inverse kinematics](../university/rigging.md#plant-a-foot-with-inverse-kinematics)

[Back to chapter contents](#in-this-chapter)

## Mesh deformation

Bend a scarf, sleeve or painted surface by animating points in a triangular mesh.

Shortcut `⌘ / Ctrl + Shift + M` · [Read online](https://complex1.github.io/Pluto-animation-app/#/docs/mesh)

![Pluto editor · Mesh deformation](../../website/media/ui/docs/p7.2/mesh.webp)

### Cover the artwork

Choose a single artwork layer and open Rig → Mesh deformation. Setup defines which source pixels are covered.

1. Fit a grid to the art or the whole page. Insert additional points along bends or cut triangles where the surface should separate.
2. Check coverage. Uncovered areas disappear from the result. For animated source artwork, check several frames before committing to a grid.

### Animate the surface

In Animate, drag a point or Shift-click several. Use the arrow keys for small changes.

1. Try Push on Scarf · Mesh in Stride. Change radius and strength to control the affected region. Pin points temporarily to protect the attachment.
2. Use Key selection or Key all to record offsets. Play the shot to see mesh, bone and layer animation together.

> [!TIP]
> Replace grid keeps animated rest points and their keys. New vertices inherit interpolated motion from nearby keys. If the new grid exceeds the key budget, the old mesh stays intact. Try a lower density and scrub through bends after rebuilding.

**Practice** · [Send a ripple down a scarf](../university/rigging.md#send-a-ripple-down-a-scarf)

[Back to chapter contents](#in-this-chapter)
