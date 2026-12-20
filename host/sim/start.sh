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
exec linuxcnc znc.ini
