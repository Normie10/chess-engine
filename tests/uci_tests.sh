#!/bin/bash
# Checks the "stop" command, the clock planning and the Hash option.

ENGINE=./engine
FAILED=0

now_ms() { echo $(( $(date +%s%N) / 1000000 )); }

pass() { echo "OK    $1"; }
fail() { echo "FAIL  $1"; FAILED=1; }

# 1. "go infinite" runs until "stop", then must answer with a move quickly.
START=$(now_ms)
OUT=$( (printf "position startpos\ngo infinite\n"; sleep 1; printf "stop\n"; sleep 0.3; printf "quit\n") | $ENGINE )
ELAPSED=$(( $(now_ms) - START ))
echo "$OUT" | grep -q "^bestmove [a-h][1-8][a-h][1-8]" && pass "infinite search ends with a move after stop" || fail "no bestmove after stop"
[ $ELAPSED -lt 3000 ] && pass "stop took effect (${ELAPSED} ms in total)" || fail "stop too slow (${ELAPSED} ms)"

# 2. The engine must answer "isready" while it is searching.
OUT=$( (printf "position startpos\ngo infinite\n"; sleep 0.3; printf "isready\n"; sleep 0.3; printf "stop\n"; sleep 0.3; printf "quit\n") | $ENGINE )
READY=$(echo "$OUT" | grep -n "^readyok" | head -1 | cut -d: -f1)
BEST=$(echo "$OUT" | grep -n "^bestmove" | head -1 | cut -d: -f1)
if [ -n "$READY" ] && [ -n "$BEST" ] && [ "$READY" -lt "$BEST" ]; then pass "readyok answered during the search"; else fail "readyok not answered during the search"; fi

# 3. A position with exactly one legal move must be answered instantly.
START=$(now_ms)
OUT=$(printf "position fen k7/8/8/8/8/8/6q1/7K w - - 0 1\ngo wtime 60000 btime 60000\nquit\n" | $ENGINE)
ELAPSED=$(( $(now_ms) - START ))
echo "$OUT" | grep -q "^bestmove h1g2" && pass "forced move found" || fail "forced move wrong: $(echo "$OUT" | grep bestmove)"
[ $ELAPSED -lt 500 ] && pass "forced move was instant (${ELAPSED} ms)" || fail "forced move too slow (${ELAPSED} ms)"

# 4. Clock planning: 30 s + 1 s increment means about 1.75 s of planned time per move.
for FEN in "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1" \
           "r1bq1rk1/pp2bppp/2n1pn2/2pp4/3P1B2/2PBPN2/PP1N1PPP/R2QK2R w KQ - 0 9"; do
    START=$(now_ms)
    printf "position fen %s\ngo wtime 30000 btime 30000 winc 1000 binc 1000\nquit\n" "$FEN" | $ENGINE | grep -q "^bestmove" || fail "no bestmove"
    ELAPSED=$(( $(now_ms) - START ))
    [ $ELAPSED -lt 4500 ] && pass "30 s + 1 s clock: move took ${ELAPSED} ms" || fail "move took ${ELAPSED} ms (limit 4500)"
done

# 5. The Hash option is accepted and the engine still works.
for MB in 1 64; do
    OUT=$(printf "setoption name Hash value %s\nposition startpos\ngo depth 6\nquit\n" "$MB" | $ENGINE)
    echo "$OUT" | grep -q "^bestmove" && pass "Hash $MB MB works" || fail "Hash $MB MB broken"
done

# 6. New game, then search again.
OUT=$(printf "ucinewgame\nposition startpos moves e2e4\ngo depth 6\nucinewgame\nposition startpos\ngo depth 6\nquit\n" | $ENGINE | grep -c "^bestmove")
[ "$OUT" == "2" ] && pass "two searches around ucinewgame" || fail "ucinewgame problem (got $OUT bestmoves)"

# 7. The engine tells the GUI about the Hash option.
printf "uci\nquit\n" | $ENGINE | grep -q "option name Hash" && pass "Hash option announced" || fail "Hash option not announced"

if [ $FAILED -eq 0 ]; then
    echo "ALL UCI TESTS PASSED"
else
    echo "SOME UCI TESTS FAILED"
    exit 1
fi
