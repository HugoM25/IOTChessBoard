// Follows a game from the reed switches, which only tell where there is a piece,
// not which one. Lights show the legal moves and how to fix a wrong board.
#pragma once
#include <stdint.h>
#include <string.h>
#include <mutex>
#include "chess_rules.h"

class ChessGame {
 public:
  static const int MAX_PLIES = 600;
  static const uint64_t FULL_SET = 0xFFFF00000000FFFFULL;  // squares of the starting position

  enum Phase { SETUP, PLAYING, CHECKMATE, STALEMATE, DRAW_MATERIAL, DRAW_75_MOVES, TOO_LONG };

  struct View {
    char board[65];
    Phase phase;
    bool whiteToMove;
    bool check;
    bool wrong;      // the pieces do not match the game
    bool promoted;   // the last move was a promotion, which can still be changed
    int plies;
    bool canStart;   // the game can begin without the missing pieces
    char without[33];  // pieces missing from the starting position, such as "Qpp"
    int version;     // changes whenever the list of moves does
  };

  ChessGame() { rebuild(); }

  View view() {
    std::lock_guard<std::mutex> lock(mutex_);
    View v;
    memcpy(v.board, now_.board, 64);
    v.board[64] = 0;
    v.phase = phase_;
    v.whiteToMove = now_.whiteToMove;
    v.check = check_;
    v.wrong = phase_ == PLAYING && wrong_;
    v.promoted = plies_ > 0 && moves_[plies_ - 1].promotion;
    v.plies = plies_;
    v.version = version_;
    v.canStart = canStart();
    uint64_t present = phase_ == SETUP ? pieces_ : startPieces_;
    const Position full;
    int count = 0;
    for (int i = 0; i < 64; i++)
      if (full.board[i] != '.' && !(present & maskOf(i))) v.without[count++] = full.board[i];
    v.without[count] = 0;
    return v;
  }

