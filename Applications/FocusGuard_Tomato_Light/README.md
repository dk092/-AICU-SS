# FocusGuard: The Tomato Light (Application 001)

> **Status: Design Phase | Hardware: AICU v0.1 + CC2540**

This is the first practical implementation of the AICU-SS architecture: a physical guardian for deep work in open offices.

## 🎯 Purpose
To create a **non-intrusive, privacy-respecting** device that uses physical sensing (sound/presence) to protect individual focus time and visually communicate availability to colleagues.

## ⚡ Hardware Mapping (AICU Channels)
Each AICU channel is mapped to a specific physical sensor:

| Channel | SS Module | Sensor | Function |
|---------|-----------|--------|----------|
| **CH0** | SS_Sound  | Electret Mic | Detects conversation & noise interruptions |
| **CH1** | SS_Presence| PIR / IR Sensor | Monitors user presence (seated/away) |
| **CH2** | SS_UserIO | Tactile Button | User initiation & manual override |
| **CH3** | (Reserved)| — | Future expansion (e.g., thermal) |

## 🚦 State Logic & Social Contract
The RGB LED strip implements a "traffic light" protocol for workplace etiquette:

| State | LED | Meaning | Social Rule |
|-------|-----|---------|-------------|
| **Idle** | Off / White | Normal operation | Available for interaction |
| **Deep Work** | 🟢 Green (Breathing) | 25-min focus session | **Constitution-level protection** (Do Not Disturb) |
| **Rest** | 🟡 Yellow (Slow Blink) | 5-min rest period | Avoid unless urgent (Cognitive reboot) |
| **Available** | 🔴 Red (Solid/Pulse) | Interrupted / Task done | Open for discussion & handover |

## 📁 Directory Guide
- `HW_Schematic/`: KiCad schematics & PCB layout for the FocusGuard board.
- `FW_CC2540/`: Firmware source code (IAR/CCS/Plain C) for the CC2540 BLE SoC.
- `DOCS/`: Datasheets, assembly guides, and calibration notes.

---
*Part of the AICU-SS Project by YinHarmony. Licensed under Apache 2.0.*