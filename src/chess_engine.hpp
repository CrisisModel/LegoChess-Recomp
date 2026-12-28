#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace chess {

enum Color : int8_t {
    WHITE = 0, // Mapped to LEGO Blue side (moves first, bottom rank 0)
    BLACK = 1  // Mapped to LEGO Red side (top rank 7)
};

enum PieceType : int8_t {
    EMPTY  = 0,
    PAWN   = 1,
    ROOK   = 2,
    KNIGHT = 3,
    BISHOP = 4,
    QUEEN  = 5,
    KING   = 6
};

struct Piece {
    PieceType type = EMPTY;
    Color color = WHITE;
    bool isEmpty() const { return type == EMPTY; }
};

struct Move {
    int from = -1; // 0..63 (r*8 + c), r=0 is white home rank
    int to = -1;
    PieceType promo = EMPTY;
    bool isCastle = false;
    bool isEnPassant = false;
    bool operator==(const Move& o) const {
        return from == o.from && to == o.to && promo == o.promo;
    }
};

struct UndoRecord {
    std::array<Piece, 64> board;
    Color turn;
    uint8_t castle; // bit0=WK, bit1=WQ, bit2=BK, bit3=BQ
    int epSquare;   // -1 or target square behind pushed pawn
    int halfMoveClock;
    Move move;
    Piece captured;
};

enum class GameStatus {
    Playing,
    Check,
    CheckmateWhiteWins,
    CheckmateBlackWins,
    Stalemate
};

class Engine {
public:
    std::array<Piece, 64> board{};
    Color turn = WHITE;
    uint8_t castle = 0x0F;
    int epSquare = -1;
    int halfMoveClock = 0;
    std::vector<UndoRecord> history;
    Move lastMove{};

    Engine() { reset(); }

    void reset() {
        board.fill({EMPTY, WHITE});
        const PieceType backRank[8] = {ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK};
        for (int c = 0; c < 8; ++c) {
            board[0 * 8 + c] = {backRank[c], WHITE};
            board[1 * 8 + c] = {PAWN, WHITE};
            board[6 * 8 + c] = {PAWN, BLACK};
            board[7 * 8 + c] = {backRank[c], BLACK};
        }
        turn = WHITE;
        castle = 0x0F;
        epSquare = -1;
        halfMoveClock = 0;
        history.clear();
        lastMove = {};
    }

    static int sq(int r, int c) { return r * 8 + c; }
    static int row(int s) { return s >> 3; }
    static int col(int s) { return s & 7; }
    static bool inBounds(int r, int c) { return r >= 0 && r < 8 && c >= 0 && c < 8; }
    static Color opp(Color c) { return c == WHITE ? BLACK : WHITE; }

