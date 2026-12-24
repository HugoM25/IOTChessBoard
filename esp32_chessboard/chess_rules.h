// The rules of chess: positions, legal moves, check and move notation.
// Squares use the same index as board_link.h: 0 = h1, 7 = a1 ... 63 = a8.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>

inline int fileOf(int square) { return 7 - square % 8; }  // 0 = a
inline int rankOf(int square) { return square / 8; }      // 0 = rank 1
inline int squareAt(int file, int rank) { return rank * 8 + 7 - file; }
inline bool onBoard(int file, int rank) { return file >= 0 && file < 8 && rank >= 0 && rank < 8; }
inline uint64_t maskOf(int square) { return 1ULL << square; }

struct ChessMove {
  uint8_t from = 0;
  uint8_t to = 0;
  char promotion = 0;  // 'q', 'r', 'b', 'n' or 0
  bool operator==(const ChessMove &o) const {
    return from == o.from && to == o.to && promotion == o.promotion;
  }
};

const int MAX_LEGAL_MOVES = 220;  // the most possible in any position is 218

class Position {
 public:
  char board[64];         // 'P' white, 'p' black, '.' empty
  bool whiteToMove = true;
  uint8_t castling = 15;  // 1 = K, 2 = Q, 4 = k, 8 = q
  int8_t enPassant = -1;  // the square a pawn has just jumped over
  int quietPlies = 0;     // since the last capture or pawn move

  Position() {
    memset(board, '.', sizeof(board));
    const char *back = "RNBQKBNR";
    for (int f = 0; f < 8; f++) {
      board[squareAt(f, 0)] = back[f];
      board[squareAt(f, 1)] = 'P';
      board[squareAt(f, 6)] = 'p';
      board[squareAt(f, 7)] = tolower(back[f]);
    }
  }

  // Leaves out the pieces that are not on the given squares of the starting position.
  void keepOnly(uint64_t squares) {
    for (int i = 0; i < 64; i++)
      if (!(squares & maskOf(i))) board[i] = '.';
    if (board[squareAt(7, 0)] != 'R') castling &= ~1;
    if (board[squareAt(0, 0)] != 'R') castling &= ~2;
    if (board[squareAt(7, 7)] != 'r') castling &= ~4;
    if (board[squareAt(0, 7)] != 'r') castling &= ~8;
  }

  static bool isWhite(char piece) { return piece >= 'A' && piece <= 'Z'; }
  bool isOwn(int square) const {
    return board[square] != '.' && isWhite(board[square]) == whiteToMove;
  }

  uint64_t occupied() const {
    uint64_t squares = 0;
    for (int i = 0; i < 64; i++)
      if (board[i] != '.') squares |= maskOf(i);
    return squares;
  }

  int kingSquare(bool white) const {
    for (int i = 0; i < 64; i++)
      if (board[i] == (white ? 'K' : 'k')) return i;
    return -1;
  }

  bool inCheck() const { return attacked(kingSquare(whiteToMove), !whiteToMove); }

  bool isEnPassant(const ChessMove &m) const {
    return tolower(board[m.from]) == 'p' && m.to == enPassant;
  }
  bool isCastling(const ChessMove &m) const {
    return tolower(board[m.from]) == 'k' && abs(fileOf(m.from) - fileOf(m.to)) == 2;
  }
  bool isCapture(const ChessMove &m) const { return board[m.to] != '.' || isEnPassant(m); }

  // Every square a piece leaves during the move, including a captured piece.
  uint64_t liftedBy(const ChessMove &m) const {
    uint64_t squares = maskOf(m.from);
    if (board[m.to] != '.') squares |= maskOf(m.to);
    if (isEnPassant(m)) squares |= maskOf(squareAt(fileOf(m.to), rankOf(m.from)));
    if (isCastling(m)) squares |= maskOf(rookFrom(m));
    return squares;
  }
  // Every square a piece arrives on during the move.
  uint64_t placedBy(const ChessMove &m) const {
    uint64_t squares = maskOf(m.to);
    if (isCastling(m)) squares |= maskOf(rookTo(m));
    return squares;
  }
  uint64_t occupiedAfter(const ChessMove &m) const {
    return (occupied() & ~liftedBy(m)) | placedBy(m);
  }

