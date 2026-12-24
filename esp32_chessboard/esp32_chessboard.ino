// ESP32 web interface for the reed switch chessboard.
// Needs only the "esp32 by Espressif" board package, no extra libraries.
//
// Wiring:
//   Nano TX1 (5 V) -> voltage divider -> ESP32 D16
//   Nano RX0       <-------------------- ESP32 D17
//   Nano GND       --------------------- ESP32 GND

#include <atomic>
#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_http_server.h>
#include "board_link.h"
#include "chess_game.h"
#include "light_modes.h"
#include "web_page.h"

// Network created by the ESP32. The password needs at least 8 characters.
const char *AP_NAME = "Chessboard";
const char *AP_PASSWORD = "chessboard";

// Optional: fill these in to join your home WiFi instead.
// If that fails, the ESP32 creates its own network as above.
const char *HOME_WIFI_NAME = "";
const char *HOME_WIFI_PASSWORD = "";

const int AP_CHANNEL = 11;

const int NANO_RX_PIN = 16;  // receives from Nano TX1
const int NANO_TX_PIN = 17;  // sends to Nano RX0

// While the Nano is being reprogrammed over USB, the ESP32 must stay off its RX0 pin.
const uint32_t RELEASE_SECONDS = 300;

BoardLink board(Serial2);
LightModes lights;
ChessGame game;
DNSServer dns;
Preferences preferences;  // keeps the settings when the power is off
std::atomic<uint32_t> releaseSecondsLeft(0);  // 0 = connected to the Nano

void renderLights(uint32_t leds[64]) {
  if (lights.settings().mode == MODE_PLAY) game.render(leds, millis());
  else lights.render(leds);
}

esp_err_t handlePage(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  esp_err_t result = httpd_resp_send(req, WEB_PAGE, HTTPD_RESP_USE_STRLEN);
  Serial.printf("Board page %s\n", result == ESP_OK ? "sent" : "could not be sent");
  return result;
}

// {"online":true,"pieces":"0101...","leds":"rrggbbrrggbb...","mode":"paint",
//  "color":"rrggbb","brightness":100,"released":0,"game":{...}}
// pieces and leds are by square index, released is the seconds left before reconnecting
esp_err_t handleState(httpd_req_t *req) {
  BoardLink::State state = board.state();
  LightSettings settings = lights.settings();
  ChessGame::View play = game.view();
  uint32_t colors[64];
  renderLights(colors);
  char pieces[65];
  char leds[64 * 6 + 1];
  for (int i = 0; i < 64; i++) {
    pieces[i] = state.pieces[i] ? '1' : '0';
    snprintf(leds + i * 6, 7, "%06x", (unsigned)colors[i]);
  }
  pieces[64] = 0;

  char json[1000];
  snprintf(json, sizeof(json), "{\"online\":%s,\"pieces\":\"%s\",\"leds\":\"%s\",\"mode\":\"%s\","
           "\"color\":\"%06x\",\"brightness\":%d,\"released\":%u,"
           "\"game\":{\"board\":\"%s\",\"phase\":%d,\"white\":%d,\"check\":%d,\"wrong\":%d,"
           "\"promoted\":%d,\"plies\":%d,\"version\":%d,"
           "\"canStart\":%d,\"without\":\"%s\"}}",
           state.online ? "true" : "false", pieces, leds, MODE_NAMES[settings.mode],
           (unsigned)settings.color, settings.brightness, (unsigned)releaseSecondsLeft.load(),
           play.board, play.phase, play.whiteToMove, play.check, play.wrong,
           play.promoted, play.plies, play.version, play.canStart, play.without);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

// Body: "rrggbb" followed by 64 characters, '1' for each square to set to that colour
esp_err_t handleLeds(httpd_req_t *req) {
  const int LENGTH = 6 + 64;
  char body[LENGTH + 1] = {};
  if (req->content_len != LENGTH)
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Expected 70 characters");
  int received = 0;
  while (received < LENGTH) {
    int n = httpd_req_recv(req, body + received, LENGTH - received);
    if (n <= 0) return ESP_FAIL;
    received += n;
  }

  char color[7] = {};
  memcpy(color, body, 6);
  for (int i = 0; i < 6; i++)
    if (!isxdigit((unsigned char)color[i]))
      return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad colour");

  bool squares[64];
  for (int i = 0; i < 64; i++) squares[i] = body[6 + i] == '1';
  lights.paint(squares, strtoul(color, nullptr, 16));
  return httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);
}

