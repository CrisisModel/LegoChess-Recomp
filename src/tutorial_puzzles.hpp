#pragma once

#include <windows.h>
#include <mmsystem.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "chess_engine.hpp"
#include "res_archive.hpp"
#include "krisalis_mesh.hpp"

namespace lc {

enum class PuzzleGoal {
    ExactMove,     // Must play targetFrom -> targetTo
    AnyCheckmate,  // Any move that delivers checkmate
    AnyCapture,    // Capture piece on targetTo
    EscapeCheck,   // Any legal move escaping check
    AnyCastle      // Castle kingside or queenside
};

struct TutorialPuzzle {
    const wchar_t* title = L"";
    const wchar_t* objective = L"";
    std::array<chess::Piece, 64> board{};
    chess::Color turn = chess::WHITE;
    uint8_t castle = 0;
    int epSquare = -1;
    PuzzleGoal goal = PuzzleGoal::ExactMove;
    int hintFrom = -1;
    int hintTo = -1;
};

// Decode original 32-byte nibble-packed LEGO Chess board from tutorial/puzzles1.cdf or puzzles2.cdf
// Nibble map: 0=empty, 1..6=White P,R,N,B,Q,K; 9..14=Black p,r,n,b,q,k (rank 7 down to rank 0)
inline bool decodeCdfBoard32(const uint8_t* b32, std::array<chess::Piece, 64>& outBoard) {
    outBoard.fill({chess::EMPTY, chess::WHITE});
    auto mapNibble = [](uint8_t n) -> chess::Piece {
        switch (n) {
            case 1:  return {chess::PAWN,   chess::WHITE};
            case 2:  return {chess::ROOK,   chess::WHITE};
            case 3:  return {chess::KNIGHT, chess::WHITE};
            case 4:  return {chess::BISHOP, chess::WHITE};
            case 5:  return {chess::QUEEN,  chess::WHITE};
            case 6:  return {chess::KING,   chess::WHITE};
            case 9:  return {chess::PAWN,   chess::BLACK};
            case 10: return {chess::ROOK,   chess::BLACK};
            case 11: return {chess::KNIGHT, chess::BLACK};
            case 12: return {chess::BISHOP, chess::BLACK};
            case 13: return {chess::QUEEN,  chess::BLACK};
            case 14: return {chess::KING,   chess::BLACK};
            default: return {chess::EMPTY,  chess::WHITE};
        }
    };
    int count = 0;
    for (int r = 0; r < 8; ++r) {
        int boardRow = 7 - r; // CDF stores rank 8 (row 7) first down to rank 1 (row 0)
        for (int c = 0; c < 4; ++c) {
            uint8_t byte = b32[r * 4 + c];
            chess::Piece p0 = mapNibble((byte >> 4) & 0x0Fu);
            chess::Piece p1 = mapNibble(byte & 0x0Fu);
            outBoard[chess::Engine::sq(boardRow, c * 2 + 0)] = p0;
            outBoard[chess::Engine::sq(boardRow, c * 2 + 1)] = p1;
            if (!p0.isEmpty()) ++count;
            if (!p1.isEmpty()) ++count;
        }
    }
    return count >= 2;
}

class TutorialManager {
public:
    bool active = false;
    int currentIdx = 0;
    int solvedMask = 0;
    std::vector<TutorialPuzzle> puzzles;
    ResArchive tutorialRes;
    bool hasVoiceovers = false;

