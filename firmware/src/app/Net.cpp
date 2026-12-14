#include "app/Net.h"

// Update 53: Wi-Fi rebuilt on ESP-IDF itself (esp_wifi, esp_http_server, esp_ota_ops) instead of
// Arduino's WiFi / WebServer / ArduinoOTA / ESPmDNS. Same page, same commands, same behaviour -
// with less of the internal RAM (no telnet, no espota, no Arduino event task, no mDNS task, a
// smaller Wi-Fi driver) and a safety net: a new firmware is "on trial" until someone reaches its
// page (or the uploader does); if nobody can within kWifiTrialMs - or it crashes first - the chip
// goes back to the firmware it had before.

#include <Arduino.h>
#include <Preferences.h>
#include <esp_event.h>
#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <esp_netif.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <fcntl.h>
#include <lwip/inet.h>
#include <lwip/sockets.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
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
std::atomic<bool> gStarted{false};    // begin() went through (server running)
std::atomic<bool> gSuspended{false};  // Wi-Fi radio stopped (night)
std::atomic<bool> gUpdating{false};
std::atomic<bool> gRestart{false};
std::atomic<uint32_t> gLastVisit{0};
std::atomic<bool> gVisited{false};
std::atomic<int> gNoRamKb{-1};        // Wi-Fi not started: this much internal RAM was free
std::atomic<bool> gStartFailed{false};

// set by the Wi-Fi events (their own task), handled in tick()
std::atomic<bool> gGotIp{false};
std::atomic<bool> gStaUp{false};      // on the home Wi-Fi with an address
std::atomic<bool> gConnecting{false}; // esp_wifi_connect() asked, no answer yet
std::atomic<bool> gLost{false};       // was on the home Wi-Fi, dropped
std::atomic<int> gLastReason{0};      // why the home Wi-Fi last dropped / refused (update 45.3)
std::atomic<int> gApClients{0};       // phones on Ivy-setup

// only touched in the server's task (tick and the pages)
bool apOn = false;
bool staPaused = false;    // a phone is on Ivy-setup: no home-Wi-Fi scanning (it throws the phone off)
uint32_t staSince = 0;     // when it last started joining the home Wi-Fi
uint32_t lastRetry = 0;
uint32_t connectAt = 0;
uint32_t apOffAt = 0;      // joined the home Wi-Fi: Ivy-setup off a little later (the page shows the IP first)
bool firstIp = true;
unsigned ramBeforeKb = 0;  // internal RAM free just before Wi-Fi started (the update-53 measurement)

esp_netif_t* staIf = nullptr;
esp_netif_t* apIf = nullptr;
httpd_handle_t server = nullptr;
esp_timer_handle_t tickTimer = nullptr;
std::atomic<bool> tickQueued{false};
std::atomic<int> gServerStackFree{-1};  // update 53.1: the page server's stack never used (bytes)
char* chunk = nullptr;     // log copies for the page (PSRAM)
constexpr size_t kChunk = 8192;

// ---------------------------------------------------------- trial (rollback) --
// A firmware that arrived by an update starts "pending verify": Arduino would accept it at once;
// here verifyRollbackLater() says "later", and the firmware is kept only once the page (or the
// uploader) reached it over Wi-Fi. A crash or a reset before that: the bootloader itself goes
// back to the previous firmware. Nobody within kWifiTrialMs: this code goes back.
std::atomic<bool> gTrial{false};
esp_timer_handle_t trialTimer = nullptr;
uint32_t trialSince = 0;

void trialExpired(void*) {
  if (!gTrial.load()) return;
  Console.println("update: nobody reached this firmware over Wi-Fi in time - going back to the previous one");
  Console.flush();
  delay(200);
  esp_ota_mark_app_invalid_rollback_and_reboot();  // restarts (only returns if there is no previous one)
  Console.println("update: no previous firmware to go back to - keeping this one");
  gTrial = false;
}

void trialStart() {
  if (const esp_partition_t* bad = esp_ota_get_last_invalid_partition())
    Console.printf("update: NOTE the last update (in %s) didn't prove itself - this is the firmware before it\n", bad->label);
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) != ESP_OK || st != ESP_OTA_IMG_PENDING_VERIFY)
    return;
  gTrial = true;
  trialSince = millis();
  const esp_timer_create_args_t a = {.callback = trialExpired, .arg = nullptr, .dispatch_method = ESP_TIMER_TASK,
                                     .name = "trial", .skip_unhandled_events = true};
  if (esp_timer_create(&a, &trialTimer) == ESP_OK) esp_timer_start_once(trialTimer, uint64_t(fw::kWifiTrialMs) * 1000ULL);
  Console.printf("update: NEW firmware on trial - open http://%s.local within %lu minutes, or it goes back to the previous one\n",
                 fw::kWifiHost, static_cast<unsigned long>(fw::kWifiTrialMs / 60000));
}

void trialPass(const char* why) {
  if (!gTrial.exchange(false)) return;
  if (trialTimer) esp_timer_stop(trialTimer);
  esp_ota_mark_app_valid_cancel_rollback();
  Console.printf("update: this firmware is confirmed (%s) - it stays\n", why);
}

// Update 45.1: heard without a serial line - a trill when it first joins the home Wi-Fi.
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

unsigned internalKb() { return static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024); }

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
  if (gStaUp.load()) return apOn ? "home+setup" : "home";
  return apOn ? "setup" : "joining";
}

uint32_t ipOf(esp_netif_t* nif) {
  esp_netif_ip_info_t i{};
  if (!nif || esp_netif_get_ip_info(nif, &i) != ESP_OK) return 0;
  return i.ip.addr;
}

