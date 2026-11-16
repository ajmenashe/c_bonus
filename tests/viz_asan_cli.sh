#!/bin/sh
# B.8: runs the visualizer, built with AddressSanitizer + UBSan, on every
# input file in DIR (good and bad), every sort, plus the built-in examples,
# stdin, bad arguments and one typed menu session.
#
# Usage: sh tests/viz_asan_cli.sh ./build/visualizer/asan/visualize tests/data/viz
#
# The visualizer exits 0 (ok) or 1 (bad input/arguments). A sanitizer report
# exits 86 (set below, since ASan's own default would also be 1) and its text
# is searched for too, so a memory error can never pass as "bad input".

CLI=$1
DIR=$2
ASAN_OPTIONS=exitcode=86:detect_leaks=1
UBSAN_OPTIONS=exitcode=86:print_stacktrace=1:halt_on_error=1
export ASAN_OPTIONS UBSAN_OPTIONS

if [ ! -x "$CLI" ] || [ ! -d "$DIR" ]; then
    echo "usage: $0 VISUALIZE DATA_DIR" >&2
    exit 2
fi

ERR=$(mktemp)
runs=0
failures=0

# check DESCRIPTION EXIT_CODE: fails on a sanitizer report or a code not 0/1.
check () {
    runs=$((runs + 1))
    if [ "$2" -ne 0 ] && [ "$2" -ne 1 ]; then
        failures=$((failures + 1))
        echo "FAIL ($1): exit code $2"
        cat "$ERR"
    elif grep -q -e "AddressSanitizer" -e "LeakSanitizer" -e "runtime error" "$ERR"; then
        failures=$((failures + 1))
        echo "FAIL ($1): sanitizer report"
        cat "$ERR"
    fi
}

for f in "$DIR"/*.txt; do
    for sort in "bubble" "quick distance" "quick duration" "quick frequency"; do
        # $sort is split into words on purpose.
        "$CLI" $sort --file "$f" --no-color > /dev/null 2> "$ERR"
        check "$sort --file $f" $?
        "$CLI" $sort --file - --fake-base 0x1000 < "$f" > /dev/null 2> "$ERR"
        check "$sort --file - < $f" $?
    done
done

for args in "bubble" "quick distance" "quick frequency --fake-base 0x1000" "quick" "quick name" \
            "bubble --fake-base 0xffffffffffffffff" "bubble --fake-base -1" "--file x" \
            "bubble --file /nonexistent" "bubble bubble" "--no-color"; do
    "$CLI" $args < /dev/null > /dev/null 2> "$ERR"
    check "$args" $?
done

# One typed session through the menu (needs a terminal; `script` gives one).
if command -v script > /dev/null 2>&1; then
    (sleep 0.3; printf '2\n2\n3\n'; sleep 0.2
     printf 'l42,300,40,20\nBad,1,10,1\nl7,120,25,15\nl19,50,10,20\n'; sleep 0.5) \
        | NO_COLOR=1 script -q -c "$CLI" /dev/null > "$ERR" 2>&1
    check "menu session" $?
    if ! grep -q "Final array" "$ERR"; then
        failures=$((failures + 1))
        echo "FAIL (menu session): the sort did not run"
        cat "$ERR"
    fi
else
    echo "note: 'script' not found, menu session skipped"
fi

rm -f "$ERR"
echo "viz_asan_cli: $runs runs, $failures failures"
[ "$failures" -eq 0 ]
