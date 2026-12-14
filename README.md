# Ivy — a little companion for your desk

<p align="center"><img src="docs/ivy.png" alt="Ivy" width="420"></p>

**Ivy** is a desk robot with a personality, built on the **ESP32-S3**. Its face is an OLED, and it reacts to touch, motion, sound, music, the camera and voice commands. It has a daily life of its own: it eats, takes baths, keeps itself busy and sleeps at night. Everything runs **on the robot itself, with no internet**.

> Designed and built by Arvin Saghafi — Computer Engineering student, University of Tabriz

The robot's behaviour core (`lib/robot_core`) is a C++ library with no hardware dependencies. The same code runs on the robot, in the desktop simulator and in the tests, so every behaviour can be seen and tested before touching any hardware.

---

## Contents
1. [What it does](#what-it-does)
2. [Parts and wiring](#parts-and-wiring)
3. [Building and uploading](#building-and-uploading)
4. [Using the robot](#using-the-robot)
5. [Serial commands](#serial-commands)
6. [Folder layout](#folder-layout)
7. [Troubleshooting](#troubleshooting)

---

## What it does

**Personality and memory**
- An inner state (happiness, energy, excitement) that changes with everything that happens and shows in its face and voice.
- Affection that grows with petting and play and is remembered across power-offs; a morning greeting, and missing you after a few hours of no attention.
- Getting used to things: the first loud noise makes it jump, the next ones less, then it just blinks.

**Touch (two TTP223s: head and back):** short touch, petting (blushing and hearts), tickling, and getting annoyed by non-stop touching. Touch is only for the character: there is no touch menu.

**Motion (BMI160):** gentle and hard shakes, knocks, being tossed in the air, falling, being turned upside down, and dozing off when laid on its back.

**Camera (no image is ever stored):** follows people with its eyes, says hello when someone shows up, follows someone who stayed with its eyes as they walk out (a little sad), and plays peekaboo (hand over the camera → "found you!"). Face detection can be tried with `FACE=1`: it then also copies a head tilt and a smile.

**Sound and music (INMP441):**
- Tells real music apart from talking, fans and room noise, and dances to the beat; it moves more in the loud parts of the song.
- Jumps at sudden noises.
- Automatic microphone sensitivity: full sensitivity in a normal room, turned down only when the sound keeps hitting the ceiling (car, party), then slowly brought back.
- Plays about 25 sounds it synthesises itself, through PWM and a MOSFET.

**Voice commands:** say **"Hey Ivy"** (a "!" appears between the eyes), then one of these:

| Command | What it does |
|---|---|
| what time is it | the time |
| roll the dice / flip a coin | two dice / heads or tails |
| dance | dances |
| go to sleep | yawns and sleeps |
| i love you | blushes, hearts |
| hello / how are you | says hello / shows how it feels |
| time to eat, eat pizza (toast, an egg, cereal, kebab, noodles, a burger, soup, salad) | a meal |
| take a bath | a bath |
| read a book / drink some tea / start coding | hobbies |
| draw something, draw a house (a cat, a flower, the sun, a heart, yourself, a car) | drawing |
| look at me | looks at you for a few seconds |
| sorry / i am sorry / forgive me / please forgive me | forgives you (two insults need two sorries) — or "for what?". While it's hurt, "i am sad" counts as a sorry too (the two sound alike) |
| shut up, i hate you, you are stupid, bad robot … | hurt (it never swears back); twice in a row: it sulks |
| well done / you are smart / you are the best | shy and proud |
| give me a kiss / kiss me | sends you a kiss (not while it's hurt) |
| do you love me | depends on how close you two are |
| bye ivy / goodbye / thank you / i am sad | a sad wave / a small happy / it comforts you |
| **we won** / we did it / you won / i won | a 23-second victory show: a gasp, fireworks, a fanfare, "IEEE" with confetti, a very happy dance and "I ♥ IEEE" (holding the head ends it; serial `WIN`) |

Instead of a command you can **clap twice**: the robot plays a piece of a song, sunglasses drop onto its eyes and it dances to the end of the song. Speech recognition runs entirely on the robot (ESP-SR: WakeNet and MultiNet7).

**Tools (by voice only):** the clock, two dice and a coin flip — shown for a moment, then back to the face.

**Daily life:** night sleep when the lights go off (waking up happy when petted, grumpy when knocked), three meals from 9 dishes followed by brushing its teeth, a bath every other night, hobbies (coding, a book, tea, 7 drawings) and the occasional hiccup.

**Birthday:** set its owner's birthday (Persian calendar) with `BDAY=` and it celebrates that day: a cake, a birthday song and candles you have to blow out.

**Battery:** reads the battery level, says when it is getting low, and protects a critically low battery with deep sleep.

**Web page:** live log, commands, camera view (`ivy.local/cam`) and firmware upload over Wi-Fi.

---

## Parts and wiring

### Parts
| Part | Job |
|---|---|
| **ESP32-S3-CAM (HW-679, N16R8)** with an OV2640 camera | the brain: 16 MB flash, 8 MB PSRAM |
| **1.3" OLED** (SH1106, I2C) | the face |
| **BMI160** | accelerometer and gyroscope |
| **ADS1115** | analog inputs: light, battery, back touch |
| **DS3231** | clock |
| **INMP441** | digital microphone (I2S) |
| **Two TTP223s** | head and back touch |
| **LDR** + 10k resistor | room light |
| **3 cm speaker** (8 Ω, 2 W) + **IRLZ44N** + 1N5819 | sound |
| **Coin vibration motor** + **2N3904** + 1N4148 | vibration |
| **2000 mAh LiPo** + **TP4056 charger (USB-C)** + **switch** + **MT3608 boost** | power |
| 470 µF and 10 nF capacitors, BOOT and RESET buttons, resistors (100 Ω, 1k, 10k ×3, 100k ×2) | on the board |

### Power
Battery → charger → switch → MT3608 (set to **5 V**) → the ESP board's 5V pin and the speaker's positive. The ESP board's own regulator makes the **3.3V** line for the modules. The switch sits between the charger and the boost, so the robot charges even when it is off. The 470 µF and 10 nF capacitors are on the 5V line.

### Pins
| ESP pin | Goes to |
|---|---|
| 41 / 40 | shared SDA / SCL: OLED, BMI160, ADS1115, DS3231 |
| 14 / 19 / 20 | microphone SCK / WS / SD (microphone **L/R pin to GND**) |
| 39 | head TTP output |
| 38 | speaker: → 100 Ω → IRLZ44N gate (10k from gate to GND). Drain to the speaker's negative, speaker's positive to 5V, and a 1N5819 across the speaker |
| 47 | motor: → 1k → 2N3904 base. Collector to the motor's negative, motor's positive to 3.3V, and a 1N4148 across the motor |
| ADS A0 | LDR (3.3V → LDR → A0 → 10k → GND) |
| ADS A1 | battery after the switch: → 100k → A1 → 100k → GND |
| ADS A2 | back TTP output |
| RX | 10k resistor to 3.3V |
| RST / 0 | RESET and BOOT buttons |

- I2C addresses: OLED `0x3C`, ADS1115 `0x48`, DS3231 `0x68`, BMI160 `0x69` (SAO and CS to 3.3V).
- Pins 38, 39 and 40 are also wired to the SD card slot, so **don't put an SD card in the board.**
- Pin definitions: `firmware/src/config/Pins.h`.

### Board
The circuit is on one **two-layer PCB** (31.6 × 41.2 mm): the ESP plugs into the front, and all the other parts and wires are on the back. Fabrication files, the parts list and the soldering order are in `hardware/pcb/`.

The previous version, **two stacked perfboards**, is still in `hardware/perfboard/` (open `perfboard.html` in a browser).

### Body
The body is generated by a Python script in Blender (`Body/desk_companion_body.py` and `Body/DeskCompanion_Body.blend`). The arms turn on ball-and-socket joints, and the legs lock in standing and sitting positions with a spring latch.
- **Printing:** PLA, 0.12–0.16 mm layers, three walls; print the legs standing on their feet with no supports. Keep supports out of the joint sockets, the leg-lock tab and the tapered holes in the waist.
- **STL:** set `EXPORT_DIR` in the script to a folder and run it.
- **To buy:** an M3×45 screw, an M3 barrel nut and two washers for the legs; two 3 mm rods, about 12 mm long, for the shoulders.

---

## Building and uploading

### Simulator (no parts needed)
```bash
cmake -S . -B build
cmake --build build -j
./build/sim/robot_sim            # Windows: build\sim\robot_sim.exe
```
Or open the root `CMakeLists.txt` in **Qt Creator** and run `robot_sim`. If Qt isn't found: `-DCMAKE_PREFIX_PATH=C:/Qt/6.7.2/mingw_64`. Everything (touch, shaking, a person in front of the camera, lights, music, voice commands, skipping time) can be done with the buttons beside the window; `robot_sim --selftest` tries them all by itself.

### Tests
```bash
./build/robot_tests              # all of them (348 tests)
./build/robot_tests Voice        # only tests with Voice in their name
```

### Firmware
1. Install VS Code and the **PlatformIO IDE** extension, and open **only the `firmware/` folder**.
2. Connect a USB-serial adapter to the PROG pads (TX, RX, GND; if it doesn't work, swap TX and RX).
3. **Hold BOOT, tap RESET, release BOOT**, then Upload. The speech models are written with every upload too (about a minute longer).
4. After uploading, press **RESET** and open the Monitor at **115200**. The log is also saved in `firmware/logs/`.

The first time, PlatformIO downloads the pioarduino platform (Arduino-ESP32 3.x) by itself.

**Wi-Fi:** `WIFI=name,password` connects it to your home Wi-Fi; until it is connected it creates its own network, `Ivy-setup` (default password `ivy12345`, change it with `WEBPASS=`). The robot's page: `http://ivy.local`. Wireless upload: `pio run -e esp32s3_ota -t upload` (or the Upload button with the `esp32s3_ota` env) — `ota_upload.py` sends the file to the robot's page and waits until it is back. A new firmware is on trial: if nobody reaches its page within 5 minutes, or it crashes before that, the robot goes back to the previous firmware by itself.

**The clap-twice song** is not in the repository (the real song belongs to its artist). Make one from any audio file:
```bash
python tools/python/make_song_clip.py my_song.mp3      # needs ffmpeg and numpy
```
This creates `lib/robot_core/src/audio/SongClip.inc`, which is in `.gitignore` and stays on your own computer. Without it, the robot plays no song after the double clap.

### First power-on
The robot prints a report of its parts:
```
=== Ivy, the desk companion — firmware update 52 ===
  OLED (0x3C)                    OK
  BMI160                         OK
  DS3231 (0x68)                  OK
  microphone, light, battery, back pad:
    ADS1115 (0x48) OK
    ...
    mic      INMP441 OK (SCK 14, WS 19, SD 20)
  touch head (TTP223, GPIO 39)   OK
  ...
```
A missing part causes no trouble; everything else keeps working. Don't touch the touch pads while it powers on (they calibrate during the first half second).

**Accelerometer calibration (once per robot):** send `IMUCAL`. The robot tells you on its screen and in the log what to do: ① stand it upright ② lay it on its back ③ lay it on its side; each time, let go and leave it still for 1.5 seconds. From these three poses it works out both the sensor's zero error and how tilted the board is mounted in the head, and saves them.

---

## Using the robot

### Touch
| Action | Result |
|---|---|
| short touch on the head | a blink and a "boop" |
| hold a hand on the head or back | petting: a smiling face, then blushing and hearts |
| head and back, fast and one after another | tickling |

The clock, the dice and the coin only come by voice; a touch puts the face back at once.

### Sound
- **"Hey Ivy"**, then a command (table above).
- **"Hey Ivy"**, then **clap twice**, 0.2–0.9 seconds apart, firmly and within about a metre: the song and the sunglasses.
- Play it some music and it dances to the beat.

---

## Serial commands
Type them in the Serial Monitor (115200) or on the web page. Upper or lower case doesn't matter. `HELP` gives the full list.

| Command | What it does |
|---|---|
| `T=2026-11-21 15:10:00` | set the clock (or `tools/python/set_rtc.py`) |
| `BDAY` / `BDAY=8-11` / `BDAY=0` | birthday, Persian calendar: show / set (month-day) / forget |
| `PARTY` / `BLOW` | a birthday party right now / a fake blow on the candles |
| `STATUS` / `MEMORY` / `FORGET` | status / affection and days / wipe the memory |
| `CAL=1` / `CAL=0` | stream raw sensor values (for `serial_plot.py`) / stop |
| `NOSLEEP=1` / `NOSLEEP=0` | turn the night-time light sleep off and on |
| `GREET=1` / `GREET=0` | the hello for whoever the camera sees showing up (one a minute at most): on / off (remembered) |
| `TAP` / `PET` / `HELLO` | a fake touch or pet / the birthday animation |
| `SOLO` / `HICCUP` / `CLAP` | a hobby right now / hiccups / a fake loud noise |
| `MEAL` / `MEAL=B\|L\|D` / `BATH` / `ROUTINE` | meal / bath / today's times |
| `SONG` | the song with the sunglasses |
| `SAY: text` | write a message on the screen |
| `SOUNDS` / `LOUD=0.5` | all the sounds / volume (0.02 to 1) |
| `VOICE` / `VOICELIST` / `VTHR=0.2` | voice-command and clap stats / every phrase / confidence threshold |
| `MIC` / `MIC=AUTO` / `MIC=1.5` | microphone for music, sudden noises and blowing: automatic (default) or a fixed sensitivity of 0.5 to 4 (remembered) |
| `VMIC` / `VMIC=AUTO` / `VMIC=1.5` | the same for voice commands and clapping |
| `IMUCAL` / `IMUCAL=STOP` / `IMUCAL=0` | three-pose accelerometer calibration / stop halfway / back to the default |
| `SHAKE` / `SHAKE=0.35` | gentle-shake threshold in g (until reset) |
| `CAM` / `SNAP` / `AE=-2..2` | camera picture as text / a raw frame / exposure |
| `CAMFLIP` / `CAMMIRROR` / `ROTATE 90\|-90\|0` / `FPS=1..25` | image direction / rotation (remembered) / frames per second |
| `FACE` / `FACE=1` / `FACE=0` | face detection: what it costs / on / off (remembered; on, it copies a head tilt and a smile) |
| `PERF` | what its work costs right now: screen, camera, face detection, memory, voice |
| `LIFT=1` / `LIFT=0` | "0o0" when picked up, a little relief when set down: on / off (remembered) |
| `EMO` | the feelings now (joy, love, hurt, sad, lonely, fear, excited) — also as bars on the robot's page |
| `I2C` / `BUZZ` / `MEM` | I2C parts / vibration motor test / free memory (and the lowest since the start; `MEM=0` watches from now) |
| `WIFI` / `WIFI=name,password` / `WIFI=OFF` / `WEBPASS=…` | Wi-Fi status and setup / the page's password |
| `SLEEPLOG` | the night's sleep log |
| `LIGHT=0..1` / `SLEPT=8` / `IDLE=10` / `TESTMODE=1` | test commands |

---

## Folder layout

| Path | Contents |
|---|---|
| `lib/robot_core/src/` | **the core**, no hardware dependencies; all of the robot's logic |
| `…/behavior/` | personality: states, inner state, reactions, daily routine |
| `…/display/` | face rendering, expressions, the clock / dice / coin, messages |
| `…/audio/` | microphone conditioning, music detection (FFT), clap and blow detection, sound synthesis |
| `…/vision/` | vision: motion, light, following people, peekaboo |
| `…/sensing/`, `…/haptics/`, `…/ui/`, `…/voice/` | motion and accelerometer calibration, vibration, touch gestures, the voice tools, voice commands |
| `…/config/Config.h` | every tunable number of the behaviour |
| `firmware/` | PlatformIO project: drivers, tasks, voice commands, Wi-Fi and web page, serial console |
| `firmware/src/config/` | pins (`Pins.h`) and hardware settings (`FirmwareConfig.h`) |
| `sim/` | desktop simulator (Qt 6 or Qt 5) |
| `tests/` | unit tests |
| `support/` | signal synthesis for the tests |
| `tools/cpp/`, `tools/python/` | sound export, face gallery, music and vision evaluation, live sensor plot, clock setting, song making |
| `hardware/pcb/` | the main board (KiCad), its fabrication files and scripts |
| `hardware/perfboard/` | perfboard layout (previous version) |
| `Body/` | the body (Blender) |
| `docs/` | the pictures on this page |

---

## Troubleshooting

| Problem | What to do |
|---|---|
| a part says `NOT FOUND` at boot | check its wires with a multimeter. `I2C` shows which parts answer |
| the microphone is `OK` but hears nothing | with `CAL=1`, the first number on the `MIC` line should be about -60 to -45 in silence. If it sits at -120, connect the **L/R** pin to GND |
| noisy places (car, party) | keep `MIC=AUTO` (the default). The log says how much it turned down (`mic: loud here …`). If you set `MIC=` to a number before, send `MIC=AUTO`. A soft pad under the robot also cuts the car's vibration |
| it doesn't catch "Hey Ivy" | `VOICE` shows what it heard. Lower the threshold with `VTHR=` |
| it doesn't catch the claps | clap after its "wooy?", harder and closer. `VOICE` shows how many claps it heard |
| the eyes are tilted, or it is slow to notice it's on its back | `IMUCAL` |
| the sound is too loud or too quiet | try `LOUD=` and put the good number in `kSpeakerSwing` |
| the OLED picture is garbled | set `kOledType` to `SSD1306` in `FirmwareConfig.h` |
| the camera doesn't start | the log says why; reseat the camera cable. `CAMCLK=10` for a long cable |
| the time is wrong | `T=` or `set_rtc.py`. Without a DS3231 the clock starts at 12:00 |
| the robot resets or hangs for no reason | check the log in `firmware/logs/` (errors are printed with file and line). Disconnect the TX and RX wires of an adapter that has no power |
| the TTPs feel touches by themselves | keep their wires away from the microphone's SCK and WS wires |
