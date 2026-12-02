#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Leo Becker
#
# lampe_capture (D-258 point 7): starts lampe_demo without a frame limit, with the GUI capture on and the window
# behind the active application, sends one capture request for the widget page ("Lampe Widgets", focused first),
# waits for the answer with a timeout, stops the demo by its process id, and checks that the PNG and the dump exist
# and that the dump reports no layout problem on that page (every count of its CHECKS line 0). ImGui's and ImPlot's
# demo windows are not checked. Runs in a fresh temporary folder, so no imgui.ini of an earlier run changes the
# layout; the folder is removed on success and kept (its path printed) on failure.
#
# Usage: tests/capture_check.sh <lampe_demo> <tools/gui_capture.sh>
# Exit: 0 pass, 1 fail, 77 no display (ctest's skip code, as lampe_smoke).

set -u

demo="$1"
capture="$2"
timeout=20
window="Lampe Widgets"

work=$(mktemp -d "${TMPDIR:-/tmp}/lampe_capture.XXXXXX")
captureDir="$work/capture"

fail(){
	echo "lampe_capture: FAIL: $*"
	echo "lampe_capture: outputs kept in $work"
	exit 1
}

# The demo gets no argument: on macOS an argument without a leading '-' would reach onOpenFile as a launch file.
# LAMPE_GUI_INPUT is not set: this test only looks.
( cd "$work" && unset LAMPE_GUI_INPUT && LAMPE_GUI_CAPTURE_DIR="$captureDir" LAMPE_GUI_BACKGROUND=1 \
	exec "$demo" > "$work/demo.log" 2>&1 ) &
pid=$!
trap 'kill "$pid" 2>/dev/null' EXIT

reply=$(LAMPE_GUI_CAPTURE_DIR="$captureDir" bash "$capture" -f -t "$timeout" "$window" 2>&1)
answered=$?

if [ "$answered" -ne 0 ]; then
	if ! kill -0 "$pid" 2>/dev/null; then
		wait "$pid"; code=$?
		if [ "$code" -eq 77 ]; then
			echo "lampe_capture: no display: skipped"
			rm -rf "$work"
			exit 77
		fi
		cat "$work/demo.log"
		fail "the demo ended with exit code $code before answering"
	fi
	cat "$work/demo.log"
	fail "no answer in $timeout s: $reply"
fi

# Stop the demo by its process id (never by name: another instance may be running)
kill "$pid" 2>/dev/null
wait "$pid" 2>/dev/null
trap - EXIT

echo "$reply"

echo "$reply" | grep -q "^pid=$pid " || fail "the reply is not from the demo this test started (pid $pid)"
echo "$reply" | grep -q "^note=" && fail "the capture added notes (window not found or not shown)"

png="$captureDir/capture.png"
dump="$captureDir/layout.txt"
[ -s "$png" ] || fail "no PNG at $png"
[ -s "$dump" ] || fail "no dump at $dump"
head -n 1 "$dump" | grep -q "^# Lampe GUI capture " || fail "the dump's first line is not '# Lampe GUI capture'"
grep -q "^W \"$window\" " "$dump" || fail "the dump does not show the window \"$window\""

checks=$(grep "^CHECKS " "$dump")
[ -n "$checks" ] || fail "the dump has no CHECKS line"
if [ "$checks" != "CHECKS 0 CLIP-X, 0 TEXT-CUT, 0 LABEL-CUT, 0 OVERLAP, 0 DUP-ID, 0 OFF-SCREEN" ]; then
	sed -n '/^CHECKS /,/^$/p' "$dump"
	fail "layout problems on the widget page"
fi

echo "lampe_capture: pass ($(wc -c < "$png" | tr -d ' ') byte PNG, $(wc -l < "$dump" | tr -d ' ') line dump, no layout problem)"
rm -rf "$work"
exit 0
