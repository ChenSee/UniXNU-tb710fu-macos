#!/bin/bash
# Pass the macOS charge limit (System Settings > Battery) to the TB710FU charger driver.
# launchd runs this at boot and whenever powerd saves its charging policy. It only undoes a limit it set
# itself, so the boot argument tb710fu-charge-limit stays in force until a limit is chosen in macOS.
# usage: tb710fu-charge-limit.sh [--print]   (--print reads a battlimit listing from stdin and applies nothing)
set -euo pipefail
export LC_ALL=C
oid=kern.tb710fu_charge_limit; mark=/var/db/tb710fu-charge-limit
# The lowest active manual limit; "none" when there is none; nothing when the text is not understood.
parse() {
  tr '\n' ' ' | awk '
    /No battery level limits set/ { print "none"; exit }
    !/Battery level limits:/ { exit }
    { n = split($0, row, "}"); best = 0
      for (i = 1; i <= n; i++) {
        if (row[i] !~ /chargeSocLimitReason = "?manualChargeLimit"?;/ || row[i] !~ /Terminated = 0;/) continue
        if (!match(row[i], /chargeSocLimitSoc = [0-9]+;/)) exit
        v = substr(row[i], RSTART + 20, RLENGTH - 21) + 0
        if (v < 1 || v > 100) exit
        if (!best || v < best) best = v
      }
      print best ? best : "none" }'
}
if [ "${1:-}" = --print ]; then parse; exit; fi
sysctl -n "$oid" >/dev/null 2>&1 || { echo "this kernel has no charge limit"; exit 0; }
want=$(/usr/bin/pmset -g battlimit | parse)
case "$want" in
  '') echo "cannot read the macOS charge limit; nothing changed" >&2; exit 1 ;;
  none|100) [ -e "$mark" ] || exit 0; want=0 ;;
  *) [ "$want" -ge 50 ] || want=50 ;;       # the driver accepts 50..99
esac
if [ "$(sysctl -n "$oid")" != "$want" ]; then sysctl "$oid=$want"; fi
if [ "$want" = 0 ]; then rm -f "$mark"; else touch "$mark"; fi
