#!/bin/bash
# Install the background services this port needs, from the unpacked tb710fu-services artifact.
#   com.tb710fu.power-mode    applies the System Settings energy mode to the kernel's CPU/GPU governor
#   com.tb710fu.charge-limit  passes the System Settings charge limit to the charger driver
#   org.unixnu.audiomxd-guard stops audiomxd when it spins at the login screen
# usage: sudo ./install-services.sh            remove: sudo ./install-services.sh --remove
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "run with sudo" >&2; exit 1; }
cd "$(dirname "$0")"; D=/Library/LaunchDaemons; L="com.tb710fu.power-mode com.tb710fu.charge-limit org.unixnu.audiomxd-guard"
for l in $L; do
  if launchctl print "system/$l" >/dev/null 2>&1; then
    launchctl bootout "system/$l" || echo "$l: still running, the change applies after a restart"
  fi
done
if [ "${1:-}" = --remove ]; then
  for l in $L; do rm -f "$D/$l.plist"; done
  rm -f /usr/local/bin/tb710fu-power-mode /usr/local/libexec/tb710fu-audiomxd-guard.sh /usr/local/libexec/tb710fu-charge-limit.sh
  rm -f /var/db/tb710fu-charge-limit; echo removed; exit 0
fi
shasum -a 256 -c SHA256SUMS
mkdir -p /usr/local/bin /usr/local/libexec
install -o root -g wheel -m 755 tb710fu-power-mode /usr/local/bin/
install -o root -g wheel -m 755 tb710fu-audiomxd-guard.sh tb710fu-charge-limit.sh /usr/local/libexec/
for l in $L; do
  install -o root -g wheel -m 644 "$l.plist" "$D/"
  launchctl print "system/$l" >/dev/null 2>&1 || launchctl bootstrap system "$D/$l.plist"
done
sleep 2
for l in $L; do launchctl print "system/$l" | grep -E "^[[:space:]]*(state|last exit code) =" | sed "s/^[[:space:]]*/$l: /"; done
if sysctl kern.tb710fu_power_mode; then /usr/local/bin/tb710fu-power-mode --status || true
else echo "this kernel has no energy mode control; the service starts working with the next kernel"; fi