    bool init(const std::string& gameRoot) {
        hasVoiceovers = tutorialRes.open(gameRoot + "\\tutorial.res");

        // Load original puzzles2.cdf Board 0 (En Passant puzzle!) directly from disk
        std::vector<uint8_t> cdf2;
        bool hasCdf2 = readBinaryFile(gameRoot + "\\tutorial\\puzzles2.cdf", cdf2) && cdf2.size() >= 32;

        puzzles.clear();
        auto sq = [](int r, int c) { return chess::Engine::sq(r, c); };
        auto emptyBoard = []() {
            std::array<chess::Piece, 64> b{};
            b.fill({chess::EMPTY, chess::WHITE});
            return b;
        };

        // 1. Book 1: Grabbing the Pawn Way
        {
            TutorialPuzzle p{};
            p.title = L"Book 1: Grabbing the Pawn Way";
            p.objective = L"Capture the Red Pawn diagonally with your Blue Pawn!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(7,4)] = {chess::KING, chess::BLACK};
            p.board[sq(3,4)] = {chess::PAWN, chess::WHITE}; // e4
            p.board[sq(4,3)] = {chess::PAWN, chess::BLACK}; // d5
            p.goal = PuzzleGoal::AnyCapture;
            p.hintFrom = sq(3,4); p.hintTo = sq(4,3);
            puzzles.push_back(p);
        }
        // 2. Book 1: The Jumping Knight
        {
            TutorialPuzzle p{};
            p.title = L"Book 1: The Jumping Knight";
            p.objective = L"Jump over the pawns and capture the Red Rook with your Knight!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(7,4)] = {chess::KING, chess::BLACK};
            p.board[sq(2,2)] = {chess::KNIGHT, chess::WHITE}; // c3
            p.board[sq(3,2)] = {chess::PAWN, chess::WHITE};
            p.board[sq(3,3)] = {chess::PAWN, chess::WHITE};
            p.board[sq(4,3)] = {chess::ROOK, chess::BLACK};   // d5
            p.goal = PuzzleGoal::AnyCapture;
            p.hintFrom = sq(2,2); p.hintTo = sq(4,3);
            puzzles.push_back(p);
        }
        // 3. Book 1: The Bishop Moves Real Tough
        {
            TutorialPuzzle p{};
            p.title = L"Book 1: The Bishop's Diagonal";
            p.objective = L"Slide your Bishop diagonally to capture the Red Queen!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(7,0)] = {chess::KING, chess::BLACK};
            p.board[sq(1,1)] = {chess::BISHOP, chess::WHITE}; // b2
            p.board[sq(5,5)] = {chess::QUEEN, chess::BLACK};  // f6
            p.goal = PuzzleGoal::AnyCapture;
            p.hintFrom = sq(1,1); p.hintTo = sq(5,5);
            puzzles.push_back(p);
        }
        // 4. Book 1: Back-Rank Rook Mate
        {
            TutorialPuzzle p{};
            p.title = L"Book 1: How the Rook Drives";
            p.objective = L"Deliver Back-Rank Checkmate in 1 move with your Rook!";
            p.board = emptyBoard();
            p.board[sq(0,6)] = {chess::KING, chess::WHITE};
            p.board[sq(7,6)] = {chess::KING, chess::BLACK};
            p.board[sq(6,5)] = {chess::PAWN, chess::BLACK};
            p.board[sq(6,6)] = {chess::PAWN, chess::BLACK};
            p.board[sq(6,7)] = {chess::PAWN, chess::BLACK};
            p.board[sq(0,3)] = {chess::ROOK, chess::WHITE}; // d1 -> d8#
            p.goal = PuzzleGoal::AnyCheckmate;
            p.hintFrom = sq(0,3); p.hintTo = sq(7,3);
            puzzles.push_back(p);
        }
        // 5. Book 1: The Queen's Checkmate
        {
            TutorialPuzzle p{};
            p.title = L"Book 1: The Queen's Strike";
            p.objective = L"Deliver Checkmate in 1 move with your Queen!";
            p.board = emptyBoard();
            p.board[sq(5,5)] = {chess::KING, chess::WHITE};  // f6 (supports g7!)
            p.board[sq(7,7)] = {chess::KING, chess::BLACK};  // h8
            p.board[sq(1,6)] = {chess::QUEEN, chess::WHITE}; // g2 -> g7#
            p.goal = PuzzleGoal::AnyCheckmate;
            p.hintFrom = sq(1,6); p.hintTo = sq(6,6);
            puzzles.push_back(p);
        }
        // 6. Book 2: Getting Out of Check
        {
            TutorialPuzzle p{};
            p.title = L"Book 2: Getting Out of Check";
            p.objective = L"Your King is in CHECK! Block or capture the attacking Rook!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(7,7)] = {chess::KING, chess::BLACK};
            p.board[sq(5,4)] = {chess::ROOK, chess::BLACK}; // e6 giving check
            p.board[sq(2,1)] = {chess::BISHOP, chess::WHITE}; // b3 -> e6 captures!
            p.goal = PuzzleGoal::EscapeCheck;
            p.hintFrom = sq(2,1); p.hintTo = sq(5,4);
            puzzles.push_back(p);
        }
        // 7. Book 2: Scholar's Checkmate
        {
            TutorialPuzzle p{};
            p.title = L"Book 2: Scholar's Checkmate";
            p.objective = L"Combine Queen and Bishop to deliver Checkmate on f7!";
            p.board = emptyBoard();
            // Standard starting pieces + e4 e5 Bc4 Nc6 Qh5 Nf6? -> Qxf7#
            chess::Engine tmp;
            tmp.reset();
            tmp.applyMoveRaw({sq(1,4), sq(3,4)}); // e4
            tmp.applyMoveRaw({sq(6,4), sq(4,4)}); // e5
            tmp.applyMoveRaw({sq(0,5), sq(3,2)}); // Bc4
            tmp.applyMoveRaw({sq(7,1), sq(5,2)}); // Nc6
            tmp.applyMoveRaw({sq(0,3), sq(4,7)}); // Qh5
            tmp.applyMoveRaw({sq(7,6), sq(5,5)}); // Nf6??
            p.board = tmp.board;
            p.goal = PuzzleGoal::AnyCheckmate;
            p.hintFrom = sq(4,7); p.hintTo = sq(6,5); // Qxf7#
            puzzles.push_back(p);
        }
        // 8. Book 2: Smothered Knight Checkmate
        {
            TutorialPuzzle p{};
            p.title = L"Book 2: Smothered Checkmate";
            p.objective = L"Deliver a classic Smothered Checkmate with your Knight!";
            p.board = emptyBoard();
            p.board[sq(0,6)] = {chess::KING, chess::WHITE};
            p.board[sq(7,7)] = {chess::KING, chess::BLACK}; // h8
            p.board[sq(7,6)] = {chess::ROOK, chess::BLACK}; // g8
            p.board[sq(6,6)] = {chess::PAWN, chess::BLACK}; // g7
            p.board[sq(6,7)] = {chess::PAWN, chess::BLACK}; // h7
            p.board[sq(4,6)] = {chess::KNIGHT, chess::WHITE}; // g5 -> f7#
            p.goal = PuzzleGoal::AnyCheckmate;
            p.hintFrom = sq(4,6); p.hintTo = sq(6,5);
            puzzles.push_back(p);
        }
        // 9. Book 3: En Passant (loaded directly from original tutorial/puzzles2.cdf!)
        {
            TutorialPuzzle p{};
            p.title = L"Book 3: En Passant (Original puzzles2.cdf)";
            p.objective = L"Capture the Red Pawn on e5 using an En Passant move to e6!";
            if (hasCdf2) {
                decodeCdfBoard32(cdf2.data(), p.board);
            } else {
                p.board = emptyBoard();
                p.board[sq(0,4)] = {chess::KING, chess::WHITE};
                p.board[sq(7,4)] = {chess::KING, chess::BLACK};
                p.board[sq(4,5)] = {chess::PAWN, chess::WHITE};
                p.board[sq(4,4)] = {chess::PAWN, chess::BLACK};
            }
            p.epSquare = sq(5, 4); // e6
            p.goal = PuzzleGoal::ExactMove;
            p.hintFrom = sq(4, 5); // f5
            p.hintTo   = sq(5, 4); // e6
            puzzles.push_back(p);
        }
        // 10. Book 3: Pawn Promotion to Checkmate
        {
            TutorialPuzzle p{};
            p.title = L"Book 3: Pawn Promotion";
            p.objective = L"Advance your Pawn to the 8th rank to promote & Checkmate!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(7,7)] = {chess::KING, chess::BLACK};
            p.board[sq(6,6)] = {chess::PAWN, chess::BLACK};
            p.board[sq(6,7)] = {chess::PAWN, chess::BLACK};
            p.board[sq(6,2)] = {chess::PAWN, chess::WHITE}; // c7 -> c8=Q#
            p.goal = PuzzleGoal::AnyCheckmate;
            p.hintFrom = sq(6,2); p.hintTo = sq(7,2);
            puzzles.push_back(p);
        }
        // 11. Book 3: Castling (How to Make a Rook Jump)
        {
            TutorialPuzzle p{};
            p.title = L"Book 3: Castling";
            p.objective = L"Move your King two squares right (e1 to g1) to Castle!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(0,7)] = {chess::ROOK, chess::WHITE};
            p.board[sq(7,4)] = {chess::KING, chess::BLACK};
            p.castle = 0x01; // White kingside castling
            p.goal = PuzzleGoal::AnyCastle;
            p.hintFrom = sq(0,4); p.hintTo = sq(0,6);
            puzzles.push_back(p);
        }
        // 12. Book 3: Royal Knight Fork
        {
            TutorialPuzzle p{};
            p.title = L"Book 3: The Royal Fork";
            p.objective = L"Fork BOTH the Red King and Queen with your Knight (c7)!";
            p.board = emptyBoard();
            p.board[sq(0,4)] = {chess::KING, chess::WHITE};
            p.board[sq(7,4)] = {chess::KING, chess::BLACK};  // e8
            p.board[sq(7,0)] = {chess::QUEEN, chess::BLACK}; // a8
            p.board[sq(4,3)] = {chess::KNIGHT, chess::WHITE}; // d5 -> c7 forks a8 & e8!
            p.goal = PuzzleGoal::ExactMove;
            p.hintFrom = sq(4,3); p.hintTo = sq(6,2);
            puzzles.push_back(p);
        }

        return !puzzles.empty();
    }

