# Virtual pets

A Tamagotchi-style game with a dinosaur and a panda, for the Waveshare
ESP32-S3-Touch-AMOLED-1.75C. The same game code runs in a desktop emulator.

## Play and develop

| Command | What it does |
|---|---|
| `make run` | Play in the emulator (needs SDL2: `brew install sdl2`) |
| `make test` | Check the game rules |
| `make flash` | Build and upload to the board (needs `uv`) |
| `make clock` | Set the board's clock from this computer |
| `make monitor` | Show the board's log |

Emulator: the mouse is your finger. `1`-`4` run time at x1, x10, x60 or x600,
`N` skips the waiting part of the current stage (a baby still needs its meals),
`H` is the board's BOOT button (back to the pet), `Esc` quits. Progress is kept in `emulator.sav`;
delete it to start fresh.

## How the pets work

- **Dinosaur:** egg -> baby -> little -> big. Rub the egg to hatch it sooner. What the
  *baby* eats decides what it becomes: mostly leaves makes a triceratops, mostly meat
  a T-Rex. A tie goes to the last meal. Dots in the food menu show the count so far.
- **Panda:** starts as a baby and eats bamboo or apples.
- The circles at the top are food, happiness, energy and cleanliness.
- Pets can get sad or sick, but they never die and can always be made better.
- The pet lives only while the board is on. Time stops when it is off.
- Picking a pet is permanent: the board opens that pet from then on. Only starting it
  over brings the choice back. The other pet is paused meanwhile.
- The BOOT button (`H` in the emulator) leaves any menu and returns to the pet.
- A short press of the PWR button turns the screen off or on. The pet carries on living
  in the dark. The screen also turns off by itself when untouched; a tap wakes it.
- The gear opens settings. Page 1 has volume, brightness and the clock: tap the speaker
  to mute, and hold a clock arrow to move faster. Swipe or tap the edge arrow for page 2:
  screen auto-off after 10, 20, 30 or 60 seconds (board only), and START OVER.
- The board has no battery-backed clock, so it forgets the time when fully powered off.
  It then hides the clock until you set it again.
- The board is silent while its screen is off.
- START OVER in settings (or holding the pet's name) says goodbye to the pet and brings
  back the choice. It asks first, and YES must be held.

## Where things are

| Path | Contents |
|---|---|
| `lib/petcore/src/tuning.h` | All timings and amounts. **Start here to change the feel.** |
| `lib/petcore/src/pet.*` | Rules: growing, needs, food |
| `lib/petcore/src/app.*` | Screens, touch, animation, star game, saving |
| `lib/petcore/src/art.*` | Drawings of pets, food, icons, scenery |
| `lib/petcore/src/canvas.*` | Shape and text renderer |
| `lib/petcore/src/sound.*` | Sound effects, written as short lists of notes |
| `emulator/`, `src/` | Desktop window / board hardware |

If you change `PetState`, bump `kSaveVersion` in `app.cpp`; old saves are then ignored.

## Testing without hands

`build/emulator --script FILE` runs commands and writes screenshots, one per line:
`tap X Y`, `hold X Y MS`, `rub MS`, `clock MINUTES`, `wait MS`, `skip SECONDS`, `home`, `shot FILE.bmp`.

The board accepts `tap X Y`, `speed N`, `time HH:MM`, `power` and `home` over USB serial.

## Restoring the original firmware

A full copy of what was on the board is in `backup/` (not in git, since it may hold
Wi-Fi details):

    uvx --from esptool esptool.py --port /dev/cu.usbmodem211401 write_flash 0 backup/original-firmware.bin