// Body: "mode rrggbb brightness", for example "pieces 00ff00 80"
esp_err_t handleSettings(httpd_req_t *req) {
  char body[32] = {};
  if (req->content_len >= sizeof(body))
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Too long");
  size_t received = 0;
  while (received < req->content_len) {
    int n = httpd_req_recv(req, body + received, req->content_len - received);
    if (n <= 0) return ESP_FAIL;
    received += n;
  }

  char mode[8];
  unsigned color;
  int brightness;
  if (sscanf(body, "%7s %6x %d", mode, &color, &brightness) == 3 &&
      brightness >= 5 && brightness <= 100) {
    for (int i = 0; i < MODE_COUNT; i++) {
      if (strcmp(mode, MODE_NAMES[i]) == 0) {
        LightSettings settings;
        settings.mode = (LightMode)i;
        settings.color = color;
        settings.brightness = brightness;
        lights.setSettings(settings);
        return httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);
      }
    }
  }
  return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad settings");
}

// All moves of the game, separated by spaces
esp_err_t handleMoves(httpd_req_t *req) {
  String moves;
  char move[8];
  for (int i = 0; game.notation(i, move); i++) {
    if (i > 0) moves += ' ';
    moves += move;
  }
  httpd_resp_set_type(req, "text/plain");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, moves.c_str(), moves.length());
}

// Body: "new", "start" (without the missing pieces), "undo", or the piece to promote to: "q", "r", "b" or "n"
esp_err_t handleGame(httpd_req_t *req) {
  char body[8] = {};
  if (req->content_len >= sizeof(body))
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Too long");
  size_t received = 0;
  while (received < req->content_len) {
    int n = httpd_req_recv(req, body + received, req->content_len - received);
    if (n <= 0) return ESP_FAIL;
    received += n;
  }
  if (strcmp(body, "new") == 0) game.newGame();
  else if (strcmp(body, "start") == 0) game.startWithoutMissing();
  else if (strcmp(body, "undo") == 0) game.undo();
  else if (strlen(body) == 1) game.promoteTo(body[0]);
  else return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Unknown command");
  return httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);
}

esp_err_t handleRelease(httpd_req_t *req) {
  releaseSecondsLeft = RELEASE_SECONDS;
  return httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);
}

esp_err_t handleReconnect(httpd_req_t *req) {
  releaseSecondsLeft = 0;
  return httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);
}

// Phones test for internet access when they join a network. Sending every unknown
// address to the board page makes them offer to open it, like a hotel's WiFi.
esp_err_t handleUnknown(httpd_req_t *req, httpd_err_code_t) {
  Serial.printf("Phone asked for %s, sent to the board page\n", req->uri);
  String page = "http://" + WiFi.softAPIP().toString() + "/";
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", page.c_str());
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, "Open the board page", HTTPD_RESP_USE_STRLEN);
}

// Has its own task because loop() can be busy with the Nano.
void dnsTask(void *) {
  for (;;) {
    dns.processNextRequest();
    delay(5);
  }
}

void logWifi(WiFiEvent_t event) {
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) Serial.println("Phone joined the WiFi");
  if (event == ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED) Serial.println("Phone got an address");
  if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) Serial.println("Phone left the WiFi");
}

void startWifi() {
  WiFi.onEvent(logWifi);
  if (strlen(HOME_WIFI_NAME) > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(HOME_WIFI_NAME, HOME_WIFI_PASSWORD);
    Serial.print("Joining home WiFi");
    for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("Open http://");
      Serial.println(WiFi.localIP());
      return;
    }
    Serial.println("Could not join, creating a network instead");
    WiFi.disconnect();
  }
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME, AP_PASSWORD, AP_CHANNEL);
  dns.start(53, "*", WiFi.softAPIP());
  xTaskCreate(dnsTask, "dns", 4096, nullptr, 1, nullptr);
  Serial.printf("Connect to WiFi \"%s\", then open http://", AP_NAME);
  Serial.println(WiFi.softAPIP());
}

esp_err_t logConnection(httpd_handle_t, int) {
  Serial.println("Browser connected");
  return ESP_OK;
}

void startWebServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 8192;
  config.max_uri_handlers = 12;
  config.lru_purge_enable = true;  // drop the oldest connection when all are in use
  config.open_fn = logConnection;
  httpd_handle_t server = nullptr;
  if (httpd_start(&server, &config) != ESP_OK) {
    Serial.println("Web server failed to start");
    return;
  }

  if (WiFi.getMode() == WIFI_AP)
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, handleUnknown);

  httpd_uri_t page = {};
  page.uri = "/";
  page.method = HTTP_GET;
  page.handler = handlePage;
  httpd_register_uri_handler(server, &page);

  httpd_uri_t state = {};
  state.uri = "/api/state";
  state.method = HTTP_GET;
  state.handler = handleState;
  httpd_register_uri_handler(server, &state);

  httpd_uri_t leds = {};
  leds.uri = "/api/leds";
  leds.method = HTTP_POST;
  leds.handler = handleLeds;
  httpd_register_uri_handler(server, &leds);

  httpd_uri_t settings = {};
  settings.uri = "/api/settings";
  settings.method = HTTP_POST;
  settings.handler = handleSettings;
  httpd_register_uri_handler(server, &settings);

  httpd_uri_t moves = {};
  moves.uri = "/api/moves";
  moves.method = HTTP_GET;
  moves.handler = handleMoves;
  httpd_register_uri_handler(server, &moves);

  httpd_uri_t gameUri = {};
  gameUri.uri = "/api/game";
  gameUri.method = HTTP_POST;
  gameUri.handler = handleGame;
  httpd_register_uri_handler(server, &gameUri);

  httpd_uri_t release = {};
  release.uri = "/api/release";
  release.method = HTTP_POST;
  release.handler = handleRelease;
  httpd_register_uri_handler(server, &release);

  httpd_uri_t reconnect = {};
  reconnect.uri = "/api/reconnect";
  reconnect.method = HTTP_POST;
  reconnect.handler = handleReconnect;
  httpd_register_uri_handler(server, &reconnect);
}

