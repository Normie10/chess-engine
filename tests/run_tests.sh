#!/bin/bash
# Checks the engine against official known perft numbers and the UCI basics.
# If any number is wrong, the move generation has a bug and the script fails.

ENGINE=./engine
FAILED=0

check_perft() {
    local fen="$1" depth="$2" expected="$3"
    local result
    result=$(printf "position fen %s\nperft %s\nquit\n" "$fen" "$depth" | $ENGINE | grep nodes | awk '{print $2}')
    if [ "$result" == "$expected" ]; then
        echo "OK    depth $depth  $expected  ($fen)"
    else
        echo "FAIL  depth $depth  expected $expected, got '$result'  ($fen)"
        FAILED=1
    fi
}

START="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
KIWIPETE="r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
POS3="8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"
POS4="r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1"
POS5="rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8"
POS6="r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"

check_perft "$START" 1 20
check_perft "$START" 2 400
check_perft "$START" 3 8902
check_perft "$START" 4 197281
check_perft "$START" 5 4865609
check_perft "$KIWIPETE" 1 48
check_perft "$KIWIPETE" 2 2039
check_perft "$KIWIPETE" 3 97862
check_perft "$KIWIPETE" 4 4085603
check_perft "$POS3" 4 43238
check_perft "$POS3" 5 674624
check_perft "$POS4" 3 9467
check_perft "$POS4" 4 422333
check_perft "$POS5" 3 62379
check_perft "$POS5" 4 2103487
check_perft "$POS6" 3 89890
check_perft "$POS6" 4 3894594

# UCI basics: the engine must answer and return a legal move.
OUT=$(printf "uci\nisready\nposition startpos moves e2e4 e7e5\ngo\nquit\n" | $ENGINE)
echo "$OUT" | grep -q "uciok"   || { echo "FAIL  no uciok";   FAILED=1; }
echo "$OUT" | grep -q "readyok" || { echo "FAIL  no readyok"; FAILED=1; }
echo "$OUT" | grep -q "bestmove [a-h][1-8][a-h][1-8]" || { echo "FAIL  no bestmove"; FAILED=1; }

# A position with no legal moves (checkmate) must not crash.
OUT=$(printf "position fen 7k/5Q2/6K1/8/8/8/8/8 b - - 0 1\ngo\nquit\n" | $ENGINE)
echo "$OUT" | grep -q "bestmove 0000" || { echo "FAIL  checkmate position"; FAILED=1; }

if [ $FAILED -eq 0 ]; then
    echo "ALL TESTS PASSED"
else
    echo "SOME TESTS FAILED"
    exit 1
fi
