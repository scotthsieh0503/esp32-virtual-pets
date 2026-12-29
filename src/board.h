// Pins for the Waveshare ESP32-S3-Touch-AMOLED-1.75C, from Waveshare's
// pin_config.h (github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C).
#pragma once

#define LCD_CS 12
#define LCD_SCLK 38
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_RESET 1
#define LCD_COL_OFFSET 6

#define IIC_SDA 15
#define IIC_SCL 14
#define TP_INT 11
#define TP_RST 2
#define TP_ADDR 0x5A

#define BTN_BOOT 0  // low while pressed
#define BTN_PWR 3   // high while pressed; a long hold is handled by the power chip

// Speaker: ES8311 codec (setup over I2C, samples over I2S) and an amplifier
#define I2S_MCLK 16
#define I2S_BCLK 9
#define I2S_LRCK 45
#define I2S_DOUT 8
#define ES8311_ADDR 0x18
#define AMP_ENABLE 46
