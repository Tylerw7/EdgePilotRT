#!/usr/bin/env python3
"""Send test AICommands to the QNX controller and show its MotorCommand replies.

Usage: send_test_commands.py <controller-ip> [port]
Wire format: docs/communication-protocol.md
"""
import socket
import struct
import sys
import time

AI_FMT = ">HBBIddBf"     # header + linear, angular, mode, confidence (29 bytes)
MOTOR_FMT = ">HBBIddB"   # header + left, right, controller mode (25 bytes)
MODES = ["STARTUP", "NORMAL", "DEGRADED", "FALLBACK", "FAULT", "RECOVERY"]


def ai_command(seq, linear, angular):
    return struct.pack(AI_FMT, 0x4550, 1, 1, seq, linear, angular, 0, 0.9)


def latest_reply(sock):
    last = None
    while True:
        try:
            data, _ = sock.recvfrom(64)
        except BlockingIOError:
            return last
        if len(data) == struct.calcsize(MOTOR_FMT):
            last = struct.unpack(MOTOR_FMT, data)


def main():
    ip = sys.argv[1]
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 5600
    target = (ip, port)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setblocking(False)

    def report(label):
        m = latest_reply(sock)
        if m:
            print(f"   {label:<24} reply: mode={MODES[m[6]]:<9} left={m[4]:6.2f} right={m[5]:6.2f} rad/s")
        else:
            print(f"   {label:<24} reply: (none)")

    print("1) 2 s of valid commands at 20 Hz")
    for seq in range(1, 41):
        sock.sendto(ai_command(seq, 0.06, 0.5), target)
        time.sleep(0.05)
    report("after valid commands")

    print("2) garbage, a duplicate and an old sequence (all should be rejected)")
    sock.sendto(b"hello", target)
    sock.sendto(ai_command(40, 0.06, 0.5), target)
    sock.sendto(ai_command(10, 0.06, 0.5), target)
    time.sleep(0.1)
    report("after bad messages")

    print("3) silence for 1 s (controller should switch to FALLBACK)")
    time.sleep(1.0)
    report("after silence")

    print("4) sender 'restart': sequence numbers start again at 1")
    for seq in range(1, 21):
        sock.sendto(ai_command(seq, 0.06, 0.0), target)
        time.sleep(0.05)
    report("after restart")


if __name__ == "__main__":
    main()
