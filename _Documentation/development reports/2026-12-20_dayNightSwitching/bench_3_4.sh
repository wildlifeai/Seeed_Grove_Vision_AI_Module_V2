#!/bin/bash
# Bench test for day/night switching steps 3 and 4 (CLAUDE_bench_steps_3_4.md).
# Needs console.py running for the AI processor on TCP 4004. Run from WSL.
cd /mnt/d/Development/wildlife.ai/Seeed_Grove_Vision_AI_Module_V2
S="python.exe _Tools/console_send.py --tcp 4004"
mark() { $S --mark "bench34 $*" >/dev/null; echo "######## $*"; }
cmd()  { $S "$1" --until "${2:-Set OpParam|Error|Forcing|Active slot|OpParam}" --timeout "${3:-6}"; }
waitfor() { $S --wait "$1" --timeout "$2" >/dev/null || { mark "FAILED waiting for: $1"; exit 1; }; }
load() {
    OUT=$($S "firmware $1" --until "updated OK|firmware: .*fail|Error|not found" --timeout 240); echo "$OUT" | tail -3
    echo "$OUT" | grep -q "updated OK" || { mark "FAILED: firmware $1"; exit 1; }
}

mark "S1: PRESS RESET NOW"
waitfor "Starting CLI Task" 900
cmd "setop 24 1"; cmd "dpd"
waitfor "Will wake to re-evaluate|No RTC wake|Will wake at" 30

mark "S2: waiting up to 90 s for the timed light-check wake"
waitfor "Starting CLI Task" 120
waitfor "AE light check|Entering DPD" 30
load H6C23E19.IMG; cmd "reset"; cmd "dpd"

mark "S3: same camera in both slots"
waitfor "Starting CLI Task" 120
cmd "slots"; cmd "setop 25 0"; cmd "setop 26 0"; cmd "setop 26 1"; cmd "getop 25"
cmd "setop 7 10"; cmd "dpd"

mark "S4: timelapse wake, expecting no light check"
waitfor "Starting CLI Task" 60
waitfor "Captured|Entering DPD" 30
cmd "setop 7 0"; cmd "dpd"
waitfor "No RTC wake|Will wake" 30

mark "S5: PRESS RESET NOW"
waitfor "Starting CLI Task" 900
load R6C23E18.IMG; cmd "reset"; cmd "dpd"

mark "S6: RP3 image, IR-only capture flash, always on"
waitfor "Starting CLI Task" 120
cmd "slots"; cmd "setop 26 0"; cmd "setop 13 2"; cmd "setop 34 2"; cmd "setop 7 10"; cmd "dpd"

mark "S7: capture with op 13 = 2 (IR only)"
waitfor "Starting CLI Task" 60
waitfor "Captured|Entering DPD" 30
cmd "setop 13 3"; cmd "dpd"

mark "S8: capture with op 13 = 3 (both LEDs)"
waitfor "Starting CLI Task" 60
waitfor "Captured|Entering DPD" 30
for s in "setop 7 0" "setop 13 0" "setop 24 0" "setop 25 0" "setop 26 0" "setop 34 0"; do cmd "$s"; done
cmd "dpd"
mark "done"
