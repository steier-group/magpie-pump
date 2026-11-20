# Magpie Pump

<p align="center">
  <img src="media/logo_v4.png" alt="Magpie Pump logo" width="420">
</p>

Magpie Pump is a magnetically actuated gas piston pump for isolated environments. This repository contains the KiCad electronics design, mechanical model exports, Arduino firmware, and project documentation.

## Repository contents

- `bom/` — the [bill of materials](bom/MAGPIE%20pump_Balance%20Of%20Materials.xlsx).
- `cad/` — exported STEP assemblies and STL parts for the mechanical design.
- `manual/` — the [technical manual](manual/MAGPIE_pump_TechnicalManual.pdf).
- `media/` — project logo images.
- `pcb/` — KiCad project, schematic, board layout, project-local symbol and footprint libraries, component 3D models, and fabrication outputs in `gerber files/`.
- `pump_firmware/` — Arduino sketch and its software licence notice.

## Build instructions

Refer to the [technical manual](manual/MAGPIE_pump_TechnicalManual.pdf) for detailed build instructions.

## PCB design

Open `pcb/MagpiePump.kicad_pro` in KiCad. Keep the project-local libraries and 3D models under `pcb/` so the relative paths resolve. The Gerber and drill outputs in `pcb/gerber files/` are fabrication files.

## Firmware

The firmware uses the following packages, which are distributed under open-source licenses:
- LiquidCrystal.h - LGPL-2.1 - https://docs.arduino.cc/libraries/liquidcrystal/
- AccelStepper.h - GPL V3 - http://airspayce.com/mikem/arduino/AccelStepper/
- EEPROM.h - LGPL 2.1 - https://docs.arduino.cc/learn/built-in-libraries/eeprom/
- stdio.h - Modified BSD License - https://github.com/avrdudes/avr-libc

This project uses an Arduino Nano Every. Check the schematic and [technical manual](manual/MAGPIE_pump_TechnicalManual.pdf) for wiring before connecting or powering the hardware. See Arduino’s [Nano Every setup guide](https://docs.arduino.cc/tutorials/nano-every/getting-started/) and [library installation guide](https://support.arduino.cc/hc/en-us/articles/5145457742236-Install-libraries-in-the-Arduino-IDE) for setup details.

## Licensing

Hardware design files are distributed under CERN-OHL-S-2.0. Firmware is distributed under GNU GPL version 3.0 only. The root [LICENSE](LICENSE) summarizes the scope and links to the full terms; folder-specific notices are also provided with the hardware and firmware files.
