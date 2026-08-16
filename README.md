# Stylized Dynamics <img align="right" width=128, height=128 src="https://github.com/Vaei/StylizedDynamics/blob/main/Resources/Icon128.png">

> [!IMPORTANT]
> Stylized secondary motion for skeletal animation
> <br>Procedural overlap and follow-through
> <br>In the spirit of the physics-assisted technique [used on *Moss*](https://agora.community/content/overlapping-action-through-the-miracle-of-physics?utm_source=chatgpt.com)

Supports UE5.8+

> [!CAUTION]
> Work in progress. Expect bugs and undocumented changelist.

## What you get

_On vs Off Gif Previews - Highly Exaggerated + Squash/Stretch_

<img width="337" height="373" alt="UnrealEditor-Win64-DebugGame_2026-08-16_23-02-42" src="https://github.com/user-attachments/assets/44dffda2-1c14-44f4-83d5-ea4f9ba430e5" /> <img width="318" height="416" alt="UnrealEditor-Win64-DebugGame_2026-08-16_23-03-24" src="https://github.com/user-attachments/assets/758f1d88-878e-4211-a193-6f85d09d439c" />


- **Stylized Dynamics** anim graph node - a skeletal control node that runs the solver every frame against the incoming pose.
- **Stylized Dynamics (States)** - a subclass that keys node-wide multipliers off a gameplay tag and blends between them, so one bone setup can read as idle wandering or high-paced combat.
- **Anim Modifier Stylized Dynamics** - bakes the identical result into a `UAnimSequence`, with a true steady-state warmup so cyclic animations loop cleanly.

All three drive the same `FStylizedDynamicsPoseSolver`, which in turn drives `FStylizedDynamicsSolver`. The modifier is not a reimplementation of the node; it is the same code path with a different source of delta time.

## How it behaves

The authored animation is always the target. Each configured bone carries a deviation from that target which is spring-pulled back to zero:

```
Authored transform -> solver -> lagged / overshooting transform -> blend against authored -> final
```

### The three response knobs

- **Inertia** is integrated. It is the pseudo-force from the target accelerating away, which is where the lag actually comes from, and it changes how the bone settles.
- **Velocity Influence** is fed forward onto the output. It produces a constant trail during constant motion, which a pure spring would settle out.
- **Acceleration Influence** is also fed forward. It sharpens the snap on acceleration and deceleration without altering settle time.

### Exaggeration

Scales the deviation, not the spring. The integrated state stays physical at any value, so pushing it to 3.0 amplifies the look rather than destabilising it. 1.0 is the simulated response, 1.5 reads as cartoony, 2.0 and above is strongly exaggerated.

## Squash and stretch

`Scale` turns the same deviation that produces the lag into non-uniform scale on the bone. It stretches while the bone trails the authored pose and squashes as it overshoots, so nothing extra is simulated and the existing knobs shape it: `Inertia` for how far it lags, `Velocity Influence` for a speed-proportional stretch, `Acceleration Influence` for an impact snap, `Exaggeration` for how far the whole thing goes.

## Chains

`Chains` configures a whole run of bones from one entry instead of listing every spine or tail bone by hand. Set `Root Bone` and `End Bone`, or leave `End Bone` as None and the chain follows first children to the end of the branch.

The settings on the entry describe the chain's **root**; `Bias` redistributes them along its length:

- **Bias** (-1 to +1) - where the motion concentrates. 0 spreads it evenly, +1 fades it out toward the base so the tip does the moving, -1 the opposite.
- **Falloff** - shapes that ramp. 1 is linear; above 1 holds the strong end longer before dropping away.
- **Tip Stiffness Scale** - below 1 gives a looser tip. Damping follows the square root of it, so the damping ratio and therefore the amount of bounce stays constant along the chain rather than the tip turning to jelly.
- **Tip Exaggeration Scale** - grows exaggeration toward the end, which is what reads as a whip.

Distribution is evaluated every frame rather than baked in at setup, so the bias can be tuned live and driven from the graph. Only the endpoints are hashed, so tweaking bias never rebuilds the solver.

An entry in `Bones` overrides a chain for the same bone, so you can run a chain across a tail and still hand-tune the last joint.

## External force

`External Force` (linear) and `External Torque` (angular) are pins, shown by default, for wind, explosions, vehicle motion or swirl. World space by default so a static wind vector stays put as the character turns; clear `External Force Is World Space` to have them follow the mesh instead.

Both are **accelerations**, not forces - the solver is massless. A bone settles at roughly `Force / Translation Stiffness` from its authored position, which makes the response predictable and means the existing max-offset clamp still bounds it. Torque is authored in degrees per second squared.

Per bone, `External Force Scale` and `External Torque Scale` decide how much each receives, so a light appendage can catch the wind while an anchored one barely moves. Both have global multipliers and blend across states like everything else.

The animation modifier takes the same two vectors as constants in component space, since a bake has no world transform.

## State Switching

To switch states without changing the bones in the arrays, simply bind the property and modify it's contents.

If you need to change the entire bone array, then [read the State Switching guide here](Docs/Slots.md)

## Suppressing a bone

Each bone entry has an optional **Alpha Curve Name**. The node reads that animation curve every frame and scales the bone's blend weight by it, so an animator can pin a hand to a railing or freeze a weapon hand from inside the sequence. A missing curve reads as 1.0. The global settings have their own curve name that scales every bone at once, multiplied on top; both are distinct from the inherited node Alpha Curve Name, which scales the whole node.

Suppressed bones still anchor their children, and their solver state is held at rest rather than left stale, so releasing the curve does not fire an impulse.

## Simulation space

- **Component Space** - offsets live in mesh space. Suits props, weapons and whole-body sway.
- **Parent Bone Space** - offsets live in the parent's frame. Suits chains: tails, antennae, cloth strips.

## Looping bakes

`Loop Mode` defaults to **Automatic**: the modifier samples the pose at `0` and at `PlayLength` and treats the sequence as a cycle when every bone matches within `Loop Detection Tolerance`. The root and pelvis are excluded from that comparison, since a travelling cycle accumulates translation there. **Looping** and **Non Looping** force the decision.

For a looping sequence the modifier does not start from zero and record the first pass. It simulates the animation repeatedly without recording, carrying solver state continuously across each loop boundary, and compares state at corresponding boundaries until positional offset, linear velocity, rotational offset and angular velocity all repeat within tolerance. Only then does it record one final traversal.

One period is `[0, PlayLength)`. The terminal key is written as a copy of the first, matching Unreal's `NumberOfKeys == NumberOfFrames + 1` so the track loops without an extra discontinuous frame.

If the state has not converged by `Max Warmup Loops` the bake still happens and a warning names the sequence.

## Baking precision

Sampling runs at `Simulation Frequency`, rounded **up** to the next integer multiple of the sequence's own frame rate (`Override Bake Sample Rate` substitutes a different target). Because the multiplier is an integer, every recorded sample lands exactly on a source frame, so there is no resampling filter and no key reduction. Sequence length and frame rate are never touched, and only the simulated bones' tracks are written.

Applying caches the original keys on the applied modifier instance, so **Revert** restores the sequence exactly. That costs asset size proportional to the number of simulated bones.

## Debugging

`a.StylizedDynamics.Debug 1`, or the per-node `Enable Debug Draw`, draws the authored target, the solved position, the displacement between them and the velocity vector. Selecting the node in Persona draws the same thing in the preview viewport. The draw calls compile to no-ops in Shipping and Test.

## Performance

Sized for 5-30 bones on a character. Bone references, solve order and every scratch array are built once, and only rebuilt when the structure hash changes; evaluation allocates nothing. Bones whose effective influence is zero skip integration entirely but stay as chain anchors for their children.

## Changelog

### 1.0.0
* Initial Release