const char* ipText(uint32_t ip, char* buf) {  // buf: 16 bytes
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&ip);
  std::snprintf(buf, 16, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
  return buf;
}

int rssi() {
  wifi_ap_record_t ap{};
  return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

// ------------------------------------------------- name "ivy.local" (mDNS) ---
// A tiny responder instead of the mDNS component (its task and its memory are internal RAM):
// it only answers "where is ivy.local?" (type A) - all the page and the uploader need.
int mdnsSock = -1;
bool mdnsSta = false, mdnsAp = false;  // joined the mDNS group on that side

void mdnsClose() {
  if (mdnsSock >= 0) close(mdnsSock);
  mdnsSock = -1;
  mdnsSta = mdnsAp = false;
}

void mdnsJoin(uint32_t ifIp, bool& joined) {
  if (joined || !ifIp) return;
  if (mdnsSock < 0) {
    mdnsSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (mdnsSock < 0) return;
    int one = 1;
    setsockopt(mdnsSock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(5353);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(mdnsSock, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
      mdnsClose();
      return;
    }
    fcntl(mdnsSock, F_SETFL, fcntl(mdnsSock, F_GETFL, 0) | O_NONBLOCK);
    uint8_t ttl = 255;
    setsockopt(mdnsSock, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    uint8_t loop = 0;
    setsockopt(mdnsSock, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop));
  }
  ip_mreq m{};
  m.imr_multiaddr.s_addr = inet_addr("224.0.0.251");
  m.imr_interface.s_addr = ifIp;
  joined = setsockopt(mdnsSock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof(m)) == 0;
}

// Reads a (possibly compressed) name at p; true if it is "ivy.local". *end = just after it in place.
bool nameIsUs(const uint8_t* msg, int len, int p, int* end) {
  const char* want[2] = {fw::kWifiHost, "local"};
  int part = 0, jumps = 0;
  *end = -1;
  bool ok = true;
  while (p < len) {
    const uint8_t n = msg[p];
    if (n == 0) {
      if (*end < 0) *end = p + 1;
      return ok && part == 2;
    }
    if ((n & 0xC0) == 0xC0) {
      if (p + 1 >= len || ++jumps > 8) return false;
      if (*end < 0) *end = p + 2;
      p = ((n & 0x3F) << 8) | msg[p + 1];
      continue;
    }
    if (p + 1 + n > len) return false;
    if (part >= 2 || std::strlen(want[part]) != n || strncasecmp(reinterpret_cast<const char*>(msg + p + 1), want[part], n) != 0)
      ok = false;
    ++part;
    p += 1 + n;
  }
  return false;
}

void mdnsPoll() {
  if (mdnsSock < 0) return;
  for (int k = 0; k < 4; ++k) {
    uint8_t q[512];
    sockaddr_in from{};
    socklen_t fl = sizeof(from);
    const int len = recvfrom(mdnsSock, q, sizeof(q), 0, reinterpret_cast<sockaddr*>(&from), &fl);
    if (len < 12) return;
    if (q[2] & 0x80) continue;  // an answer, not a question
    const int qd = (q[4] << 8) | q[5];
    int p = 12;
    bool hit = false, unicast = false;
    int qStart = 0, qEnd = 0;
    for (int i = 0; i < qd && p < len; ++i) {
      int end = 0;
      const int start = p;
      const bool us = nameIsUs(q, len, p, &end);
      if (end < 0 || end + 4 > len) break;
      const int type = (q[end] << 8) | q[end + 1];
      const int cls = (q[end + 2] << 8) | q[end + 3];
      p = end + 4;
      if (us && (type == 1 || type == 255) && (cls & 0x7FFF) == 1) {
        hit = true;
        unicast = cls & 0x8000;
        qStart = start;
        qEnd = p;
      }
    }
    if (!hit) continue;
    // which of our addresses: the side the question came from
    const uint32_t apIp = apOn ? ipOf(apIf) : 0, staIp = gStaUp.load() ? ipOf(staIf) : 0;
    uint32_t ip = staIp;
    if (apIp && ((from.sin_addr.s_addr ^ apIp) & htonl(0xFFFFFF00)) == 0) ip = apIp;
    if (!ip) ip = apIp;
    if (!ip) continue;
    const bool legacy = ntohs(from.sin_port) != 5353;  // a plain resolver: answer it like DNS
    uint8_t r[96];
    int n = 0;
    r[n++] = legacy ? q[0] : 0;
    r[n++] = legacy ? q[1] : 0;
    r[n++] = 0x84;  // answer, authoritative
    r[n++] = 0x00;
    const int qlen = qEnd - qStart;
    const bool withQ = legacy && qlen > 0 && qlen < 48 && qEnd <= len;
    r[n++] = 0;
    r[n++] = withQ ? 1 : 0;
    r[n++] = 0;
    r[n++] = 1;  // one answer
    for (int i = 0; i < 4; ++i) r[n++] = 0;
    if (withQ) {
      std::memcpy(r + n, q + qStart, qlen);  // (a compressed question can't be copied - then no copy needed)
      n += qlen;
    }
    const size_t hl = std::strlen(fw::kWifiHost);
    r[n++] = static_cast<uint8_t>(hl);
    std::memcpy(r + n, fw::kWifiHost, hl);
    n += static_cast<int>(hl);
    r[n++] = 5;
    std::memcpy(r + n, "local", 5);
    n += 5;
    r[n++] = 0;
    const uint32_t ttl = legacy ? 10 : 120;
    const uint8_t tail[] = {0, 1, static_cast<uint8_t>(legacy ? 0x00 : 0x80), 1,  // A, IN (+ cache flush)
                            uint8_t(ttl >> 24), uint8_t(ttl >> 16), uint8_t(ttl >> 8), uint8_t(ttl), 0, 4};
    std::memcpy(r + n, tail, sizeof(tail));
    n += sizeof(tail);
    std::memcpy(r + n, &ip, 4);
    n += 4;
    sockaddr_in to{};
    to.sin_family = AF_INET;
    if (legacy || unicast) {
      to = from;
    } else {
      to.sin_port = htons(5353);
      to.sin_addr.s_addr = inet_addr("224.0.0.251");
      in_addr ifa{};
      ifa.s_addr = ip;
      setsockopt(mdnsSock, IPPROTO_IP, IP_MULTICAST_IF, &ifa, sizeof(ifa));
    }
    sendto(mdnsSock, r, n, 0, reinterpret_cast<sockaddr*>(&to), sizeof(to));
  }
}

// --------------------------------------------------------------- radio -----
void onWifiEvent(void*, esp_event_base_t base, int32_t id, void* data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    gStaUp = true;
    gConnecting = false;
    gLastReason = 0;
    gGotIp = true;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    gLastReason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
    if (gStaUp.exchange(false)) gLost = true;
    gConnecting = false;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
    gApClients.fetch_add(1);
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
    if (gApClients.fetch_sub(1) <= 0) gApClients = 0;
  } else if (base == WIFI_EVENT && (id == WIFI_EVENT_AP_STOP || id == WIFI_EVENT_STA_STOP)) {
    if (id == WIFI_EVENT_AP_STOP) gApClients = 0;
    else gStaUp = false;
  }
}

void setStaConfig() {
  wifi_config_t c{};
  std::memcpy(c.sta.ssid, gSsid, std::strlen(gSsid));
  std::memcpy(c.sta.password, gPass, std::strlen(gPass));
  c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // the strongest of several with the same name
  c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  c.sta.threshold.authmode = WIFI_AUTH_OPEN;
  c.sta.pmf_cfg.capable = true;
  esp_wifi_set_config(WIFI_IF_STA, &c);
}

void startAp() {
  if (apOn) return;
  if (!apIf) apIf = esp_netif_create_default_wifi_ap();
  esp_wifi_set_mode(gSsid[0] ? WIFI_MODE_APSTA : WIFI_MODE_AP);
  wifi_config_t c{};
  const size_t n = std::strlen(fw::kWifiSetupAp);
  std::memcpy(c.ap.ssid, fw::kWifiSetupAp, n);
  c.ap.ssid_len = static_cast<uint8_t>(n);
  std::memcpy(c.ap.password, gWeb, std::strlen(gWeb));
  c.ap.authmode = WIFI_AUTH_WPA2_PSK;
  c.ap.channel = 1;  // with the home Wi-Fi too it follows the home Wi-Fi's channel
  c.ap.max_connection = 2;
  c.ap.beacon_interval = 100;
  esp_wifi_set_config(WIFI_IF_AP, &c);
  apOn = true;
  char ip[16];
  Console.printf("wifi: own network \"%s\" (password %s) -> http://%s\n", fw::kWifiSetupAp,
                 std::strcmp(gWeb, fw::kWifiDefaultPass) == 0 ? gWeb : "= WEBPASS", ipText(ipOf(apIf), ip));
  mdnsJoin(ipOf(apIf), mdnsAp);
}

void stopAp() {
  if (!apOn) return;
  esp_wifi_set_mode(WIFI_MODE_STA);
  apOn = false;
  mdnsClose();  // the AP side is gone: join again on the home side only
  mdnsJoin(ipOf(staIf), mdnsSta);
  Console.println("wifi: own network Ivy-setup off (on the home Wi-Fi now)");
}

void joinHome() {
  if (!gSsid[0]) return;
  gStaUp = false;  // (dropped on purpose: not a "lost")
  esp_wifi_disconnect();
  setStaConfig();
  staSince = millis();
  lastRetry = 0;  // tick() connects at once
  staPaused = false;
}

void radioOn() {
  if (gSsid[0]) {
    esp_wifi_set_mode(WIFI_MODE_STA);
    setStaConfig();
  } else {
    startAp();
  }
  esp_wifi_start();
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);  // modem sleep between the router's beacons (less current)
  esp_wifi_set_max_tx_power(60);       // 15 dBm: lower peaks on the battery and the 5 V booster; plenty at a desk
  staSince = millis();
  lastRetry = 0;
  staPaused = false;
}

