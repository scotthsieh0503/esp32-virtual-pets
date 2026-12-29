// Desktop emulator: runs the same game code as the board in an SDL window.
//
//   emulator                 play with the mouse
//   emulator --script FILE   no window; run commands and write screenshots (see README)
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <vector>

#include "app.h"

static constexpr int kStrip = 58;  // same strip height as the board
static std::vector<uint16_t> frame(kScreen* kScreen);

static void renderFrame(const App& app) {
  for (int y = 0; y < kScreen; y += kStrip) {
    Canvas c(frame.data() + y * kScreen, y, std::min(kScreen, y + kStrip));
    app.render(c);
  }
}

// The real glass is round, so hide the corners.
static void maskCorners() {
  for (int y = 0; y < kScreen; y++)
    for (int x = 0; x < kScreen; x++)
      if (std::hypot(x + 0.5f - kMid, y + 0.5f - kMid) > kMid) frame[y * kScreen + x] = 0x0841;
}

static bool loadFrom(App& app, const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::vector<char> d((std::istreambuf_iterator<char>(f)), {});
  return app.load(reinterpret_cast<uint8_t*>(d.data()), d.size());
}

static void saveTo(const App& app, const std::string& path) {
  uint8_t d[App::kSaveSize];
  app.save(d);
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<char*>(d), sizeof d);
}

static void screenshot(const App& app, const std::string& path) {
  renderFrame(app);
  maskCorners();
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(frame.data(), kScreen, kScreen, 16, kScreen * 2, SDL_PIXELFORMAT_RGB565);
  if (!s || SDL_SaveBMP(s, path.c_str())) std::cerr << "screenshot failed: " << SDL_GetError() << "\n";
  SDL_FreeSurface(s);
}

static int macMinutes() {
  std::time_t t = std::time(nullptr);
  std::tm* l = std::localtime(&t);
  return l->tm_hour * 60 + l->tm_min;
}

static void audioCallback(void* synth, Uint8* out, int bytes) {
  static_cast<Synth*>(synth)->fill(reinterpret_cast<int16_t*>(out), bytes / 2);
}

static SDL_AudioDeviceID openAudio(Synth& synth) {
  SDL_AudioSpec want{};
  want.freq = Synth::kRate;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512;
  want.callback = audioCallback;
  want.userdata = &synth;
  SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
  if (dev) SDL_PauseAudioDevice(dev, 0);
  else std::cerr << "no sound: " << SDL_GetError() << "\n";
  return dev;
}

static int runScript(const char* path) {
  std::ifstream in(path);
  if (!in) { std::cerr << "cannot open " << path << "\n"; return 1; }
  App app;
  app.begin(1234);
  auto run = [&](int ms, int speed) {
    for (; ms > 0; ms -= 33) app.update(33, 33 * speed);
  };
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream a(line);
    std::string cmd, file;
    float x = 0, y = 0;
    if (!(a >> cmd) || cmd[0] == '#') continue;
    if (cmd == "tap") { a >> x >> y; app.touch(true, x, y); run(66, 1); app.touch(false, x, y); run(33, 1); }
    else if (cmd == "hold") { int ms = 0; a >> x >> y >> ms; app.touch(true, x, y); run(ms, 1); app.touch(false, x, y); run(33, 1); }
    else if (cmd == "rub") {
      int ms = 0; a >> ms;
      for (float k = 0; ms > 0; ms -= 33, k += 0.4f) { app.touch(true, kMid + std::sin(k) * 50, 240); run(33, 1); }
      app.touch(false, kMid, 240);
    }
    else if (cmd == "wait") { int ms = 0; a >> ms; run(ms, 1); }
    else if (cmd == "skip") { int sec = 0; a >> sec; app.update(33, sec * 1000); }
    else if (cmd == "clock") { int m = 0; a >> m; app.setClock(m); }
    else if (cmd == "home") app.goHome();
    else if (cmd == "shot") { a >> file; screenshot(app, file); }
    else { std::cerr << "unknown command: " << line << "\n"; return 1; }
  }
  return 0;
}

int main(int argc, char** argv) {
  if (argc == 3 && !std::strcmp(argv[1], "--script")) return runScript(argv[2]);
  const std::string saveFile = argc > 1 ? argv[1] : "emulator.sav";

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { std::cerr << SDL_GetError() << "\n"; return 1; }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  SDL_Window* win = SDL_CreateWindow("Virtual Pets", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 600, 600,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
  if (!win || !ren) { std::cerr << SDL_GetError() << "\n"; return 1; }
  SDL_RenderSetLogicalSize(ren, kScreen, kScreen);
  SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, kScreen, kScreen);

  App app;
  app.begin(std::random_device{}());
  loadFrom(app, saveFile);
  Synth synth;
  SDL_AudioDeviceID audio = openAudio(synth);

  const int speeds[] = {1, 10, 60, 600};
  int speed = 0, clockOffset = 0;
  bool running = true, down = false;
  float mx = 0, my = 0;
  auto title = [&] {
    char t[96];
    std::snprintf(t, sizeof t, "Virtual Pets  -  time x%d  (1-4 speed, H home, N next stage)", speeds[speed]);
    SDL_SetWindowTitle(win, t);
  };
  title();
  uint32_t last = SDL_GetTicks();
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) running = false;
      // Mouse events are already in logical 466x466 coordinates.
      if (e.type == SDL_MOUSEBUTTONDOWN) { down = true; mx = e.button.x; my = e.button.y; app.touch(true, mx, my); }
      if (e.type == SDL_MOUSEMOTION && down) { mx = e.motion.x; my = e.motion.y; app.touch(true, mx, my); }
      if (e.type == SDL_MOUSEBUTTONUP) { down = false; app.touch(false, mx, my); }
      if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        SDL_Keycode k = e.key.keysym.sym;
        if (k == SDLK_ESCAPE) running = false;
        if (k == SDLK_h) app.goHome();
        if (k >= SDLK_1 && k <= SDLK_4) { speed = k - SDLK_1; title(); }
        if (k == SDLK_n) {  // skip the waiting for the pet on screen; meals still count
          PetState s = app.pet(app.current()).state();
          s.stageSec += 4 * 60 * 60;
          app.pet(app.current()).restore(s);
        }
      }
    }
    uint32_t now = SDL_GetTicks(), dt = std::min<uint32_t>(now - last, 100);
    last = now;
    app.setClock((macMinutes() + clockOffset) % 1440);
    app.update(dt, dt * speeds[speed]);
    // Changing the clock here only affects the emulator, not this computer.
    if (int m; app.takeClockChange(m)) clockOffset = (m - macMinutes() + 1440) % 1440;
    synth.setVolume(app.volume());
    Uint8 light = Uint8(55 + 20 * app.brightness());
    SDL_SetTextureColorMod(tex, light, light, light);
    for (Sfx s; app.nextSound(s);) synth.play(s);
    if (app.takeSaveRequest()) saveTo(app, saveFile);

    renderFrame(app);
    maskCorners();
    SDL_UpdateTexture(tex, nullptr, frame.data(), kScreen * 2);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, nullptr, nullptr);
    SDL_RenderPresent(ren);
    SDL_Delay(5);
  }
  saveTo(app, saveFile);
  if (audio) SDL_CloseAudioDevice(audio);
  SDL_Quit();
}
