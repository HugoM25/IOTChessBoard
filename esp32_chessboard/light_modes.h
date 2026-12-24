// Decides the colour of each square from the pieces on the board and the chosen mode.
// Squares use the same index as board_link.h: 0 = h1, 7 = a1 ... 63 = a8.
#pragma once
#include <stdint.h>
#include <string.h>
#include <mutex>

enum LightMode {
  MODE_PAINT,   // squares painted from the phone
  MODE_PIECES,  // squares with a piece on them
  MODE_MOVES,   // where the last piece came from and went to
  MODE_START,   // what is missing or misplaced for the starting position
  MODE_PLAY,    // a game of chess, lit by chess_game.h
  MODE_COUNT
};
const char *const MODE_NAMES[MODE_COUNT] = {"paint", "pieces", "moves", "start", "play"};

struct LightSettings {
  LightMode mode = MODE_PAINT;
  uint32_t color = 0x00FF00;  // used by the pieces and moves modes
  int brightness = 100;       // percent
};

class LightModes {
 public:
  LightSettings settings() {
    std::lock_guard<std::mutex> lock(mutex_);
    return settings_;
  }

  void setSettings(const LightSettings &settings) {
    std::lock_guard<std::mutex> lock(mutex_);
    settings_ = settings;
  }

  void paint(const bool squares[64], uint32_t rgb) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < 64; i++)
      if (squares[i]) painted_[i] = rgb;
  }

  // Call whenever the board has been read. Follows moves in every mode.
  void updatePieces(const bool pieces[64], bool online) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!online) {
      piecesKnown_ = false;
      return;
    }
    int changes = 0;
    for (int i = 0; i < 64; i++) changes += pieces[i] != pieces_[i];
    // Many changes at once are the board (re)starting, not someone playing.
    if (!piecesKnown_ || changes > 4) {
      shown_ = previous_ = Move();
    } else {
      for (int i = 0; i < 64; i++)
        if (pieces_[i] && !pieces[i]) lifted(i);
      for (int i = 0; i < 64; i++)
        if (!pieces_[i] && pieces[i]) placed(i);
    }
    memcpy(pieces_, pieces, sizeof(pieces_));
    piecesKnown_ = true;
  }

  // Colours at full brightness, 0xRRGGBB.
  void render(uint32_t leds[64]) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool startReady = true;
    for (int i = 0; i < 64; i++) startReady &= pieces_[i] == isStartSquare(i);
    uint32_t fromColor = settings_.color == WHITE ? BLUE : WHITE;

    for (int i = 0; i < 64; i++) {
      leds[i] = 0;
      switch (settings_.mode) {
        case MODE_PIECES:
          if (pieces_[i]) leds[i] = settings_.color;
          break;
        case MODE_MOVES:
          if (shown_.from[i]) leds[i] = fromColor;
          if (shown_.to[i]) leds[i] = settings_.color;
          break;
        case MODE_START:
          if (startReady) leds[i] = isStartSquare(i) ? GREEN : 0;
          else if (isStartSquare(i) && !pieces_[i]) leds[i] = ORANGE;
          else if (!isStartSquare(i) && pieces_[i]) leds[i] = RED;
          break;
        case MODE_PAINT:
          leds[i] = painted_[i];
          break;
        default:
          break;
      }
    }
  }

  static uint32_t dim(uint32_t rgb, int percent) {
    uint32_t out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
      uint32_t channel = (rgb >> shift) & 0xFF;
      // Rounded up, so a colour never loses a channel completely.
      out |= ((channel * percent + 99) / 100) << shift;
    }
    return out;
  }

 private:
  static const uint32_t WHITE = 0xFFFFFF, BLUE = 0x0000FF, GREEN = 0x00FF00,
                        ORANGE = 0xFF6000, RED = 0xFF0000;

  struct Move {
    bool from[64] = {};
    bool to[64] = {};
    bool done = false;  // a piece has been put down
  };

  std::mutex mutex_;
  LightSettings settings_;
  uint32_t painted_[64] = {};
  bool pieces_[64] = {};
  bool piecesKnown_ = false;
  Move shown_;
  Move previous_;  // comes back if a lifted piece returns to its square

  static bool isStartSquare(int i) { return i < 16 || i >= 48; }

  void lifted(int i) {
    if (shown_.done) {
      previous_ = shown_;
      shown_ = Move();
    }
    shown_.from[i] = true;
  }

  void placed(int i) {
    bool cameFromHere = shown_.from[i];
    shown_.from[i] = false;
    bool othersLifted = false;
    for (int k = 0; k < 64; k++) othersLifted |= shown_.from[k];
    if (cameFromHere && !othersLifted && !shown_.done) {
      shown_ = previous_;  // put back: not a move
      return;
    }
    // Otherwise it moved here. If a piece was lifted from here too, it was captured.
    shown_.to[i] = true;
    shown_.done = true;
  }
};
