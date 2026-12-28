# Parts list

## Electronics

| Qty | Part |
|--:|---|
| 1 | ESP32-S3 N16R8 dev board, 2 x 22 pins |
| 1 | Touch display 1.69", 240x280, ST7789V2 + CST816T |
| 1 | PN532 V3 NFC reader |
| 1 | Adafruit Audio BFF (5769): MAX98357A amp + microSD slot |
| 1 | microSD card |
| 1 | Visaton BF 45 speaker, 8 ohm |
| 1 | Seeed Grove RGB LED ring, 20x WS2813 Mini |
| 3 | WS2811 pixel boards (2 in the foot, 1 in the dome) |
| 2 | RGB LED 5 mm, **common anode** (dome) |
| 3 | Lit push buttons TS-G010 (green, white, red) |
| 1 | Metal push button 12 mm, RGB, momentary, 3-6 V |
| 1 | USB-C board 21.5 x 12 mm with 2x 5.1k on CC |
| 1 per figure | NFC sticker 25 mm, thinner than 0.4 mm |
| 1 each | Capacitor 100 nF, resistor 10k |
| 3 / 2 / 2 / 4 | Resistors 2k / 1k / 330 / 100 ohm |
| | Female headers, wire AWG 28 and AWG 30, heat shrink |

## Hardware

Where each screw goes: [assembly plan](assembly/assembly.pdf)

| Qty | Part | For |
|--:|---|---|
| 3 | M3x50 cap head | base |
| 2 | M3x16 cap head + 8 washers | speaker |
| 2 | M3x6 | USB-C board |
| 7 | M3x12 countersunk | fins, cone |
| 9 | M3x8 countersunk | buttons, platform, dome |
| 4 + 4 | M2x4 and M2x8 countersunk | display |
| 3 / 6 / 12 | Heat-set inserts M3x6x5 / M3x5x5 / M3x4x5 | |
| 4 | Heat-set inserts M2x4x3.2 | display box |
| 2 | Loose pins 3 x 5 mm | dome crescent |
| 3 | Rubber feet 12 x 3 mm | |
| 8 | Steel stick-on weights, 5 g | base |
| | Ferrite sheet 0.3 mm, polyester wadding, 2-part epoxy | |

## Printed

PETG for the case, clear PETG for dome and base plate, TPU 95A for the two seals. Files in [`print/case`](print/case).
Print 3x `05_fin`, `16_button_insert` and `19_button_socket`, everything else once.
