#!/usr/bin/env bash
# Runs the tests that run on Linux, by name or all of them. From any directory:
#
#   tests/run.sh --list
#   tests/run.sh cobs ggep-read
#   tests/run.sh all
#
# Each test is a name in TESTS and the function test_<name> below, with the
# compiler flags its workflow used before the workflows called this script. Binaries go to a
# directory of their own that is removed on exit, so parallel runs share nothing.
# The Windows tests are not here; see tests/README.md.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

TESTS=(
	busy-wait bzip-bound client-scenarios cobs collection-kind collection-page connect-back diagnostics discovery-count discovery-pace export-format external-address g1-extension g1-guess g1-header g1-search g1-trace
	g1-udp-intake g2-addressed g2-hit-address g2-hit-name g2-hit-urn g2-query-ack g2-udp-intake ggep-read host-cache-load html-text inflate-bound ip-lists job-queue
	neighbour-broadcast packet-grow panel-display push-limit push-schedule query-hash query-relay reachability receive-budget release-notes source-network
	source-time string-search thread-slot version-check web-address xml-char geoip encoding lang-po packaging g1-bench registry docs wiring
)

BIN="$(mktemp -d)"
trap 'rm -rf "$BIN"' EXIT

# cxx <std> <trap|plain> <test file> [g++ arguments after the common ones]
# Builds one test file into $BIN and runs it. "trap" includes the min/max
# macros of windows.h; the file name without directory and extension names
# the binary.
cxx() {
	local std="$1" trap="$2" src="$3" out
	shift 3
	out="$BIN/$(basename "$src" .cpp)"
	local flags=(-std="$std" -Wall -Wextra -Werror)
	if [[ $trap == trap ]]; then flags+=(-include tests/common/minmax_trap.h); fi
	g++ "${flags[@]}" -I shareaza "$@" -o "$out" "$src" && "$out"
}

