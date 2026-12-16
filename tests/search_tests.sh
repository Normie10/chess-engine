#!/bin/bash
# Checks that the search finds simple tactics and respects the clock.

ENGINE=./engine
FAILED=0

best_move() {
    printf "position fen %s\ngo %s\nquit\n" "$1" "$2" | $ENGINE | grep "^bestmove" | awk '{print $2}'
}

check_move() {
    local name="$1" fen="$2" go="$3" expected="$4"
    local result
    result=$(best_move "$fen" "$go")
    if [ "$result" == "$expected" ]; then
        echo "OK    $name  ($result)"
    else
        echo "FAIL  $name  expected $expected, got '$result'"
        FAILED=1
    fi
}

check_move "mate in 1 (back rank)"  "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1" "depth 4" "a1a8"
check_move "mate in 1 (Scholar's)"  "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4" "depth 4" "h5f7"
check_move "mate in 1 (rook)"       "k7/8/1K6/8/8/8/8/7R w - - 0 1" "depth 4" "h1h8"
check_move "win a free queen"       "4k3/8/8/3q4/8/8/3R4/4K3 w - - 0 1" "depth 5" "d2d5"
check_move "black takes free queen" "4k3/3r4/8/8/3Q4/8/8/4K3 b - - 0 1" "depth 5" "d7d4"

# No legal moves: the engine must answer "0000" and not crash.
OUT=$(printf "position fen 7k/5Q2/6K1/8/8/8/8/8 b - - 0 1\ngo depth 3\nquit\n" | $ENGINE | grep "^bestmove")
[ "$OUT" == "bestmove 0000" ] && echo "OK    checkmated side has no move" || { echo "FAIL  checkmated side: '$OUT'"; FAILED=1; }

# Clock: "movetime 300" must finish in well under 2 seconds.
START=$(date +%s%N)
printf "position startpos\ngo movetime 300\nquit\n" | $ENGINE | grep -q "^bestmove" || { echo "FAIL  no bestmove for movetime"; FAILED=1; }
ELAPSED=$(( ($(date +%s%N) - START) / 1000000 ))
if [ $ELAPSED -lt 2000 ]; then echo "OK    movetime 300 took ${ELAPSED} ms"; else echo "FAIL  movetime 300 took ${ELAPSED} ms"; FAILED=1; fi

# Clock: with 2 seconds left on the clock the engine must answer quickly.
START=$(date +%s%N)
printf "position startpos\ngo wtime 2000 btime 2000 winc 0 binc 0\nquit\n" | $ENGINE | grep -q "^bestmove" || { echo "FAIL  no bestmove for wtime"; FAILED=1; }
ELAPSED=$(( ($(date +%s%N) - START) / 1000000 ))
if [ $ELAPSED -lt 1500 ]; then echo "OK    wtime 2000 took ${ELAPSED} ms"; else echo "FAIL  wtime 2000 took ${ELAPSED} ms"; FAILED=1; fi

if [ $FAILED -eq 0 ]; then
    echo "ALL SEARCH TESTS PASSED"
else
    echo "SOME SEARCH TESTS FAILED"
    exit 1
fi
