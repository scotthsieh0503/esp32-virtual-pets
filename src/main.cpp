// Board firmware: connects the shared game (lib/petcore) to the real screen,
// touch panel, button and flash storage. Game changes don't belong here.
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <TouchDrvCSTXXX.hpp>
#include <Wire.h>

#include <sys/time.h>

#include <atomic>

#include "app.h"
#include "board.h"
#include "speaker.h"

static constexpr int kStrip = 58;  // rows drawn at once; must be even for this panel
static constexpr int kCodecVolume = 75;  // speaker chip, 0..100; 75 is its neutral level

static Arduino_DataBus* bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
static Arduino_CO5300* gfx = new Arduino_CO5300(bus, LCD_RESET, 0, kScreen, kScreen, LCD_COL_OFFSET, 0, 0, 0);
static TouchDrvCST92xx touchPanel;
static Preferences store;
static App app;
static Synth synth;
static bool speakerOk = false;
static bool touchOk = false;
static volatile bool touchIrq = false;

enum class Light : uint8_t { On, Dim, Off };
static Light light = Light::On;
static int backlight = -1;  // last value sent to the panel
static uint32_t lastActive = 0;
static bool switchedOff = false;   // by the power button; touching won't wake it
static bool swallowTouch = false;  // the touch that wakes the screen does nothing else
static uint32_t speed = 1;         // serial command "speed N"

static void IRAM_ATTR onTouch() { touchIrq = true; }

static void setLight(Light l) {
  if (l != light) {
    if (light == Light::Off) gfx->displayOn();
    if (l == Light::Off) {
      gfx->displayOff();
      Serial.printf("screen off, untouched for %u s\n", unsigned((millis() - lastActive) / 1000));
    }
    light = l;
  }
  if (l == Light::Off) return;
  int b = lround(255 * pow(app.brightness() / 10.0, 1.1));
  if (l == Light::Dim) b = max(8, b / 5);
  if (b != backlight) gfx->setBrightness(backlight = b);
}

// The board has no clock chip: the ESP32 keeps time while powered, and starts
// from zero after a power-off, which we report as "not known".
static constexpr time_t kClockBase = 1704067200;  // any midnight; the date isn't used
static int clockMinutes() {
  time_t t = time(nullptr);
  return t < kClockBase ? -1 : t % 86400 / 60;
}
static void setClockMinutes(int m) {
  timeval tv = {kClockBase + m * 60, 0};
  settimeofday(&tv, nullptr);
}

static void saveNow() {
  uint8_t d[App::kSaveSize];
  app.save(d);
  if (store.putBytes("pets", d, sizeof d) != sizeof d) Serial.println("save failed");
}

static void loadSaved() {
  uint8_t d[App::kSaveSize];
  size_t n = store.getBytesLength("pets");
  bool ok = n && n <= sizeof d && store.getBytes("pets", d, n) == n && app.load(d, n);
  Serial.println(ok ? "save loaded" : "no save, starting fresh");
}

static void wake() {
  switchedOff = false;
  if (light == Light::Off) swallowTouch = true;
  lastActive = millis();
  setLight(Light::On);
}

static void togglePower() {
  if (light == Light::Off) {
    wake();
    swallowTouch = false;
  } else {
    app.touch(false, 0, 0);  // let go of anything being held
    switchedOff = true;
  }
  Serial.printf("power button: screen %s\n", switchedOff ? "off" : "on");
}

static void handleTouch(bool down, int x, int y) {
  static bool was = false;
  static int lx = 0, ly = 0;
  if (switchedOff) {
    swallowTouch = down;  // a finger still down when it comes back on does nothing
    was = down;
    return;
  }
  if (down) {
    if (!was) { wake(); Serial.printf("touch %d %d\n", x, y); }
    lastActive = millis();
    lx = x; ly = y;
  }
  if (!swallowTouch && (down || was)) app.touch(down, lx, ly);
  if (!down) swallowTouch = false;
  was = down;
}