test_busy-wait()      { cxx c++14 trap tests/busy-wait/test_busy_wait.cpp; }
test_cobs()           { cxx c++14 trap tests/cobs/test_cobs.cpp; }
test_collection-kind() { cxx c++14 trap tests/collection-kind/test_collection_kind.cpp; }
test_collection-page() { cxx c++14 trap tests/collection-page/test_collection_page.cpp; }
test_connect-back()   { cxx c++14 trap tests/connect-back/test_connect_back.cpp; }
# Reads Data/DefaultServices.dat from the repository root, where this script runs.
test_discovery-count() { cxx c++14 trap tests/discovery-count/test_discovery_count.cpp; }
test_discovery-pace() { cxx c++14 trap tests/discovery-pace/test_discovery_pace.cpp; }
test_export-format()  { cxx c++14 trap tests/export-format/test_export_format.cpp; }
test_external-address() { cxx c++14 trap tests/external-address/test_external_address.cpp; }
# Built with ASan and UBSan, which report a read past the end of the extension.
test_g1-extension() {
	cxx c++14 trap tests/g1-extension/test_g1_extension.cpp \
		-fsanitize=address,undefined -fno-sanitize-recover=all -g
}
test_g1-guess()       { cxx c++14 trap tests/g1-guess/test_g1_guess.cpp; }
test_g1-header() {
	cxx c++14 trap tests/g1-header/test_g1_header.cpp \
		-fsanitize=address,undefined -fno-sanitize-recover=all -g
}
test_g1-search()      { cxx c++14 trap tests/g1-search/test_g1_search.cpp; }
test_g1-trace()       { cxx c++14 plain tests/g1-trace/test_g1_trace.cpp; }
test_g1-udp-intake()  { cxx c++14 trap tests/g1-udp-intake/test_g1_udp_intake.cpp; }
test_g2-query-ack()   { cxx c++14 trap tests/g2-query-ack/test_g2_query_ack.cpp; }
test_g2-udp-intake()  { cxx c++14 trap tests/g2-udp-intake/test_g2_udp_intake.cpp; }
test_g2-addressed()   { cxx c++14 trap tests/g2-addressed/test_g2_addressed.cpp; }
test_g2-hit-address() { cxx c++14 trap tests/g2-hit-address/test_g2_hit_address.cpp; }
# Built with ASan and UBSan.
test_g2-hit-name() {
	cxx c++14 trap tests/g2-hit-name/test_g2_hit_name.cpp \
		-fsanitize=address,undefined -fno-sanitize-recover=all -g
}
# Built with ASan and UBSan.
test_g2-hit-urn() {
	cxx c++14 trap tests/g2-hit-urn/test_g2_hit_urn.cpp \
		-fsanitize=address,undefined -fno-sanitize-recover=all -g
}
test_ggep-read()      { cxx c++14 trap tests/ggep-read/test_ggep_read.cpp; }
test_host-cache-load() { cxx c++14 trap tests/host-cache-load/test_host_cache_load.cpp; }
test_html-text()      { cxx c++14 trap tests/html-text/test_html_text.cpp; }
test_job-queue()      { cxx c++14 trap tests/job-queue/test_job_queue.cpp; }
test_neighbour-broadcast() { cxx c++14 trap tests/neighbour-broadcast/test_neighbour_broadcast.cpp; }
test_push-limit()     { cxx c++14 trap tests/push-limit/test_push_limit.cpp; }
test_push-schedule() { cxx c++14 trap tests/push-schedule/test_push_schedule.cpp; }
test_packet-grow()    { cxx c++14 trap tests/packet-grow/test_packet_grow.cpp; }
test_panel-display()  { cxx c++14 trap tests/panel-display/test_panel_display.cpp; }
test_query-hash()     { cxx c++14 trap tests/query-hash/test_query_hash.cpp; }
test_reachability()  { cxx c++14 trap tests/reachability/test_reachability.cpp; }
test_query-relay()    { cxx c++14 trap tests/query-relay/test_query_relay.cpp; }
test_receive-budget() { cxx c++14 plain tests/receive-budget/test_receive_budget.cpp; }
test_source-network() { cxx c++14 trap tests/source-network/test_source_network.cpp; }
test_source-time()    { cxx c++14 trap tests/source-time/test_source_time.cpp; }
test_string-search()  { cxx c++14 trap tests/string-search/test_string_search.cpp; }
test_thread-slot()    { cxx c++14 trap tests/thread-slot/test_thread_slot.cpp; }
test_web-address()    { cxx c++14 trap tests/web-address/test_web_address.cpp; }
test_xml-char()       { cxx c++14 trap tests/xml-char/test_xml_char.cpp; }
# check_version_lines.py reads the four version lines of shareaza/Shareaza.rc.
test_version-check() {
	cxx c++14 trap tests/version-check/test_version_compare.cpp &&
	cxx c++14 trap tests/version-check/test_version_name.cpp &&
	cxx c++14 trap tests/version-check/test_update_check_rule.cpp &&
	python3 -I -m unittest discover -s tests/version-check &&
	python3 -I tests/version-check/check_version_lines.py
}

# One binary per test file.
test_diagnostics() {
	local t
	for t in tests/diagnostics/test_*.cpp; do
		cxx c++14 plain "$t" || return 1
	done
}

test_release-notes() {
	cxx c++17 plain tests/release-notes/test_release_notes.cpp &&
	cxx c++17 plain tests/release-notes/test_upgrade_asset.cpp
}

