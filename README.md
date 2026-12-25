[English](README.md) | [Español](README.es.md)

# Pocket metronome made from a vape board

A metronome built with the **MRG009-Y54-V1.3** board from an electronic cigarette. It reuses the display, the battery and the USB-C charging, with a new program flashed onto the chip.

<p align="center"><img src="fotos/metronomo.jpg" width="420" alt="Metronome running"></p>

**Video:** [watch it working on YouTube](https://youtu.be/IzV3OrHwKGQ)

## The board

Name printed on the board: **MRG009-Y54-V1.3**

| Wire side | Chip side |
|---|---|
| ![Wire side](fotos/placa-cables.jpg) | ![Chip side](fotos/placa-chip.jpg) |

![Display](fotos/pantalla.jpg)

## How the chip and the board work

The chip (U1) is a **PUYA C616EE15**: an ARM Cortex-M0+ at 24 MHz with 24 KB of program memory and 2 KB of RAM. It was not protected, so it can be flashed.

| Part | How it works |
|---|---|
| Display | 66 groups of lights on just 10 lines (charlieplexing). The chip lights them in turns, so fast that they look steady |
| H1 and H2 | Power outputs. The chip switches them with two MOSFETs (Q1 and Q2), from PA1 and PA3. H1 drives the buzzer |
| M1 and M2 | Inputs for the puff sensors, on PA6 and PA7. They now read the encoder rotation |
| H2+ | The chip can also read this output, and the encoder push button comes in through it |
| U2 (BC1502) | Charges the battery from USB-C. The chip detects the cable on PB1 |
| Battery | The chip works out the charge level using its internal 1.2 V reference |

The 10 display lines:

| Line | Pins | Line | Pins |
|---|---|---|---|
| 0 | PB2 + PA8 | 5 | PB4 |
| 1 | PA9 + PA10 | 6 | PB5 |
| 2 | PA11 + PA12 | 7 | PB6 + PB7 |
| 3 | PA15 | 8 | PB8 + PF4 |
| 4 | PB3 | 9 | PA0 + PF3 |

| Detail: charger and Q2 | Detail: chip and Q1 |
|---|---|
| ![Charger detail](fotos/placa-detalle-1.jpg) | ![Chip detail](fotos/placa-detalle-2.jpg) |

## Components

- MRG009-Y54-V1.3 board with its display
- The vape's own battery
- HW-040 rotary encoder
- Magnetic buzzer from a computer (17-20 Ω) with a silicon diode. A piezo can also be used
- For flashing: a Raspberry Pi Pico and a switch

## Wiring

![Wiring diagram](esquemas/montaje.png)

| Board | Goes to | Wire |
|---|---|---|
| M1− | Encoder **+** | yellow |
| M1G | Encoder **CLK** | white |
| M1+ | Encoder **GND** | brown |
| H2+ | Encoder **SW** | blue |
| M2G | Encoder **DT** | orange |
| H1+ | Buzzer **+** and the striped end of the diode | red |
| H1− | Buzzer **−** and the other end of the diode | black |
| B+ | Battery **+** | red |
| B− | Battery **−** | black |

The encoder's **+** and **GND** are swapped on purpose: this board reads its inputs when they receive positive voltage.

![Soldered wires](fotos/cables.jpg)

In the photo, the four thin yellow wires are the ones used for flashing.

## Flashing the program

![Flashing diagram](esquemas/grabacion.png)

The four pads are below the MRG009-Y54-V1.3 text. Count them from left to right, with the display facing up.

| Pad | Signal | Pico |
|---|---|---|
| 1 | 3.3 V | pin 36 (3V3), **through the switch** |
| 2 | SWCLK | pin 4 (GP2) |
| 3 | SWDIO | pin 5 (GP3) |
| 4 | GND | pin 3 (GND) |

1. Flash `debugprobe_on_pico.uf2` onto the Pico, from [raspberrypi/debugprobe](https://github.com/raspberrypi/debugprobe/releases).
2. Install pyOCD:
   ```
   pip install pyocd
   ```
3. From the `programa` folder, run:
   ```
   python grabar.py metronomo.bin
   ```
4. While it says "Conectando..." (connecting), **turn the 3.3 V switch off and on again**.
5. When "LISTO" (done) appears, the program has been flashed.

**The switch is needed the first time you flash it.** The original program puts the chip to sleep after a few seconds and disables the programming pins, so you have to connect right after powering it up. The metronome program leaves those pins alone, so the switch is no longer needed after that.

## Usage

| Action | What it does |
|---|---|
| Turn | Changes the BPM, from 30 to 199. Turning fast goes in steps of 4 |
| Press | Changes the time signature: 2, 3, 4, 5 or 6 beats |
| Hold and turn | Changes the volume, from 0 to 6 |
| Hold for 6 seconds | Turns it off, with a countdown on the display |
| Press or turn while off | Turns it on and shows the battery % |

On the display, the left hexagon shows the beat within the bar and the right one advances within each beat. The edges swing like a pendulum, and on the first beat the red swirls and the logo light up too.

## Files

| File | What it is |
|---|---|
| `programa/metronomo.bin` | Program ready to flash |
| `programa/metronomo.c` | Program source code |
| `programa/flash.ld` | Memory map used to compile it |
| `programa/grabar.py` | Flashes the program using the Pico |

To compile it (with `pip install ziglang`), from the `programa` folder:

```
python -m ziglang cc -target thumb-freestanding-eabi -mcpu=cortex_m0plus -Os -ffreestanding -fno-builtin -nostdlib -fno-sanitize=all -T flash.ld metronomo.c -o metronomo.elf
python -m ziglang objcopy -O binary metronomo.elf metronomo.bin
```
