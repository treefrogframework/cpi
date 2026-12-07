#!/usr/bin/env bash
#
# Tests for interactive mode: pasting multiple lines (commits e90460e "Fix a
# bug that occurs when multiple lines are copied and pasted" and 252c070
# "bugfix"), EOF on stdin, and C++23 code.
#
# Usage: tests/test_interactive_mode.sh
#
# Each chunk passed to run_repl is written to cpi's stdin in one write, so
# cpi reads it the same way as a paste from a terminal. The pause between
# chunks gives cpi time to compile and run (WAIT seconds, default 3).

BASEDIR=$(cd "$(dirname "$0")" && pwd)
CPI=$(realpath "${BASEDIR}/../cpi")
WAIT=${WAIT:-3}
failures=0

# run_repl chunk...  types each chunk as is (no escapes), then ".quit".
run_repl() {
    {
        for chunk in "$@"; do
            printf '%s' "$chunk"
            sleep "$WAIT"
        done
        printf '.quit\n'
    } | timeout --foreground 120 "$CPI" 2>&1
}

# text VAR <<'EOF' ... EOF  stores the here-document in VAR, including the
# newline at the end of the last line.
text() {
    IFS= read -r -d '' "$1"
}

expect_contains() {  # name, output, expected text
    echo "TEST $1"
    if grep -qF -- "$3" <<<"$2"; then
        echo "PASS"
    else
        echo "FAIL"
        echo "  expected to find: $3"
        echo "---- output ----"; echo "$2"; echo "----------------"
        failures=$((failures + 1))
    fi
}

expect_not_contains() {  # name, output, unexpected text
    echo "TEST $1"
    if grep -qF -- "$3" <<<"$2"; then
        echo "FAIL"
        echo "  did not expect: $3"
        echo "---- output ----"; echo "$2"; echo "----------------"
        failures=$((failures + 1))
    else
        echo "PASS"
    fi
}

# expect_line name output text: a line of the output is exactly text.
expect_line() {
    echo "TEST $1"
    if grep -qxF -- "$3" <<<"$2"; then
        echo "PASS"
    else
        echo "FAIL"
        echo "  expected the line: $3"
        echo "---- output ----"; echo "$2"; echo "----------------"
        failures=$((failures + 1))
    fi
}

# supports MACRO: the compiler (with cpi's settings) defines the feature
# test macro MACRO, so a check that needs it can run.
supports() {
    local f st
    f=$(mktemp "${TMPDIR:-/tmp}/cpi-feature-XXXXXX")
    printf '#include <version>\n#if !defined(%s)\n#error unsupported\n#endif\nint main() {}\n' "$1" > "$f"
    "$CPI" "$f" >/dev/null 2>&1
    st=$?
    rm -f "$f"
    return $st
}

show=$'.show\n'


#############################################################################
# 1. Pasted lines are split: headers go to the header section and each
#    statement becomes its own line. Blank lines are dropped.
#############################################################################
text paste <<'EOF'
#include <cstdio>
int x = 20;

int y = 22;
printf("sum=%d\n", x + y);
EOF
out=$(run_repl "$paste" "$show")
expect_contains     "paste: program runs"             "$out" "sum=42"
expect_contains     "paste: header stored"            "$out" '  1| #include <cstdio>'
expect_contains     "paste: 1st statement stored"     "$out" '  2| int x = 20;'
expect_contains     "paste: 2nd statement stored"     "$out" '  3| int y = 22;'
expect_contains     "paste: 3rd statement stored"     "$out" '  4| printf("sum=%d\n", x + y);'
expect_not_contains "paste: blank line not stored"    "$out" '  5|'


#############################################################################
# 2. CRLF line endings are split the same way.
#############################################################################
text paste <<'EOF'
#include <cstdio>
int a = 7;
printf("a=%d\n", a);
EOF
paste=${paste//$'\n'/$'\r\n'}   # LF -> CRLF
out=$(run_repl "$paste" "$show")
expect_contains     "crlf: program runs"              "$out" "a=7"
expect_contains     "crlf: statement stored"          "$out" '  2| int a = 7;'


#############################################################################
# 3. A single line typed with a compile error is removed again
#    (fixed in 252c070: the trailing newline used to count as a second line,
#    so the bad line was kept).
#############################################################################
out=$(run_repl $'#include <cstdio>\n' \
               $'int ok = 1;\n' \
               $'int bad = ;\n' \
               "$show")
expect_contains     "single error line: good line kept" "$out" '  2| int ok = 1;'
expect_not_contains "single error line: removed"        "$out" '  3| int bad = ;'


#############################################################################
# 4. Lines pasted together are all kept even if they fail to compile, so the
#    user can fix them with .del instead of pasting again (e90460e).
#############################################################################
text paste <<'EOF'
#include <cstdio>
int p = 1;
int q = ;
EOF
out=$(run_repl "$paste" "$show")
expect_contains     "pasted error: 1st line kept"     "$out" '  2| int p = 1;'
expect_contains     "pasted error: bad line kept"     "$out" '  3| int q = ;'


#############################################################################
# 5. cpi exits at EOF on stdin without ".quit", and still compiles the
#    lines read last (it used to wait forever).
#############################################################################
text input <<'EOF'
#include <cstdio>
printf("eof=%d\n", 5);
EOF

echo "TEST eof: exits"
out=$(printf '%s' "$input" | timeout --foreground 30 "$CPI" 2>&1)
status=$?
if [ "$status" -eq 0 ]; then echo "PASS"; else echo "FAIL"; echo " status: $status"; failures=$((failures + 1)); fi
expect_contains "eof: last lines compiled" "$out" "eof=5"


#############################################################################
# 6. A last line without a newline is still used at EOF.
#############################################################################
text input <<'EOF'
#include <cstdio>
printf("nonl=%d\n", 6);
EOF

input=${input%$'\n'}   # drop the last newline
out=$(printf '%s' "$input" | timeout --foreground 30 "$CPI" 2>&1)
expect_contains "eof: line without newline"       "$out" "nonl=6"


#############################################################################
# 7. C++23 in interactive mode: the value of the last expression is printed
#    and the output of std::println is shown. Skipped if the compiler does
#    not support the feature.
#############################################################################
if supports __cpp_explicit_this_parameter; then
    out=$(run_repl $'auto fib = [](this auto self, int n) -> int { return n < 2 ? n : self(n - 1) + self(n - 2); };\n' \
                   $'fib(20);\n')
    expect_line "c++23: deducing this (recursive lambda)" "$out" "6765"
else
    echo "SKIP c++23: deducing this (recursive lambda)"
fi

if supports __cpp_lib_ranges_fold; then
    text paste <<'EOF'
#include <algorithm>
#include <functional>
#include <vector>
EOF

    out=$(run_repl "$paste" \
                   $'std::vector<int> v {100, 20, 3};\n' \
                   $'std::ranges::fold_left(v, 0, std::plus {});\n')
    expect_line "c++23: ranges::fold_left value"         "$out" "123"
else
    echo "SKIP c++23: ranges::fold_left value"
fi

if supports __cpp_lib_print; then
    out=$(run_repl $'#include <print>\n' \
                   $'std::println("hello {}", 23);\n')
    expect_line     "c++23: std::println"                    "$out" "hello 23"
else
    echo "SKIP c++23: std::println"
fi


echo
if [ "$failures" -eq 0 ]; then
    echo "All interactive mode tests passed."
else
    echo "$failures interactive mode test(s) failed."
fi
exit $((failures > 0))
