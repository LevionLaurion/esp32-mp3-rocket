// Pins of the ESP32-S3 N16R8 board, number = GPIO. Plans: wiring/

#pragma once

// Display ST7789V2, 240 x 280, own SPI bus
#define PIN_LCD_DIN   21
#define PIN_LCD_CLK   10
#define PIN_LCD_CS    11
#define PIN_LCD_DC    12
#define PIN_LCD_RST   13
#define PIN_LCD_BL    14

// Touch CST816T, I2C
#define PIN_TP_SDA    15
#define PIN_TP_SCL    16
#define PIN_TP_RST    17
#define PIN_TP_IRQ    18

// Audio BFF: SD card and MAX98357A amplifier
#define PIN_SD_CS     4
#define PIN_SD_SCK    39
#define PIN_SD_MISO   40
#define PIN_SD_MOSI   41
#define PIN_I2S_DOUT  5
#define PIN_I2S_LRC   6
#define PIN_I2S_BCLK  7

// NFC reader PN532, serial (HSU)
#define PIN_NFC_RX    1       // pad SDA of the reader (sends)
#define PIN_NFC_TX    2       // pad SCL of the reader (receives)

// Foot: resistor ladder of the buttons, LED chain via 100 Ohm
#define PIN_TASTER    8
#define PIN_LICHT     47
#define PIN_LED_BOARD 48      // RGB LED on the board
#define PIN_KUPPEL    42      // WS2811 in the dome, via 100 Ohm

// GPIO 19 and 20 belong to the USB cable from the foot.
