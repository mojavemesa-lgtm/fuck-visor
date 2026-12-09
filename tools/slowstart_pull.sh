#!/bin/bash
# slowstart_pull.sh [--all] - copy the goggles' slow-start log to logs/slowstart-goggles.log (kept: never overwritten by a shorter file)
# and print the one-line summary (tools/slowstart_summary.py). --all also lists each slow/give-up/unsure/odd line. See notes/BANDAID-slowstart.md.
T=$(dirname "$(readlink -f "$0")"); L=$T/../logs; mkdir -p "$L"
tmp=$(mktemp "$L/.pull.XXXXXX") || exit 1
if adb pull /data/local/tmp/slowstart.log "$tmp" >/dev/null 2>&1; then
  if [ ! -f "$L/slowstart-goggles.log" ] || [ "$(wc -l < "$tmp")" -ge "$(wc -l < "$L/slowstart-goggles.log")" ]; then mv "$tmp" "$L/slowstart-goggles.log"
  else echo "WARNING: goggles log is shorter than the saved copy (log cleared?). Saved as $L/slowstart-goggles.log.$(date +%s); old copy kept."; mv "$tmp" "$L/slowstart-goggles.log.$(date +%s)"; fi
else rm -f "$tmp"; echo "no slowstart.log on the goggles yet (or adb not reachable); using the saved copy if any"; fi
[ -f "$L/slowstart-goggles.log" ] && python3 -I "$T/slowstart_summary.py" ${1:+"$1"} "$L/slowstart-goggles.log" $( [ -f "$L/slowstart-pcfallback.log" ] && echo "$L/slowstart-pcfallback.log")