# The bundled zlib is built with ASan and UBSan, and each test file is linked to it.
test_inflate-bound() {
	local f sanitize=(-fsanitize=address,undefined)
	mkdir -p "$BIN/zlib"
	for f in adler32 compress crc32 deflate inffast inflate inftrees trees uncompr zutil; do
		gcc -O1 -g "${sanitize[@]}" -c "zlibwapi/zlib/$f.c" -o "$BIN/zlib/$f.o"
	done
	for f in tests/inflate-bound/test_*.cpp; do
		cxx c++14 trap "$f" -I zlibwapi/zlib "$BIN"/zlib/*.o "${sanitize[@]}" -fno-sanitize-recover=all || return 1
	done
}

# The bundled bzip2 is built with ASan and UBSan, and the test is linked to it.
# Only the test needs zlib's header, for the status codes.
test_bzip-bound() {
	local f sanitize=(-fsanitize=address,undefined)
	mkdir -p "$BIN/bzlib"
	for f in blocksort bzlib compress crctable decompress huffman randtable; do
		gcc -O1 -g -D_fdopen=fdopen "${sanitize[@]}" -c "bzlib/$f.c" -o "$BIN/bzlib/$f.o"
	done
	cxx c++14 trap tests/bzip-bound/test_bzip_bound.cpp -I zlibwapi/zlib \
		"$BIN"/bzlib/*.o "${sanitize[@]}" -fno-sanitize-recover=all
}

# check_shipped_guids.py reads the git history and needs a full clone.
test_ip-lists() {
	cxx c++14 trap tests/ip-lists/test_reserved.cpp &&
	cxx c++14 trap tests/ip-lists/test_range_set.cpp &&
	cxx c++14 trap tests/ip-lists/test_parser.cpp &&
	python3 -I tests/ip-lists/check_shipped_guids.py
}

# test_refresh.sh needs the debian-archive-keyring package and network access.
test_geoip()     { bash tests/geoip/run_all.sh; }
# Also a step of msbuild.yml, on the Windows build runner.
test_encoding()  { python3 -I tests/encoding/check-cp1252.py shareaza/Shareaza.rc setup/scripts/main.iss; }
test_lang-po()   { python3 -I -m unittest discover -s tests/lang-po && python3 -I tests/lang-po/check_po.py; }
test_packaging() { python3 -I -m unittest discover -v -s packaging; }
test_g1-bench()  { python3 -m unittest discover -s tools/g1-bench/tests -t tools/g1-bench; }
test_client-scenarios() { python3 -m unittest discover -s tools/client-scenarios/tests -t tools/client-scenarios; }
test_registry()  { python3 -I -m unittest discover -s tests/registry && python3 -I tests/registry/check_registry.py; }
# Reads the list of tracked files from git.
test_docs()      { python3 -I -m unittest discover -s tests/docs && python3 -I tests/docs/check_docs.py; }

# Tests the script; its workflow also runs it on the client's code.
test_wiring()    { python3 -I -m unittest discover -s tests/wiring; }

is_test() {
	local t
	for t in "${TESTS[@]}"; do [[ $t == "$1" ]] && return 0; done
	return 1
}

usage() {
	echo "usage: tests/run.sh --list | all | <name>..."
	echo "tests: ${TESTS[*]}"
}

if [[ $# -eq 0 ]]; then usage >&2; exit 2; fi
if [[ $1 == --list ]]; then printf '%s\n' "${TESTS[@]}"; exit 0; fi

names=("$@")
if [[ $1 == all && $# -eq 1 ]]; then names=("${TESTS[@]}"); fi
for name in "${names[@]}"; do
	if ! is_test "$name"; then
		echo "tests/run.sh: unknown test '$name'" >&2
		usage >&2
		exit 2
	fi
done

results=() failed=0
for name in "${names[@]}"; do
	echo "=== $name"
	# A subshell outside any condition keeps "set -e" in force inside the test.
	set +e
	( set -e; "test_$name" )
	rc=$?
	set -e
	if [[ $rc -eq 0 ]]; then
		results+=("PASS $name")
	else
		results+=("FAIL $name")
		failed=1
	fi
done

echo
echo "=== summary"
printf '%s\n' "${results[@]}"
[[ $failed -eq 0 ]]
