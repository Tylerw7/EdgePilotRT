#!/usr/bin/env bash
# Forward UDP traffic arriving at this VM's public interface to the QNX target.
# Run on the Ubuntu VM AFTER the QNX target has booted.
# The rules are not persistent: re-run after every VM restart.
set -euo pipefail
PORT="${PORT:-5600}"

[ -n "${QNX_HOST:-}" ] || source ~/qnx800/qnxsdp-env.sh > /dev/null
QNX_IP="${QNX_IP:-$(cd ~/qnxvm && mkqnximage --getip)}"
EXT_IF="$(ip route show default | awk '{print $5; exit}')"

if [ -z "$QNX_IP" ]; then
  echo "QNX target not found. Is it running?" >&2
  exit 1
fi

# Our rules live in their own chains, so re-running replaces them cleanly
# without touching anything else (including libvirt's own rules).
sudo iptables -t nat -N EDGEPILOT 2>/dev/null || true
sudo iptables -t nat -F EDGEPILOT
sudo iptables -t nat -C PREROUTING -i "$EXT_IF" -j EDGEPILOT 2>/dev/null \
  || sudo iptables -t nat -I PREROUTING -i "$EXT_IF" -j EDGEPILOT
sudo iptables -t nat -A EDGEPILOT -p udp --dport "$PORT" -j DNAT --to-destination "$QNX_IP:$PORT"

sudo iptables -N EDGEPILOT 2>/dev/null || true
sudo iptables -F EDGEPILOT
sudo iptables -C FORWARD -j EDGEPILOT 2>/dev/null || sudo iptables -I FORWARD -j EDGEPILOT
sudo iptables -A EDGEPILOT -i "$EXT_IF" -p udp -d "$QNX_IP" --dport "$PORT" -j ACCEPT

sudo sysctl -q -w net.ipv4.ip_forward=1
echo "Forwarding UDP $PORT arriving on $EXT_IF -> QNX $QNX_IP:$PORT"
