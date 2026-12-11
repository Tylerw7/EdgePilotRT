# Running the Demo

The exact steps used to run EdgePilot RT end to end. One-time setup of the cloud
VM and QNX SDP is in [qnx-setup.md](qnx-setup.md).

**Where each command runs:**

| Label | Prompt looks like | Machine |
|---|---|---|
| **MAC** | `user@MacBook ... %` | the Mac (Webots, AI worker, bridge, dashboard, `gcloud`) |
| **VM** | `user@edgepilot-dev:~/EdgePilotRT$` | the Ubuntu VM (QNX tools, controller builds) |
| **QNX console** | QNX boot messages | the QEMU window started by `mkqnximage` |

Ports: UDP **5600** (QNX controller), **5601** (AI worker, localhost),
**5602** (dashboard, localhost).

## 1. Start the cloud side

**MAC:**
```bash
gcloud compute instances start edgepilot-dev --zone=us-west1-a
gcloud compute config-ssh                      # the VM's IP changes on every start
gcloud compute firewall-rules update edgepilot-udp-5600 \
  --source-ranges="$(curl -4 -s https://ifconfig.me)/32"   # only if your home IP changed
VM_IP=$(gcloud compute instances describe edgepilot-dev --zone=us-west1-a \
  --format='get(networkInterfaces[0].accessConfigs[0].natIP)')
```

Connect VS Code with Remote-SSH to `edgepilot-dev.us-west1-a.<project>`.

**VM, terminal 1:** update and build:
```bash
cd ~/EdgePilotRT && git pull
./scripts/build-qnx.sh
```

**VM, terminal 2:** boot the QNX target (this terminal becomes the QNX console):
```bash
source ~/qnx800/qnxsdp-env.sh && cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 --ssh-ident=$HOME/.ssh/id_ed25519.pub --run
```
Wait for `Startup complete`.

**VM, terminal 1:** forward port 5600 to QNX and start the controller:
```bash
source ~/qnx800/qnxsdp-env.sh > /dev/null
IP=$(cd ~/qnxvm && mkqnximage --getip) && echo "QNX IP: $IP"
./scripts/setup-port-forward.sh
scp build/qnx/qnx/controller/edgepilot_controller root@$IP:/tmp/
ssh -t root@$IP /tmp/edgepilot_controller --duration 1800
```
Expect four `[sched]` lines (control SCHED_FIFO 50, receive 30, transmit 25,
telemetry default), then one status line per second in `STARTUP`.

Controller options: `--rt-priority P` (0 = baseline, no real-time priorities),
`--timeout-ms MS`, `--duration S`, `--csv FILE`, `--port N`.

## 2. Start the Mac side

**MAC** (once per change): build the AI worker and the bridge:
```bash
cd ~/EdgePilotRT && git pull
export WEBOTS_HOME=/Applications/Webots.app/Contents   # or put it in ~/.zshrc
./scripts/build-host.sh
```

**Webots:** open `simulator/worlds/qnx_project.wbt`. The e-puck's `controller`
field must be `<extern>`. Press **Reset**, then **Play**.

**MAC, terminal 1:** the bridge:
```bash
/Applications/Webots.app/Contents/MacOS/webots-controller \
  ./build/host/host/webots_bridge/edgepilot_webots_bridge --qnx $VM_IP:5600
```
Expect `QNX mode=STARTUP wheels L= 0.00 R= 0.00`, with `motor msgs` rising.

**MAC, terminal 2:** the dashboard:
```bash
python3 host/dashboard/dashboard.py
```

**MAC, terminal 3:** the AI worker:
```bash
./build/host/host/ai_worker/edgepilot_ai_worker --profile normal \
  --target $VM_IP:5600 --state-port 5601 --dashboard-port 5602 --quiet
```
The robot starts driving; the dashboard turns green (NORMAL).

AI worker options: `--profile fast|normal|slow|overloaded|unavailable`, `--cpu`
(burn CPU instead of sleeping), `--duration S`, `--seed N`.

## 3. Demo scenarios

| Do this | See this |
|---|---|
| **Ctrl+C** the AI worker | Command age climbs past 150 (DEGRADED) and 250 ms (**FALLBACK**); the robot stops; the loop timing panel is unchanged |
| Restart the worker (normal) | RECOVERY (half speed), then NORMAL |
| Restart with `--profile overloaded` | AI time 150–300 ms; the controller goes to FALLBACK and stays stopped |
| Switch back to `--profile normal` | Recovers to NORMAL |

## 4. Benchmarks (optional)

**VM:** with the AI worker running from the Mac:
```bash
./benchmarks/scripts/run-controller-benchmark.sh
python3 benchmarks/scripts/summarize.py "$(ls -d benchmarks/results/*/ | tail -1)"
```
Platform probe: `ssh root@$IP /tmp/rt_probe [--fifo 50] --seconds 10`, with
`/tmp/cpu_hog` for load (see `benchmark-results.md`).

## 5. Shut down (stops the charges)

1. QNX console: **Ctrl+A**, then **X**.
2. **MAC:** `gcloud compute instances stop edgepilot-dev --zone=us-west1-a`
   (check: `gcloud compute instances list` shows `TERMINATED`).
3. Quit Webots.

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `mkqnximage --getip` prints nothing | QNX isn't running (boot it), or `net-tools` is missing (`sudo apt install net-tools`) |
| `ssh: Could not resolve hostname :` | `$IP` is empty; see above |
| Controller stays in STARTUP, `rx ok=0` | Port forwarding not set up (`setup-port-forward.sh`), firewall source IP outdated, or wrong `VM_IP` |
| `gcloud` "insufficient authentication scopes" | You ran `gcloud` on the VM; run it on the Mac |
| `qnx800/qnxsdp-env.sh: No such file` | You ran a VM command on the Mac |
| Bridge: `Library not loaded: @rpath/...libCppController.dylib` | Rebuild after `git pull` (the bridge rpath must point at `/Applications/Webots.app`) |
| Bridge shows `[waiting for QNX]` | Controller not running, or UDP 5600 is not reaching QNX |
| Bridge shows `[LINK LOST: stopped locally]` | No motor commands for 500 ms: network or controller stopped |
| `git push` rejected | The other machine pushed first: `git pull --rebase && git push` |
| Dashboard says "no telemetry from QNX" | Bridge not running, or the controller is an old build without telemetry |