    void loadCurrentIntoEngine(chess::Engine& eng) const {
        if (puzzles.empty()) return;
        const auto& p = puzzles[currentIdx % puzzles.size()];
        eng.reset();
        eng.board = p.board;
        eng.turn = p.turn;
        eng.castle = p.castle;
        eng.epSquare = p.epSquare;
        eng.history.clear();
        eng.lastMove = {};
    }

    bool checkMoveSolved(const chess::Move& m, const chess::Piece& captured, chess::Engine& engAfter) const {
        if (puzzles.empty()) return false;
        const auto& p = puzzles[currentIdx % puzzles.size()];
        switch (p.goal) {
            case PuzzleGoal::ExactMove:
                return m.from == p.hintFrom && m.to == p.hintTo;
            case PuzzleGoal::AnyCheckmate: {
                auto st = engAfter.status();
                return st == chess::GameStatus::CheckmateWhiteWins;
            }
            case PuzzleGoal::AnyCapture:
                return !captured.isEmpty() && (p.hintTo < 0 || m.to == p.hintTo);
            case PuzzleGoal::EscapeCheck:
                return !engAfter.inCheck(chess::WHITE);
            case PuzzleGoal::AnyCastle:
                return m.isCastle;
        }
        return false;
    }

    void playVoiceFromRes(const std::string& vpath, bool soundEnabled) {
        if (!soundEnabled || !hasVoiceovers) return;
        if (tutorialRes.readFile(vpath, m_voiceBuf) && !m_voiceBuf.empty()) {
            PlaySoundA(reinterpret_cast<const char*>(m_voiceBuf.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        }
    }

    void playCorrectVoice(bool soundEnabled) {
        if (!soundEnabled || !hasVoiceovers) return;
        int n = (currentIdx % 12) + 1;
        char path[64];
        std::snprintf(path, sizeof(path), "Samples/Correct/Correct%02d.wav", n);
        playVoiceFromRes(path, soundEnabled);
    }

private:
    // Keep buffer alive while SND_ASYNC plays from memory
    std::vector<uint8_t> m_voiceBuf;
};

} // namespace lc
