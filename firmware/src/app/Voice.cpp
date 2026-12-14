#include "app/Voice.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <freertos/stream_buffer.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

#include "app/Console.h"
#include "app/Shared.h"
#include "audio/ClapDetector.h"
#include "config/FirmwareConfig.h"
#include "events/Event.h"
#include "voice/VoiceCommands.h"

extern "C" {
#include "esp_afe_config.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_wn_iface.h"
#include "flite_g2p.h"
#include "model_path.h"
}

namespace app {
namespace voice {

namespace {

constexpr size_t kStreamBytes = 16000 * sizeof(int16_t);  // 1 s of speech in hand at most
// The recogniser's own limit for a command. Update 40: was 5760 — a command it didn't understand
// kept core 0 busy that long, past the 5 s of the task watchdog, which then restarted the robot.
// People say the command right after the name: 4 s is plenty.
constexpr uint32_t kCommandTimeoutMs = 4000;

StreamBufferHandle_t gStream = nullptr;
StaticStreamBuffer_t gStreamStruct;
int16_t* gFeedIn = nullptr;   // one chunk from the microphone
int16_t* gFeedBuf = nullptr;  // the same, laid out the way the AFE wants it
const esp_afe_sr_iface_t* gAfe = nullptr;
esp_afe_sr_data_t* gAfeData = nullptr;
const esp_mn_iface_t* gMn = nullptr;
model_iface_data_t* gMnData = nullptr;
std::atomic<bool> gReady{false};
std::atomic<bool> gListening{false};  // between its name and the end of the command (update 40)
std::atomic<int> gThrRequest{0};  // ×100, 0 = nothing to change
float gThreshold = fw::kVoiceThreshold;
std::atomic<uint32_t> gWakes{0}, gCommands{0}, gUnheard{0}, gClapSongs{0};
std::atomic<bool> gClapPair{false};  // update 44: two claps heard while listening (feed → detect task)
std::atomic<uint32_t> gClapsHeard{0};  // single claps in the last listening (VOICE)
std::atomic<uint32_t> gClapsIgnored{0};  // update 46/47: claps not counted because it was talking
std::atomic<float> gLastLevel{-99.0f};
char gWakeName[24] = "Hi ESP";  // the robot's name, from the wake word model on the chip (update 39)

// High-pass (twice, 4th order): the room's rumble below ~150 Hz goes.
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  void highPass(float fc, float fs) {
    const float w = 2.0f * 3.14159265f * fc / fs, c = std::cos(w), al = std::sin(w) / (2.0f * 0.7071f);
    const float a0 = 1.0f + al;
    b0 = (1.0f + c) / 2.0f / a0;
    b1 = -(1.0f + c) / a0;
    b2 = b0;
    a1 = -2.0f * c / a0;
    a2 = (1.0f - al) / a0;
  }
  float step(float x) {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

void feedTask(void*) {
  const int chunk = gAfe->get_feed_chunksize(gAfeData);
  const int channels = gAfe->get_feed_channel_num(gAfeData);
  int16_t* in = gFeedIn;  // (allocated and checked in begin())
  int16_t* buf = gFeedBuf;
  Biquad hp1, hp2;
  hp1.highPass(fw::kVoiceHighPassHz, 16000.0f);
  hp2.highPass(fw::kVoiceHighPassHz, 16000.0f);
  robot::ClapDetector claps;  // update 44: "Hey Ivy" + two claps = the song
  bool clapsOn = false;
  for (;;) {
    size_t got = 0;
    while (got < chunk * sizeof(int16_t))
      got += xStreamBufferReceive(gStream, reinterpret_cast<uint8_t*>(in) + got, chunk * sizeof(int16_t) - got,
                                  portMAX_DELAY);
    // its own sounds are not commands (the robot mutes the microphone while it plays them)
    const bool muted = static_cast<int32_t>(gMicMuteUntil.load() - millis()) > 0;
    // Claps count only while it listens for a command, and not over its own "woo-ee?".
    const bool listenClaps = gListening.load() && !muted;
    if (listenClaps != clapsOn) {
      claps.reset();
      clapsOn = listenClaps;
    }
    claps.setInputGainDb(gVoiceAgcDb.load());  // update 51: VMIC=AUTO turned the input down this much
    for (int i = 0; i < chunk; ++i) {
      float y = hp2.step(hp1.step(static_cast<float>(in[i])));
      y = y > 32767.0f ? 32767.0f : (y < -32768.0f ? -32768.0f : y);
      const int16_t s = muted ? 0 : static_cast<int16_t>(y);
      for (int c = 0; c < channels; ++c) buf[i * channels + c] = c == 0 ? s : 0;
      if (listenClaps && claps.pushSample(s)) gClapPair = true;
    }
    if (listenClaps) gClapsHeard = claps.claps();
    // Update 47: every loud onset and what it was judged, for tuning (CAL=1)
    static uint32_t seen = 0;
    if (claps.candidates() != seen) {
      seen = claps.candidates();
      const robot::ClapDetector::Candidate& c = claps.last();
      if (c.verdict == robot::ClapDetector::Verdict::Speech) ++gClapsIgnored;
      if (gCalibration.load())
        Console.printf("CLAP,%s,peak %.0f,room %.0f,hf %.2f,%lu frames\n", robot::ClapDetector::verdictName(c.verdict),
                       c.peakDb, c.roomDb, c.hf, static_cast<unsigned long>(c.frames));
    }
    gAfe->feed(gAfeData, buf);
  }
}

void detectTask(void*) {
  bool listening = false;
  uint32_t listenSince = 0;
  double sumSq = 0.0;
  size_t n = 0;
  for (;;) {
    const int thr = gThrRequest.exchange(0);
    if (thr > 0) gMn->set_det_threshold(gMnData, thr / 100.0f);
    afe_fetch_result_t* res = gAfe->fetch(gAfeData);
    if (!res || res->ret_value == ESP_FAIL) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    const uint32_t now = millis();
    if (!listening) {
      if (res->wakeup_state == WAKENET_DETECTED) {
        gAfe->disable_wakenet(gAfeData);
        gMn->clean(gMnData);  // a fresh start for every command
        gClapPair = false;
        gClapsHeard = 0;
        listening = true;
        gListening = true;
        listenSince = now;
        sumSq = 0.0;
        n = 0;
        ++gWakes;
        postEvent(robot::makeEvent(robot::EventType::VoiceWake, now));
        Console.printf("voice: \"%s\" - listening\n", gWakeName);
      }
      continue;
    }
    if (gClapPair.exchange(false)) {  // update 44: two claps instead of a command → the song
      ++gClapSongs;
      postEvent(robot::makeEvent(robot::EventType::VoiceClaps, now));
      Console.println("voice: two claps - the song");
      listening = false;
      gListening = false;
      gAfe->enable_wakenet(gAfeData);
      continue;
    }
    if (now - listenSince > kCommandTimeoutMs + 3000) {  // the microphone was off meanwhile (it fell asleep): forget it
      listening = false;
      gListening = false;
      gAfe->enable_wakenet(gAfeData);
      continue;
    }
    const size_t samples = static_cast<size_t>(res->data_size) / sizeof(int16_t);
    for (size_t i = 0; i < samples; ++i) sumSq += static_cast<double>(res->data[i]) * res->data[i];
    n += samples;
    esp_mn_state_t st = gMn->detect(gMnData, res->data);
    // Update 40: a breath for the other tasks of core 0 after every piece of the command — the
    // recogniser is heavy, and the core's idle task must run now and then or the watchdog restarts
    // the chip (1 ms per 32 ms of sound: nothing is lost, the front end buffers it).
    vTaskDelay(1);
    if (st == ESP_MN_STATE_DETECTING && now - listenSince < kCommandTimeoutMs + 1000) continue;  // (+1 s: in case it never says)
    const float rms = n ? std::sqrt(static_cast<float>(sumSq / n)) : 0.0f;
    gLastLevel = rms > 0.5f ? 20.0f * std::log10(rms / 32768.0f) : -99.0f;
    esp_mn_results_t* r = st == ESP_MN_STATE_DETECTED ? gMn->get_results(gMnData) : nullptr;
    const int cmd = (r && r->num > 0) ? r->command_id[0] : -1;
    if (cmd >= 0 && cmd < static_cast<int>(robot::VoiceCommand::Count)) {
      ++gCommands;
      postEvent(robot::makeEvent(robot::EventType::VoiceCommand, now, static_cast<float>(cmd), r->prob[0]));
      Console.printf("voice: %s (sure %.2f, level %.0f dBFS)\n", robot::voiceCommandName(static_cast<robot::VoiceCommand>(cmd)),
                     r->prob[0], gLastLevel.load());
      // Update 53.3: what it heard, sound by sound - also when it did understand (a weak "sure"
      // shows which sounds to add as another spelling).
      if (r->raw_string[0]) Console.printf("       heard as: %s\n", r->raw_string);
      // Update 52.4: what else it might have been - the next guesses and how sure of each, to
      // see which phrase a misheard one loses to (and how close it was).
      if (r->num > 1) {
        Console.print("       next guesses:");
        for (int i = 1; i < r->num && i < 3; ++i) {
          const int c = r->command_id[i];
          Console.printf(" %s (%.2f)%s",
                         c >= 0 && c < static_cast<int>(robot::VoiceCommand::Count)
                             ? robot::voiceCommandName(static_cast<robot::VoiceCommand>(c))
                             : "?",
                         r->prob[i], i + 1 < r->num && i + 1 < 3 ? "," : "");
        }
        Console.println();
      }
    } else {
      ++gUnheard;
      postEvent(robot::makeEvent(robot::EventType::VoiceUnheard, now));
      Console.printf("voice: no command understood (level %.0f dBFS)\n", gLastLevel.load());
      // Update 53.2: what it heard, sound by sound (MultiNet's own letters: n = "a" of father,
      // e = "o" of caught, a = "a" of cat, c = "u" of cut, m = "ee", R = r ...) - the way to add
      // a pronunciation it misses exactly as it hears it.
      // (53.3: also when this loop stopped waiting itself - 53.2 asked only after the recogniser's own timeout)
      esp_mn_results_t* t = gMn->get_results(gMnData);
      Console.printf("       heard as: %s\n", t && t->raw_string[0] ? t->raw_string : "(nothing it could spell)");
    }
    listening = false;
    gListening = false;
    gAfe->enable_wakenet(gAfeData);
  }
}

}  // namespace

bool begin() {
  if (!fw::kVoiceCommands) return false;
  // The speech models must be in the "model" partition (the upload writes them). Without them
  // ESP-SR itself would crash, so look first.
  const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
  uint8_t head[4] = {0xFF, 0xFF, 0xFF, 0xFF};
  if (part) esp_partition_read(part, 0, head, sizeof(head));
  if (!part || (head[0] == 0xFF && head[1] == 0xFF && head[2] == 0xFF && head[3] == 0xFF)) {
    Console.println(part ? "voice: the speech models are not on the chip - upload again (they go with every upload)"
                         : "voice: no \"model\" partition - upload again (partitions_voice.csv)");
    return false;
  }
  // The 1-second sound buffer (32 KB in one piece) goes in PSRAM, and before the recogniser
  // loads: the recogniser cuts the internal RAM into small pieces, and with update 25's 117
  // phrases no 32 KB piece was left — the buffer couldn't be made and voice stayed off.
  uint8_t* store = static_cast<uint8_t*>(heap_caps_malloc(kStreamBytes + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!store) store = static_cast<uint8_t*>(heap_caps_malloc(kStreamBytes + 1, MALLOC_CAP_8BIT));
  gStream = store ? xStreamBufferCreateStatic(kStreamBytes, 512 * sizeof(int16_t), store, &gStreamStruct) : nullptr;
  if (!gStream) {
    Console.println("voice: no memory for the sound buffer");
    return false;
  }
  const uint32_t t0 = millis();
  srmodel_list_t* models = esp_srmodel_init("model");
  if (!models) {
    Console.println("voice: the speech models could not be read - upload again");
    return false;
  }
  afe_config_t* cfg = afe_config_init("M", models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
  if (!cfg) {
    Console.println("voice: could not set up the sound front end");
    return false;
  }
  // Which name it answers to (update 39: "Hey Ivy", see firmware/voice_models/)
  if (cfg->wakenet_model_name) {
    const char* wn = cfg->wakenet_model_name;
    if (std::strstr(wn, "heyivy")) std::strcpy(gWakeName, "Hey Ivy");
    else if (std::strstr(wn, "hiesp")) std::strcpy(gWakeName, "Hi ESP");
    else std::snprintf(gWakeName, sizeof(gWakeName), "%s", wn);
  }
  // Update 52.2: as much of the front end as it can in PSRAM — the internal RAM it doesn't take is
  // what face detection would need. (Says what it was set to, to know if this changed anything.)
  Console.printf("voice: front end memory mode %d -> %d (3 = most of it in PSRAM)\n", static_cast<int>(cfg->memory_alloc_mode),
                 static_cast<int>(AFE_MEMORY_ALLOC_MORE_PSRAM));
  cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
  const size_t inBefore = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  gAfe = esp_afe_handle_from_config(cfg);
  gAfeData = gAfe ? gAfe->create_from_config(cfg) : nullptr;
  afe_config_free(cfg);
  char* mnName = esp_srmodel_filter(models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
  gMn = mnName ? esp_mn_handle_from_name(mnName) : nullptr;
  gMnData = gMn ? gMn->create(mnName, static_cast<int>(kCommandTimeoutMs)) : nullptr;
  if (!gAfeData || !gMnData) {
    Console.println("voice: could not start the recogniser");
    return false;
  }
  gMn->set_det_threshold(gMnData, gThreshold);
  // Update 55.4: 265 phrases - their many small parts go to PSRAM, not internal RAM (anything
  // under 4 KB normally goes inside; the face models load the same way, 52.1).
  const size_t phrasesInBefore = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  heap_caps_malloc_extmem_enable(16);
  esp_mn_commands_alloc(gMn, gMnData);
  int added = 0;
  for (int i = 0; i < robot::kVoicePhraseCount; ++i) {
    const robot::VoicePhrase& p = robot::kVoicePhrases[i];
    char* ph = p.phonemes ? strdup(p.phonemes) : flite_g2p(p.text, 1);
    if (!ph) continue;
    if (esp_mn_commands_phoneme_add(static_cast<int>(p.command), p.text, ph) == ESP_OK) ++added;
    free(ph);
  }
  esp_mn_error_t* bad = esp_mn_commands_update();
  heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
  const size_t phrasesInAfter = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  Console.printf("voice: %d phrases (%d KB of internal RAM for them)\n", added,
                 static_cast<int>((phrasesInBefore > phrasesInAfter ? phrasesInBefore - phrasesInAfter : 0) / 1024));
  if (bad)
    for (int i = 0; i < bad->num; ++i) Console.printf("voice: phrase not accepted: %s\n", bad->phrases[i]->string);
  const int chunk = gAfe->get_feed_chunksize(gAfeData);
  const int channels = gAfe->get_feed_channel_num(gAfeData);
  gFeedIn = static_cast<int16_t*>(heap_caps_malloc(chunk * sizeof(int16_t), MALLOC_CAP_INTERNAL));
  gFeedBuf = static_cast<int16_t*>(heap_caps_malloc(chunk * channels * sizeof(int16_t), MALLOC_CAP_INTERNAL));
  if (!gFeedIn || !gFeedBuf) {
    Console.println("voice: no memory for the microphone chunks");
    return false;
  }
  // Core 0, under the sensors: the screen (core 1) stays smooth.
  if (!startTaskPsramStack(feedTask, "vfeed", 4096, 3, 0) ||
      !startTaskPsramStack(detectTask, "vdetect", 8192, 2, 0)) {  // update 45: its stack in PSRAM
    Console.println("voice: no memory for the voice tasks");
    return false;
  }
  gReady = true;
  Console.printf("voice: ready - \"%s\" + %d phrases for %d commands (%lu ms; took %u KB internal RAM)\n", gWakeName, added,
                 static_cast<int>(robot::VoiceCommand::Count), static_cast<unsigned long>(millis() - t0),
                 static_cast<unsigned>((inBefore - heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)) / 1024));
  return true;
}

bool ready() { return gReady.load(); }

bool listening() { return gListening.load(); }

void push(const int16_t* samples, size_t n) {
  if (!gReady.load() || n == 0) return;
  xStreamBufferSend(gStream, samples, n * sizeof(int16_t), 0);  // full (it fell behind): drop, never wait
}

void printStatus() {
  if (!ready()) {
    Console.println("voice: off");
    return;
  }
  Console.printf("voice: \"%s\" heard %lu, commands %lu, not understood %lu; last command level %.0f dBFS; VTHR=%.2f\n",
                 gWakeName, static_cast<unsigned long>(gWakes.load()), static_cast<unsigned long>(gCommands.load()),
                 static_cast<unsigned long>(gUnheard.load()), gLastLevel.load(), gThreshold);
  Console.printf("  two claps (the song) %lu times, %lu ignored as speech; claps heard in the last listening: %lu\n",
                 static_cast<unsigned long>(gClapSongs.load()), static_cast<unsigned long>(gClapsIgnored.load()),
                 static_cast<unsigned long>(gClapsHeard.load()));
  Console.println("  commands: what time is it | roll the dice | flip a coin | dance | go to sleep |");
  Console.println("            i love you | hello (hi, hey) | how are you | time to eat |");
  Console.println("            eat pizza (toast, an egg, cereal, kebab, noodles, a burger, soup, salad) | take a bath |");
  Console.println("            read a book | drink some tea | start coding | draw something (a house, a cat, a flower,");
  Console.println("            the sun, a heart, yourself, a car) | look at me |");
  Console.println("            (i am) sorry, forgive me | well done | give me a kiss | do you love me | bye ivy | thank you |");
  Console.println("            i am sad | we won (we did it, you won) | and insults (shut up, i hate you ...)");
  Console.println("            (VOICELIST: every phrase)");
  Console.println("  or two claps instead of a command: the song");
}

void setThreshold(float t) {
  if (t < 0.05f || t > 0.95f) return;
  gThreshold = t;
  gThrRequest = static_cast<int>(lrintf(t * 100.0f));
}

}  // namespace voice
}  // namespace app
