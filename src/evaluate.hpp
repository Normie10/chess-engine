// Evaluation: material + piece-square tables (tapered king) + bishop pair.
// This file is separate so that improving the evaluation never touches the search.

#pragma once

#include "chess.hpp"

namespace engine {

using namespace chess;

// ---------------------------------------------------------------------------
// Evaluation
// ---------------------------------------------------------------------------

// Order: pawn, knight, bishop, rook, queen, king
constexpr int PIECE_VALUE[6] = {100, 320, 330, 500, 900, 0};

// Tables are written from White's point of view, rank 8 first (a8 = first number).
constexpr int PST[6][64] = {
    // pawn
    {0,  0,  0,  0,   0,   0,  0,  0,
     50, 50, 50, 50,  50,  50, 50, 50,
     10, 10, 20, 30,  30,  20, 10, 10,
     5,  5,  10, 25,  25,  10, 5,  5,
     0,  0,  0,  20,  20,  0,  0,  0,
     5,  -5, -10, 0,  0,  -10, -5, 5,
     5,  10, 10, -20, -20, 10, 10, 5,
     0,  0,  0,  0,   0,   0,  0,  0},
    // knight
    {-50, -40, -30, -30, -30, -30, -40, -50,
     -40, -20, 0,   0,   0,   0,   -20, -40,
     -30, 0,   10,  15,  15,  10,  0,   -30,
     -30, 5,   15,  20,  20,  15,  5,   -30,
     -30, 0,   15,  20,  20,  15,  0,   -30,
     -30, 5,   10,  15,  15,  10,  5,   -30,
     -40, -20, 0,   5,   5,   0,   -20, -40,
     -50, -40, -30, -30, -30, -30, -40, -50},
    // bishop
    {-20, -10, -10, -10, -10, -10, -10, -20,
     -10, 0,   0,   0,   0,   0,   0,   -10,
     -10, 0,   5,   10,  10,  5,   0,   -10,
     -10, 5,   5,   10,  10,  5,   5,   -10,
     -10, 0,   10,  10,  10,  10,  0,   -10,
     -10, 10,  10,  10,  10,  10,  10,  -10,
     -10, 5,   0,   0,   0,   0,   5,   -10,
     -20, -10, -10, -10, -10, -10, -10, -20},
    // rook
    {0,  0,  0,  0,  0,  0,  0,  0,
     5,  10, 10, 10, 10, 10, 10, 5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     0,  0,  0,  5,  5,  0,  0,  0},
    // queen
    {-20, -10, -10, -5, -5, -10, -10, -20,
     -10, 0,   0,   0,  0,  0,   0,   -10,
     -10, 0,   5,   5,  5,  5,   0,   -10,
     -5,  0,   5,   5,  5,  5,   0,   -5,
     0,   0,   5,   5,  5,  5,   0,   -5,
     -10, 5,   5,   5,  5,  5,   0,   -10,
     -10, 0,   5,   0,  0,  0,   0,   -10,
     -20, -10, -10, -5, -5, -10, -10, -20},
    // king, middlegame
    {-30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30,
     -20, -30, -30, -40, -40, -30, -30, -20,
     -10, -20, -20, -20, -20, -20, -20, -10,
     20,  20,  0,   0,   0,   0,   20,  20,
     20,  30,  10,  0,   0,   10,  30,  20},
};

constexpr int KING_ENDGAME[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10, 0,   0,   -10, -20, -30,
    -30, -10, 20,  30,  30,  20,  -10, -30,
    -30, -10, 30,  40,  40,  30,  -10, -30,
    -30, -10, 30,  40,  40,  30,  -10, -30,
    -30, -10, 20,  30,  30,  20,  -10, -30,
    -30, -30, 0,   0,   0,   0,   -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50};

inline int typeIndex(PieceType pt) { return static_cast<int>(pt.internal()); }

// Score from the point of view of the side to move (positive = good for them).
inline int evaluate(const Board& board) {
    int score = 0;
    int phase = 0;
    int kingMg[2] = {0, 0};
    int kingEg[2] = {0, 0};

    for (int c = 0; c < 2; ++c) {
        const Color color = (c == 0) ? Color(Color::WHITE) : Color(Color::BLACK);
        const int sign    = (c == 0) ? 1 : -1;

        for (int pt = 0; pt < 5; ++pt) {
            Bitboard bb = board.pieces(PieceType(static_cast<PieceType::underlying>(pt)), color);
            const int count = bb.count();

            if (pt == 1 || pt == 2) phase += count;
            if (pt == 3) phase += 2 * count;
            if (pt == 4) phase += 4 * count;
            if (pt == 2 && count >= 2) score += sign * 30;  // bishop pair

            while (!bb.empty()) {
                const int sq  = bb.pop();
                const int idx = (c == 0) ? (sq ^ 56) : sq;
                score += sign * (PIECE_VALUE[pt] + PST[pt][idx]);
            }
        }

        const int ksq = board.kingSq(color).index();
        const int kidx = (c == 0) ? (ksq ^ 56) : ksq;
        kingMg[c] = PST[5][kidx];
        kingEg[c] = KING_ENDGAME[kidx];
    }

    if (phase > 24) phase = 24;
    const int kingWhite = (kingMg[0] * phase + kingEg[0] * (24 - phase)) / 24;
    const int kingBlack = (kingMg[1] * phase + kingEg[1] * (24 - phase)) / 24;
    score += kingWhite - kingBlack;

    const int stmScore = (board.sideToMove() == Color::WHITE) ? score : -score;
    return stmScore + 10;  // small bonus for having the move
}

}  // namespace engine