  void play(const ChessMove &m) {
    char piece = board[m.from];
    quietPlies = (isCapture(m) || tolower(piece) == 'p') ? 0 : quietPlies + 1;
    if (isEnPassant(m)) board[squareAt(fileOf(m.to), rankOf(m.from))] = '.';
    if (isCastling(m)) {
      board[rookTo(m)] = board[rookFrom(m)];
      board[rookFrom(m)] = '.';
    }
    board[m.from] = '.';
    board[m.to] = !m.promotion ? piece : isWhite(piece) ? toupper(m.promotion) : m.promotion;

    bool jump = tolower(piece) == 'p' && abs(rankOf(m.to) - rankOf(m.from)) == 2;
    enPassant = jump ? (m.from + m.to) / 2 : -1;
    // Anything leaving or landing on these squares ends the right to castle there.
    static const struct { int file, rank, rights; } HOMES[] = {
        {4, 0, 3}, {7, 0, 1}, {0, 0, 2}, {4, 7, 12}, {7, 7, 4}, {0, 7, 8}};
    for (const auto &home : HOMES) {
      int square = squareAt(home.file, home.rank);
      if (m.from == square || m.to == square) castling &= ~home.rights;
    }
    whiteToMove = !whiteToMove;
  }

  int legalMoves(ChessMove *moves) const {
    int count = 0;
    for (int from = 0; from < 64; from++) {
      if (!isOwn(from)) continue;
      switch (tolower(board[from])) {
        case 'p': pawnMoves(from, moves, count); break;
        case 'n': pieceMoves(from, KNIGHT, 8, 1, moves, count); break;
        case 'b': pieceMoves(from, LINES + 4, 4, 7, moves, count); break;
        case 'r': pieceMoves(from, LINES, 4, 7, moves, count); break;
        case 'q': pieceMoves(from, LINES, 8, 7, moves, count); break;
        case 'k':
          pieceMoves(from, LINES, 8, 1, moves, count);
          castlingMoves(from, moves, count);
          break;
      }
    }
    return count;
  }

  // Neither side can ever give mate.
  bool insufficientMaterial() const {
    int minor = 0;
    for (char piece : board) {
      char type = tolower(piece);
      if (type == 'p' || type == 'r' || type == 'q') return false;
      if (type == 'b' || type == 'n') minor++;
    }
    return minor <= 1;
  }

  // Standard notation such as "Nbd2", "exd8=Q+" or "O-O". out needs 8 characters.
  void notation(const ChessMove &m, const ChessMove *legal, int count, char *out) const {
    char piece = toupper(board[m.from]);
    if (isCastling(m)) {
      strcpy(out, fileOf(m.to) == 6 ? "O-O" : "O-O-O");
      out += strlen(out);
    } else {
      if (piece != 'P') {
        *out++ = piece;
        bool ambiguous = false, sameFile = false, sameRank = false;
        for (int i = 0; i < count; i++) {
          const ChessMove &o = legal[i];
          if (o.to != m.to || o.from == m.from || board[o.from] != board[m.from]) continue;
          ambiguous = true;
          sameFile |= fileOf(o.from) == fileOf(m.from);
          sameRank |= rankOf(o.from) == rankOf(m.from);
        }
        if (ambiguous && (!sameFile || sameRank)) *out++ = 'a' + fileOf(m.from);
        if (ambiguous && sameFile) *out++ = '1' + rankOf(m.from);
      } else if (isCapture(m)) {
        *out++ = 'a' + fileOf(m.from);
      }
      if (isCapture(m)) *out++ = 'x';
      *out++ = 'a' + fileOf(m.to);
      *out++ = '1' + rankOf(m.to);
      if (m.promotion) {
        *out++ = '=';
        *out++ = toupper(m.promotion);
      }
    }
    Position after = *this;
    after.play(m);
    if (after.inCheck()) *out++ = after.hasLegalMove() ? '+' : '#';
    *out = 0;
  }

  bool hasLegalMove() const {
    ChessMove moves[MAX_LEGAL_MOVES];
    return legalMoves(moves) > 0;
  }

