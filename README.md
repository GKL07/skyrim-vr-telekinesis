# Dual Telekinesis VR (Skyrim VR)

A native C++ **SKSEVR** dual-handed VR telekinesis mod for **Skyrim VR (1.4.15)** built for smooth, weighty Havok physics on Quest 3 and all VR headsets — with **zero local build tools** required.

## BETA v1.8 — Force Crush (OpenAI GPT-6)

Hold **Trigger** to grab a target with **Telekinesis (VR)**. Keep Trigger down and squeeze **Grip** on that hand. Release Trigger to throw. Keep it closed for a pulse every **0.5 seconds**. Open your hand to cancel the next pulse. Each hand charges separately. Wrist tilt still controls distance. A squeeze pulls free limbs inward and each pulse triggers haptics, a magic shader and a sound using Skyrim spell assets.

- At 15 Alteration and 100 permanent Magicka, each pulse deals **150 damage** before game modifiers. Each additional Alteration point adds 0.5% of base damage (up to 50%) and each extra 100 permanent Magicka adds 10% (up to 90%). Tune the base damage and folding speed in the INI under `[ForceCrush]`.
- [Dismembering Framework](https://www.nexusmods.com/skyrimspecialedition/mods/126203) is optional. With API 1.0.2 and matching limb packs, a fatal pulse or squeezing a corpse requests every configured node present on the skeleton. DF decides which cuts can occur. Living targets, children and ghosts are never dismembered.
- Objects receive damage and a spell-hit event. A bottle needs a destruction stage or a mod that responds to those events. Quest objects are skipped. The plugin never deletes items to simulate breakage.
- **ISPVR compatibility in v1.8** uses an early SKSEVR callback. While holding a target, the plugin reads Grip before ISPVR and hides just that hand’s grip buttons from later callbacks. Trigger can sustain an existing grab through an interrupted cast. Set `bBridgeISPVR = false` to turn off masking and cast continuation. Quest defaults to grip press. Set `bCrushGripTouch = true` to also accept grip touch. Separate actions reading raw controller input can still conflict.
- The squeeze now curls limbs forward with a stronger pull and uses Soul Trap or Paralyze visuals instead of Lightning Bolt. No secondary spell is cast. To diagnose missed squeezes, set `bDebugLogging = true`, restart Skyrim VR and check `Documents/My Games/Skyrim VR/SKSE/DualTelekinesisVR.log` for **Crush** lines showing input, cast state, pulse and folding body count.

## Features

- **True Dual-Handed Equippable Spell (like Flames):** Equip **`Telekinesis (VR)`** in your Left hand, Right hand, or **both hands at the same time**. Each hand independently grabs, controls, reels, and throws its own NPC, creature, or physics object (or grab two different limbs on the same giant!).
- **Exact-Bone Grabbing & Instant Ragdoll:** Point at any NPC, creature (humanoids, skeevers, giants, mammoths, trolls, etc.), or dynamic physics object and hold **Trigger**. Living targets instantly ragdoll and dangle/move from **whichever bone you hit** (head, arm, leg, tail, torso, etc.).
- **Native 3D Dual-Hand VR Aiming Crosshairs:** Uses Skyrim VR's native ranged spell crosshair system (just like vanilla Telekinesis and Lightning Storm) on each hand equipped with **`Telekinesis (VR)`** — fully compatible with VR crosshair color/HUD mods and requiring zero extra hooks.
- **Snappy, Weighty Aim Tracking & Distance Lock:** Grabbed targets stay locked at the exact distance they were grabbed relative to your hand, following your hand's aim smoothly with configurable weight lag (`fWeightDelaySeconds = 0.08`) and whole-body assist when grabbing small bones like hands, feet, or legs.
- **Gradual Palm Orientation Pull / Push:** While holding a target, simply rotate your palm:
  - **Palm facing sideways (`±20°` deadzone):** Keeps target locked at its current distance.
  - **Palm facing UP:** Gradually pulls target closer — the flatter/more upward your palm faces, the faster it pulls.
  - **Palm facing DOWN:** Gradually pushes target farther away — the flatter/more downward your palm faces, the faster it pushes.
- **Throwing (Including Push/Pull Momentum) & Physics Impact Damage:** Release **Trigger** while swinging your hand, pushing away, or pulling toward you to launch targets with full momentum. Grabbing and lifting targets deals **zero** damage — impact damage only triggers from genuine high-speed throws or wall/floor/collateral slams.
- **Automatically Added & Configurable Magicka Cost:** **`Telekinesis (VR)`** is automatically added to your Alteration spells on load/new game. Costs `1 Magicka/sec` per hand by default (configurable in `.ini`, always free in God Mode / `tgm`).
- **Built for FUS / Modern VR Modlists:** Designed to work cleanly alongside **VRIK**, **HIGGS**, **PLANCK**, and **Skyrim VR ESL Support**.

## Idiot-Proof Installation & Updating (Mod Organizer 2)

You do **not** need to install Visual Studio, CMake, Creation Kit, or any build tools on your PC. Each version is archived as its own permanent download on [**Releases**](../../releases) so you can roll back anytime.

1. Open the [**Releases**](../../releases) page and download the versioned `.zip` (for example, **`DualTelekinesisVR-BETA-v1.8-MO2.zip`**).
2. In **Mod Organizer 2**, install the `.zip` using **Install a new mod from an archive** (or drag it into MO2's Downloads tab).
3. Enable the new version in MO2's left pane (if updating from an older version, simply uncheck or remove the old version in MO2) and confirm **`DualTelekinesisVR.esp`** is enabled in the Plugins pane.
4. Launch Skyrim VR via **SKSEVR**. Equip **`Telekinesis (VR)`** from your Alteration spells in one or both hands!

### Requirements
- **Skyrim VR** (`1.4.15`)
- **SKSEVR** (`2.0.12`)
- **VR Address Library for SKSEVR** (Nexus #58101)
- **Skyrim VR ESL Support** (included in FUS; required for the ESL-flagged `.esp`)

### Clean Uninstall & Minimal Footprint
- **Safe to add, update, or uninstall mid-save at any time:** `DualTelekinesisVR.esp` contains only 2 tiny records (`MGEF` + `SPEL`) with **zero Papyrus scripts**, **zero SKSE co-save data**, and **zero edits to vanilla records**.
- **Zero PC hooks left behind:** Everything lives strictly inside MO2's virtual mod folder (`DualTelekinesisVR.esp`, `SKSE/Plugins/DualTelekinesisVR.dll`, `SKSE/Plugins/DualTelekinesisVR.ini`). The DLL installs only a single in-memory `PlayerCharacter::Update` hook while Skyrim VR is running. Uncheck or delete the mod in MO2 and nothing remains on your PC.

## Configuration

Edit `SKSE/Plugins/DualTelekinesisVR.ini` inside the mod folder in MO2 (right-click mod → Open in Explorer) to customize:
- `fMagickaCostPerSecond` (default `1.0`; `0.0` for free; always free in `tgm`)
- `bEnableCrosshair` (default `true`; uses Skyrim VR's native ranged spell crosshair), `bEnableHandLight` (default `false` for Community Shaders / ENB Light FPS)
- `fWeightDelaySeconds` (default `0.08`), `fSpringStiffness` (`34.0`), `fHeldBodyAssistFactor` (`0.45`)
- `fWristDeadzoneDegrees`, `fWristMaxTwistDegrees`, `fWristPullPushSpeed` (default `900.0`), `fWristResponseCurve`, `bInvertWristDirection`
- `fThrowMultiplier` (`1.55`), `fMaxThrowSpeed` (`3800.0`), `fRagdollGravityCancel` (`0.96`), `fSecondaryBoneFollowFactor` (`0.95`)
- `bEnableImpactDamage`, `fGrabDamageGraceSeconds`, `fMinImpactSpeed`, `fMinHeldImpactSpeed`, `fDamagePerSpeed`, `fMaxImpactDamage`
- `bRagdollLargeCreatures`, `bMakeTargetHostile`, `bEnableHaptics`
