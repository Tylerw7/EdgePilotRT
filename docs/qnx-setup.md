# QNX Development Setup (one-time)

Status: **Verified 2026-11-26** — a C++ program built with QNX SDP 8.0 ran on a QNX 8.0 QEMU target.

## Environment

| Item | Value |
|---|---|
| Developer machine | Apple Silicon MacBook Pro (macOS) |
| Dev host | Google Cloud VM `edgepilot-dev`, zone us-west1 |
| Machine type | n2-standard-4 (Intel), nested virtualization enabled |
| Disk | 50 GB balanced persistent disk |
| Host OS | Ubuntu 24.04.5 LTS (x86_64) |
| VM user | `tylerwettach` (connect from the Mac with `gcloud compute ssh`) |
| QNX license | QNX Everywhere (non-commercial) |
| QNX Software Center | 2.0.4 |
| QNX SDP | 8.0, installed at `~/qnx800` |
| QNX target | QNX 8.0.0 x86_64, QEMU image built with `mkqnximage` in `~/qnxvm` |
| Target IP | 192.168.122.x on the VM's libvirt network; can change between boots, so always use `mkqnximage --getip` |

Why a cloud VM: QNX SDP 8.0 does not support macOS or ARM hosts, and VirtualBox on Apple Silicon only runs ARM guests.

## One-time setup

### 1. Turn on nested virtualization (run in Cloud Shell, not on the VM)
```bash
ZONE=$(gcloud compute instances list --filter="name=edgepilot-dev" --format="value(zone.basename())")
gcloud compute instances stop edgepilot-dev --zone=$ZONE
gcloud compute instances set-machine-type edgepilot-dev --zone=$ZONE --machine-type=n2-standard-4
gcloud compute instances export edgepilot-dev --zone=$ZONE --destination=vm.yaml
# add under advancedMachineFeatures:  enableNestedVirtualization: true
gcloud compute instances update-from-file edgepilot-dev --zone=$ZONE \
  --source=vm.yaml --most-disruptive-allowed-action=RESTART
gcloud compute instances start edgepilot-dev --zone=$ZONE
```
Check on the VM: `grep -cw vmx /proc/cpuinfo` should print a number greater than 0.

### 2. Install the VM's packages
```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y qemu-system-x86 qemu-utils qemu-kvm libvirt-daemon-system \
  libvirt-clients bridge-utils build-essential cmake git xauth libgtk-3-0t64 net-tools
sudo usermod -aG kvm,libvirt $USER   # log out and back in afterward
```
`net-tools` provides `arp`, which `mkqnximage --getip` needs.

### 3. Set up the Mac
```bash
brew install --cask google-cloud-sdk xquartz   # log out of macOS and back in afterward
gcloud init
gcloud compute config-ssh
```

### 4. Install QNX (needs the graphical window, so use X forwarding)
```bash
# Mac:
open -a XQuartz && export DISPLAY=:0
gcloud compute scp ~/Downloads/qnx-setup-*.run edgepilot-dev:~ --zone=<zone>
gcloud compute ssh edgepilot-dev --zone=<zone> -- -Y
# VM:
chmod +x ~/qnx-setup-*.run && ~/qnx-setup-*.run
~/qnx/qnxsoftwarecenter/qnxsoftwarecenter &
```
In Software Center: sign in, deploy the license, then Add Installation → QNX SDP 8.0 → `~/qnx800`.

### 5. Set up the QNX target with root SSH
```bash
[ -f ~/.ssh/id_ed25519 ] || ssh-keygen -t ed25519 -N "" -f ~/.ssh/id_ed25519
```
Boot with `--ssh-ident=$HOME/.ssh/id_ed25519.pub` so `root` can log in with that key.

### 6. Open UDP 5600 from your Mac only (run on the Mac)
```bash
MYIP=$(curl -4 -s https://ifconfig.me)
gcloud compute instances add-tags edgepilot-dev --zone=us-west1-a --tags=edgepilot-qnx
gcloud compute firewall-rules create edgepilot-udp-5600 \
  --network=default --direction=INGRESS --action=ALLOW \
  --rules=udp:5600 --source-ranges="$MYIP/32" --target-tags=edgepilot-qnx
```
Inside the VM, `scripts/setup-port-forward.sh` forwards that port to the QNX
target (re-run it after every VM or QNX restart).

### 7. Webots on the Mac
Homebrew's `webots` cask is disabled (it fails macOS Gatekeeper), so download
the macOS `.dmg` from cyberbotics.com, drag Webots to Applications, then allow
it once in **System Settings → Privacy & Security → Open Anyway**. Set
`export WEBOTS_HOME=/Applications/Webots.app/Contents` (note `Contents`).

## Every session (the short version; full guide in running-the-demo.md)

**Terminal 1 (VM): boot the QNX target**
```bash
source ~/qnx800/qnxsdp-env.sh
cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 --ssh-ident=$HOME/.ssh/id_ed25519.pub --run
```
Use `--clean` only when you want to rebuild the image. To exit QEMU, press Ctrl+A, then X.

**Terminal 2 (VM): build and run**
```bash
source ~/qnx800/qnxsdp-env.sh
cd ~/qnxvm && IP=$(mkqnximage --getip)
q++ -Vgcc_ntox86_64 hello.cpp -o hello
scp hello root@$IP:/tmp/ && ssh root@$IP /tmp/hello
```

**When you're done:** stop the VM so it doesn't keep costing money:
`gcloud compute instances stop edgepilot-dev --zone=<zone>`

## Verification log (2026-11-26)

```
$ q++ -Vgcc_ntox86_64 hello.cpp -o hello
$ file hello
hello: ELF 64-bit LSB pie executable, x86-64, version 1 (SYSV), dynamically linked,
interpreter /usr/lib/ldqnx-64.so.2, ... with debug_info, not stripped

Target boot:
QNX noname 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64

$ ssh root@192.168.122.143 /tmp/hello
Hello from QNX
```

## Known gotchas
- Running `gcloud` commands **inside** the VM fails with "insufficient authentication scopes". Use Cloud Shell or the Mac instead.
- The console's browser SSH button logs you in as `t4wettach`, a different user from `tylerwettach`. Do all project work as `tylerwettach`.
- `No matching fbConfigs` and `glx` warnings from Software Center over X forwarding are harmless.
- Don't upgrade to Ubuntu 26.04. QNX SDP 8.0 supports 22.04 and 24.04.
- Console-created VMs default to an `e2` machine type, which has no nested virtualization; use an Intel type such as `n2-standard-4`.
- The QNX target only allows root SSH with a key (`--ssh-ident`).