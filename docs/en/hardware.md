# Hardware

*[Italiano](../it/hardware.md)* · Read the [disclaimer](../../DISCLAIMER.md) first.

## Parts list

| Part | What to look for | Notes |
|---|---|---|
| Player | Pioneer CDJ-200 | |
| Board | **Waveshare RP2350-USB-A** | USB-A takes the stick, USB-C is for power and updates |
| Connector | **JST PH, 4 pins, 2.0 mm pitch**, female, pre-crimped cable | Mates with CN106 (B4B-PH-K-S). Housing PHR-4 if you crimp your own |
| Internal cable | 3 wires, **at least 40-45 cm** | From CN106 to outside the case with some slack. Pre-crimped cables are often 10-20 cm: extend them |
| Power, version A | 5 V USB power supply and USB-C cable | No soldering inside the player |
| Power, version B | See below | Needs soldering inside the player |
| For the first install | One blank CD-R and a CD burner | |
| Optional | 3D printed case: RP holder, RP cover, LED diffuser | [Models](../../hardware/3d-models), work in progress |

The wires do have to be connected to the RP2350 board. That soldering is on the board, not on the player.

## The connection: CN106

CN106 is a 4-pin connector on the player's MAIN board. The service manual calls it "UPDATE CONNECTOR, only designer uses". It carries a 3.3 V serial port, the same level the RP2350 uses, so no adapter is needed.

| CN106 pin | Signal | Goes to |
|---|---|---|
| 1 | CPUTXD, player transmits | **GP1** (RX) |
| 2 | CPURXD, player receives | **GP0** (TX) |
| 3 | V+3, 3.3 V supply | **Leave it unconnected** |
| 4 | GND (GNDD on the schematic) | **GND** |

TX and RX are crossed: each side's transmitter goes to the other side's receiver. Do not trust wire colours on pre-made cables, because they are not standard: find pin 1 on the board and follow each wire with a multimeter.

## Version A: external power (recommended)

![Version A](../img/wiring-A-en.svg)

Power the board from its USB-C port with a 5 V supply. Three wires go to CN106 and nothing is soldered in the player. Unplug the connector and the hardware is back to original.

For normal use, turn the board and the player on and off together, for example with the same switched power strip, and do not leave the board powered for days with the player off: its signal reaches the player's processor directly. This comes from the schematic and is only a precaution: no damage has been seen.

If you hear a hum with USB-C connected to a computer or a charger, try another power supply. Never remove the earth connection of your mixer or computer.

## Version B: power from inside the player

![Version B](../img/wiring-B-en.svg)

> [!WARNING]
> Version B is **derived from the service manual schematic and has not been tested on hardware**. It needs soldering close to the mains side of the player. A mistake, or too much current, can blow fuses that are soldered to the board, and the player will not start until they are replaced.

This way the board turns on and off with the player. You can also mount the board inside, with a hole for the USB-A port wherever you like. Before drilling, check that the spot is clear of the CD mechanism, the transformer and the boards, and remove all metal chips.

How the player makes its 5 V:

```
V+8B (C910) ─ IC907, 500 mA fuse ─ IC911 BA05T, 5 V regulator ─┬─ IC909, 400 mA fuse ─ V+5D, player logic
                                                               └─ CN904 pin 3
```

Choose B1 **or** B2, never both. B2 is the recommended one. In both cases the 5 V wire goes to the board's 5V pin. Before you solder: unplug the player, let the capacitors discharge and measure. If a fuse blows, replace it only with one of the same type and rating.

**B1, straight from the 5 V regulator.** This is the 5 V point with the most current available: **CN904 pin 3** (5 V) and **CN904 pin 2** (GND), on the small regulator board. It sits before the 400 mA fuse. The player, the RP2350 and the stick still share the **500 mA** of IC907, and the service manual does not say how much the player itself draws. Measure it first, and use only low-power sticks. The extra current also makes the IC911 regulator run hotter.

> [!CAUTION]
> The pins next to it carry other voltages: **pin 4 is about 10 V and pin 1 about 8 V**. A solder bridge between pins 3 and 4 sends 10 V into the board, the stick and the player's logic. Check with a multimeter before you restore power.

**B2, from the 8 V rail with a step-down converter.** The option with more margin: take **V+8B across C910** (about 8 V), before fuses IC907 and IC913, through **your own 1 A fuse**, into a small **5 V step-down converter rated for at least 1 A**. The converter must accept well over 8 V at its input. Make sure it is C910 and not the nearby C911, which is on the 10 V rail, and check the polarity. Set and check 5.0 V before connecting the board. The spare capacity of the transformer is not documented, so check that it does not overheat.

Do not take power from CN106 pin 3: it is the 3.3 V supply of the player's logic.

> [!CAUTION]
> On this board the 5 V lines of USB-A and USB-C are joined, with no protection between them. With version B, never connect USB-C to a computer or a power supply unless the cable's 5 V wire is disconnected (data-only cable), or the internal supply is disconnected.

## Case

The [3D models](../../hardware/3d-models) are a **work in progress**: RP holder, RP cover and LED diffuser. Feel free to design your own solution, and share it if you do. They are derived from the *Waveshare RP2350-USB-A Case* by **barrenechea** (Printables 1261378, CC BY 4.0).
