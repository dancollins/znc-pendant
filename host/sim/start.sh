#!/usr/bin/env bash
set -euo pipefail
src=/usr/share/doc/linuxcnc/examples/sample-configs/sim
rm -rf /tmp/sim
cp -r "$src" /tmp/sim
cd /tmp/sim/axis
sed -e 's|^DISPLAY = axis|DISPLAY = /work/host/sim/headless|' \
    -e 's|^HALFILE = axis_manualtoolchange.hal|HALFILE = /work/host/sim/toolchange.hal|' \
    -e 's|^PROGRAM_PREFIX = .*|PROGRAM_PREFIX = /work/host/sim|' \
    axis_mm.ini > znc.ini
sed -i '/^HALFILE = cooling.hal/a HALFILE = /work/host/hal/znc-pendant.hal' znc.ini
remap='SUBROUTINE_PATH = /work/host/sim\nREMAP = M6 modalgroup=6 ngc=znc_toolchange'
sed -i "/^\[RS274NGC\]/a ${remap}" znc.ini
echo 'T99 P99 Z50 D2 ;touch probe' >> sim_mm.tbl
if [ -d /config/subroutines ]; then
    ini="$(grep -l '^\[PROBE\]' /config/*.ini | head -n 1)"
    sed -i 's|^SUBROUTINE_PATH = /work/host/sim$|&:/config/subroutines|' znc.ini
    sed -i '/^\[RS274NGC\]/a FEATURES = 30\nON_ABORT_COMMAND = O <on_abort> call' znc.ini
    probe_hal='HALFILE = /work/host/sim/probe.hal'
    sed -i "/^HALFILE = \/work\/host\/hal\/znc-pendant.hal/a ${probe_hal}" znc.ini
    sed -n '/^\[PROBE\]/,/^\[/{/^\[PROBE\]/p;/^[A-Z_0-9]* *=/p}' "${ini}" >> znc.ini
fi
printf '\n[ZNC_PENDANT]\nPORT = /dev/ttyUSB0\n' >> znc.ini
exec linuxcnc znc.ini