  // Copies the notation of a move, or returns false after the last one.
  bool notation(int ply, char out[8]) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ply >= plies_) return false;
    memcpy(out, notation_[ply], 8);
    return true;
  }

  void newGame() {
    std::lock_guard<std::mutex> lock(mutex_);
    reset();
  }

  // Begins with the pieces that are on the board now.
  void startWithoutMissing() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (canStart()) begin(pieces_);
  }

  // Takes back the last move. The pieces must then be put back on the real board.
  void undo() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (plies_ == 0) return;
    plies_--;
    rebuild();
    mustMatch_ = true;
  }

  // Changes the piece chosen in the last move, if it was a promotion.
  void promoteTo(char piece) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (plies_ == 0 || !moves_[plies_ - 1].promotion || !strchr("qrbn", piece) || !piece) return;
    moves_[plies_ - 1].promotion = piece;
    rebuild();
  }

  // Call often, with the squares that have a piece on them.
  void update(uint64_t pieces, bool online, uint32_t ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!online) {
      seen_ = false;
      return;
    }
    if (!seen_ || pieces != pieces_) notice(pieces, ms);
    // A piece being slid passes over squares, so wait until it stays put.
    if (!settled_ && ms - changedAt_ >= SETTLE_MS) {
      settled_ = true;
      boardSettled();
    }
  }

  void render(uint32_t leds[64], uint32_t ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    memset(leds, 0, 64 * sizeof(uint32_t));
    uint64_t expected = now_.occupied();
    uint64_t missing = expected & ~pieces_, extra = pieces_ & ~expected;

    if (phase_ == SETUP) {
      fill(leds, missing, ORANGE);
      fill(leds, extra, RED);
      return;
    }
    if (phase_ != PLAYING) {
      bool mate = phase_ == CHECKMATE;
      leds[now_.kingSquare(now_.whiteToMove)] = mate ? RED : BLUE;
      leds[now_.kingSquare(!now_.whiteToMove)] = mate ? GREEN : BLUE;
      return;
    }
    if (!(missing | extra) || (wrong_ && !settled_)) {
      if (plies_ > 0) fill(leds, maskOf(moves_[plies_ - 1].from) | maskOf(moves_[plies_ - 1].to), BLUE);
      if (check_) leds[now_.kingSquare(now_.whiteToMove)] = RED;
      return;
    }
    if (wrong_) {
      fill(leds, missing, ORANGE);
      if (ms / 400 % 2) fill(leds, extra, RED);
      return;
    }

    // Moves of the lifted piece, or if only its target is lifted, of all that can take it.
    bool moverLifted = false;
    for (int i = 0; i < legalCount_; i++)
      moverLifted |= possible(legal_[i], missing, extra) && (missing & maskOf(legal_[i].from));
    for (int i = 0; i < legalCount_; i++) {
      const ChessMove &m = legal_[i];
      if (!possible(m, missing, extra) || (moverLifted && !(missing & maskOf(m.from)))) continue;
      uint64_t stillToLift = now_.liftedBy(m) & pieces_ & ~maskOf(m.to);
      if (!(extra & maskOf(m.to))) {
        leds[m.from] = WHITE;
        leds[m.to] = now_.isCapture(m) ? RED : GREEN;
      } else {
        // Second half of castling or en passant.
        fill(leds, stillToLift, now_.isCastling(m) ? WHITE : RED);
        fill(leds, now_.placedBy(m) & ~pieces_, GREEN);
      }
    }
  }

  // For keeping the game when the power goes off. start is 0 if no game has begun.
  bool takeUnsaved(uint16_t *moves, int &plies, uint64_t &start) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (savedVersion_ == version_) return false;
    savedVersion_ = version_;
    plies = plies_;
    start = phase_ == SETUP ? 0 : startPieces_;
    for (int i = 0; i < plies_; i++) moves[i] = pack(moves_[i]);
    return true;
  }

  void load(const uint16_t *moves, int plies, uint64_t start) {
    std::lock_guard<std::mutex> lock(mutex_);
    reset();
    if (start != 0 && start != FULL_SET) begin(start);
    for (int i = 0; i < plies && i < MAX_PLIES; i++) {
      ChessMove m = unpack(moves[i]);
      bool legal = false;
      for (int k = 0; k < legalCount_; k++) legal |= legal_[k] == m;
      if (!legal || phase_ > PLAYING) break;
      append(m);
    }
    savedVersion_ = version_;
  }

 private:
  static const uint32_t SETTLE_MS = 500;
  static const uint32_t WHITE = 0xFFFFFF, GREEN = 0x00FF00, RED = 0xFF0000,
                        ORANGE = 0xFF6000, BLUE = 0x0000FF;

  std::mutex mutex_;

  // The game
  ChessMove moves_[MAX_PLIES];
  char notation_[MAX_PLIES][8];
  int plies_ = 0;
  uint64_t startPieces_ = FULL_SET;
  Position now_;
  Position before_;  // before the last move
  ChessMove legal_[MAX_LEGAL_MOVES];
  int legalCount_ = 0;
  Phase phase_ = SETUP;
  bool check_ = false;
  int version_ = 0;
  int savedVersion_ = 0;

  // The real board
  uint64_t pieces_ = 0;
  bool seen_ = false;
  bool settled_ = false;
  uint32_t changedAt_ = 0;
  bool wrong_ = false;
  bool mustMatch_ = false;    // no moves until the board matches the game again
  uint32_t filledAt_[64] = {};  // when a square was emptied and filled again, 0 = never
  uint64_t emptied_ = 0;      // squares emptied since the board last matched the game
  uint32_t fills_ = 0;

  static void fill(uint32_t *leds, uint64_t squares, uint32_t rgb) {
    for (int i = 0; i < 64; i++)
      if (squares & maskOf(i)) leds[i] = rgb;
  }

  static uint16_t pack(const ChessMove &m) {
    const char *names = "qrbn";
    int promotion = m.promotion ? strchr(names, m.promotion) - names + 1 : 0;
    return m.from | m.to << 6 | promotion << 12;
  }
  static ChessMove unpack(uint16_t packed) {
    ChessMove m;
    m.from = packed & 63;
    m.to = packed >> 6 & 63;
    int promotion = packed >> 12;
    m.promotion = promotion >= 1 && promotion <= 4 ? "qrbn"[promotion - 1] : 0;
    return m;
  }

  bool canStart() const {
    if (phase_ != SETUP || !seen_ || (pieces_ & ~FULL_SET)) return false;
    Position start;
    start.keepOnly(pieces_);
    return start.kingSquare(true) >= 0 && start.kingSquare(false) >= 0 &&
           !start.insufficientMaterial();
  }

  void begin(uint64_t pieces) {
    reset();
    startPieces_ = pieces;
    phase_ = PLAYING;
    rebuild();
  }

  void reset() {
    plies_ = 0;
    startPieces_ = FULL_SET;
    mustMatch_ = false;
    phase_ = SETUP;
    rebuild();
  }

  // Replays all moves, for when the end of the list has changed.
  void rebuild() {
    int count = plies_;
    plies_ = 0;
    now_ = Position();
    now_.keepOnly(startPieces_);
    before_ = now_;
    if (count > 0 || phase_ > PLAYING) phase_ = PLAYING;
    prepare();
    for (int i = 0; i < count; i++) append(moves_[i]);
    version_++;
    forgetLifts();
    wrong_ = !matches();
    settled_ = false;
  }

  void append(const ChessMove &m) {
    moves_[plies_] = m;
    now_.notation(m, legal_, legalCount_, notation_[plies_]);
    plies_++;
    before_ = now_;
    now_.play(m);
    phase_ = PLAYING;
    prepare();
    version_++;
    forgetLifts();
  }

  void prepare() {
    legalCount_ = now_.legalMoves(legal_);
    check_ = now_.inCheck();
    if (phase_ == SETUP) return;
    if (legalCount_ == 0) phase_ = check_ ? CHECKMATE : STALEMATE;
    else if (now_.insufficientMaterial()) phase_ = DRAW_MATERIAL;
    else if (now_.quietPlies >= 150) phase_ = DRAW_75_MOVES;
    else if (plies_ == MAX_PLIES) phase_ = TOO_LONG;
  }

  bool matches() const { return pieces_ == now_.occupied(); }

  void forgetLifts() {
    emptied_ = 0;
    memset(filledAt_, 0, sizeof(filledAt_));
  }

  void notice(uint64_t pieces, uint32_t ms) {
    if (seen_) {
      emptied_ |= pieces_ & ~pieces;
      uint64_t filled = pieces & ~pieces_ & emptied_;
      for (int i = 0; i < 64; i++)
        if (filled & maskOf(i)) filledAt_[i] = ++fills_;
    } else {
      forgetLifts();
    }
    pieces_ = pieces;
    seen_ = true;
    settled_ = false;
    changedAt_ = ms;
    if (matches()) {
      forgetLifts();
      wrong_ = mustMatch_ = false;
      return;
    }
    uint64_t expected = now_.occupied();
    wrong_ = true;
    for (int i = 0; i < legalCount_ && !mustMatch_; i++)
      if (possible(legal_[i], expected & ~pieces, pieces & ~expected)) wrong_ = false;
  }

  // The board could be in the middle of this move.
  bool possible(const ChessMove &m, uint64_t missing, uint64_t extra) const {
    return !(missing & ~now_.liftedBy(m)) && !(extra & ~now_.placedBy(m));
  }

  void boardSettled() {
    if (phase_ == SETUP) {
      if (pieces_ == FULL_SET) begin(FULL_SET);
      return;
    }
    if (matches() || mustMatch_) return;

    if (phase_ == PLAYING) {
      // A capture leaves the same squares filled as just lifting the piece that takes, so
      // it only counts once the captured piece has been lifted and its square filled again.
      const ChessMove *found = nullptr;
      for (int i = 0; i < legalCount_; i++) {
        const ChessMove &m = legal_[i];
        if (now_.occupiedAfter(m) != pieces_) continue;
        if (now_.board[m.to] != '.' && !filledAt_[m.to]) continue;
        if (!found || filledAt_[m.to] > filledAt_[found->to]) found = &m;
      }
      if (found) {
        append(ChessMove(*found));
        wrong_ = false;
        return;
      }
    }
    if (plies_ > 0 && pieces_ == before_.occupied()) {  // the last move was taken back
      plies_--;
      rebuild();
      return;
    }
    if (plies_ > 0 && correctLastMove()) return;
    if (pieces_ == FULL_SET) begin(FULL_SET);  // all pieces set up again: a new game
  }

  // The same piece was moved on to another square, or the king followed the rook to castle.
  bool correctLastMove() {
    const ChessMove last = moves_[plies_ - 1];
    ChessMove moves[MAX_LEGAL_MOVES];
    int count = before_.legalMoves(moves);
    for (int i = 0; i < count; i++) {
      const ChessMove &m = moves[i];
      if (before_.isCapture(m) || before_.occupiedAfter(m) != pieces_) continue;
      if (m.from != last.from && !before_.isCastling(m)) continue;
      moves_[plies_ - 1] = m;
      rebuild();
      return true;
    }
    return false;
  }
};
