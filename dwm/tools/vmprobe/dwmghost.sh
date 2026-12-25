#!/bin/bash
# The scripted hang session of layer 7: dwmghost.sh <tag> <host output dir>. Run once on each whole stack (../../../tools/win10/win7stack.cmd), then
# diff <tag>.txt and look at the screenshots. dwmghost.exe must be in C:\dwm_test. Each step waits past the 5 seconds that make a thread hung.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2
T='C:\dwm_test\dwmghost.exe'
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$T" "$@"; }
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive "$T" "$@"; }
g 'del C:\dwm_test\ghost.txt'

ui count

echo "$TAG: hang and recover"
bg hang recover 13000
sleep 8; ui click recover; sleep 2; ui list; shot "$OUT/$TAG-1-ghost.png"
sleep 2; ui key; sleep 1; ui list
sleep 7; ui list; shot "$OUT/$TAG-1-recovered.png"
sleep 5; ui count

echo "$TAG: frost on a click, WER dialog on close"
bg hang closing 40000
sleep 8; ui click closing; sleep 2; ui list
ui close closing; sleep 8; ui list; shot "$OUT/$TAG-2-wer.png"
ui press Wait; sleep 3; ui list
sleep 2; ui close closing; sleep 6; ui list
ui press Close; sleep 6; ui list; shot "$OUT/$TAG-2-closed.png"
sleep 3; ui count

echo "$TAG: siblings"
bg hang sib 30000 1
sleep 8; ui click sib; sleep 2; ui list
ui close sib; sleep 8; ui list; shot "$OUT/$TAG-3-siblings.png"
ui press Wait; sleep 3; ui list
sleep 20; ui list; ui count

echo "$TAG: an owned window"
bg hang own 20000 2
sleep 8; ui click 'own owned'; sleep 2; ui list; shot "$OUT/$TAG-4-owned.png"
sleep 16; ui list; ui count

echo "$TAG: crash"
bg crash crash 3000
sleep 12; ui list; shot "$OUT/$TAG-5-crash.png"
ui press Close; sleep 6; ui list; ui count

echo "$TAG: a second desktop"
ui desktop dwmghostdesk 12000
sleep 2; ui count

get 'C:\dwm_test\ghost.txt' "$OUT/$TAG.txt"
echo "$TAG: done"
