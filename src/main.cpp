// Chess engine - Stage 1: UCI skeleton + perft test.
// The engine currently plays a random legal move. Real search comes in Stage 2.

#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "chess.hpp"

using namespace chess;

static const char* ENGINE_NAME = "OurEngine 0.1";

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

static std::string pickMove(Board& board, std::mt19937& rng) {
    Movelist moves;
    movegen::legalmoves(moves, board);
    if (moves.empty()) {
        return "0000";
    }
    std::uniform_int_distribution<int> dist(0, static_cast<int>(moves.size()) - 1);
    return uci::moveToUci(moves[dist(rng)]);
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

int main() {
    Board board;
    std::mt19937 rng(std::random_device{}());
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
        } else if (command == "position") {
            handlePosition(board, in);
        } else if (command == "go") {
            std::cout << "bestmove " << pickMove(board, rng) << std::endl;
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