void radioOff() {
  gStaUp = false;  // first: the stop's own "disconnected" isn't a "lost"
  esp_wifi_stop();
  mdnsClose();
  apOn = false;
  gConnecting = false;
  gLost = false;
}

// ------------------------------------------------------------- the page ----
// HTTP basic auth: user "ivy", the page password.
bool authOk(httpd_req_t* req) {
  char got[128];
  if (httpd_req_get_hdr_value_str(req, "Authorization", got, sizeof(got)) != ESP_OK) return false;
  char plain[80];
  const int pn = std::snprintf(plain, sizeof(plain), "ivy:%s", gWeb);
  static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char want[128] = "Basic ";
  int w = 6;
  for (int i = 0; i < pn; i += 3) {
    const uint32_t v = (uint8_t(plain[i]) << 16) | (i + 1 < pn ? uint8_t(plain[i + 1]) << 8 : 0) | (i + 2 < pn ? uint8_t(plain[i + 2]) : 0);
    want[w++] = b64[(v >> 18) & 63];
    want[w++] = b64[(v >> 12) & 63];
    want[w++] = i + 1 < pn ? b64[(v >> 6) & 63] : '=';
    want[w++] = i + 2 < pn ? b64[v & 63] : '=';
  }
  want[w] = 0;
  return std::strcmp(got, want) == 0;
}