 private:
  static constexpr int8_t KNIGHT[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2},
                                          {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
  // Straight lines first, then diagonals.
  static constexpr int8_t LINES[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1},
                                         {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

  static int rookFrom(const ChessMove &m) {
    return squareAt(fileOf(m.to) == 6 ? 7 : 0, rankOf(m.from));
  }
  static int rookTo(const ChessMove &m) {
    return squareAt(fileOf(m.to) == 6 ? 5 : 3, rankOf(m.from));
  }

  bool attacked(int square, bool byWhite) const {
    if (square < 0) return false;
    int file = fileOf(square), rank = rankOf(square);
    auto pieceAt = [&](int f, int r) -> char {  // lower case, only the attacker's
      if (!onBoard(f, r)) return 0;
      char piece = board[squareAt(f, r)];
      return piece != '.' && isWhite(piece) == byWhite ? tolower(piece) : 0;
    };
    int pawnRank = rank + (byWhite ? -1 : 1);
    if (pieceAt(file - 1, pawnRank) == 'p' || pieceAt(file + 1, pawnRank) == 'p') return true;
    for (const auto &d : KNIGHT)
      if (pieceAt(file + d[0], rank + d[1]) == 'n') return true;
    for (int i = 0; i < 8; i++) {
      for (int step = 1; step < 8; step++) {
        int f = file + LINES[i][0] * step, r = rank + LINES[i][1] * step;
        if (!onBoard(f, r)) break;
        char piece = pieceAt(f, r);
        if (piece == 'q' || piece == (i < 4 ? 'r' : 'b') || (piece == 'k' && step == 1)) return true;
        if (board[squareAt(f, r)] != '.') break;
      }
    }
    return false;
  }

  void addIfLegal(int from, int to, char promotion, ChessMove *moves, int &count) const {
    ChessMove m;
    m.from = from;
    m.to = to;
    m.promotion = promotion;
    Position after = *this;
    after.play(m);
    if (!after.attacked(after.kingSquare(whiteToMove), !whiteToMove)) moves[count++] = m;
  }

  void pieceMoves(int from, const int8_t (*directions)[2], int directionCount, int reach,
                  ChessMove *moves, int &count) const {
    for (int i = 0; i < directionCount; i++) {
      for (int step = 1; step <= reach; step++) {
        int f = fileOf(from) + directions[i][0] * step, r = rankOf(from) + directions[i][1] * step;
        if (!onBoard(f, r) || isOwn(squareAt(f, r))) break;
        addIfLegal(from, squareAt(f, r), 0, moves, count);
        if (board[squareAt(f, r)] != '.') break;
      }
    }
  }

  void pawnMoves(int from, ChessMove *moves, int &count) const {
    int file = fileOf(from), rank = rankOf(from), forward = whiteToMove ? 1 : -1;
    auto add = [&](int to) {
      if (rankOf(to) == 0 || rankOf(to) == 7) {
        for (char p : {'q', 'r', 'b', 'n'}) addIfLegal(from, to, p, moves, count);
      } else {
        addIfLegal(from, to, 0, moves, count);
      }
    };
    int ahead = squareAt(file, rank + forward);
    if (board[ahead] == '.') {
      add(ahead);
      int jump = ahead + 8 * forward;
      if (rank == (whiteToMove ? 1 : 6) && board[jump] == '.') add(jump);
    }
    for (int side : {-1, 1}) {
      if (!onBoard(file + side, rank + forward)) continue;
      int to = squareAt(file + side, rank + forward);
      if ((board[to] != '.' && !isOwn(to)) || to == enPassant) add(to);
    }
  }

  void castlingMoves(int from, ChessMove *moves, int &count) const {
    int rank = whiteToMove ? 0 : 7;
    int rights = whiteToMove ? castling : castling >> 2;
    auto free = [&](int file) { return board[squareAt(file, rank)] == '.'; };
    auto safe = [&](int file) { return !attacked(squareAt(file, rank), !whiteToMove); };
    if (!(rights & 3) || !safe(4)) return;
    if ((rights & 1) && free(5) && free(6) && safe(5))
      addIfLegal(from, squareAt(6, rank), 0, moves, count);
    if ((rights & 2) && free(3) && free(2) && free(1) && safe(3))
      addIfLegal(from, squareAt(2, rank), 0, moves, count);
  }
};

constexpr int8_t Position::KNIGHT[8][2];
constexpr int8_t Position::LINES[8][2];
