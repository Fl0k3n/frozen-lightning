A DIY display case for a small Lichtenberg figure (frozen lightning) sold by [electron impressions](https://www.youtube.com/@ElectronImpressions). The cases they sell, with either no lighting or uniform lighting, don't quite do the figure justice.

The base contains eight individually addressable RGB LEDs, controlled by an RP2040. Two potentiometers allow for brightness and colour adjustment, while a button switches between nine lighting modes, ranging from static colours and gradients to animated auroras, comets and simulated lightning flashes. Longer higher quality recording available on [youtube](https://youtube.com/shorts/YadU6ZCpLZQ).

<div align="center">
  <img src="imgs/demo_hq.gif" width="600" alt="demo"/>
  <br />
  <sub>Selected color modes</sub>
</div>

<br />
<br />

<div align="center">
  <img src="imgs/case.gif" width="600" alt="Rotating figure"/>
  <br />
  <sub>Case disconnected</sub>
</div>

## Hardware

- Seeed Studio XIAO RP2040
- WS2812 RGB LED module (8 LEDs, 53 mm)
- CD74HCT125E logic level shifter
- 2 × 10 kΩ linear potentiometers
- 330R and 100nF cap
- Push button
- Custom PLA 3D-printed enclosure

Total hardware cost ~ 15$.

## Assembly

The case was desgined to be as small as possible, wiring and fitting everything was not trivial but is doable. First solder cables individually to LEDs, MCU and push button, then insert button, LEDs and MCU in this order. Then drag cables out to the back through hole near MCU and solder everything together. Lastly screw the potentiometers in place and close the back.

<div align="center">
  <img src="./imgs/cad_assembly.png" alt="X" />
  <br />
  <sub>Case assembly in FreeCad</sub>
</div>

<div align="center">
  <img src="./imgs/wiring.jpg" alt="X" />
  <br />
  <sub>Wiring</sub>
</div>

### 3D printer settings

Parts were printed on BambuLab P1S with PLA on default settings, including supports where needed, `main.3mf` file includes FreeCad export of `main.FCStd`.

### GPIO assignments

| Function                               | GPIO |
| -------------------------------------- | ---: |
| Mode selection button                  | GP27 |
| Line driver input                      |  GP0 |
| Line driver output enable (active LOW) |  GP7 |
| Colour potentiometer                   | GP28 |
| Brightness potentiometer               | GP29 |

The LED module and the line driver are powered directly from the USB 5V rail. Both potentiometers are connected between 3.3V and GND, with their wipers connected to the respective ADC inputs. The button connects its GPIO to GND and uses the internal pull-up resistor.

All GPIO numbers refer to the RP2040 GPIO numbering, not the XIAO's D0–D10 pin labels.

## Lighting modes

1. **Solid colour** – continuous hue selection.
2. **Colour palette** – predefined colours, including warm and cool white.
3. **Static gradient** – colour gradient across the LED strip.
4. **Colour cycling** – automatic hue cycling with adjustable speed.
5. **Aurora** – overlapping, slowly moving colour waves.
6. **Dual-colour plasma** – two contrasting colours with a moving boundary.
7. **Travelling comet** – a moving bright spot with a fading tail.
8. **Frozen lightning** – occasional localized flashes of light.
9. **Breathing gradient** – a gently pulsating gradient with subtle hue drift.

Brightness is adjustable in every mode.

## Firmware

Written in C using the Raspberry Pi Pico SDK. WS2812 communication is handled by PIO, while the potentiometers are read using the RP2040's ADC. Brightness adjustment uses a quadratic mapping for finer control at low light levels.

### Precompiled firmware

A ready-to-use `.uf2` file is included in this repository, compiled for the Seeed XIAO RP2040 with the GPIO assignments listed above. If you use the same wiring, there is no need to build the firmware yourself.

### Building from source

You will need the Raspberry Pi Pico SDK, CMake and an ARM cross-compiler. The official **Raspberry Pi Pico extension for VS Code** can help set up the SDK, toolchain and build environment.

From the root of the repository, run:

```bash
cmake -S . -B build -DPICO_BOARD=seeed_xiao_rp2040
cmake --build build -j
```

The generated `.uf2` file will be available in the `build` directory.

GPIO assignments, maximum brightness and lighting effect parameters can be modified in `main.c`.

The firmware can also run on a regular Raspberry Pi Pico with appropriate GPIO assignments and board configuration.

### Flashing the firmware

Connect the board to your computer via USB and enter BOOTSEL mode by holding the BOOT button while resetting the board.

Alternatively, on Linux, if the currently running firmware supports USB serial reset, run:

```bash
sudo stty -F /dev/ttyACM0 1200
```

Adjust the device path if necessary. This method is particularly useful once the board is inside the enclosure and the physical buttons are difficult to access.

The board should appear as a removable drive named `RPI-RP2`. Copy the `.uf2` file onto it. The board will automatically reboot and start running the new firmware.

## Power and brightness

The entire display is powered through a single USB-C cable. A 5V USB power supply rated for at least 1A is recommended.

If increasing `MAX_BRIGHTNESS` in the firmware, check current consumption and temperature inside the enclosure, particularly when running all eight LEDs at full white for extended periods.