bool auth(httpd_req_t* req, bool visit = false) {
  if (authOk(req)) {
    if (visit) visited();  // the page opened / a command: awake a while (log polling alone isn't)
    trialPass("reached over Wi-Fi");
    return true;
  }
  httpd_resp_set_status(req, "401 Unauthorized");
  httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"Ivy\"");
  httpd_resp_set_type(req, "text/plain");
  httpd_resp_sendstr(req, "wrong password");
  return false;
}

esp_err_t sendText(httpd_req_t* req, const char* status, const char* text) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  return httpd_resp_sendstr(req, text);
}

// "a=1&b=x%20y": the value of key, decoded (+ and %xx). false = not there.
bool formValue(const char* body, const char* key, char* out, size_t cap) {
  const size_t kl = std::strlen(key);
  for (const char* p = body; p && *p;) {
    if (std::strncmp(p, key, kl) == 0 && p[kl] == '=') {
      p += kl + 1;
      size_t n = 0;
      while (*p && *p != '&' && n + 1 < cap) {
        if (*p == '+') {
          out[n++] = ' ';
          ++p;
        } else if (*p == '%' && p[1] && p[2]) {
          const char hex[3] = {p[1], p[2], 0};
          out[n++] = static_cast<char>(std::strtol(hex, nullptr, 16));
          p += 3;
        } else {
          out[n++] = *p++;
        }
      }
      out[n] = 0;
      return true;
    }
    p = std::strchr(p, '&');
    if (p) ++p;
  }
  return false;
}

// The (small) form body of a POST; false = too long or cut off (answered already).
bool readBody(httpd_req_t* req, char* buf, size_t cap) {
  if (req->content_len >= cap) {
    sendText(req, "400 Bad Request", "too long");
    return false;
  }
  size_t got = 0;
  while (got < req->content_len) {
    const int r = httpd_req_recv(req, buf + got, req->content_len - got);
    if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (r <= 0) return false;
    got += static_cast<size_t>(r);
  }
  buf[got] = 0;
  return true;
}

uint32_t queryNumber(httpd_req_t* req, const char* key, bool* found = nullptr) {
  char q[64], v[16];
  const bool ok = httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK && httpd_query_key_value(q, key, v, sizeof(v)) == ESP_OK;
  if (found) *found = ok;
  return ok ? static_cast<uint32_t>(std::strtoul(v, nullptr, 10)) : 0;
}

esp_err_t pageRoot(httpd_req_t* req) {
  if (!auth(req, true)) return ESP_OK;
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_send(req, kPage, sizeof(kPage) - 1);
}

esp_err_t pageLog(httpd_req_t* req) {
  if (!auth(req)) return ESP_OK;
  bool has = false;
  uint32_t from = queryNumber(req, "from", &has);
  const uint32_t total = tap::total();
  size_t lead = 0;
  if (!has || from == 0 || from > total) {  // first visit, or the robot restarted since: the last 16 KB
    if (has && from > total && chunk) lead = std::snprintf(chunk, 64, "\n----- the robot restarted -----\n");
    from = total > 16384 ? total - 16384 : 0;
  }
  const size_t n = chunk ? lead + tap::copy(from, chunk + lead, kChunk - lead) : 0;
  char next[16];
  std::snprintf(next, sizeof(next), "%lu", static_cast<unsigned long>(from + static_cast<uint32_t>(n - lead)));
  httpd_resp_set_hdr(req, "X-Next", next);
  httpd_resp_set_hdr(req, "Access-Control-Expose-Headers", "X-Next");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  return httpd_resp_send(req, chunk ? chunk : "", n);
}

// Update 48: the camera view (page + frames).
esp_err_t pageCam(httpd_req_t* req) {
  if (!auth(req, true)) return ESP_OK;
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_send(req, kCamPage, sizeof(kCamPage) - 1);
}

