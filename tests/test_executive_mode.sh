#!/usr/bin/env bash
#
# Tests for executive mode: "cpi FILE [ARGS...]" compiles FILE and runs it,
# passing ARGS and standard input to the program (see "Executive mode" in
# README.md).
#
# Usage: tests/test_executive_mode.sh [path/to/cpi]
#
# KNOWN checks are behaviour that is wrong today. They print XFAIL and do
# not fail the run; when one starts to pass it prints XPASS, so it can be
# turned into a normal check.

BASEDIR=$(pwd)/$(dirname $0)
CPI=$(realpath "${BASEDIR}/../cpi")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

check() {  # name, condition result (0 = ok), details
    if [ "$2" -eq 0 ]; then
        echo "PASS: $1"
    else
        echo "FAIL: $1"
        echo "$3" | sed 's/^/  /'
        failures=$((failures + 1))
    fi
}

known() {  # name, condition result (0 = ok)
    if [ "$2" -eq 0 ]; then
        echo "XPASS: $1 (fixed? make it a normal check)"
    else
        echo "XFAIL: $1"
    fi
}

# run cmd...  sets $out (\r from the PTY removed), $raw (as is) and $rc.
# Standard input is passed on, so use it with "<<<" or "<".
#
# --foreground is needed: without it timeout runs cpi in a background
# process group, and when stdin is a terminal cpi's tcsetattr() stops the
# whole group (SIGTTOU), timeout included, so the test hangs forever.
run() {
    raw=$(timeout --foreground 10 "$@" 2>&1); rc=$?
    out=${raw//$'\r'/}
}


#############################################################################
## Arguments
#############################################################################

# args.cpp: prints its arguments, one per bracket.
cat > "$work/args.cpp" <<'EOF'
#include <cstdio>
int main(int argc, char *argv[])
{
    printf("argc=%d", argc);
    for (int i = 1; i < argc; i++) printf(" [%s]", argv[i]);
    printf("\n");
}
EOF

run "$CPI" "$work/args.cpp"
check "args: none"                 "$([ "$out" = "argc=1" ]; echo $?)" "output: $out"
check "args: exit status 0"        "$rc" "status: $rc"

run "$CPI" "$work/args.cpp" a "b c" ""
check "args: spaces and empty arg" "$([ "$out" = "argc=4 [a] [b c] []" ]; echo $?)" "output: $out"

run "$CPI" "$work/args.cpp" 'x*y' '$HOME' "it's" '日本語'
check "args: special characters"   "$([ "$out" = "argc=5 [x*y] [\$HOME] [it's] [日本語]" ]; echo $?)" "output: $out"

# Relative path to the file, run from another directory.
run bash -c "cd '$work' && '$CPI' args.cpp rel"
check "args: relative file path"   "$([ "$out" = "argc=2 [rel]" ]; echo $?)" "output: $out"

# Arguments after the file that start with "-" go to the program, not to
# cpi (they used to be parsed as cpi's options: "Unknown options", or
# --help showed cpi's help).
run "$CPI" "$work/args.cpp" -n 5
check "args: '-n 5' reaches the program" \
      "$([ "$out" = "argc=3 [-n] [5]" ]; echo $?)" "output: $out"

run "$CPI" "$work/args.cpp" --help -v -
check "args: '--help -v -' reach the program" \
      "$([ "$out" = "argc=4 [--help] [-v] [-]" ]; echo $?)" "output: $out"

# cpi's own -debug option (writes dummy.cpp) is not taken from the
# program's arguments.
run bash -c "cd '$work' && '$CPI' args.cpp -debug"
check "args: '-debug' reaches the program" \
      "$([ "$out" = "argc=2 [-debug]" ] && [ ! -e "$work/dummy.cpp" ]; echo $?)" "output: $out"

# cpi's own options before the file still work.
run "$CPI" --version
check "args: cpi's own option" \
      "$([[ "$out" == "cpi "[0-9]* ]]; echo $?)" "output: $out"


#############################################################################
## Standard input
#############################################################################

# one.cpp: reads one line from stdin and prints it with the first argument.
cat > "$work/one.cpp" <<'EOF'
#include <iostream>
#include <string>
int main(int argc, char *argv[])
{
    std::string s;
    std::getline(std::cin, s);
    std::cout << "arg=" << (argc > 1 ? argv[1] : "-") << " in=" << s
              << " len=" << s.size() << std::endl;
}
EOF

run "$CPI" "$work/one.cpp" X <<<"hello"
check "stdin: one line"            "$(grep -qx 'arg=X in=hello len=5' <<<"$out"; echo $?)" "output: $out"

run "$CPI" "$work/one.cpp" X <<<"こんにちは"
check "stdin: UTF-8"               "$(grep -qx 'arg=X in=こんにちは len=15' <<<"$out"; echo $?)" "output: $out"

# args.cpp (from "Arguments") does not read stdin.
run "$CPI" "$work/args.cpp" q </dev/null
check "stdin: empty, not read"     "$([ "$out" = "argc=2 [q]" ] && [ "$rc" -eq 0 ]; echo $?)" "output: $out, status: $rc"

printf 'first\nsecond\n' > "$work/in.txt"
run "$CPI" "$work/one.cpp" F <"$work/in.txt"
check "stdin: from a file"         "$(grep -qx 'arg=F in=first len=5' <<<"$out"; echo $?)" "output: $out"


#############################################################################
## EOF on standard input
#############################################################################

# lines.cpp: reads stdin until EOF.
cat > "$work/lines.cpp" <<'EOF'
#include <iostream>
#include <string>
int main()
{
    std::string s;
    int n = 0;
    while (std::getline(std::cin, s)) {
        std::cout << "line" << ++n << "=" << s << "\n";
    }
    std::cout << "total=" << n << std::endl;
}
EOF

# EOF on stdin is passed to the program, so reading until EOF ends
# (it used to wait forever and be killed by the timeout).
run "$CPI" "$work/lines.cpp" <"$work/in.txt"
check "stdin: EOF reaches the program" \
      "$(grep -qx 'total=2' <<<"$out" && [ "$rc" -eq 0 ]; echo $?)" "output: $out, status: $rc"

# Also when the last line has no newline.
run "$CPI" "$work/lines.cpp" < <(printf 'first\nsecond')
check "stdin: EOF after a line without newline" \
      "$(grep -q 'line2=second$' <<<"$out" && grep -qx 'total=2' <<<"$out"; echo $?)" "output: $out, status: $rc"

# Empty stdin: EOF right away.
run "$CPI" "$work/lines.cpp" </dev/null
check "stdin: EOF on empty input" \
      "$(grep -qx 'total=0' <<<"$out" && [ "$rc" -eq 0 ]; echo $?)" "output: $out, status: $rc"


#############################################################################
## Piped input and output
#   When stdin or stdout is not a terminal the program is run without a
#   pseudo terminal (PTY), which caused these (fixed). Uses one.cpp and
#   args.cpp from above.
#############################################################################

# The PTY echoed the input back, so piped input showed up in the output.
run "$CPI" "$work/one.cpp" E <<<"secret"
check "stdin: input is not echoed to the output" \
      "$([ "$out" = "arg=E in=secret len=6" ]; echo $?)" "output: $out"

# The PTY turned "\n" in the program's output into "\r\n".
run "$CPI" "$work/args.cpp"
check "output: lines end with \\n, not \\r\\n" \
      "$([[ "$raw" != *$'\r'* ]]; echo $?)" "output: $(od -c <<<"$raw" | head -3)"

# A terminal line holds at most 4095 characters, so a longer input line
# was cut short.
long=$(head -c 5000 /dev/zero | tr '\0' x)
run "$CPI" "$work/one.cpp" L <<<"$long"
check "stdin: 5000-character line is not cut" \
      "$(grep -q 'len=5000$' <<<"$out"; echo $?)" "output: ${out:0:80}..."


#############################################################################
## Exit status
#############################################################################

# status.cpp: exits with the status given as the first argument.
cat > "$work/status.cpp" <<'EOF'
#include <cstdlib>
int main(int argc, char *argv[]) { return argc > 1 ? std::atoi(argv[1]) : 0; }
EOF

# The program's exit status is passed on (cpi used to exit with 0).
run "$CPI" "$work/status.cpp" 3
check "exit status of the program is returned" \
      "$([ "$rc" -eq 3 ]; echo $?)" "status: $rc"


echo
if [ "$failures" -eq 0 ]; then
    echo "All executive mode tests passed."
else
    echo "$failures executive mode test(s) failed."
fi
exit $((failures > 0))
