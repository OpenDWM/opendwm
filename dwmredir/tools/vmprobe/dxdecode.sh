#!/bin/bash
# Decodes every screenshot of a dwmdxsession.sh run: dxdecode.sh <dir> <tag>. The origins are those dwmdx logs for each scenario
# (<tag>.txt): a top-level window's client area at 108,130, a child's at 128,150, D3D9 full screen ends maximised at 8,30. The adapter
# restart's windows move, so those shots are not decoded.
D=$1; T=$2
PY="python -I $(dirname "$0")/dxshots.py"
for api in 9 10 11; do
  for sc in plain glass move; do $PY 108 130 "$D/$T-$api-$sc-"[1-4].png | tail -1 | sed "s/^/$api $sc: /"; done
  for sc in child clip; do $PY 128 150 "$D/$T-$api-$sc-"[1-4].png | tail -1 | sed "s/^/$api $sc: /"; done
  if [ $api = 9 ]; then $PY 8 30 "$D/$T-$api-full-"[1-4].png | tail -1 | sed "s/^/$api full: /"
  else $PY 108 130 "$D/$T-$api-full-"[1-4].png | tail -1 | sed "s/^/$api full: /"; fi
done