esp_err_t pageCamFrame(httpd_req_t* req) {
  if (!auth(req)) return ESP_OK;
  gLiveWantedAt = millis() | 1u;
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  const int st = gCamState.load();
  if (st != static_cast<int>(CamState::Running)) {
    char msg[120];
    if (st == static_cast<int>(CamState::Failing))
      std::snprintf(msg, sizeof(msg), "camera: init failed (error 0x%x) - see the log", gCamLastErr.load());
    else
      std::snprintf(msg, sizeof(msg), "camera off (the robot is asleep or resting)");
    return sendText(req, "503 Service Unavailable", msg);
  }
  // Update 51: ?after=N waits (up to 0.4 s) for a picture newer than N.
  uint32_t after = queryNumber(req, "after");
  if (after > gLiveSeq.load() / 2) after = 0;  // the robot restarted since the page's last picture
  const uint32_t t0 = millis();
  while (gLiveSeq.load() / 2 <= after && millis() - t0 < 400) {
    gLiveWantedAt = millis() | 1u;
    vTaskDelay(pdMS_TO_TICKS(8));
  }
  static uint8_t* live = nullptr;
  if (!live) live = static_cast<uint8_t*>(heap_caps_malloc(kLiveBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  uint32_t seq = 0;
  const size_t len = live ? copyLiveFrame(live, &seq) : 0;
  if (len == 0) return sendText(req, "503 Service Unavailable", "waiting for a picture...");
  if (seq <= after) {  // nothing new yet: the page asks again at once
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, nullptr, 0);
  }
  std::memcpy(live + 12, &seq, 4);  // the frame's number travels in the header (bytes 12..15)
  httpd_resp_set_type(req, "application/octet-stream");
  return httpd_resp_send(req, reinterpret_cast<const char*>(live), len);
}

esp_err_t pageCmd(httpd_req_t* req) {
  if (!auth(req, true)) return ESP_OK;
  char body[400], c[130];
  if (!readBody(req, body, sizeof(body))) return ESP_OK;
  if (!formValue(body, "c", c, sizeof(c) - 1)) c[0] = 0;
  char* s = c;
  while (*s == ' ') ++s;
  size_t n = std::strlen(s);
  while (n && (s[n - 1] == ' ' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
  if (n == 0 || n > 120) return sendText(req, "400 Bad Request", "empty or too long");
  s[n++] = '\n';
  tap::inject(s, n);  // read by the serial console as if typed
  return sendText(req, "200 OK", "ok");
}

esp_err_t pageStatus(httpd_req_t* req) {
  if (!auth(req)) return ESP_OK;
  const uint32_t s = millis() / 1000;
  char up[24], ip[16];
  std::snprintf(up, sizeof(up), "%luh%02lum", static_cast<unsigned long>(s / 3600), static_cast<unsigned long>(s / 60 % 60));
  const bool sta = gStaUp.load();
  char json[300];
  std::snprintf(json, sizeof(json),
                "{\"net\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"ram\":%u,\"up\":\"%s\",\"fw\":%d,\"fix\":%d,"
                "\"emo\":[%u,%u,%u,%u,%u,%u,%u],\"scar\":%u}",  // update 54: the feelings' bars
                modeName(), ipText(sta ? ipOf(staIf) : ipOf(apIf), ip), sta ? rssi() : 0, internalKb(), up,
                fw::kFirmwareUpdate, fw::kFirmwareFix, gEmo[0].load(), gEmo[1].load(), gEmo[2].load(), gEmo[3].load(),
                gEmo[4].load(), gEmo[5].load(), gEmo[6].load(), gEmoScar.load());
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, json);
}

esp_err_t pageWifi(httpd_req_t* req) {
  if (!auth(req, true)) return ESP_OK;
  char body[300], s[40], p[70];
  if (!readBody(req, body, sizeof(body))) return ESP_OK;
  if (!formValue(body, "s", s, sizeof(s))) s[0] = 0;
  if (!formValue(body, "p", p, sizeof(p))) p[0] = 0;
  const size_t sl = std::strlen(s), pl = std::strlen(p);
  if (sl == 0 || sl > 32 || pl > 63 || (pl > 0 && pl < 8))
    return sendText(req, "400 Bad Request", "name 1..32, password empty or 8..63 characters");
  std::snprintf(gSsid, sizeof(gSsid), "%s", s);
  std::snprintf(gPass, sizeof(gPass), "%s", p);
  gOff = false;
  savePrefs();
  Console.printf("wifi: home Wi-Fi set from the page: \"%s\"\n", gSsid);
  sendText(req, "200 OK", "Saved. Joining it now - the new address shows in the log (or open http://ivy.local).");
  gReq = Req::Reconnect;
  return ESP_OK;
}

// A firmware upload: from the page (a form, multipart) or from the uploader (the same form, so the
// old firmware's page took it too). Written straight into the other app slot as it arrives.
esp_err_t pageUpdate(httpd_req_t* req) {
  if (!auth(req)) return ESP_OK;
  visited();
  const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
  if (!part)
    return sendText(req, "500 Internal Server Error", "Update failed: this chip has the old partition table (one app slot)");
  const size_t total = req->content_len;
  // the form's boundary: the file sits between its headers and "\r\n--boundary--\r\n"
  char type[160] = {};
  httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type));
  size_t tail = 0;
  bool form = false;
  if (strncasecmp(type, "multipart/form-data", 19) == 0) {
    const char* b = std::strstr(type, "boundary=");
    if (!b) return sendText(req, "400 Bad Request", "Update failed: form without a boundary");
    b += 9;
    size_t bl = std::strlen(b);
    if (*b == '"') bl = bl >= 2 ? bl - 2 : 0;
    tail = bl + 8;  // \r\n--B--\r\n
    form = true;
  }
  constexpr size_t kBuf = 4096;
  char* buf = static_cast<char*>(heap_caps_malloc(kBuf, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!buf) buf = static_cast<char*>(heap_caps_malloc(kBuf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!buf) return sendText(req, "500 Internal Server Error", "Update failed: no memory");

  Console.printf("update: receiving %u KB over Wi-Fi\n", static_cast<unsigned>(total / 1024));
  gUpdating = true;  // main: camera and mic off, no sleep
  vTaskDelay(pdMS_TO_TICKS(400));

  const char* err = nullptr;
  esp_ota_handle_t ota = 0;
  bool begun = false;
  size_t received = 0, fileLeft = 0, written = 0, have = 0;
  bool inFile = !form;
  if (!form) fileLeft = total;
  int lastQuarter = 0, idle = 0;
  while (received < total && !err) {
    // the form's part headers (a few hundred bytes) are gathered first, then the file streams through
    const size_t room = inFile ? kBuf : kBuf - have;
    const size_t want = total - received < room ? total - received : room;
    const int r = httpd_req_recv(req, buf + (inFile ? 0 : have), want);
    if (r == HTTPD_SOCK_ERR_TIMEOUT) {
      if (++idle > 3) err = "the upload stalled";
      continue;
    }
    if (r <= 0) {
      err = "the upload was cut off";
      break;
    }
    idle = 0;
    received += static_cast<size_t>(r);
    const char* data = buf;
    size_t n = static_cast<size_t>(r);
    if (!inFile) {
      have += n;
      const char* end = nullptr;
      for (size_t i = 0; i + 3 < have; ++i)
        if (std::memcmp(buf + i, "\r\n\r\n", 4) == 0) {
          end = buf + i + 4;
          break;
        }
      if (!end) {
        if (have >= kBuf || received >= total) err = "the form's headers weren't understood";
        continue;
      }
      const size_t head = static_cast<size_t>(end - buf);
      if (total < head + tail + 1024) {
        err = "that's not a firmware file (too small)";
        break;
      }
      fileLeft = total - head - tail;
      data = end;
      n = have - head;
      inFile = true;
    }
    if (n > fileLeft) n = fileLeft;  // the form's end line isn't firmware
    if (n == 0) continue;
    if (!begun) {
      if (static_cast<uint8_t>(data[0]) != 0xE9) {
        err = "that's not a firmware file (pick .pio/build/esp32s3/firmware.bin)";
        break;
      }
      const esp_err_t e = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota);
      if (e != ESP_OK) {
        err = e == ESP_ERR_OTA_ROLLBACK_INVALID_STATE ? "this firmware is still on trial - open the page first" : esp_err_to_name(e);
        break;
      }
      begun = true;
    }
    const esp_err_t e = esp_ota_write(ota, data, n);
    if (e != ESP_OK) {
      err = esp_err_to_name(e);
      break;
    }
    written += n;
    fileLeft -= n;
    const int quarter = static_cast<int>(written * 4 / (written + fileLeft));
    if (quarter > lastQuarter && quarter < 4) {
      lastQuarter = quarter;
      Console.printf("update: %d%%\n", quarter * 25);
    }
  }
  free(buf);
  if (!err && (!begun || fileLeft)) err = "the file didn't arrive whole";
  if (!err) {
    const esp_err_t e = esp_ota_end(ota);  // checks the whole image (and its checksum)
    begun = false;
    if (e != ESP_OK) err = e == ESP_ERR_OTA_VALIDATE_FAILED ? "the file is damaged or not for this robot" : esp_err_to_name(e);
    else if (esp_ota_set_boot_partition(part) != ESP_OK) err = "couldn't switch to the new firmware";
  }
  if (begun) esp_ota_abort(ota);
  if (err) {
    Console.printf("update: FAILED (%s)\n", err);
    char msg[140];
    std::snprintf(msg, sizeof(msg), "Update failed: %s", err);
    gUpdating = false;
    return sendText(req, "500 Internal Server Error", msg);
  }
  Console.printf("update: %u KB written - restarting with the new firmware (on trial until its page is reached)\n",
                 static_cast<unsigned>(written / 1024));
  Console.printf("update: page server stack never used during it: %u bytes (of %u)\n",  // 53.2: to size it
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)), static_cast<unsigned>(fw::kStackHttp));
  sendText(req, "200 OK", "Done - the robot restarts with the new firmware (about 15 s).");
  gRestart = true;
  return ESP_OK;
}