static void readTouch() {
  static bool down = false;
  static uint32_t seen = 0;
  if (!touchOk) return;
  // The panel signals while touched; also re-check if it goes quiet mid-touch.
  if (!touchIrq && !(down && millis() - seen > 80)) return;
  touchIrq = false;
  seen = millis();
  int16_t x[5], y[5];
  down = touchPanel.getPoint(x, y, touchPanel.getSupportTouchPoint()) > 0;
  handleTouch(down, down ? x[0] : 0, down ? y[0] : 0);
}

struct Button {
  int pin, pressed;  // level while pressed
  bool was = false;
  uint32_t changed = 0;
  void begin(int mode) { pinMode(pin, mode); was = digitalRead(pin) == pressed; }
  // 1 = just pressed, -1 = just released. heldMs is how long the last state lasted.
  int poll(uint32_t& heldMs) {
    bool is = digitalRead(pin) == pressed;
    if (is == was || millis() - changed < 40) return 0;
    heldMs = millis() - changed;
    changed = millis();
    was = is;
    return is ? 1 : -1;
  }
};
static Button bootButton{BTN_BOOT, LOW}, powerButton{BTN_PWR, HIGH};

static void readButtons() {
  uint32_t held = 0;
  if (bootButton.poll(held) == 1) {
    bool dark = light == Light::Off;
    wake();
    swallowTouch = false;
    if (!dark) app.goHome();
  }
  // Act on release of a short press: the press that starts the board, and the long
  // hold that shuts it down, shouldn't also flip the screen.
  static bool pressSeen = false;
  int p = powerButton.poll(held);
  if (p == 1) pressSeen = true;
  if (p == -1 && pressSeen && held < 1500) togglePower();
}

// Handy while developing: "tap X Y", "speed N", "home", "power", "time HH:MM" over USB serial.
static void readSerial() {
  static char line[40];
  static size_t n = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch != '\n' && ch != '\r') {
      if (n < sizeof line - 1) line[n++] = ch;
      continue;
    }
    line[n] = 0;
    n = 0;
    int a, b;
    if (sscanf(line, "tap %d %d", &a, &b) == 2) { wake(); swallowTouch = false; app.touch(true, a, b); app.touch(false, a, b); }
    else if (sscanf(line, "speed %d", &a) == 1) speed = constrain(a, 1, 600);
    else if (sscanf(line, "time %d:%d", &a, &b) == 2 && a >= 0 && a < 24 && b >= 0 && b < 60) {
      setClockMinutes(a * 60 + b);
      Serial.printf("clock set to %02d:%02d\n", a, b);
    }
    else if (!strcmp(line, "power")) togglePower();
    else if (!strcmp(line, "home")) { wake(); swallowTouch = false; app.goHome(); }
  }
}

// --- Drawing: both CPU cores take strips until the frame is done. The game
// state is only read while drawing, and the screen bus is shared by a lock. ---
static uint16_t* strips[2];
static std::atomic<int> nextY{kScreen};
static std::atomic<uint32_t> drawUs{0}, sendUs{0};
static SemaphoreHandle_t busLock, helperGo, helperDone;

static void drawStrips(uint16_t* buf) {
  for (int y; (y = nextY.fetch_add(kStrip)) < kScreen;) {
    int h = min(kStrip, kScreen - y);
    uint32_t t0 = micros();
    Canvas c(buf, y, y + h);
    app.render(c);
    // The panel wants big-endian pixels; swapping here keeps the shared bus free.
    uint32_t* w = reinterpret_cast<uint32_t*>(buf);
    for (int i = 0; i < kScreen * h / 2; i++) w[i] = (w[i] & 0x00FF00FF) << 8 | (w[i] >> 8 & 0x00FF00FF);
    drawUs += micros() - t0;
    xSemaphoreTake(busLock, portMAX_DELAY);
    t0 = micros();
    gfx->draw16bitBeRGBBitmap(0, y, buf, kScreen, h);
    sendUs += micros() - t0;
    xSemaphoreGive(busLock);
  }
}

