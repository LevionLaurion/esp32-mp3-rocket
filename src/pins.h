// speakerrocket - Belegung am grossen Board (ESP32-S3 N16R8, 2 x 22 Stifte)
//
// Zahl = GPIO, wie auf dem Board gedruckt. Loetplan: doku/loetskizze_n16r8_v2
// und doku/loetskizze_bff_v1. Jeder Stift ist mit tools/stufentest_n16r8 am
// Geraet geprueft (20.12.2026).

#pragma once

// Display ST7789V2, 240 x 280, eigener SPI-Bus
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

// Audio BFF: SD-Karte und Verstaerker MAX98357A
#define PIN_SD_CS     4
#define PIN_SD_SCK    39
#define PIN_SD_MISO   40
#define PIN_SD_MOSI   41
#define PIN_I2S_DOUT  5
#define PIN_I2S_LRC   6
#define PIN_I2S_BCLK  7

// NFC-Leser PN532, seriell (HSU)
#define PIN_NFC_RX    1       // Pad SDA des Lesers, der Leser sendet
#define PIN_NFC_TX    2       // Pad SCL des Lesers, der Leser empfaengt

// Fuss: Widerstandsleiter der vier Taster, Lichtkette ueber 100 Ohm
#define PIN_TASTER    8
#define PIN_LICHT     47
#define PIN_LED_BOARD 48      // RGB-LED auf dem Board, zeigt den Metalltaster mit
#define PIN_KUPPEL    42      // WS2811 in der Kuppel, 2 LEDs auf die Figur, ueber 100 Ohm

// GPIO 19 und 20 gehoeren dem USB-Kabel aus dem Fuss.
