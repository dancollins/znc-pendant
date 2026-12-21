#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")/../.." && pwd)"
port="${1:-/dev/ttyUSB0}"
sim="${here}/host/sim"
podman build -q -t znc-linuxcnc-sim -f "${sim}/Containerfile" "${sim}" >/dev/null
podman rm -f znc-linuxcnc >/dev/null 2>&1 || true
config=()
if [ -n "${ZNC_CONFIG:-}" ]; then
    config=(-v "$(cd "${ZNC_CONFIG}" && pwd):/config:ro")
fi
exec podman run --rm -t --name znc-linuxcnc \
    --device "${port}:/dev/ttyUSB0" --group-add keep-groups \
    --security-opt label=disable \
    -v "${here}:/work:ro" "${config[@]}" \
    znc-linuxcnc-sim /work/host/sim/start.sh