void connectNano() {
  Serial2.begin(9600, SERIAL_8N1, NANO_RX_PIN, NANO_TX_PIN);
}

// Leaves the pins unconnected until the time is up or the user reconnects.
void releaseNano() {
  Serial2.end();
  pinMode(NANO_TX_PIN, INPUT);
  pinMode(NANO_RX_PIN, INPUT);
  board.disconnected();
  Serial.println("Nano line released");
  uint32_t lastSecond = millis();
  while (releaseSecondsLeft > 0) {
    delay(20);
    if (millis() - lastSecond >= 1000) {
      lastSecond += 1000;
      // Only counts down if the web server has not just changed the value.
      uint32_t left = releaseSecondsLeft;
      if (left > 0) releaseSecondsLeft.compare_exchange_strong(left, left - 1);
    }
  }
  connectNano();
  Serial.println("Nano line reconnected");
}

void loadSettings() {
  preferences.begin("lights");
  LightSettings settings;
  int mode = preferences.getInt("mode", settings.mode);
  if (mode >= 0 && mode < MODE_COUNT) settings.mode = (LightMode)mode;
  settings.color = preferences.getUInt("color", settings.color);
  settings.brightness = preferences.getInt("brightness", settings.brightness);
  lights.setSettings(settings);

  static uint16_t moves[ChessGame::MAX_PLIES];
  size_t bytes = preferences.getBytesLength("game");
  if (bytes > sizeof(moves)) bytes = 0;
  if (bytes > 0) preferences.getBytes("game", moves, bytes);
  game.load(moves, bytes / sizeof(moves[0]), preferences.getULong64("start", 0));
}

void saveGame() {
  static uint16_t moves[ChessGame::MAX_PLIES];
  int plies;
  uint64_t start;
  if (!game.takeUnsaved(moves, plies, start)) return;
  if (preferences.getULong64("start", 0) != start) preferences.putULong64("start", start);
  if (plies > 0) preferences.putBytes("game", moves, plies * sizeof(moves[0]));
  else if (preferences.isKey("game")) preferences.remove("game");
}

// Waits until the settings have been left alone for a while, to spare the flash memory.
void saveSettings() {
  static LightSettings last = lights.settings();
  static uint32_t changedAt = 0;
  static bool unsaved = false;
  LightSettings now = lights.settings();
  if (now.mode != last.mode || now.color != last.color || now.brightness != last.brightness) {
    last = now;
    changedAt = millis();
    unsaved = true;
  } else if (unsaved && millis() - changedAt > 3000) {
    preferences.putInt("mode", now.mode);
    preferences.putUInt("color", now.color);
    preferences.putInt("brightness", now.brightness);
    unsaved = false;
  }
}

void setup() {
  Serial.begin(115200);
  loadSettings();
  connectNano();
  startWifi();
  MDNS.begin("chessboard");  // http://chessboard.local
  startWebServer();
}

void loop() {
  static bool wasOnline = false;
  if (releaseSecondsLeft > 0) {
    releaseNano();
    wasOnline = false;
  }
  board.poll();

  BoardLink::State state = board.state();
  lights.updatePieces(state.pieces, state.online);
  uint64_t pieces = 0;
  for (int i = 0; i < 64; i++)
    if (state.pieces[i]) pieces |= maskOf(i);
  // Outside Play mode the game is paused, and pieces can be moved freely.
  game.update(pieces, state.online && lights.settings().mode == MODE_PLAY, millis());
  uint32_t leds[64];
  renderLights(leds);
  int brightness = lights.settings().brightness;
  for (int i = 0; i < 64; i++) leds[i] = LightModes::dim(leds[i], brightness);
  board.setLeds(leds);
  saveSettings();
  saveGame();

  bool online = state.online;
  if (online != wasOnline) {
    Serial.println(online ? "Nano connected" : "Nano not responding");
    wasOnline = online;
  }
  delay(2);
}
