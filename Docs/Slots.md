# Slot Setup

How to wire the two-slot state system.

**Use this only** if your states need **different bones**. If every state uses the same bone set and only differs in intensity, put the multipliers on a single `Stylized Dynamics` node's `Global` and drive those instead - none of this is needed.

## Setup

### 1. Anim instance

Add a variable of type `Stylized Dynamics State Machine`. Fill its `States` map: one entry per gameplay tag, each holding that state's `Bones`, `Chains` and `Global`.

<img width="521" height="833" alt="UnrealEditor-Win64-DebugGame_2026-08-16_20-24-27" src="https://github.com/user-attachments/assets/fe0cd534-ac9d-4b9a-97ea-5df25f2e912d" />

### 2. Update State from Game Thread

Assign the state based on your animation state from `NativeUpdateAnimation()` in C++ or `Event BlueprintUpdateAnimation` in BP:

<img width="819" height="360" alt="UnrealEditor-Win64-DebugGame_2026-08-16_20-18-07" src="https://github.com/user-attachments/assets/c80d7fb4-590e-4185-9537-0f2dc6f72c7d" />

### 2. Thread-safe update

Call once per frame from your thread-safe update:

<img width="862" height="321" alt="UnrealEditor-Win64-DebugGame_2026-08-16_20-20-06" src="https://github.com/user-attachments/assets/6dddcfb1-07fd-4c36-b666-3c1f53300bd4" />

> [!TIP]
> An empty or unlisted tag is valid - it blends the system out and leaves the authored pose alone.

### 3. Anim graph

<img width="1492" height="312" alt="UnrealEditor-Win64-DebugGame_2026-08-16_20-20-15" src="https://github.com/user-attachments/assets/c50fa266-c51f-412b-af59-8616b4da2dc0" />

Cache your pre-existing pose, then on the nodes:

- Slot A node: `Slot = SlotA`, `Slot Config` bound to `StateMachine.SlotA`
- Slot B node: `Slot = SlotB`, `Slot Config` bound to `StateMachine.SlotB`

On the `Blend Poses by bool`:

- `Active Value` bound to `StateMachine.bBlendToSlotB`
- **True Pose = Slot B**, **False Pose = Slot A**
- `True Blend Time` and `False Blend Time` both equal to `StateMachine.BlendTime`
- `Transition Type` set to `Inertialization`

Add Dead Blending or Inertialization node at the end. [Learn more about these here.](https://github.com/Vaei/LocoTips/wiki/Inertialization-&-Dead-Blending)

## Getting it wrong

These are the mistakes that produce a working-looking graph that does not work.

**True and False swapped.** `bBlendToSlotB` true means Slot B. If Slot A is on `True Pose`, every state change cross-fades to the slot that is *not* being updated. The result looks almost right and drifts one state behind.

**Blend times not matching `BlendTime`.** The C++ retires the outgoing slot when its own timer expires. If the visual fade is longer, that slot resets while still partly visible and you see exactly the pop the system exists to avoid. If it is shorter, the fade finishes against a slot that has already been cleared.

## Checking it

`a.StylizedDynamics.Debug 1`

The node's debug line reads:

```
(Slot: A, State: Loco.Dynamics.Combat, Simulated: 8)
```

During a transition the two slots should show **different** states, and the one blending in should be the one whose state just changed. If both show the same state, `Slot Config` is wired wrong.

`a.StylizedDynamics.Enable 0` disables the whole system, both slots included, for an A/B against the authored pose.
