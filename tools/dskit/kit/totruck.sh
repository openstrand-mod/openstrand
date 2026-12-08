#!/bin/bash
# From the fresh ep3-28h start (terminal), walk s0 to the garage truck's "Use Vehicle" spot and get in. totruck.sh TAG
. "$(dirname "$(readlink -f "$0")")/kitenv.sh"
D="python3 -B $T/ds.py 0 $1"
$D keys focus wait:1500 >/dev/null
$D keys tap:7C wait:300 look:-900:0 wait:800 look:-900:0 wait:800 hold:W:1500 wait:500 look:-400:0 wait:300 hold:W:1200 wait:600 hold:A:1500 wait:600 hold:W:1300 wait:800 look:-500:0 wait:300 hold:W:1400 wait:800 hold:W:1300 wait:700 look:350:0 wait:300 hold:W:1300 wait:800 hold:A:1500 wait:500 hold:W:1300 wait:700 hold:W:600 wait:700 tap:F:250 wait:6000 >/dev/null
$D log 60 | grep "RIDE local" | tail -1
