// Stage 3: search. (The evaluation lives in evaluate.hpp.)
//
// Search:  negamax alpha-beta with iterative deepening, transposition table,
//          quiescence search, move ordering (hash move, captures, killers,
//          history), null-move pruning, late move reductions, check extension.
// Clock:   plans its time, stops early on easy moves, can be stopped at any
//          moment from another thread ("stop" command).

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "chess.hpp"
#include "evaluate.hpp"

namespace engine {

using namespace chess;

constexpr int INF        = 32000;
constexpr int MATE       = 31000;
constexpr int MAX_PLY    = 100;
constexpr int MATE_BOUND = MATE - MAX_PLY;

// All output goes through here, so lines from two threads never get mixed.
inline void out(const std::string& text) {
    static std::mutex outputMutex;
    std::lock_guard<std::mutex> lock(outputMutex);
    std::cout << text << std::endl;
}

struct Limits {
    int depth          = 0;   // 0 = not set
    long long movetime = -1;  // milliseconds, -1 = not set
    long long wtime    = -1;
    long long btime    = -1;
    long long winc     = 0;
    long long binc     = 0;
    int movestogo      = 0;
    bool infinite      = false;
};

enum Bound : std::uint8_t { BOUND_NONE = 0, BOUND_EXACT = 1, BOUND_LOWER = 2, BOUND_UPPER = 3 };

struct TTEntry {
    std::uint64_t key  = 0;
    std::int16_t score = 0;
    std::uint16_t move = 0;
    std::int8_t depth  = 0;
    std::uint8_t bound = BOUND_NONE;
};

class Searcher {
   public:
    Searcher() : tt_(DEFAULT_TT_ENTRIES), ttMask_(DEFAULT_TT_ENTRIES - 1) { clearAll(); }

    void newGame() { clearAll(); }

    // Ask a running search to finish as soon as possible (safe to call from another thread).
    void requestStop() { stopRequested_ = true; }
    void clearStop() { stopRequested_ = false; }

    // Size of the transposition table in megabytes (call only when no search is running).
    void setHashMB(int mb) {
        mb = std::max(1, std::min(mb, 1024));
        const std::size_t entries = (static_cast<std::size_t>(mb) * 1024 * 1024) / sizeof(TTEntry);
        std::size_t size          = 1;
        while (size * 2 <= entries) size *= 2;
        tt_.assign(size, TTEntry());
        ttMask_ = size - 1;
    }

    // Returns the best move in UCI text form ("e2e4"), or "0000" if there is none.
    std::string think(Board board, const Limits& limits) {
        using namespace std::chrono;
        start_   = steady_clock::now();
        nodes_   = 0;
        stopped_ = false;
        canStop_ = false;
        hardMs_  = -1;
        long long softMs = -1;
        int maxDepth     = MAX_PLY - 1;

        allocateTime(board, limits, softMs, maxDepth);

        for (auto& k : killers_) k[0] = k[1] = Move(Move::NO_MOVE);
        for (auto& h : history_) h /= 2;

        Movelist rootMoves;
        movegen::legalmoves(rootMoves, board);
        if (rootMoves.empty()) {
            waitIfInfinite(limits);
            return "0000";
        }

        Move best     = rootMoves[0];
        rootPrevBest_ = best;

        const bool analysis = limits.infinite || limits.depth > 0;
        if (rootMoves.size() == 1 && !analysis) return uci::moveToUci(best);  // forced move: no thinking

        Move previousBest       = Move(Move::NO_MOVE);
        int stable              = 0;  // how many rounds in a row the best move stayed the same

        for (int depth = 1; depth <= maxDepth; ++depth) {
            if (depth > 1 && stopRequested_.load()) break;

            const long long iterationStart = elapsedMs();
            rootBest_ = Move(Move::NO_MOVE);
            canStop_  = depth > 1;

            const int score = negamax(board, depth, -INF, INF, 0, true);

            if (stopped_) {
                if (rootBest_ != Move(Move::NO_MOVE)) best = rootBest_;
                break;
            }

            best          = rootBest_;
            rootPrevBest_ = best;
            printInfo(depth, score, best);

            const long long now           = elapsedMs();
            const long long lastRoundMs   = std::max(1LL, now - iterationStart);
            stable                        = (best == previousBest) ? stable + 1 : 0;
            previousBest                  = best;

            if (softMs > 0) {
                // The next round usually takes about 2 to 3 times longer than the last one.
                const long long predictedEnd = now + lastRoundMs * 5 / 2;
                if (predictedEnd > softMs) break;
                if (stable >= 4 && depth >= 8 && predictedEnd > softMs / 2) break;  // easy move
            }
            if (!limits.infinite && std::abs(score) >= MATE_BOUND &&
                depth >= (MATE - std::abs(score)) + 1)
                break;
        }

        waitIfInfinite(limits);
        return uci::moveToUci(best);
    }