    bool isSquareAttacked(int s, Color byColor) const {
        int r = row(s), c = col(s);

        // Pawns
        int pawnDir = (byColor == WHITE) ? -1 : 1; // white pawn attacks from r-1 to r
        int pr = r + pawnDir;
        if (pr >= 0 && pr < 8) {
            for (int dc : {-1, 1}) {
                int pc = c + dc;
                if (pc >= 0 && pc < 8) {
                    const Piece& p = board[sq(pr, pc)];
                    if (p.type == PAWN && p.color == byColor) return true;
                }
            }
        }

        // Knights
        static const int kDr[8] = {-2,-2,-1,-1, 1, 1, 2, 2};
        static const int kDc[8] = {-1, 1,-2, 2,-2, 2,-1, 1};
        for (int i = 0; i < 8; ++i) {
            int nr = r + kDr[i], nc = c + kDc[i];
            if (inBounds(nr, nc)) {
                const Piece& p = board[sq(nr, nc)];
                if (p.type == KNIGHT && p.color == byColor) return true;
            }
        }

        // King
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                if (dr == 0 && dc == 0) continue;
                int nr = r + dr, nc = c + dc;
                if (inBounds(nr, nc)) {
                    const Piece& p = board[sq(nr, nc)];
                    if (p.type == KING && p.color == byColor) return true;
                }
            }
        }

        // Orthogonal (rook / queen)
        static const int oDr[4] = {-1, 1, 0, 0};
        static const int oDc[4] = { 0, 0,-1, 1};
        for (int d = 0; d < 4; ++d) {
            int nr = r + oDr[d], nc = c + oDc[d];
            while (inBounds(nr, nc)) {
                const Piece& p = board[sq(nr, nc)];
                if (!p.isEmpty()) {
                    if (p.color == byColor && (p.type == ROOK || p.type == QUEEN)) return true;
                    break;
                }
                nr += oDr[d]; nc += oDc[d];
            }
        }

        // Diagonal (bishop / queen)
        static const int dDr[4] = {-1,-1, 1, 1};
        static const int dDc[4] = {-1, 1,-1, 1};
        for (int d = 0; d < 4; ++d) {
            int nr = r + dDr[d], nc = c + dDc[d];
            while (inBounds(nr, nc)) {
                const Piece& p = board[sq(nr, nc)];
                if (!p.isEmpty()) {
                    if (p.color == byColor && (p.type == BISHOP || p.type == QUEEN)) return true;
                    break;
                }
                nr += dDr[d]; nc += dDc[d];
            }
        }

        return false;
    }

    int findKing(Color color) const {
        for (int i = 0; i < 64; ++i) {
            if (board[i].type == KING && board[i].color == color) return i;
        }
        return -1;
    }

    bool inCheck(Color color) const {
        int ks = findKing(color);
        if (ks < 0) return false;
        return isSquareAttacked(ks, opp(color));
    }

    void generatePseudoLegal(Color color, std::vector<Move>& out) const {
        out.clear();
        for (int s = 0; s < 64; ++s) {
            const Piece& p = board[s];
            if (p.isEmpty() || p.color != color) continue;
            int r = row(s), c = col(s);

            if (p.type == PAWN) {
                int dir = (color == WHITE) ? 1 : -1;
                int startRank = (color == WHITE) ? 1 : 6;
                int promoRank = (color == WHITE) ? 7 : 0;

                // Forward 1
                int nr = r + dir;
                if (inBounds(nr, c) && board[sq(nr, c)].isEmpty()) {
                    if (nr == promoRank) {
                        out.push_back({s, sq(nr, c), QUEEN});
                    } else {
                        out.push_back({s, sq(nr, c)});
                    }
                    // Forward 2
                    int nr2 = r + dir * 2;
                    if (r == startRank && board[sq(nr2, c)].isEmpty()) {
                        out.push_back({s, sq(nr2, c)});
                    }
                }
                // Captures
                for (int dc : {-1, 1}) {
                    int nc = c + dc;
                    if (!inBounds(nr, nc)) continue;
                    int ts = sq(nr, nc);
                    if (!board[ts].isEmpty() && board[ts].color != color) {
                        if (nr == promoRank) out.push_back({s, ts, QUEEN});
                        else out.push_back({s, ts});
                    } else if (ts == epSquare) {
                        Move m{s, ts};
                        m.isEnPassant = true;
                        out.push_back(m);
                    }
                }
            } else if (p.type == KNIGHT) {
                static const int kDr[8] = {-2,-2,-1,-1, 1, 1, 2, 2};
                static const int kDc[8] = {-1, 1,-2, 2,-2, 2,-1, 1};
                for (int i = 0; i < 8; ++i) {
                    int nr = r + kDr[i], nc = c + kDc[i];
                    if (!inBounds(nr, nc)) continue;
                    int ts = sq(nr, nc);
                    if (board[ts].isEmpty() || board[ts].color != color) {
                        out.push_back({s, ts});
                    }
                }
            } else if (p.type == KING) {
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        if (dr == 0 && dc == 0) continue;
                        int nr = r + dr, nc = c + dc;
                        if (!inBounds(nr, nc)) continue;
                        int ts = sq(nr, nc);
                        if (board[ts].isEmpty() || board[ts].color != color) {
                            out.push_back({s, ts});
                        }
                    }
                }
                // Castling
                if (!isSquareAttacked(s, opp(color))) {
                    if (color == WHITE && r == 0 && c == 4) {
                        if ((castle & 0x01) && board[sq(0,5)].isEmpty() && board[sq(0,6)].isEmpty() &&
                            board[sq(0,7)].type == ROOK && board[sq(0,7)].color == WHITE &&
                            !isSquareAttacked(sq(0,5), BLACK) && !isSquareAttacked(sq(0,6), BLACK)) {
                            Move m{s, sq(0,6)}; m.isCastle = true; out.push_back(m);
                        }
                        if ((castle & 0x02) && board[sq(0,3)].isEmpty() && board[sq(0,2)].isEmpty() && board[sq(0,1)].isEmpty() &&
                            board[sq(0,0)].type == ROOK && board[sq(0,0)].color == WHITE &&
                            !isSquareAttacked(sq(0,3), BLACK) && !isSquareAttacked(sq(0,2), BLACK)) {
                            Move m{s, sq(0,2)}; m.isCastle = true; out.push_back(m);
                        }
                    } else if (color == BLACK && r == 7 && c == 4) {
                        if ((castle & 0x04) && board[sq(7,5)].isEmpty() && board[sq(7,6)].isEmpty() &&
                            board[sq(7,7)].type == ROOK && board[sq(7,7)].color == BLACK &&
                            !isSquareAttacked(sq(7,5), WHITE) && !isSquareAttacked(sq(7,6), WHITE)) {
                            Move m{s, sq(7,6)}; m.isCastle = true; out.push_back(m);
                        }
                        if ((castle & 0x08) && board[sq(7,3)].isEmpty() && board[sq(7,2)].isEmpty() && board[sq(7,1)].isEmpty() &&
                            board[sq(7,0)].type == ROOK && board[sq(7,0)].color == BLACK &&
                            !isSquareAttacked(sq(7,3), WHITE) && !isSquareAttacked(sq(7,2), WHITE)) {
                            Move m{s, sq(7,2)}; m.isCastle = true; out.push_back(m);
                        }
                    }
                }
            } else {
                // Sliding pieces
                static const int drs[8] = {-1, 1, 0, 0,-1,-1, 1, 1};
                static const int dcs[8] = { 0, 0,-1, 1,-1, 1,-1, 1};
                int startD = (p.type == BISHOP) ? 4 : 0;
                int endD   = (p.type == ROOK)   ? 4 : 8;
                for (int d = startD; d < endD; ++d) {
                    int nr = r + drs[d], nc = c + dcs[d];
                    while (inBounds(nr, nc)) {
                        int ts = sq(nr, nc);
                        if (board[ts].isEmpty()) {
                            out.push_back({s, ts});
                        } else {
                            if (board[ts].color != color) out.push_back({s, ts});
                            break;
                        }
                        nr += drs[d]; nc += dcs[d];
                    }
                }
            }
        }
    }

    Piece applyMoveRaw(const Move& m) {
        UndoRecord rec{};
        rec.board = board;
        rec.turn = turn;
        rec.castle = castle;
        rec.epSquare = epSquare;
        rec.halfMoveClock = halfMoveClock;
        rec.move = m;

        Piece moving = board[m.from];
        Piece captured = board[m.to];
        if (m.isEnPassant) {
            int capSq = (moving.color == WHITE) ? (m.to - 8) : (m.to + 8);
            captured = board[capSq];
            board[capSq] = {EMPTY, WHITE};
        }
        rec.captured = captured;

        board[m.to] = moving;
        board[m.from] = {EMPTY, WHITE};
        if (m.promo != EMPTY) {
            board[m.to].type = m.promo;
        }
        if (m.isCastle) {
            if (m.to == sq(0,6)) { board[sq(0,5)] = board[sq(0,7)]; board[sq(0,7)] = {EMPTY, WHITE}; }
            else if (m.to == sq(0,2)) { board[sq(0,3)] = board[sq(0,0)]; board[sq(0,0)] = {EMPTY, WHITE}; }
            else if (m.to == sq(7,6)) { board[sq(7,5)] = board[sq(7,7)]; board[sq(7,7)] = {EMPTY, WHITE}; }
            else if (m.to == sq(7,2)) { board[sq(7,3)] = board[sq(7,0)]; board[sq(7,0)] = {EMPTY, WHITE}; }
        }

        // Update castling rights
        if (m.from == sq(0,4) || m.to == sq(0,4)) castle &= ~0x03;
        if (m.from == sq(7,4) || m.to == sq(7,4)) castle &= ~0x0C;
        if (m.from == sq(0,7) || m.to == sq(0,7)) castle &= ~0x01;
        if (m.from == sq(0,0) || m.to == sq(0,0)) castle &= ~0x02;
        if (m.from == sq(7,7) || m.to == sq(7,7)) castle &= ~0x04;
        if (m.from == sq(7,0) || m.to == sq(7,0)) castle &= ~0x08;

        // En passant square
        epSquare = -1;
        if (moving.type == PAWN && std::abs(row(m.to) - row(m.from)) == 2) {
            epSquare = (m.from + m.to) / 2;
        }

        halfMoveClock = (moving.type == PAWN || !captured.isEmpty()) ? 0 : (halfMoveClock + 1);
        turn = opp(turn);
        lastMove = m;
        history.push_back(rec);
        return captured;
    }

    bool undoMove() {
        if (history.empty()) return false;
        UndoRecord rec = history.back();
        history.pop_back();
        board = rec.board;
        turn = rec.turn;
        castle = rec.castle;
        epSquare = rec.epSquare;
        halfMoveClock = rec.halfMoveClock;
        lastMove = history.empty() ? Move{} : history.back().move;
        return true;
    }

    std::vector<Move> legalMoves(Color color) {
        std::vector<Move> pseudo, legal;
        generatePseudoLegal(color, pseudo);
        legal.reserve(pseudo.size());
        for (const Move& m : pseudo) {
            applyMoveRaw(m);
            if (!inCheck(color)) {
                legal.push_back(m);
            }
            undoMove();
        }
        return legal;
    }

    std::vector<Move> legalMovesFrom(int fromSq) {
        std::vector<Move> all = legalMoves(turn);
        std::vector<Move> res;
        for (const Move& m : all) {
            if (m.from == fromSq) res.push_back(m);
        }
        return res;
    }

    GameStatus status() {
        auto moves = legalMoves(turn);
        bool chk = inCheck(turn);
        if (moves.empty()) {
            if (chk) return (turn == WHITE) ? GameStatus::CheckmateBlackWins : GameStatus::CheckmateWhiteWins;
            return GameStatus::Stalemate;
        }
        return chk ? GameStatus::Check : GameStatus::Playing;
    }

    static int pieceValue(PieceType t) {
        switch (t) {
            case PAWN:   return 100;
            case KNIGHT: return 320;
            case BISHOP: return 330;
            case ROOK:   return 500;
            case QUEEN:  return 900;
            case KING:   return 20000;
            default:     return 0;
        }
    }

    int evaluate() const {
        static const int pawnPst[64] = {
             0,  0,  0,  0,  0,  0,  0,  0,
             5, 10, 10,-20,-20, 10, 10,  5,
             5, -5,-10,  0,  0,-10, -5,  5,
             0,  0,  0, 20, 20,  0,  0,  0,
             5,  5, 10, 25, 25, 10,  5,  5,
            10, 10, 20, 30, 30, 20, 10, 10,
            50, 50, 50, 50, 50, 50, 50, 50,
             0,  0,  0,  0,  0,  0,  0,  0
        };
        static const int knightPst[64] = {
            -50,-40,-30,-30,-30,-30,-40,-50,
            -40,-20,  0,  5,  5,  0,-20,-40,
            -30,  5, 10, 15, 15, 10,  5,-30,
            -30,  0, 15, 20, 20, 15,  0,-30,
            -30,  5, 15, 20, 20, 15,  5,-30,
            -30,  0, 10, 15, 15, 10,  0,-30,
            -40,-20,  0,  0,  0,  0,-20,-40,
            -50,-40,-30,-30,-30,-30,-40,-50
        };
        static const int centerPst[64] = {
            -20,-10,-10,-10,-10,-10,-10,-20,
            -10,  5,  0,  0,  0,  0,  5,-10,
            -10, 10, 10, 10, 10, 10, 10,-10,
            -10,  0, 10, 15, 15, 10,  0,-10,
            -10,  5,  5, 15, 15,  5,  5,-10,
            -10,  0,  5, 10, 10,  5,  0,-10,
            -10,  0,  0,  0,  0,  0,  0,-10,
            -20,-10,-10,-10,-10,-10,-10,-20
        };

        int score = 0;
        for (int s = 0; s < 64; ++s) {
            const Piece& p = board[s];
            if (p.isEmpty()) continue;
            int idx = (p.color == WHITE) ? s : sq(7 - row(s), col(s));
            int val = pieceValue(p.type);
            if (p.type == PAWN) val += pawnPst[idx];
            else if (p.type == KNIGHT) val += knightPst[idx];
            else if (p.type == BISHOP || p.type == QUEEN) val += centerPst[idx] / 2;
            score += (p.color == WHITE) ? val : -val;
        }
        return (turn == WHITE) ? score : -score;
    }

    int negamax(int depth, int alpha, int beta) {
        auto moves = legalMoves(turn);
        if (moves.empty()) {
            if (inCheck(turn)) return -30000 - depth;
            return 0; // stalemate
        }
        if (depth == 0) return evaluate();

        // Simple capture-first move ordering for faster pruning
        std::sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
            int sa = board[a.to].isEmpty() ? 0 : pieceValue(board[a.to].type);
            int sb = board[b.to].isEmpty() ? 0 : pieceValue(board[b.to].type);
            return sa > sb;
        });

        int best = -100000;
        for (const Move& m : moves) {
            applyMoveRaw(m);
            int val = -negamax(depth - 1, -beta, -alpha);
            undoMove();
            if (val > best) best = val;
            if (best > alpha) alpha = best;
            if (alpha >= beta) break;
        }
        return best;
    }

    bool findBestMove(int difficulty, Move& outMove) {
        // difficulty: 1=Novice(depth 1), 2=Casual(depth 2), 3=Club(depth 3), 4=Master(depth 3 + deterministic)
        int depth = (difficulty <= 1) ? 1 : (difficulty == 2 ? 2 : 3);
        auto moves = legalMoves(turn);
        if (moves.empty()) return false;

        std::sort(moves.begin(), moves.end(), [&](const Move& a, const Move& b) {
            int sa = board[a.to].isEmpty() ? 0 : pieceValue(board[a.to].type);
            int sb = board[b.to].isEmpty() ? 0 : pieceValue(board[b.to].type);
            return sa > sb;
        });

        int bestScore = -100000;
        std::vector<Move> bestMoves;
        for (const Move& m : moves) {
            applyMoveRaw(m);
            int val = -negamax(depth - 1, -100000, 100000);
            undoMove();
            if (val > bestScore) {
                bestScore = val;
                bestMoves.clear();
                bestMoves.push_back(m);
            } else if (val == bestScore) {
                bestMoves.push_back(m);
            }
        }
        if (bestMoves.empty()) return false;
        // Slight variety for lower difficulties
        size_t pick = (difficulty >= 4) ? 0 : (static_cast<size_t>(history.size() * 7 + moves.size()) % bestMoves.size());
        outMove = bestMoves[pick];
        return true;
    }
};

} // namespace chess
