// Chess engine - Stage 3: UCI interface (with "stop" and threads), perft test, search.

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

#include "chess.hpp"
#include "search.hpp"

using namespace chess;

static const char* ENGINE_NAME = "OurEngine 0.3";

// Counts every possible sequence of legal moves to a given depth.
// The result is compared to official known numbers to prove that
// the move generation is correct.
static unsigned long long perft(Board& board, int depth) {
    Movelist moves;
    movegen::legalmoves(moves, board);

    if (depth == 1) {
        return moves.size();
    }

    unsigned long long nodes = 0;
    for (const auto& move : moves) {
        board.makeMove(move);
        nodes += perft(board, depth - 1);
        board.unmakeMove(move);
    }
    return nodes;
}

static void handlePosition(Board& board, std::istringstream& in) {
    std::string token;
    in >> token;

    if (token == "startpos") {
        board.setFen(constants::STARTPOS);
        in >> token;  // may be "moves" or nothing
    } else if (token == "fen") {
        std::string fen;
        while (in >> token && token != "moves") {
            fen += token + " ";
        }
        board.setFen(fen);
    }

    if (token == "moves") {
        std::string moveText;
        while (in >> moveText) {
            board.makeMove(uci::uciToMove(board, moveText));
        }
    }
}

static engine::Limits parseGo(std::istringstream& in) {
    engine::Limits limits;
    std::string token;
    while (in >> token) {
        if (token == "wtime") in >> limits.wtime;
        else if (token == "btime") in >> limits.btime;
        else if (token == "winc") in >> limits.winc;
        else if (token == "binc") in >> limits.binc;
        else if (token == "movestogo") in >> limits.movestogo;
        else if (token == "movetime") in >> limits.movetime;
        else if (token == "depth") in >> limits.depth;
        else if (token == "infinite") limits.infinite = true;
    }
    return limits;
}

int main() {
    Board board;
    engine::Searcher searcher;
    std::thread worker;          // the search runs here, so we can still read "stop"
    bool searchIsInfinite = false;

    auto stopSearch = [&]() {
        searcher.requestStop();
        if (worker.joinable()) worker.join();
    };

    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string command;
        in >> command;

        if (command == "uci") {
            engine::out(std::string("id name ") + ENGINE_NAME +
                        "\nid author Our Team"
                        "\noption name Hash type spin default 32 min 1 max 1024"
                        "\nuciok");
        } else if (command == "isready") {
            engine::out("readyok");
        } else if (command == "setoption") {
            std::string token, name, value;
            in >> token;  // "name"
            while (in >> token && token != "value") name += (name.empty() ? "" : " ") + token;
            in >> value;
            if (name == "Hash") {
                stopSearch();
                searcher.setHashMB(std::atoi(value.c_str()));
            }
        } else if (command == "ucinewgame") {
            stopSearch();
            board.setFen(constants::STARTPOS);
            searcher.newGame();
        } else if (command == "position") {
            handlePosition(board, in);
        } else if (command == "go") {
            stopSearch();
            searcher.clearStop();
            const engine::Limits limits = parseGo(in);
            searchIsInfinite            = limits.infinite;
            Board searchBoard           = board;  // the search works on its own copy
            worker = std::thread([&searcher, searchBoard, limits]() mutable {
                const std::string bestMove = searcher.think(searchBoard, limits);
                engine::out("bestmove " + bestMove);
            });
        } else if (command == "stop") {
            stopSearch();
        } else if (command == "perft") {
            int depth = 1;
            in >> depth;
            engine::out("nodes " + std::to_string(perft(board, depth)));
        } else if (command == "quit") {
            break;
        }
    }

    // A normal search is allowed to finish (its move is still printed);
    // an infinite one must be stopped, otherwise we would wait forever.
    if (searchIsInfinite) searcher.requestStop();
    if (worker.joinable()) worker.join();
    return 0;
}
