#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Leo Becker
# adapted for Lampe by Leo Becker, 2026 (from Stacato's tools/dev/gui_capture.sh)
#
# Ask a running Lampe app for a GUI capture: a PNG of the main window (or of one ImGui window) and a text dump of the
# layout with automatic checks, optionally after scripted input (-i, -s). The app must have been started with
# LAMPE_GUI_CAPTURE_DIR set to the same directory; LAMPE_GUI_INPUT=1 and a guard set by the app
# (Lampe::Capture::setInputGuard) for input; LAMPE_GUI_BACKGROUND=1 to stay behind the active application (see
# docs/GUI_CAPTURE.md):
#
#   LAMPE_GUI_CAPTURE_DIR=/tmp/lampe-gui LAMPE_GUI_BACKGROUND=1 Build/lampe_demo &
#
# Usage: tools/gui_capture.sh [options] [window name]
#   -f          focus the window first (selects its dock tab), then capture
#   -n          native framebuffer pixels (Retina 2x) instead of ImGui points
#   -o          outline the reported items in the PNG (magenta; red = named by a check)
#   -c          also list items scrolled out of view
#   -w          dump the window list only (no items)
#   -p          no PNG (dump only)
#   -d          no dump (PNG only)
#   -i step     scripted input, run before the capture (repeatable, in order); needs LAMPE_GUI_INPUT=1 and the guard
#   -s file     scripted input, one step per line (# comments)
#   -t seconds  how long to wait for the app (default 10, 30 with input)
# Steps (targets: "label" [window] dx,dy | [window] x,y | x,y, in points, as in the dump; see GUI_CAPTURE.md):
#   move T, hover T, click [T], rclick [T], dclick [T], down [left|right|middle], up [..], drag T, rdrag T,
#   wheel dy [dx], key chord (ctrl+z, Delete), keydown chord, keyup chord, text chars, wait frames, snap name,
#   expect "text" (drawn within 30 frames, else FAILED); the reply ends with result=pass | ... FAILED | script stopped
# Prints the app's reply (the paths of capture.png and layout.txt). Exit 1 if the app did not answer.
set -euo pipefail

dir="${LAMPE_GUI_CAPTURE_DIR:-/tmp/lampe-gui}"
focus=0; native=0; outline=0; clipped=0; dump=full; png=1; timeout=""
steps=()
while getopts "fnocwpdt:i:s:" opt; do
	case "$opt" in
		f) focus=1 ;;
		n) native=1 ;;
		o) outline=1 ;;
		c) clipped=1 ;;
		w) dump=windows ;;
		p) png=0 ;;
		d) dump=none ;;
		t) timeout="$OPTARG" ;;
		i) steps+=("$OPTARG") ;;
		s) while IFS= read -r line || [ -n "$line" ]; do
			line="${line#"${line%%[![:space:]]*}"}"
			[ -z "$line" ] || [ "${line:0:1}" = "#" ] || steps+=("$line")
		   done < "$OPTARG" ;;
		*) sed -n '6,29p' "$0"; exit 2 ;;
	esac
done
shift $((OPTIND - 1))
window="${*:-}"
[ -n "$timeout" ] || { [ ${#steps[@]} -gt 0 ] && timeout=30 || timeout=10; }

mkdir -p "$dir"
seq=$(( $(date +%s) % 1000000 ))
rm -f "$dir/done"
{
	echo "seq=$seq"
	[ -n "$window" ] && echo "window=$window"
	echo "focus=$focus"
	echo "png=$png"
	echo "dump=$dump"
	[ "$native" = 1 ] && echo "pixels=native"
	echo "outline=$outline"
	echo "clipped=$clipped"
	for s in ${steps[@]+"${steps[@]}"}; do echo "step=$s"; done
} > "$dir/request.tmp"
mv "$dir/request.tmp" "$dir/request"

deadline=$(( $(date +%s) + timeout ))
while [ "$(date +%s)" -le "$deadline" ]; do
	if [ -f "$dir/done" ] && grep -q "^seq=$seq\$" "$dir/done"; then
		cat "$dir/done"
		exit 0
	fi
	perl -e 'select(undef, undef, undef, 0.1)'
done
rm -f "$dir/request"
echo "no answer from the app in ${timeout} s: is it running with LAMPE_GUI_CAPTURE_DIR=$dir ?" >&2
exit 1