esp_err_t notFound(httpd_req_t* req, httpd_err_code_t) { return sendText(req, "404 Not Found", "not here"); }

// ------------------------------------------------------------------ tick ---
// Everything that changes the radio runs here, in the server's own task (a timer queues it every
// 100 ms): no task of its own, so no stack of its own.
void tick(void*) {
  const Req r = gReq.exchange(Req::None);
  if (r == Req::Suspend && !gSuspended.load()) {
    // Update 45.1: only the radio stops (light sleep can't keep it); the driver keeps its memory.
    radioOff();
    gSuspended = true;
  } else if (r == Req::Resume && gSuspended.load()) {
    gSuspended = false;
    radioOn();
  } else if (r == Req::Reconnect && !gSuspended.load()) {
    if (gSsid[0]) {
      if (apOn) esp_wifi_set_mode(WIFI_MODE_APSTA);
      joinHome();
    } else {
      esp_wifi_disconnect();
      if (apOn) esp_wifi_set_mode(WIFI_MODE_AP);  // no home Wi-Fi to look for any more
      startAp();
    }
  }
  if (gSuspended.load()) {
    tickQueued = false;
    return;
  }
  const uint32_t now = millis();
  if (gGotIp.exchange(false)) {
    char ip[16];
    mdnsJoin(ipOf(staIf), mdnsSta);
    Console.printf("wifi: on \"%s\" -> http://%s.local or http://%s  (signal %d dBm)\n", gSsid, fw::kWifiHost,
                   ipText(ipOf(staIf), ip), rssi());
    if (firstIp) {
      firstIp = false;
      const unsigned nowKb = internalKb();
      Console.printf("wifi: internal RAM %u KB free now (%u KB before Wi-Fi started)\n", nowKb, ramBeforeKb);
    }
    if (apOn) apOffAt = now + 30000;  // time for the page to show the new address
    if (!gTrilled) {
      gTrilled = true;
      say(robot::SoundId::Trill);
    }
  }
  if (gLost.exchange(false) && gSsid[0]) {
    Console.printf("wifi: lost \"%s\" (reason %d) - joining again\n", gSsid, gLastReason.load());
    mdnsSta = false;
    staSince = now;  // quick tries again before Ivy-setup comes on
    lastRetry = now;
  }
  if (gConnecting.load() && now - connectAt > 20000) gConnecting = false;  // no answer at all: try again
  // A phone on Ivy-setup: no home-Wi-Fi scanning (except right after a new name was given).
  const bool joining = gSsid[0] && now - staSince < fw::kWifiConnectWaitMs;
  const bool phoneOnSetup = apOn && gApClients.load() > 0 && !joining;
  if (phoneOnSetup && !gStaUp.load() && !staPaused) {
    staPaused = true;  // its channel hopping would throw the phone off Ivy-setup
    esp_wifi_disconnect();
  } else if (!phoneOnSetup) {
    staPaused = false;
  }
  if (gSsid[0] && !gStaUp.load() && !staPaused) {
    if (!apOn && now - staSince >= fw::kWifiConnectWaitMs) {
      Console.printf("wifi: \"%s\" not joined (reason %d: wrong password, or out of reach) - Ivy-setup is on to fix it\n",
                     gSsid, gLastReason.load());
      startAp();
    }
    const uint32_t every = joining ? 4000 : fw::kWifiRetryMs;
    if (!gConnecting.load() && (lastRetry == 0 || now - lastRetry >= every)) {
      lastRetry = now ? now : 1;
      connectAt = now;
      gConnecting = true;
      if (esp_wifi_connect() != ESP_OK) gConnecting = false;
    }
  }
  if (apOffAt && static_cast<int32_t>(now - apOffAt) >= 0) {
    apOffAt = 0;
    if (gStaUp.load()) stopAp();
  }
  if (gStaUp.load()) mdnsJoin(ipOf(staIf), mdnsSta);  // (again after a drop, a night, a new network)
  if (apOn) mdnsJoin(ipOf(apIf), mdnsAp);
  mdnsPoll();
  gServerStackFree = static_cast<int>(uxTaskGetStackHighWaterMark(nullptr));  // (this is the server's task)
  tickQueued = false;
}

