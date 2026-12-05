# Hobbywing ESC programming from the radio (ELRS fork)

This fork adds a **Hobbywing ESC** folder to the ExpressLRS Lua script of PWM
receivers. You read the ESC's settings, change them on the radio and write them back.
It works over the same wire the receiver already uses for throttle, so you don't need
the LCD box.

It was tested against captures from an EZRUN Mini28 (FW 01-00.2.12, HW4105SD_V1.1).
The code is based on ExpressLRS master (4.x), so the transmitter module must also run
4.x.

## Wiring

There is no extra wiring: the ESC's signal wire stays on a receiver output, as normal.
The receiver drives the line open-drain (it only pulls it low), the same way the LCD
box does, so you don't need a diode or resistor.

On the **ER3C-i** the outputs are CH1 = GPIO0, CH2 = GPIO1, CH3 = GPIO3. GPIO1 is the
chip's boot-message pin, so put the ESC on **output 3** (or 1) if you can, and map it
to your throttle channel in *Output Mapping*.

## Build and flash

**Easiest: ExpressLRS Configurator**

1. Unzip this folder somewhere without spaces in the path.
2. In ExpressLRS Configurator, pick **Local** as the firmware source and point it at
   the unzipped folder (the one that contains `src`).
3. Pick your device, either *RadioMaster ER3C-i 2.4GHz PWM RX* or *HappyModel EPW6
   2.4GHz PWM RX*.
4. Choose WiFi or UART as the flashing method, then click **Build & Flash**.

**Alternative: VS Code + PlatformIO**

1. Open the `src` folder in VS Code.
2. Build `Unified_ESP8285_2400_RX_via_WIFI` and flash it through the receiver's WiFi
   page. The receiver keeps its existing hardware layout.

## Use

1. Open ExpressLRS Lua → *Hobbywing ESC* → set **ESC Output** to the output the ESC
   is on.
   - This saves the receiver config, and the link reconnects.
   - Power-cycle the car once afterwards, so the receiver can catch the ESC's
     start-up session code.
2. With the throttle at neutral, run **Read ESC**. The settings appear in the folder.
3. Change what you want. **Write to ESC \*** shows a star while there are unsaved
   changes.
4. Run **Write to ESC** and confirm. You should see "Saved to ESC". The firmware reads
   the values back to check them.

Notes:

- Read and write refuse to run unless the throttle channel is at neutral (±60 µs).
- While the ESC is being programmed, PWM pulses to it stop. Afterwards they resume
  automatically.
- If the receiver missed the start-up code, it uses 43267240, the code for FW 2.12.
  A different ESC firmware can have a different code. If that happens, power-cycle
  the car with ESC Output already set, so the receiver can catch the code.
- Some settings make the ESC restart after saving. That is normal: the LCD box does
  the same.

## What changed

| Path | Change |
|---|---|
| `src/lib/HwEsc/HwEscProtocol.h` | Frames, CRC-16/MODBUS, 48-byte settings map |
| `src/lib/HwEsc/HwEscWire.*` | Open-drain, half-duplex bit-banged UART for ESP8266/ESP8285 |
| `src/lib/HwEsc/devHwEsc.*` | Device that captures the boot code and runs the read/write state machine |
| `src/lib/ServoOutput` | `servoHoldOutput()` lends an output to another module |
| `src/lib/CONFIG/config.h` | `hwEsc` flag in the PWM output config (it uses a spare bit) |
| `src/lib/rx-crsf/RXParameters.cpp` | The Lua folder: 30 parameters |

ESP32 receivers compile, but the ESC programming part is ESP8266/ESP8285 only for now.

## Futaba SR (Super Response) output

The *Output Mapping* folder has a **Futaba SR** option (Off/On) for each servo PWM
output. It needs an SR-capable Futaba servo. When it's On, the output works the way a
Futaba receiver in SR mode does:

- **Frame:** 1200 µs (833 Hz), whatever refresh rate the output mode is set to.
- **Pulse width:** half the normal one, with Futaba's 760 µs neutral. ELRS
  988…1500…2012 µs becomes 504…760…1016 µs.

These numbers come from a capture of a Futaba receiver in SR mode with an SR servo:
- the frame was 1200 µs;
- neutral was 760 µs;
- the sweep ran from 582 to 940 µs.

**Never switch SR on for a normal servo or an ESC.** At 833 Hz a normal servo can
overheat.

## HW ESC tool script (all settings on one screen)

Copy `src/lua/HW ESC.lua` to the radio SD card, into `/SCRIPTS/TOOLS/`, then run it
from **SYS → Tools → HW ESC**. You don't need to open the receiver's menu.

- It loads all ESC settings in a single request, through a hidden *ESC Raw* field.
- **Scroll wheel:** move between lines.
- **ENTER:** edit a value. ENTER again keeps the change; **EXIT** cancels it.
- **[Read ESC] / [Write to ESC]:** read from or write to the ESC. Write asks for
  confirmation first.

The receiver needs firmware built from this tree, including the *ESC Raw* field. The
script finds the ESC fields from the receiver's field count, because the Hobbywing ESC
fields are registered last.
