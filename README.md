# Dual Telekinesis VR (Skyrim VR)

A native C++ **SKSEVR** dual-handed VR telekinesis mod for **Skyrim VR (1.4.15)** built for smooth, weighty Havok physics on Quest 3 and all VR headsets — with **zero local build tools** required.

## Features

- **True Dual-Handed Equippable Spell (like Flames):** Equip **`Telekinesis (VR)`** in your Left hand, Right hand, or **both hands at the same time**. Each hand independently grabs, controls, reels, and throws its own NPC, creature, or physics object (or grab two different limbs on the same giant!).
- **Exact-Bone Grabbing & Instant Ragdoll:** Point at any NPC, creature (humanoids, skeevers, giants, mammoths, trolls, etc.), or dynamic physics object and hold **Trigger**. Living targets instantly ragdoll and dangle/move from **whichever bone you hit** (head, arm, leg, tail, torso, etc.).
- **3D Dual-Hand VR Aiming Crosshairs:** Shows a 3D aiming crosshair for each hand equipped with **`Telekinesis (VR)`** (just like Lightning Storm / vanilla Telekinesis), pulsing larger when locked onto a grabbable NPC, creature, or object, and hiding cleanly while holding a target.
- **Weighty 0.2s Follow Delay & Distance Lock:** Grabbed targets stay locked at the exact distance they were grabbed relative to your hand, tracking your hand's aim with a configurable `0.20s` lag to simulate weight.
- **Palm Orientation Pull / Push:** While holding a target, simply rotate your palm:
  - **Palm facing sideways:** Keeps target locked at its current distance.
  - **Palm facing UP:** Pulls target closer toward you.
  - **Palm facing DOWN:** Pushes target farther away from you.
- **Throwing & Physics Impact Damage:** Release **Trigger** while swinging your hand to launch targets. Grabbing and lifting targets deals **zero** damage — damage only triggers from genuine high-speed throws or wall/floor/collateral slams.
- **Automatically Added & Configurable Magicka Cost:** **`Telekinesis (VR)`** is automatically added to your Alteration spells on load/new game. Costs `1 Magicka/sec` per hand by default (configurable in `.ini`, always free in God Mode / `tgm`).
- **Built for FUS / Modern VR Modlists:** Designed to work cleanly alongside **VRIK**, **HIGGS**, **PLANCK**, and **Skyrim VR ESL Support**.

## Idiot-Proof Installation (Mod Organizer 2)

You do **not** need to install Visual Studio, CMake, Creation Kit, or any build tools on your PC.

1. Open the [**Releases**](../../releases) page and download **`DualTelekinesisVR-MO2.zip`**.
2. In **Mod Organizer 2**, install `DualTelekinesisVR-MO2.zip` using **Install a new mod from an archive** (or drag it into MO2's Downloads tab).
3. Enable the mod in MO2's left pane and confirm **`DualTelekinesisVR.esp`** is enabled in the Plugins pane.
4. Launch Skyrim VR via **SKSEVR**. Equip **`Telekinesis (VR)`** from your Alteration spells in one or both hands!

### Requirements
- **Skyrim VR** (`1.4.15`)
- **SKSEVR** (`2.0.12`)
- **VR Address Library for SKSEVR** (Nexus #58101)
- **Skyrim VR ESL Support** (included in FUS; required for the ESL-flagged `.esp`)

### Uninstalling
Simply uncheck or delete **Dual Telekinesis VR** in Mod Organizer 2. Nothing is installed outside MO2's virtual mod folder.

## Configuration

Edit `SKSE/Plugins/DualTelekinesisVR.ini` inside the mod folder in MO2 (right-click mod → Open in Explorer) to customize:
- `fMagickaCostPerSecond` (default `1.0`; `0.0` for free; always free in `tgm`)
- `bEnableCrosshair`, `fCrosshairScale`
- `fWeightDelaySeconds` (default `0.20`)
- `fWristDeadzoneDegrees`, `fWristMaxTwistDegrees`, `fWristPullPushSpeed`, `bInvertWristDirection`
- `fThrowMultiplier`, `fMaxThrowSpeed`, `fRagdollGravityCancel`
- `bEnableImpactDamage`, `fGrabDamageGraceSeconds`, `fMinImpactSpeed`, `fMinHeldImpactSpeed`, `fDamagePerSpeed`, `fMaxImpactDamage`
- `bRagdollLargeCreatures`, `bMakeTargetHostile`, `bEnableHaptics`
