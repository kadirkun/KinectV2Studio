#!/bin/sh
# kvs_export exit codes (contract C4.1): 2 + usage on bad args, 1 + message on unreadable input, 0 on --help.
# usage: export_cli_test.sh PATH_TO_kvs_export
exe="$1"
fail() { echo "FAIL: $*"; exit 1; }
expect() {  # expect CODE ARGS...
    code="$1"; shift
    "$exe" "$@" >/dev/null 2>&1
    got=$?
    [ "$got" -eq "$code" ] || fail "kvs_export $* exited $got, expected $code"
}

expect 2
expect 2 --format
expect 2 --format bogus a b
expect 2 --format tum onlyone
expect 2 --format tum a b c
expect 2 --bogus --format tum a b
expect 0 --help
"$exe" --help | grep -q 'usage: kvs_export' || fail "--help prints no usage"
"$exe" --format tum a 2>&1 | grep -q 'usage: kvs_export' || fail "bad args print no usage"
out="${TMPDIR:-/tmp}/export_cli_test_$$"
expect 1 --format tum /nonexistent/recording "$out"
"$exe" --format tum /nonexistent/recording "$out" 2>&1 | grep -q 'not a recording' || fail "no message for bad input"
[ ! -e "$out" ] || fail "out dir created for bad input"
expect 2 --format open3d onlyone
expect 1 --format open3d /nonexistent/recording "$out"
"$exe" --format open3d /nonexistent/recording "$out" 2>&1 | grep -q 'not a recording' || fail "no message for bad input (open3d)"
[ ! -e "$out" ] || fail "out dir created for bad input (open3d)"
echo "export_cli_test passed"