   private:
    static constexpr std::size_t DEFAULT_TT_ENTRIES = 1 << 21;  // 32 MB

    std::vector<TTEntry> tt_;
    std::size_t ttMask_;
    Move killers_[MAX_PLY + 2][2];
    int history_[2 * 64 * 64];

    std::chrono::steady_clock::time_point start_;
    long long nodes_   = 0;
    bool stopped_      = false;
    bool canStop_      = false;
    long long hardMs_  = -1;
    std::atomic<bool> stopRequested_{false};
    Move rootBest_     = Move(Move::NO_MOVE);
    Move rootPrevBest_ = Move(Move::NO_MOVE);

    void clearAll() {
        std::fill(tt_.begin(), tt_.end(), TTEntry());
        for (auto& k : killers_) k[0] = k[1] = Move(Move::NO_MOVE);
        std::fill(std::begin(history_), std::end(history_), 0);
    }

    // "go infinite" must not print a move until the user says "stop".
    void waitIfInfinite(const Limits& limits) const {
        if (!limits.infinite) return;
        while (!stopRequested_.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    long long elapsedMs() const {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now() - start_).count();
    }

    void checkTime() {
        if (!canStop_) return;
        if (stopRequested_.load()) {
            stopped_ = true;
            return;
        }
        if (hardMs_ >= 0 && elapsedMs() >= hardMs_) stopped_ = true;
    }

    // softMs: the time we plan to use; we do not start a round that would run past it.
    // hardMs_: absolute limit, the search is cut off immediately.
    void allocateTime(const Board& board, const Limits& lim, long long& softMs, int& maxDepth) {
        if (lim.depth > 0) maxDepth = std::min(lim.depth, MAX_PLY - 1);

        if (lim.movetime >= 0) {
            hardMs_ = std::max(1LL, lim.movetime - 20);  // use all of the given time
            return;
        }
        if (lim.infinite) return;  // no limit, waits for "stop"

        const bool white          = board.sideToMove() == Color::WHITE;
        const long long remaining = white ? lim.wtime : lim.btime;
        const long long inc       = white ? lim.winc : lim.binc;

        if (remaining >= 0) {
            const int moves     = lim.movestogo > 0 ? std::min(lim.movestogo, 40) : 30;
            long long allocated = remaining / moves + inc * 3 / 4;
            allocated           = std::min(allocated, remaining / 3);
            allocated           = std::max(5LL, allocated);
            softMs              = allocated;
            hardMs_             = std::max(10LL, std::min(allocated * 3 / 2, remaining / 2) - 20);
            return;
        }

        if (lim.depth > 0) return;  // fixed depth, no clock
        hardMs_ = 1000;             // plain "go" without parameters
    }

    void printInfo(int depth, int score, const Move& best) const {
        const long long ms  = std::max(1LL, elapsedMs());
        const long long nps = nodes_ * 1000 / ms;
        std::ostringstream line;
        line << "info depth " << depth << " score ";
        if (std::abs(score) >= MATE_BOUND) {
            const int plies = MATE - std::abs(score);
            const int moves = (plies + 1) / 2;
            line << "mate " << (score > 0 ? moves : -moves);
        } else {
            line << "cp " << score;
        }
        line << " nodes " << nodes_ << " nps " << nps << " time " << ms << " pv " << uci::moveToUci(best);
        out(line.str());
    }

    // --- transposition table helpers ---

    static int toTT(int score, int ply) {
        if (score >= MATE_BOUND) return score + ply;
        if (score <= -MATE_BOUND) return score - ply;
        return score;
    }

    static int fromTT(int score, int ply) {
        if (score >= MATE_BOUND) return score - ply;
        if (score <= -MATE_BOUND) return score + ply;
        return score;
    }

    // --- move ordering ---

    int historyIndex(const Board& board, const Move& m) const {
        return static_cast<int>(board.sideToMove()) * 4096 + m.from().index() * 64 + m.to().index();
    }

    int captureScore(const Board& board, const Move& m) const {
        const int victim   = (m.typeOf() == Move::ENPASSANT) ? 0 : typeIndex(board.at<PieceType>(m.to()));
        const int attacker = typeIndex(board.at<PieceType>(m.from()));
        return 100000 + PIECE_VALUE[victim] * 10 - PIECE_VALUE[attacker] / 10;
    }

    int scoreMove(const Board& board, const Move& m, const Move& ttMove, int ply) const {
        if (ply == 0 && m == rootPrevBest_) return 2000000;
        if (m == ttMove) return 1000000;
        if (board.isCapture(m)) return captureScore(board, m);
        if (m.typeOf() == Move::PROMOTION) {
            return m.promotionType() == PieceType::QUEEN ? 95000 : 1000;
        }
        if (m == killers_[ply][0]) return 90000;
        if (m == killers_[ply][1]) return 89000;
        return std::min(history_[historyIndex(board, m)], 80000);
    }

    // --- quiescence search: only captures, so we never evaluate in the middle of a trade ---

    int quiescence(Board& board, int alpha, int beta, int ply) {
        if (stopped_) return 0;
        if ((++nodes_ & 2047) == 0) checkTime();

        if (board.isInsufficientMaterial() || board.isHalfMoveDraw()) return 0;
        if (ply >= MAX_PLY) return evaluate(board);

        const bool inCheck = board.inCheck();
        int best;
        Movelist list;

        if (inCheck) {
            best = -INF;
            movegen::legalmoves(list, board);
            if (list.empty()) return -MATE + ply;
        } else {
            best = evaluate(board);
            if (best >= beta) return best;
            if (best > alpha) alpha = best;
            movegen::legalmoves<movegen::MoveGenType::CAPTURE>(list, board);
        }

        const int n = list.size();
        Move moves[256];
        int scores[256];
        for (int i = 0; i < n; ++i) {
            moves[i]  = list[i];
            scores[i] = board.isCapture(moves[i]) ? captureScore(board, moves[i])
                                                  : (moves[i].typeOf() == Move::PROMOTION ? 95000 : 0);
        }

        for (int i = 0; i < n; ++i) {
            int bi = i;
            for (int j = i + 1; j < n; ++j)
                if (scores[j] > scores[bi]) bi = j;
            std::swap(moves[i], moves[bi]);
            std::swap(scores[i], scores[bi]);
            const Move m = moves[i];

            board.makeMove(m);
            const int score = -quiescence(board, -beta, -alpha, ply + 1);
            board.unmakeMove(m);
            if (stopped_) return 0;

            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score;
                    if (alpha >= beta) break;
                }
            }
        }
        return best;
    }

