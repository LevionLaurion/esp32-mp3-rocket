# ESP32 MP3 Rocket

**A DIY music box for kids. Put a figure on top and the rocket takes off.**

<p align="center"><img src="photos/campfire.jpg" width="420" alt="Rocket with campfire figure"></p>

| Clock & weather | Racing game | Castle game |
|:-:|:-:|:-:|
| ![Clock](photos/clock.jpg) | ![Racing](photos/racing.jpg) | ![Castle](photos/castle.jpg) |

- MP3 stories and music from SD card, started by NFC figures
- Mini games: memory, racing, castle, falling blocks
- Campfire with crackling sound and synced lights, lava lamp, night light
- Clock and weather when idle
- Web page for parents: volume, quiet hours, time limits

## Moving pictures

While a story plays, the display shows little animated scenes. These are examples; you can let Claude [paint your own](tools/pictures/README.md) to match your stories.

| ![Lighthouse](tools/pictures/lighthouse.gif) | ![Sheep](tools/pictures/sheep.gif) | ![Fire engine](tools/pictures/fire_engine.gif) |
|:-:|:-:|:-:|

## Hardware

ESP32-S3 N16R8 · 240x280 touch display (ST7789V2, CST816T) · PN532 NFC reader · Adafruit Audio BFF · Visaton BF 45 speaker · WS2813 LED ring · 4 buttons · 3D-printed case (PETG)

**[Full parts list](PARTS.md)**

## Build

1. Print the parts in [`print`](print) and wire them up with [`wiring`](wiring) (plans in German).
2. Copy `include/secrets.example.h` to `include/secrets.h`, add your WiFi (or leave it empty).
3. Flash with [PlatformIO](https://platformio.org): `pio run -t upload`
4. Put your own MP3s on the SD card, one folder per album: `/A0001/01 Title - Album.mp3`

Optional: a nicer [web app](server/README.md) for a NUC or Raspberry Pi at home.

Music is not included. Code comments and the on-device texts are in German.

<p align="center"><img src="photos/campfire_2.jpg" width="260" alt="Campfire"> <img src="photos/racing_2.jpg" width="260" alt="Racing"></p>

## Safety

A hobby project, not a certified toy. Some figures have small parts that must be glued.

## License

Code: [GPL-3.0](LICENSE). Case, figures and photos: [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/).
