#!/usr/bin/env bash
# Copy the controller to the running QNX target and run it.
set -euo pipefail
cd "$(dirname "$0")/.."
[ -n "${QNX_HOST:-}" ] || source ~/qnx800/qnxsdp-env.sh > /dev/null
IP="${QNX_IP:-$(cd ~/qnxvm && mkqnximage --getip)}"
scp build/qnx/qnx/controller/edgepilot_controller "root@${IP}:/tmp/"
ssh "root@${IP}" /tmp/edgepilot_controller