void tickTimerFired(void*) {
  if (!server || tickQueued.exchange(true)) return;
  if (httpd_queue_work(server, tick, nullptr) != ESP_OK) tickQueued = false;
}

// The Wi-Fi task's stack is a setting only in some ESP-IDF versions (wifi_task_stack_size):
// set it where it exists, skip it where it doesn't - the same code builds on both.
template <typename C>
auto smallWifiTask(C& c, int) -> decltype(c.wifi_task_stack_size = 0, bool()) {
  c.wifi_task_stack_size = fw::kWifiTaskStack;
  return true;
}
template <typename C>
bool smallWifiTask(C&, long) {
  return false;
}

bool startDriver() {
  esp_netif_init();
  const esp_err_t le = esp_event_loop_create_default();
  if (le != ESP_OK && le != ESP_ERR_INVALID_STATE) return false;
  if (!staIf) staIf = esp_netif_create_default_wifi_sta();
  if (!staIf) return false;
  esp_netif_set_hostname(staIf, fw::kWifiHost);
  // Update 53: a smaller driver. Fewer fixed receive buffers (the rest come and go, in PSRAM), and
  // without WPA3 its task needs a much smaller stack (WPA2 routers - nearly all - are unaffected).
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  cfg.static_rx_buf_num = fw::kWifiStaticRxBuffers;
  if (!fw::kWifiAmpduRx) cfg.ampdu_rx_enable = 0;  // (53.1)
  if (cfg.rx_ba_win > 2 * fw::kWifiStaticRxBuffers) cfg.rx_ba_win = 2 * fw::kWifiStaticRxBuffers;
  cfg.nvs_enable = false;  // the names live in our own "wifi" namespace
  // (only where this framework lets the task stack be set: without that, WPA3 off saves nothing)
  const bool small = !fw::kWifiWpa3 && smallWifiTask(cfg, 0);
  if (small) {
#ifdef CONFIG_FEATURE_WPA3_SAE_BIT
    cfg.feature_caps &= ~CONFIG_FEATURE_WPA3_SAE_BIT;
#endif
#ifdef CONFIG_FEATURE_WPA3_OWE_STA_BIT
    cfg.feature_caps &= ~CONFIG_FEATURE_WPA3_OWE_STA_BIT;
#endif
#ifdef CONFIG_FEATURE_OWE_SOFTAP_BIT
    cfg.feature_caps &= ~CONFIG_FEATURE_OWE_SOFTAP_BIT;
#endif
  }
  if (esp_wifi_init(&cfg) != ESP_OK) {
    Console.println("wifi: the small driver didn't start - trying the standard one");
    wifi_init_config_t def = WIFI_INIT_CONFIG_DEFAULT();
    def.nvs_enable = false;
    if (esp_wifi_init(&def) != ESP_OK) return false;
  }
  Console.printf("wifi: driver with %d fixed receive buffers, aggregation %s, %s\n", static_cast<int>(cfg.static_rx_buf_num),
                 cfg.ampdu_rx_enable ? "on" : "off",
                 small ? "small task (no WPA3)" : "standard task (this framework can't make it smaller)");
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifiEvent, nullptr, nullptr);
  esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onWifiEvent, nullptr, nullptr);
  return true;
}

