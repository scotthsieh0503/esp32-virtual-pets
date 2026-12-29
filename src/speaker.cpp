#include "speaker.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <Wire.h>

#include "board.h"

static I2SClass i2s;

static bool writeReg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Playback-only setup, following the ES8311 driver in Waveshare's example for this
// board. The clock values are for 16 kHz with a 4.096 MHz (256x) master clock.
static bool startCodec(int volume) {
  static const uint8_t setup[][2] = {
      {0x00, 0x1F}, {0x00, 0x00}, {0x00, 0x80},                // reset, power on
      {0x01, 0x3F},                                            // all clocks, from MCLK pin
      {0x02, 0x00}, {0x03, 0x10}, {0x04, 0x10}, {0x05, 0x00},  // dividers
      {0x06, 0x03}, {0x07, 0x00}, {0x08, 0xFF},
      {0x09, 0x0C}, {0x0A, 0x0C},                              // 16-bit I2S
      {0x0D, 0x01}, {0x0E, 0x02}, {0x12, 0x00}, {0x13, 0x10},  // analog power, DAC, output
      {0x1C, 0x6A}, {0x37, 0x08},                              // bypass equalizers
  };
  for (auto& r : setup)
    if (!writeReg(r[0], r[1])) return false;
  volume = constrain(volume, 0, 100);
  return writeReg(0x32, volume ? volume * 256 / 100 - 1 : 0);
}

static void speakerTask(void* arg) {
  Synth& synth = *static_cast<Synth*>(arg);
  constexpr int N = 160;  // 10 ms
  static int16_t mono[N], stereo[N * 2];
  int quiet = 0;
  bool amp = false;
  for (;;) {
    if (synth.active()) {
      quiet = 0;
      if (!amp) { digitalWrite(AMP_ENABLE, HIGH); amp = true; }
    } else if (amp && ++quiet > 50) {  // let the last note leave the buffer first
      digitalWrite(AMP_ENABLE, LOW);
      amp = false;
    }
    synth.fill(mono, N);
    for (int i = 0; i < N; i++) stereo[2 * i] = stereo[2 * i + 1] = mono[i];
    if (!i2s.write(reinterpret_cast<uint8_t*>(stereo), sizeof stereo)) vTaskDelay(pdMS_TO_TICKS(10));
  }
}

bool startSpeaker(Synth& synth, int volume) {
  pinMode(AMP_ENABLE, OUTPUT);
  digitalWrite(AMP_ENABLE, LOW);
  i2s.setPins(I2S_BCLK, I2S_LRCK, I2S_DOUT, -1, I2S_MCLK);
  if (!i2s.begin(I2S_MODE_STD, Synth::kRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) return false;
  if (!startCodec(volume)) return false;
  return xTaskCreatePinnedToCore(speakerTask, "speaker", 4096, &synth, 3, nullptr, 0) == pdPASS;
}
