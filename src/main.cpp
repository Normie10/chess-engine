// Chess engine - Stage 2: UCI interface, perft test, search.

#include <iostream>
#include <sstream>
#include <string>

#include "chess.hpp"
#include "search.hpp"

using namespace chess;

static const char* ENGINE_NAME = "OurEngine 0.2";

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
    std::string line;

    while (std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string command;
        in >> command;

        if (command == "uci") {
            std::cout << "id name " << ENGINE_NAME << "\n";
            std::cout << "id author Our Team\n";
            std::cout << "uciok" << std::endl;
        } else if (command == "isready") {
            std::cout << "readyok" << std::endl;
        } else if (command == "ucinewgame") {
            board.setFen(constants::STARTPOS);
            searcher.newGame();
        } else if (command == "position") {
            handlePosition(board, in);
        } else if (command == "go") {
            const engine::Limits limits = parseGo(in);
            const std::string bestMove = searcher.think(board, limits);
            std::cout << "bestmove " << bestMove << std::endl;
        } else if (command == "perft") {
            int depth = 1;
            in >> depth;
            std::cout << "nodes " << perft(board, depth) << std::endl;
        } else if (command == "quit") {
            break;
        }
    }
    return 0;
}
