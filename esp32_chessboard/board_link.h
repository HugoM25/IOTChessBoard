// Talks to the Arduino Nano using the protocol described in the IOTChessBoard README.
//
// Square index (same as the Python backend): 0 = h1, 7 = a1, 8 = h2 ... 63 = a8.
#pragma once
#include <Arduino.h>
#include <mutex>

// The original arduino.ino dropped the top bit of red in command 0001. The version in
// ../arduino fixes that. Set this to false if the Nano still runs the original sketch.
#define NANO_RED_FIXED true

class BoardLink {
 public:
  struct State {
    bool online;
    bool pieces[64];
    uint32_t leds[64];  // 0xRRGGBB, by square
  };

  explicit BoardLink(Stream &serial) : serial_(serial) {
    for (int i = 0; i < 64; i++) sent_[i] = UNKNOWN;
  }

  // The LEDs are updated by poll().
  void setLeds(const uint32_t leds[64]) {
    std::lock_guard<std::mutex> lock(mutex_);
    memcpy(state_.leds, leds, sizeof(state_.leds));
  }

  State state() {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
  }

  // Call repeatedly from loop().
  void poll() {
    readIncoming();
    if (!online_ || millis() - lastHeartbeat_ >= HEARTBEAT_MS) {
      heartbeat();
    } else {
      sendNextLedChange();
    }
  }

  // Call when the serial line is cut on purpose. poll() then starts over.
  void disconnected() {
    incoming_ = "";
    setOnline(false);
  }

 private:
  static const uint32_t UNKNOWN = 0xFFFFFFFF;
  static const uint32_t HEARTBEAT_MS = 1500;
  static const uint32_t ACK_TIMEOUT_MS = 1000;
  // Keeps a command below the Nano's 64-byte receive buffer, so nothing is lost
  // while the Nano is busy scanning the reed switches.
  static const int MAX_LEDS_PER_COMMAND = 4;

  Stream &serial_;
  std::mutex mutex_;
  State state_ = {};
  uint32_t sent_[64];  // what the Nano is showing, by LED strip position
  bool online_ = false;
  bool ackSeen_ = false;
  uint32_t lastHeartbeat_ = 0;
  String incoming_;

  // The LED strip snakes: every other row runs backwards. Works in both directions.
  static int snake(int i) { return (i / 8) % 2 ? (i / 8) * 8 + 7 - i % 8 : i; }

  static void addBits(String &out, uint32_t value, int bits) {
    while (bits--) out += ((value >> bits) & 1) ? '1' : '0';
  }

  void setOnline(bool online) {
    online_ = online;
    // After a dropout the Nano may have restarted with its LEDs off: resend them all.
    if (!online)
      for (int i = 0; i < 64; i++) sent_[i] = UNKNOWN;
    std::lock_guard<std::mutex> lock(mutex_);
    state_.online = online;
  }

  // Asks for the whole board, which also proves that the Nano is alive.
  void heartbeat() {
    bool wasOnline = online_;
    if (!wasOnline) serial_.print(";");  // ends any half-received command
    bool ok = sendCommand("0110;");
    lastHeartbeat_ = millis();
    if (ok && !wasOnline) {
      // Let the replies to earlier attempts arrive, so they aren't mistaken for new ones.
      uint32_t start = millis();
      while (millis() - start < 300) {
        readIncoming();
        delay(1);
      }
    }
    if (ok != wasOnline) setOnline(ok);
  }

  void sendNextLedChange() {
    uint32_t wanted[64];
    {
      std::lock_guard<std::mutex> lock(mutex_);
      for (int i = 0; i < 64; i++) wanted[i] = state_.leds[snake(i)];
    }

    int first = 0;
    while (first < 64 && wanted[first] == sent_[first]) first++;
    if (first == 64) return;

    uint32_t rgb = wanted[first];
    int last = first;
    while (last < 63 && wanted[last + 1] == rgb) last++;

    int leds[64];
    int count = 0;
    String command;
    bool rangeOk = NANO_RED_FIXED || (rgb >> 16) < 128;
    if (rangeOk && last - first + 1 > MAX_LEDS_PER_COMMAND) {
      for (int i = first; i <= last; i++) leds[count++] = i;
      command = "0001";
      addBits(command, first, 6);
      addBits(command, last, 6);
      addBits(command, rgb, 24);
    } else {
      for (int i = first; i < 64 && count < MAX_LEDS_PER_COMMAND; i++)
        if (wanted[i] == rgb && sent_[i] != rgb) leds[count++] = i;
      command = "0100";
      addBits(command, count, 6);
      addBits(command, rgb, 24);
      for (int i = 0; i < count; i++) addBits(command, leds[i], 6);
    }
    command += ';';

    if (sendCommand(command)) {
      for (int i = 0; i < count; i++) sent_[leds[i]] = rgb;
    } else {
      setOnline(false);
    }
  }

  bool sendCommand(const String &command) {
    readIncoming();
    ackSeen_ = false;
    serial_.print(command);
    uint32_t start = millis();
    while (millis() - start < ACK_TIMEOUT_MS) {
      readIncoming();
      if (ackSeen_) return true;
      delay(1);
    }
    return false;
  }

  void readIncoming() {
    while (serial_.available() > 0) {
      char c = serial_.read();
      if (c == ';') {
        handleMessage();
        incoming_ = "";
      } else if (c == '0' || c == '1') {
        if (incoming_.length() < 80) incoming_ += c;
      } else {
        incoming_ = "";  // line noise
      }
    }
  }

  void handleMessage() {
    if (incoming_ == "1111") {
      ackSeen_ = true;
    } else if (incoming_.length() == 68 && incoming_.startsWith("0101")) {
      std::lock_guard<std::mutex> lock(mutex_);
      for (int i = 0; i < 64; i++) state_.pieces[i] = incoming_[4 + i] == '1';
    }
  }
};
