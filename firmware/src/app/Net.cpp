#include "app/Net.h"

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_wifi.h>
#include <esp_wifi_types.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "app/Console.h"
#include "app/NetPage.h"
#include "app/Shared.h"
#include "audio/SoundLibrary.h"
#include "config/FirmwareConfig.h"

namespace app {
namespace net {
namespace {

// ------------------------------------------------------------------ state ---
// Saved in the flash ("wifi" namespace, next to the robot's own memory):
//   ssid / pass  the home Wi-Fi     web  the password of the page, updates and Ivy-setup
//   off          WIFI=OFF            svc  the next start is the service one (SERVICE)
Preferences prefs;
char gSsid[33] = {};
char gPass[65] = {};
char gWeb[65] = {};
bool gOff = false;

enum class Req : uint8_t { None, Suspend, Resume, Reconnect };
std::atomic<Req> gReq{Req::None};
std::atomic<bool> gStarted{false};    // begin() went through (task running)
std::atomic<bool> gSuspended{false};  // Wi-Fi radio stopped (night)
std::atomic<bool> gUpdating{false};
std::atomic<bool> gRestart{false};
std::atomic<uint32_t> gLastVisit{0};
std::atomic<bool> gVisited{false};
std::atomic<bool> gGotIp{false};      // set by the Wi-Fi event, handled in the task
std::atomic<int> gLastReason{0};      // why the home Wi-Fi last dropped / refused (update 45.3)
std::atomic<int> gNoRamKb{-1};        // Wi-Fi not started: this much internal RAM was free
std::atomic<bool> gStartFailed{false};

bool apOn = false;
uint32_t staSince = 0;     // when it last started joining the home Wi-Fi
uint32_t lastRetry = 0;
uint32_t apOffAt = 0;      // joined the home Wi-Fi: Ivy-setup off a little later (the page shows the IP first)
bool servicesUp = false;

WebServer server(80);
WiFiServer telnet(fw::kTelnetPort);
WiFiClient tel;
uint32_t telFrom = 0;
char* chunk = nullptr;     // log copies for the page / telnet (PSRAM)
constexpr size_t kChunk = 8192;

bool updateOk = false;     // the web upload so far
bool updateAuth = false;
String updateError;

// Update 45.1: heard without a serial line - a trill when it first joins the home Wi-Fi after
// starting, a puzzled "huh?" when Wi-Fi couldn't start at all.
void say(robot::SoundId id) {
  if (!gSoundQueue) return;
  robot::SoundRequest req;
  req.id = id;
  req.volume = 0.6f;
  xQueueSend(gSoundQueue, &req, 0);
}
bool gTrilled = false;

void visited() {
  gLastVisit = millis();
  gVisited = true;
}

void loadPrefs() {
  prefs.begin("wifi", true);
  prefs.getString("ssid", gSsid, sizeof(gSsid));
  prefs.getString("pass", gPass, sizeof(gPass));
  if (prefs.getString("web", gWeb, sizeof(gWeb)) == 0 || std::strlen(gWeb) < 8)
    std::snprintf(gWeb, sizeof(gWeb), "%s", fw::kWifiDefaultPass);
  gOff = prefs.getBool("off", false);
  prefs.end();
}

void savePrefs() {
  prefs.begin("wifi", false);
  prefs.putString("ssid", gSsid);
  prefs.putString("pass", gPass);
  prefs.putString("web", gWeb);
  prefs.putBool("off", gOff);
  prefs.end();
}

const char* modeName() {
  if (gOff) return "off";
  if (gSuspended.load()) return "asleep";
  if (WiFi.status() == WL_CONNECTED) return apOn ? "home+setup" : "home";
  return apOn ? "setup" : "joining";
}

// --------------------------------------------------------------- radio -----
void startAp() {
  if (apOn) return;
  WiFi.mode(gSsid[0] ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(fw::kWifiSetupAp, gWeb);
  apOn = true;
  Console.printf("wifi: own network \"%s\" (password %s) -> http://%s\n", fw::kWifiSetupAp,
                 std::strcmp(gWeb, fw::kWifiDefaultPass) == 0 ? gWeb : "= WEBPASS", WiFi.softAPIP().toString().c_str());
}

void stopAp() {
  if (!apOn) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
  Console.println("wifi: own network Ivy-setup off (on the home Wi-Fi now)");
}

void joinHome() {
  if (!gSsid[0]) return;
  if (!apOn) WiFi.mode(WIFI_STA);
  WiFi.begin(gSsid, gPass);
  staSince = lastRetry = millis();
}

void startServices() {
  // Updates from PlatformIO (espota) + the name ivy.local (ArduinoOTA starts mDNS with it).
  ArduinoOTA.end();
  ArduinoOTA.setHostname(fw::kWifiHost);
  ArduinoOTA.setPort(fw::kOtaPort);
  ArduinoOTA.setPassword(gWeb);
  ArduinoOTA.setRebootOnSuccess(false);  // main saves the robot's memory first, then restarts
  ArduinoOTA.begin();
  MDNS.addService("http", "tcp", 80);
  MDNS.addService("telnet", "tcp", fw::kTelnetPort);
  servicesUp = true;
}

void radioOn() {
  WiFi.setHostname(fw::kWifiHost);
  if (gSsid[0]) {
    joinHome();
  } else {
    startAp();
  }
  WiFi.setSleep(true);                 // modem sleep between the router's beacons (less current)
  WiFi.setTxPower(WIFI_POWER_15dBm);   // lower peaks on the battery and the 5 V booster; plenty at a desk
}

// ------------------------------------------------------------- the page ----
bool auth(bool visit = false) {
  if (server.authenticate("ivy", gWeb)) {
    if (visit) visited();  // the page opened / a command: awake a while (log polling alone isn't)
    return true;
  }
  server.requestAuthentication(BASIC_AUTH, "Ivy", "wrong password");
  return false;
}

void pageRoot() {
  if (!auth(true)) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", kPage, sizeof(kPage) - 1);
}

void pageLog() {
  if (!auth()) return;
  uint32_t from = 0;
  const uint32_t total = tap::total();
  if (server.hasArg("from")) from = static_cast<uint32_t>(strtoul(server.arg("from").c_str(), nullptr, 10));
  size_t lead = 0;
  if (from == 0 || from > total) {  // first visit, or the robot restarted since: the last 16 KB
    if (from > total && chunk) lead = std::snprintf(chunk, 64, "\n----- the robot restarted -----\n");
    from = total > 16384 ? total - 16384 : 0;
  }
  const size_t n = chunk ? lead + tap::copy(from, chunk + lead, kChunk - lead) : 0;
  server.sendHeader("X-Next", String(from + static_cast<uint32_t>(n - lead)));
  server.sendHeader("Access-Control-Expose-Headers", "X-Next");
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(n);
  server.send(200, "text/plain; charset=utf-8", "");
  if (n) server.sendContent(chunk, n);
}

// Update 48: the camera view (page + frames).
void pageCam() {
  if (!auth(true)) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", kCamPage, sizeof(kCamPage) - 1);
}

void pageCamFrame() {
  if (!auth()) return;
  gLiveWantedAt = millis() | 1u;
  server.sendHeader("Cache-Control", "no-store");
  const int st = gCamState.load();
  if (st != static_cast<int>(CamState::Running)) {
    char msg[120];
    if (st == static_cast<int>(CamState::Failing))
      std::snprintf(msg, sizeof(msg), "camera: init failed (error 0x%x) - see the log", gCamLastErr.load());
    else
      std::snprintf(msg, sizeof(msg), "camera off (the robot is asleep or resting)");
    server.send(503, "text/plain; charset=utf-8", msg);
    return;
  }
  // Update 51: ?after=N waits (up to 0.4 s) for a picture newer than N instead of the page asking
  // again and again: every answer is a new picture, and the robot isn't kept busy for nothing.
  uint32_t after = static_cast<uint32_t>(server.arg("after").toInt());
  if (after > gLiveSeq.load() / 2) after = 0;  // the robot restarted since the page's last picture
  const uint32_t t0 = millis();
  while (gLiveSeq.load() / 2 <= after && millis() - t0 < 400) {
    gLiveWantedAt = millis() | 1u;
    delay(8);
  }
  static uint8_t* live = nullptr;
  if (!live) live = static_cast<uint8_t*>(heap_caps_malloc(kLiveBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  uint32_t seq = 0;
  const size_t len = live ? copyLiveFrame(live, &seq) : 0;
  if (len == 0) {
    server.send(503, "text/plain; charset=utf-8", "waiting for a picture...");
    return;
  }
  if (seq <= after) {  // nothing new yet: the page asks again at once
    server.send(204, "text/plain", "");
    return;
  }
  // the frame's number travels in the header (bytes 12..15 replaced: the page needs it to ask for the next)
  std::memcpy(live + 12, &seq, 4);
  server.setContentLength(len);
  server.send(200, "application/octet-stream", "");
  server.sendContent(reinterpret_cast<const char*>(live), len);
}

void pageCmd() {
  if (!auth(true)) return;
  String c = server.arg("c");
  c.trim();
  if (c.length() == 0 || c.length() > 120) {
    server.send(400, "text/plain", "empty or too long");
    return;
  }
  c += '\n';
  tap::inject(c.c_str(), c.length());  // read by the serial console as if typed
  server.send(200, "text/plain", "ok");
}

void pageStatus() {
  if (!auth()) return;
  const uint32_t s = millis() / 1000;
  char up[24];
  std::snprintf(up, sizeof(up), "%luh%02lum", static_cast<unsigned long>(s / 3600), static_cast<unsigned long>(s / 60 % 60));
  const bool sta = WiFi.status() == WL_CONNECTED;
  char json[200];
  std::snprintf(json, sizeof(json), "{\"net\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"ram\":%u,\"up\":\"%s\"}", modeName(),
                (sta ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str(), sta ? static_cast<int>(WiFi.RSSI()) : 0,
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024), up);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

void pageWifi() {
  if (!auth(true)) return;
  const String s = server.arg("s"), p = server.arg("p");
  if (s.length() == 0 || s.length() > 32 || p.length() > 63 || (p.length() > 0 && p.length() < 8)) {
    server.send(400, "text/plain; charset=utf-8", "name 1..32, password empty or 8..63 characters");
    return;
  }
  std::snprintf(gSsid, sizeof(gSsid), "%s", s.c_str());
  std::snprintf(gPass, sizeof(gPass), "%s", p.c_str());
  gOff = false;
  savePrefs();
  Console.printf("wifi: home Wi-Fi set from the page: \"%s\"\n", gSsid);
  server.send(200, "text/plain; charset=utf-8",
              "Saved. Joining it now - the new address shows in the log (or open http://ivy.local).");
  gReq = Req::Reconnect;
}

// Begin of a web update: camera and mic off first (main does it), so nothing else is busy.
void updateStarting() {
  gUpdating = true;
  vTaskDelay(pdMS_TO_TICKS(400));
}

void pageUpdateChunk() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    updateError = "";
    updateOk = false;
    updateAuth = server.authenticate("ivy", gWeb);
    if (!updateAuth) return;
    visited();
    if (!esp_ota_get_next_update_partition(nullptr)) {
      updateError = "this chip has the old partition table (one app slot): upload once over the cable";
      return;
    }
    Console.printf("update: receiving %s over Wi-Fi\n", up.filename.c_str());
    updateStarting();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!updateAuth || updateError.length()) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (!updateAuth || updateError.length()) return;
    if (Update.end(true)) updateOk = true;
    else updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    updateError = "upload cut off";
  }
}

void pageUpdateDone() {
  if (!updateAuth) {
    server.requestAuthentication(BASIC_AUTH, "Ivy", "wrong password");
    return;
  }
  if (updateOk) {
    Console.println("update: written - restarting with the new firmware");
    server.send(200, "text/plain; charset=utf-8", "Done - the robot restarts with the new firmware (about 10 s).");
    gRestart = true;
  } else {
    Console.printf("update: FAILED (%s)\n", updateError.c_str());
    server.send(500, "text/plain; charset=utf-8", String("Update failed: ") + updateError);
    gUpdating = false;
  }
}

// --------------------------------------------------------------- telnet ----
void telnetStep() {
  if (telnet.hasClient()) {
    if (tel && tel.connected()) tel.stop();  // one at a time: the newest wins
    tel = telnet.accept();
    const uint32_t total = tap::total();
    telFrom = total > 4096 ? total - 4096 : 0;
    tel.print("\r\n--- Ivy log over Wi-Fi (type commands as on the serial line) ---\r\n");
  }
  if (!tel || !tel.connected()) return;
  // in: typed lines (telnet option bytes skipped)
  char in[64];
  int n = 0;
  while (tel.available() > 0 && n < static_cast<int>(sizeof(in))) {
    const int c = tel.read();
    if (c == 255) {  // IAC + 2 bytes: a telnet option, not text
      tel.read();
      tel.read();
      continue;
    }
    if (c >= 0 && c < 128) in[n++] = static_cast<char>(c);
  }
  if (n > 0) {
    tap::inject(in, n);
    visited();  // typing over telnet: awake a while, like on the serial line
  }
  // out: the log since the last time
  if (chunk) {
    const size_t k = tap::copy(telFrom, chunk, 1460);
    if (k) {
      tel.write(reinterpret_cast<const uint8_t*>(chunk), k);
      telFrom += static_cast<uint32_t>(k);
    }
  }
}

// ----------------------------------------------------------------- task ----
void netTask(void*) {
  for (;;) {
    const Req r = gReq.exchange(Req::None);
    if (r == Req::Suspend && !gSuspended.load()) {
      // Update 45.1: only the radio stops (light sleep can't keep it); the driver keeps its memory,
      // so coming back never depends on finding ~35 KB of internal RAM again.
      if (tel) tel.stop();
      ArduinoOTA.end();
      esp_wifi_stop();
      apOn = false;
      servicesUp = false;
      gSuspended = true;
    } else if (r == Req::Resume && gSuspended.load()) {
      gSuspended = false;
      esp_wifi_start();
      radioOn();
    } else if (r == Req::Reconnect && !gSuspended.load()) {
      servicesUp = false;  // up again with the new name / password
      WiFi.setAutoReconnect(true);
      WiFi.disconnect();
      if (gSsid[0]) joinHome();
      else startAp();
    }
    if (gSuspended.load()) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    const uint32_t now = millis();
    if (gGotIp.exchange(false)) {
      startServices();
      Console.printf("wifi: on \"%s\" -> http://%s.local or http://%s  (signal %d dBm)\n", gSsid, fw::kWifiHost,
                     WiFi.localIP().toString().c_str(), static_cast<int>(WiFi.RSSI()));
      if (apOn) apOffAt = now + 30000;  // time for the page to show the new address
      if (!gTrilled) {
        gTrilled = true;
        say(robot::SoundId::Trill);
      }
    }
    // A phone on Ivy-setup: no home-Wi-Fi scanning (except right after a new name was given).
    const bool joining = gSsid[0] && now - staSince < fw::kWifiConnectWaitMs;
    const bool phoneOnSetup = apOn && WiFi.softAPgetStationNum() > 0 && !joining;
    if (phoneOnSetup && WiFi.getAutoReconnect() && WiFi.status() != WL_CONNECTED) {
      WiFi.setAutoReconnect(false);  // its channel hopping would throw the phone off Ivy-setup
      WiFi.disconnect();
    } else if (!phoneOnSetup && !WiFi.getAutoReconnect()) {
      WiFi.setAutoReconnect(true);
    }
    if (gSsid[0] && WiFi.status() != WL_CONNECTED && !phoneOnSetup) {
      if (!apOn && now - staSince >= fw::kWifiConnectWaitMs) {
        Console.printf("wifi: \"%s\" not joined (wrong password, or out of reach) - Ivy-setup is on to fix it\n", gSsid);
        startAp();
        if (!servicesUp) startServices();
      }
      if (now - lastRetry >= fw::kWifiRetryMs) {
        lastRetry = now;
        WiFi.reconnect();
      }
    }
    if (apOn && !gSsid[0] && !servicesUp) startServices();
    if (apOffAt && static_cast<int32_t>(now - apOffAt) >= 0) {
      apOffAt = 0;
      if (WiFi.status() == WL_CONNECTED) stopAp();
    }
    if (servicesUp) ArduinoOTA.handle();
    server.handleClient();
    telnetStep();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

}  // namespace

// ----------------------------------------------------------------- API -----
bool takeServiceMode() {
  prefs.begin("wifi", false);
  const bool svc = prefs.getBool("svc", false);
  if (svc) prefs.putBool("svc", false);
  prefs.end();
  return svc;
}

void* gReserve[4] = {};

void reserveMemory() {
  if (!fw::kWifi) return;
  // In pieces: one big block may not exist, and Wi-Fi uses many small ones anyway.
  const size_t piece = fw::kWifiReserveKb * 1024 / 4;
  size_t got = 0;
  for (void*& p : gReserve) {
    p = heap_caps_malloc(piece, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p) got += piece;
  }
  Console.printf("wifi: %u KB of internal RAM kept for Wi-Fi while the voice starts\n", static_cast<unsigned>(got / 1024));
}

bool begin() {
  if (!fw::kWifi) return false;
  for (void*& p : gReserve) {  // update 45.4: Wi-Fi's share back, for Wi-Fi
    free(p);
    p = nullptr;
  }
  loadPrefs();
  if (gOff) {
    Console.println("wifi: off (WIFI=ON turns it on)");
    return false;
  }
  const unsigned freeKb = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024;
  if (freeKb < fw::kWifiMinInternalKb) {
    Console.printf("wifi: NOT started - %u KB internal RAM free, it needs %u KB. SERVICE = one start without voice, with Wi-Fi\n",
                   freeKb, static_cast<unsigned>(fw::kWifiMinInternalKb));
    gNoRamKb = static_cast<int>(freeKb);
    // (update 48: no sound when Wi-Fi doesn't come up - only the log line; the trill stays for "connected")
    return false;
  }
  if (!chunk) chunk = static_cast<char*>(heap_caps_malloc(kChunk, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  WiFi.onEvent([](arduino_event_id_t e, arduino_event_info_t info) {
    if (e == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
      gGotIp = true;
      gLastReason = 0;
    } else if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      gLastReason = info.wifi_sta_disconnected.reason;
    }
  });
  WiFi.persistent(false);  // the names live in our own "wifi" namespace
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(fw::kWifiHost);
  if (!WiFi.mode(WIFI_STA)) {
    Console.println("wifi: could not start (not enough memory?) - SERVICE starts once without voice, for updates");
    gStartFailed = true;  // (update 48: silent, see above)
    return false;
  }
  radioOn();
  server.on("/", HTTP_GET, pageRoot);
  server.on("/log", HTTP_GET, pageLog);
  server.on("/cmd", HTTP_POST, pageCmd);
  server.on("/cam", HTTP_GET, pageCam);          // update 48
  server.on("/cam.bin", HTTP_GET, pageCamFrame);
  server.on("/status", HTTP_GET, pageStatus);
  server.on("/wifi", HTTP_POST, pageWifi);
  server.on("/update", HTTP_POST, pageUpdateDone, pageUpdateChunk);
  server.onNotFound([] { server.send(404, "text/plain", "not here"); });
  server.begin();
  telnet.begin();
  telnet.setNoDelay(true);

  ArduinoOTA.onStart([] {
    Console.println("update: from PlatformIO over Wi-Fi...");
    updateStarting();
  });
  ArduinoOTA.onEnd([] {
    Console.println("update: written - restarting with the new firmware");
    gRestart = true;
  });
  ArduinoOTA.onError([](ota_error_t e) {
    Console.printf("update: FAILED (error %d)\n", static_cast<int>(e));
    gUpdating = false;
  });

  if (xTaskCreatePinnedToCore(netTask, "net", fw::kStackNet, nullptr, 1, nullptr, 0) != pdPASS) {
    Console.println("wifi: no memory for its task");
    WiFi.mode(WIFI_OFF);
    return false;
  }
  gStarted = true;
  if (gSsid[0]) Console.printf("wifi: joining \"%s\"...\n", gSsid);
  if (!esp_ota_get_next_update_partition(nullptr))
    Console.println("wifi: NOTE updates over Wi-Fi need the new partition table - upload once over the cable");
  return true;
}

void suspend() {
  if (!gStarted.load() || gSuspended.load()) return;
  gReq = Req::Suspend;
  for (int i = 0; i < 60 && !gSuspended.load(); ++i) vTaskDelay(pdMS_TO_TICKS(10));
}

void resume() {
  if (!gStarted.load() || !gSuspended.load() || gOff) return;  // WIFI=OFF stays off
  gReq = Req::Resume;
}

bool suspended() { return gSuspended.load(); }
bool updating() { return gUpdating.load(); }
bool restartRequested() { return gRestart.load(); }

bool visitedRecently(uint32_t nowMs) {
  return gVisited.load() && nowMs - gLastVisit.load() < fw::kWifiAwakeMs;
}

void printStatus() {
  if (!fw::kWifi) {
    Console.println("wifi: not in this firmware (kWifi = false)");
    return;
  }
  if (!gStarted.load()) loadPrefs();
  if (gNoRamKb.load() >= 0)
    Console.printf("wifi: NOT started at boot - %d KB internal RAM free, it needs %u KB\n", gNoRamKb.load(),
                   static_cast<unsigned>(fw::kWifiMinInternalKb));
  if (gStartFailed.load()) Console.println("wifi: NOT started at boot - the Wi-Fi driver couldn't start");
  Console.printf("wifi: %s", modeName());
  if (gSsid[0]) Console.printf(", home Wi-Fi \"%s\"", gSsid);
  else Console.print(", no home Wi-Fi set (WIFI=name,password)");
  if (gStarted.load() && !gSuspended.load()) {
    if (WiFi.status() == WL_CONNECTED)
      Console.printf("\n  http://%s.local  or  http://%s   signal %d dBm\n", fw::kWifiHost,
                     WiFi.localIP().toString().c_str(), static_cast<int>(WiFi.RSSI()));
    else if (gLastReason.load())  // 201 = network not found, 202 / 15 = wrong password
      Console.printf("\n  (last refusal: reason %d)\n", gLastReason.load());
    else
      Console.println();
    if (apOn)
      Console.printf("  own network \"%s\" -> http://%s (%d connected)\n", fw::kWifiSetupAp,
                     WiFi.softAPIP().toString().c_str(), WiFi.softAPgetStationNum());
    Console.printf("  telnet %s.local %u   updates over Wi-Fi: %s\n", fw::kWifiHost, fw::kTelnetPort,
                   esp_ota_get_next_update_partition(nullptr) ? "ready" : "need one cable upload (new partitions)");
  } else {
    Console.println();
  }
  Console.printf("  page / update password: %s\n",
                 std::strcmp(gWeb, fw::kWifiDefaultPass) == 0 ? "ivy12345 (default - WEBPASS=... changes it)" : "your own");
}

void printHelp() {
  Console.println("  WIFI | WIFI=name,password  Wi-Fi status / join the home Wi-Fi (saved)");
  Console.println("  WIFI=OFF | WIFI=ON | WIFI=FORGET   Wi-Fi off / on / forget the home Wi-Fi");
  Console.println("  WEBPASS=password        password of the page, updates and Ivy-setup (8..63 characters)");
  Console.println("  RESTART | SERVICE       restart / restart once without voice (Wi-Fi updates if memory is short)");
}

bool command(const char* raw) {
  while (*raw == ' ') ++raw;
  char line[128];
  std::snprintf(line, sizeof(line), "%s", raw);
  for (int n = static_cast<int>(std::strlen(line)); n > 0 && (line[n - 1] == ' ' || line[n - 1] == '\r'); --n) line[n - 1] = 0;
  auto is = [&](const char* word) { return strcasecmp(line, word) == 0; };
  auto starts = [&](const char* word) { return strncasecmp(line, word, std::strlen(word)) == 0; };

  if (is("WIFI")) {
    Console.println("> WIFI");
    printStatus();
    return true;
  }
  if (is("RESTART")) {
    Console.println("> RESTART");
    Console.println("restarting...");
    gRestart = true;
    return true;
  }
  if (is("SERVICE")) {
    Console.println("> SERVICE");
    prefs.begin("wifi", false);
    prefs.putBool("svc", true);
    prefs.end();
    Console.println("service start: restarting once without voice commands (Wi-Fi + updates); RESTART goes back");
    gRestart = true;
    return true;
  }
  if (starts("WEBPASS=")) {
    Console.println("> WEBPASS=********");
    const char* p = line + 8;
    const size_t n = std::strlen(p);
    if (n < 8 || n > 63) {
      Console.println("password NOT changed: 8..63 characters");
      return true;
    }
    if (!gStarted.load()) loadPrefs();
    std::snprintf(gWeb, sizeof(gWeb), "%s", p);
    savePrefs();
    Console.println("password saved: the page and updates use it now; Ivy-setup after a restart");
    if (gStarted.load()) gReq = Req::Reconnect;  // the update service takes the new password
    return true;
  }
  if (!starts("WIFI=")) return false;

  const char* v = line + 5;
  if (!gStarted.load()) loadPrefs();
  if (strcasecmp(v, "OFF") == 0) {
    Console.println("> WIFI=OFF");
    gOff = true;
    savePrefs();
    if (gStarted.load()) suspend();
    Console.println("wifi: off (saved; WIFI=ON turns it back on)");
    return true;
  }
  if (strcasecmp(v, "ON") == 0) {
    Console.println("> WIFI=ON");
    const bool was = gOff;
    gOff = false;
    savePrefs();
    if (gStarted.load()) resume();
    else if (was) Console.println("wifi: on from the next start (RESTART)");
    return true;
  }
  if (strcasecmp(v, "FORGET") == 0) {
    Console.println("> WIFI=FORGET");
    gSsid[0] = gPass[0] = 0;
    savePrefs();
    Console.println("wifi: home Wi-Fi forgotten - its own network Ivy-setup comes on");
    if (gStarted.load()) gReq = Req::Reconnect;
    return true;
  }
  const char* comma = std::strchr(v, ',');
  const size_t sl = comma ? static_cast<size_t>(comma - v) : std::strlen(v);
  const char* pw = comma ? comma + 1 : "";
  Console.printf("> WIFI=%.*s,%s\n", static_cast<int>(sl), v, *pw ? "********" : "");
  if (sl == 0 || sl > 32 || std::strlen(pw) > 63 || (*pw && std::strlen(pw) < 8)) {
    Console.println("NOT saved: WIFI=name,password (name 1..32, password empty or 8..63 characters)");
    return true;
  }
  std::snprintf(gSsid, sizeof(gSsid), "%.*s", static_cast<int>(sl), v);
  std::snprintf(gPass, sizeof(gPass), "%s", pw);
  gOff = false;
  savePrefs();
  if (gStarted.load()) {
    Console.printf("wifi: joining \"%s\"...\n", gSsid);
    gReq = Req::Reconnect;
  } else {
    Console.println("wifi: saved - on from the next start (RESTART)");
  }
  return true;
}

}  // namespace net
}  // namespace app