static void helperTask(void*) {
  for (;;) {
    xSemaphoreTake(helperGo, portMAX_DELAY);
    drawStrips(strips[1]);
    xSemaphoreGive(helperDone);
  }
}

static void drawFrame() {
  nextY = 0;
  xSemaphoreGive(helperGo);
  drawStrips(strips[0]);
  xSemaphoreTake(helperDone, portMAX_DELAY);
}

static bool startDrawing() {
  for (auto& b : strips) {
    b = static_cast<uint16_t*>(heap_caps_malloc(kScreen * kStrip * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!b) return false;
  }
  busLock = xSemaphoreCreateMutex();
  helperGo = xSemaphoreCreateBinary();
  helperDone = xSemaphoreCreateBinary();
  return busLock && helperGo && helperDone &&
         xTaskCreatePinnedToCore(helperTask, "draw", 8192, nullptr, 1, nullptr, 0) == pdPASS;
}

static bool startTouch() {
  Wire.begin(IIC_SDA, IIC_SCL, 400000);
  touchPanel.setPins(TP_RST, TP_INT);
  if (!touchPanel.begin(Wire, TP_ADDR, IIC_SDA, IIC_SCL)) return false;
  touchPanel.reset();
  touchPanel.setMaxCoordinates(kScreen, kScreen);
  touchPanel.setMirrorXY(true, true);
  attachInterrupt(TP_INT, onTouch, FALLING);
  Serial.printf("touch: %s\n", touchPanel.getModelName());
  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // never stall the game when no computer is listening
  bootButton.begin(INPUT_PULLUP);
  powerButton.begin(INPUT);

  bool ready = startDrawing();
  if (!ready || !gfx->begin()) {
    for (;;) { Serial.println(ready ? "display failed to start" : "out of memory"); delay(2000); }
  }
  gfx->fillScreen(0);
  gfx->setBrightness(0);  // the first frame sets the real level

  touchOk = startTouch();
  if (!touchOk) Serial.println("touch panel not found");
  speakerOk = startSpeaker(synth, kCodecVolume);

  app.begin(esp_random());
  store.begin("virtualpets");
  loadSaved();
  lastActive = millis();
}

void loop() {
  static uint32_t last = millis(), frames = 0, statAt = millis();
  readSerial();
  readButtons();
  readTouch();

  uint32_t now = millis(), dt = now - last;
  last = now;
  app.setClock(clockMinutes());
  app.update(min<uint32_t>(dt, 100), dt * speed);  // pets keep living while the screen is off
  if (int m; app.takeClockChange(m)) setClockMinutes(m);
  synth.setVolume(app.volume());
  for (Sfx s; app.nextSound(s);)
    if (light != Light::Off) synth.play(s);  // stay quiet while the screen is off
  if (app.takeSaveRequest()) saveNow();

  uint32_t idle = millis() - lastActive;
  uint32_t off = app.screenOffSeconds() * 1000;
  uint32_t warn = min<uint32_t>(off / 3, 10 * 1000);  // dim first, as a hint
  setLight(switchedOff || idle > off ? Light::Off : idle > off - warn ? Light::Dim : Light::On);
  if (light == Light::Off) { delay(30); return; }

  drawFrame();

  frames++;
  if (millis() - statAt >= 5000) {
    Serial.printf("fps %.1f  off after %d s  clock %d  light %d  volume %d  draw %u ms  send %u ms  touch %s  speaker %s  free heap %u\n", frames * 1000.0f / (millis() - statAt),
                  app.screenOffSeconds(), clockMinutes(), backlight, app.volume(),
                  unsigned(drawUs / 1000 / frames), unsigned(sendUs / 1000 / frames),
                  touchOk ? touchPanel.getModelName() : "MISSING", speakerOk ? app.muted() ? "muted" : "on" : "MISSING",
                  unsigned(ESP.getFreeHeap()));
    drawUs = sendUs = 0;
    frames = 0;
    statAt = millis();
  }
}