bool startServer() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = fw::kStackHttp;  // internal RAM: an update writes the flash from this task
  c.core_id = 0;
  c.task_priority = 2;
  c.max_open_sockets = 4;
  c.max_uri_handlers = 10;
  c.lru_purge_enable = true;  // a phone that left a connection open doesn't lock the page out
  c.recv_wait_timeout = 10;
  c.send_wait_timeout = 10;
  if (httpd_start(&server, &c) != ESP_OK) return false;
  const httpd_uri_t pages[] = {
      {.uri = "/", .method = HTTP_GET, .handler = pageRoot, .user_ctx = nullptr},
      {.uri = "/log", .method = HTTP_GET, .handler = pageLog, .user_ctx = nullptr},
      {.uri = "/cmd", .method = HTTP_POST, .handler = pageCmd, .user_ctx = nullptr},
      {.uri = "/cam", .method = HTTP_GET, .handler = pageCam, .user_ctx = nullptr},  // update 48
      {.uri = "/cam.bin", .method = HTTP_GET, .handler = pageCamFrame, .user_ctx = nullptr},
      {.uri = "/status", .method = HTTP_GET, .handler = pageStatus, .user_ctx = nullptr},
      {.uri = "/wifi", .method = HTTP_POST, .handler = pageWifi, .user_ctx = nullptr},
      {.uri = "/update", .method = HTTP_POST, .handler = pageUpdate, .user_ctx = nullptr},
  };
  for (const httpd_uri_t& p : pages) httpd_register_uri_handler(server, &p);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, notFound);
  return true;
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
  trialStart();
  if (gOff) {
    Console.println("wifi: off (WIFI=ON turns it on)");
    trialPass("Wi-Fi is off on purpose");
    return false;
  }
  ramBeforeKb = internalKb();
  if (ramBeforeKb < fw::kWifiMinInternalKb) {
    Console.printf("wifi: NOT started - %u KB internal RAM free, it needs %u KB. SERVICE = one start without voice, with Wi-Fi\n",
                   ramBeforeKb, static_cast<unsigned>(fw::kWifiMinInternalKb));
    gNoRamKb = static_cast<int>(ramBeforeKb);
    // (update 48: no sound when Wi-Fi doesn't come up - only the log line; the trill stays for "connected")
    return false;
  }
  if (!chunk) chunk = static_cast<char*>(heap_caps_malloc(kChunk, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!startDriver()) {
    Console.println("wifi: could not start (not enough memory?) - SERVICE starts once without voice, for updates");
    gStartFailed = true;  // (update 48: silent, see above)
    return false;
  }
  radioOn();
  if (!startServer()) {
    Console.println("wifi: no memory for the page's server");
    radioOff();
    gStartFailed = true;
    return false;
  }
  const esp_timer_create_args_t t = {.callback = tickTimerFired, .arg = nullptr, .dispatch_method = ESP_TIMER_TASK,
                                     .name = "net", .skip_unhandled_events = true};
  if (esp_timer_create(&t, &tickTimer) == ESP_OK) esp_timer_start_periodic(tickTimer, 100000);
  gStarted = true;
  const unsigned afterKb = internalKb();
  Console.printf("wifi: started - internal RAM %u KB free before, %u KB after (Wi-Fi took %d KB so far)\n", ramBeforeKb,
                 afterKb, static_cast<int>(ramBeforeKb) - static_cast<int>(afterKb));
  if (gSsid[0]) Console.printf("wifi: joining \"%s\"...\n", gSsid);
  if (!esp_ota_get_next_update_partition(nullptr))
    Console.println("wifi: NOTE updates over Wi-Fi need the new partition table - upload once over the cable");
  return true;
}

void suspend() {
  if (!gStarted.load() || gSuspended.load()) return;
  gReq = Req::Suspend;
  for (int i = 0; i < 100 && !gSuspended.load(); ++i) vTaskDelay(pdMS_TO_TICKS(10));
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
  char ip[16];
  if (gStarted.load() && !gSuspended.load()) {
    if (gStaUp.load())
      Console.printf("\n  http://%s.local  or  http://%s   signal %d dBm\n", fw::kWifiHost, ipText(ipOf(staIf), ip), rssi());
    else if (gLastReason.load())  // 201 = network not found, 202 / 15 = wrong password
      Console.printf("\n  (last refusal: reason %d)\n", gLastReason.load());
    else
      Console.println();
    if (apOn)
      Console.printf("  own network \"%s\" -> http://%s (%d connected)\n", fw::kWifiSetupAp, ipText(ipOf(apIf), ip),
                     gApClients.load());
    Console.printf("  updates over Wi-Fi: %s\n",
                   esp_ota_get_next_update_partition(nullptr) ? "ready" : "need one cable upload (new partitions)");
  } else {
    Console.println();
  }
  if (gStarted.load()) {  // update 53.1: how much of each Wi-Fi task's stack was never used
    auto spare = [](const char* name) {
      TaskHandle_t t = xTaskGetHandle(name);
      return t ? static_cast<int>(uxTaskGetStackHighWaterMark(t)) : -1;
    };
    Console.printf("  stacks never used: Wi-Fi %d, network %d, page server %d bytes (of %u)\n", spare("wifi"), spare("tiT"),
                   gServerStackFree.load(), static_cast<unsigned>(fw::kStackHttp));
  }
  if (gTrial.load())
    Console.printf("  this firmware is ON TRIAL: open the page within %lu s, or the previous one comes back\n",
                   static_cast<unsigned long>((fw::kWifiTrialMs - (millis() - trialSince)) / 1000));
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

// Update 53: Arduino would accept a new firmware at once; here it is kept only once it is
// reachable over Wi-Fi (net::begin / the page). With Wi-Fi left out of the build: Arduino's way.
extern "C" bool verifyRollbackLater() { return fw::kWifi; }