    static bool hasNonPawnMaterial(const Board& board, Color c) {
        return !(board.pieces(PieceType::KNIGHT, c) | board.pieces(PieceType::BISHOP, c) |
                 board.pieces(PieceType::ROOK, c) | board.pieces(PieceType::QUEEN, c))
                    .empty();
    }

    // --- main search ---

    int negamax(Board& board, int depth, int alpha, int beta, int ply, bool allowNull) {
        if (stopped_) return 0;

        const bool root    = (ply == 0);
        const bool pvNode  = (beta - alpha) > 1;
        const bool inCheck = board.inCheck();

        if (!root) {
            if (board.isRepetition(1) || board.isHalfMoveDraw() || board.isInsufficientMaterial()) return 0;
            if (ply >= MAX_PLY) return evaluate(board);

            // If we already know a faster mate, do not search for slower ones.
            alpha = std::max(alpha, -MATE + ply);
            beta  = std::min(beta, MATE - ply - 1);
            if (alpha >= beta) return alpha;
        }

        if (inCheck) ++depth;  // check extension
        if (depth <= 0) return quiescence(board, alpha, beta, ply);

        if ((++nodes_ & 2047) == 0) checkTime();

        const std::uint64_t key = board.hash();
        TTEntry& entry          = tt_[key & ttMask_];
        Move ttMove             = Move(Move::NO_MOVE);

        if (entry.key == key && entry.bound != BOUND_NONE) {
            ttMove = Move(entry.move);
            if (!root && !pvNode && entry.depth >= depth) {
                const int s = fromTT(entry.score, ply);
                if (entry.bound == BOUND_EXACT) return s;
                if (entry.bound == BOUND_LOWER && s >= beta) return s;
                if (entry.bound == BOUND_UPPER && s <= alpha) return s;
            }
        }

        // Null move: if we pass and are still winning, this position is too good.
        if (!root && !pvNode && !inCheck && allowNull && depth >= 3 &&
            hasNonPawnMaterial(board, board.sideToMove())) {
            const int reduction = depth >= 6 ? 3 : 2;
            board.makeNullMove();
            const int s = -negamax(board, depth - 1 - reduction, -beta, -beta + 1, ply + 1, false);
            board.unmakeNullMove();
            if (stopped_) return 0;
            if (s >= beta) return s >= MATE_BOUND ? beta : s;
        }

        Movelist list;
        movegen::legalmoves(list, board);
        if (list.empty()) return inCheck ? -MATE + ply : 0;

        const int n = list.size();
        Move moves[256];
        int scores[256];
        for (int i = 0; i < n; ++i) {
            moves[i]  = list[i];
            scores[i] = scoreMove(board, moves[i], ttMove, ply);
        }

        int bestScore       = -INF;
        Move bestMove       = Move(Move::NO_MOVE);
        const int origAlpha = alpha;

        for (int i = 0; i < n; ++i) {
            int bi = i;
            for (int j = i + 1; j < n; ++j)
                if (scores[j] > scores[bi]) bi = j;
            std::swap(moves[i], moves[bi]);
            std::swap(scores[i], scores[bi]);
            const Move m = moves[i];

            const bool capture = board.isCapture(m);
            const bool promo   = m.typeOf() == Move::PROMOTION;
            const bool quiet   = !capture && !promo;

            board.makeMove(m);
            const bool givesCheck = board.inCheck();
            const int newDepth    = depth - 1;
            int score;

            if (i == 0) {
                score = -negamax(board, newDepth, -beta, -alpha, ply + 1, true);
            } else {
                int reduction = 0;
                if (depth >= 3 && i >= 3 && quiet && !inCheck && !givesCheck) {
                    reduction = 1 + (depth >= 6 ? 1 : 0) + (i >= 8 ? 1 : 0);
                    reduction = std::min(reduction, newDepth - 1);
                    if (reduction < 0) reduction = 0;
                }
                score = -negamax(board, newDepth - reduction, -alpha - 1, -alpha, ply + 1, true);
                if (score > alpha && reduction > 0)
                    score = -negamax(board, newDepth, -alpha - 1, -alpha, ply + 1, true);
                if (score > alpha && score < beta)
                    score = -negamax(board, newDepth, -beta, -alpha, ply + 1, true);
            }

            board.unmakeMove(m);
            if (stopped_) return 0;

            if (score > bestScore) {
                bestScore = score;
                bestMove  = m;
                if (root) rootBest_ = m;
                if (score > alpha) {
                    alpha = score;
                    if (alpha >= beta) {
                        if (quiet) {
                            if (!(m == killers_[ply][0])) {
                                killers_[ply][1] = killers_[ply][0];
                                killers_[ply][0] = m;
                            }
                            int& h = history_[historyIndex(board, m)];
                            h += depth * depth;
                            if (h > 80000) h = 80000;
                        }
                        break;
                    }
                }
            }
        }

        if (!stopped_) {
            std::uint8_t bound = BOUND_EXACT;
            if (bestScore >= beta) bound = BOUND_LOWER;
            else if (bestScore <= origAlpha) bound = BOUND_UPPER;

            if (entry.key != key || depth >= entry.depth) {
                entry.key   = key;
                entry.score = static_cast<std::int16_t>(toTT(bestScore, ply));
                entry.move  = bestMove.move();
                entry.depth = static_cast<std::int8_t>(std::min(depth, 127));
                entry.bound = bound;
            }
        }
        return bestScore;
    }
};

}  // namespace engine
