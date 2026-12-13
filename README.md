# ExpressLRS + Hobbywing ESC programming

A fork of [ExpressLRS](https://github.com/ExpressLRS/ExpressLRS) that lets you
**read and change a Hobbywing ESC's settings from your radio**. The receiver talks
to the ESC over the same wire it already uses for throttle, so you don't need the
LCD Program Box, a PC or extra wiring.

You can program the ESC in three ways:
- the **HW ESC** tool script on the radio: all settings on one screen, the fastest;
- the normal **ExpressLRS Lua** script → *Hobbywing ESC* folder;
- the receiver's **WiFi page** at `http://10.0.0.1/hwesc`.

It also adds a **Futaba SR (Super Response)** output option.

> Not affiliated with Hobbywing or the ExpressLRS team. Use at your own risk.
> Keep a stock firmware file for your receiver so you can always flash back.

How the ESC protocol works is explained in the companion repo
**[hobbywing-esc-programmer](https://github.com/tegots123/hobbywing-esc-programmer)**.

---

## What you need

| | Requirement |
|---|---|
| **ESC** | Hobbywing EZRUN Mini28. Developed and tested on FW 01-00.2.12, HW4105SD_V1.1. Other ESCs that use the same LCD box protocol may work but are untested. |
| **Receiver** | An **ExpressLRS 2.4 GHz PWM receiver with an ESP8285/ESP8266 chip**. Tested: **RadioMaster ER3C-i**. Same target, expected to work: **HappyModel EPW6**. ESP32-based receivers compile, but the ESC feature is disabled on them. |
| **Radio** | EdgeTX radio with an ExpressLRS **4.x** TX module (developed on a RadioMaster MT12). The fork is based on ExpressLRS master (4.x), so the TX must be on a compatible version. |
| **Build PC** | ExpressLRS Configurator (simplest) or VS Code + PlatformIO |

Why ESP8285? The ESC must be talked to at 115200 baud on a pin that normally
outputs PWM. The code drives the pin **open-drain** and bit-bangs the serial data
with precise timing on the ESP8266 core. It hasn't been ported to ESP32 yet.

## Wiring

**None.** The ESC signal wire stays on a receiver output as usual. The ESC's
red wire powers the receiver as usual.

On the ER3C-i the outputs are CH1 = GPIO0, CH2 = GPIO1, CH3 = GPIO3. GPIO3 (output 3)
is best for the ESC, because replies are received by the UART hardware there. Map
your throttle channel to that output in *Output Mapping*.

## Use

A Hobbywing ESC only accepts programming **before it has seen a throttle signal**.
So programming happens in **program mode**:

1. Open **SYS → Tools → HW ESC** (or *ExpressLRS → Hobbywing ESC*) and set
   **ESC Output** to the output your ESC is on.
2. Run **Program ESC**, then **power-cycle the car**.
3. The receiver starts with that output silent, so the ESC can't arm and the car
   can't drive. The receiver catches the ESC's start-up code, connects and reads
   the settings. The screen shows **Read OK**.
4. Change settings, then run **Write to ESC** (it asks for confirmation). The ESC
   answers with what it stored, and the receiver checks it.
5. Run **Exit Prog Mode** with the throttle at neutral, or just power-cycle. The ESC
   gets throttle back and arms normally.

Program mode lasts for one power-up only. A normal power-up never touches the ESC
line.

Extra commands:
- **Load Defaults:** puts Hobbywing's factory values into the editor. Then run Write.
- **Save Backup / Load Backup:** keeps one copy of the ESC settings in the
  receiver, so you can go back to a known setup.
- **Reset / Last Reset:** if the receiver ever crashes, this line shows where it
  crashed. Useful for bug reports.

### HW ESC tool script

Copy `src/lua/HW ESC.lua` to the radio's SD card in `/SCRIPTS/TOOLS/`. Run it from
**SYS → Tools → HW ESC**.
- Scroll to move. **ENTER** edits a value, ENTER again keeps it, **EXIT** cancels.
- Buttons: **[Program ESC] [Exit Prog Mode] [Read ESC] [Write to ESC]**.

It loads every setting in one request through a hidden receiver field called
*ESC Raw*. That's why it's much faster than the normal ELRS menu.

### WiFi page

Put the receiver in WiFi mode (ELRS Lua → *Other Devices* → receiver → *WiFi*, or
wait for its auto-WiFi). Join the `ExpressLRS RX` network and open
`http://10.0.0.1/hwesc`. Use the same program-mode steps.

### Futaba SR output

*Output Mapping* → an output → **Futaba SR: On**. That output then sends 1200 µs
frames (833 Hz) with Futaba's half-width pulses (neutral 760 µs, range 504–1016 µs).
Use this **only** with SR-capable Futaba servos. A normal servo or an ESC on SR can
overheat.

### Tips
- When any receiver setting is saved, ELRS briefly goes to failsafe. If your
  throttle output's failsafe is the default 1500 µs, the car may twitch. Set the
  throttle output's failsafe to **No Pulses**.
- Edit *Output Mapping* on the WiFi page. The radio Lua loads its field list once,
  so it can show stale values after you change things.

---

## How the firmware works

| Path | What it does |
|---|---|
| `src/lib/HwEsc/HwEscProtocol.h` | Frames, CRC-16/MODBUS, the 48-byte settings map, connect sequence constants |
| `src/lib/HwEsc/HwEscWire.*` | Half-duplex serial on a PWM pin. TX is bit-banged **open-drain** (pull low / release), one byte at a time with interrupts off for ~90 µs only, so the radio link keeps its timing. RX uses the UART0 hardware on GPIO3, or a pin-change interrupt that reads one byte on other pins. |
| `src/lib/HwEsc/devHwEsc.*` | ELRS "device" with a state machine: boot listen (19200 baud code) → hello → code → enter → polls → read / write / verify. Program-mode flag, backup storage, Load Defaults. |
| `src/lib/HwEsc/HwEscWeb.*` | The `/hwesc` WiFi page (JSON API + one HTML page) |
| `src/lib/ServoOutput/devServoOutput.*` | `servoHoldOutput()`: lends one PWM output to the ESC code (output stays silent), and the Futaba SR output mode |
| `src/lib/CONFIG/config.*` | `hwEsc` / SR bits in the PWM output config, and `RequestCommit()` so extra data is saved by ELRS's safe commit (radio paused first) |
| `src/lib/rx-crsf/RXParameters.cpp` | The *Hobbywing ESC* Lua folder plus the hidden *ESC Raw* field |
| `src/lua/HW ESC.lua` | The radio tool script |
| `src/lib/HWTIMER/ESP8266_hwTimer.cpp` | Fix: never schedule a timer in the past. Bit-banging could delay the timer interrupt. |

Flow in program mode:

```
power-up ── output held silent ── listen 19200 baud for "NNNNNNNN    "
        └─ 115200: hello → poll → code+poll → enter+poll → poll… → ESC answers
        └─ read 0x3538 → Lua shows settings
Write:  write 48 bytes (fn 0x17) → compare read-back → "Write OK"
```

## Build your own firmware

See **[BUILD.md](BUILD.md)**. In short:

1. Download this repo (green **Code → Download ZIP**, or `git clone`). Unzip it to a
   path **without spaces**.
2. In **ExpressLRS Configurator**, choose **Local** as the source and point it at
   the folder that contains `src`.
3. Pick your receiver, for example *RadioMaster ER3C-i 2.4GHz PWM RX*, and set
   **your binding phrase**.
4. Choose **WiFi** or **UART** as the flashing method → **Build & Flash**.

## Versions

| Tag | Changes |
|---|---|
| `hobbywing-esc-v1` | ESC read/write in the ELRS Lua menu, program mode, HW ESC tool script, Futaba SR output |
| `v1.1` | Timer fix (no more crashes), commands always visible in the Lua menu |
| `v1.2` | WiFi page `/hwesc` |
| `v1.3` | Load Defaults |
| `v1.4` | Save/Load Backup |
| `v1.5` | Save Backup uses ELRS's safe commit (in v1.4 it could reset the receiver config) |

**Use v1.5.** v1.4's Save Backup could corrupt the receiver config and reset the
output mapping.

## Licence

GPL-3.0, same as ExpressLRS. The original ExpressLRS README is in
`README.ExpressLRS.md`.
