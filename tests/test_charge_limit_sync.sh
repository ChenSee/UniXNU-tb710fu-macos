#!/bin/bash
# Host test of the battlimit parser in tools/tb710fu-charge-limit.sh.
set -euo pipefail
t="$(dirname "$0")/../tools/tb710fu-charge-limit.sh"
row() { printf '    {\n        Terminated = %s;\n        chargeSocLimitOwner = 123;\n        chargeSocLimitReason = %s;\n        chargeSocLimitSoc = %s;\n    }' "$1" "$2" "$3"; }
check() { local got; got=$(bash "$t" --print); [ "$got" = "$2" ] || { echo "FAIL $1: got '$got', want '$2'"; exit 1; }; }
wrap() { printf 'Battery level limits:\n(\n%s\n)\n' "$1"; }
echo 'No battery level limits set' | check none none
wrap "$(row 0 manualChargeLimit 85)" | check manual 85
wrap "$(row 0 '"manualChargeLimit"' 80)" | check quoted 80
wrap "$(row 0 optimizedBatteryCharging 80)" | check other none
wrap "$(row 1 manualChargeLimit 80)" | check terminated none
wrap "$(row 0 optimizedBatteryCharging 70),
$(row 0 manualChargeLimit 90)" | check two 90
echo 'Usage: pmset' | check unknown ''
: | check empty ''
wrap "$(row 0 manualChargeLimit 101)" | check range ''
echo "charge limit parser: 9 checks passed"
