#!/bin/bash
#
# Project: HAT-trie NG
# Version: 1.0
# File:    quiet.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

# Reversible "quiet box" mode for benchmarking.
#   sudo ./quiet.sh on       text mode (multi-user.target), all timers and the noisy services below stopped
#   sudo ./quiet.sh off      restore the previous target, restart exactly what "on" stopped
#   sudo ./quiet.sh status
#
# "on" can be run from a terminal inside GNOME: it hands the work to a detached systemd unit, prints a message,
# and ~3 seconds later the desktop goes away and a text login prompt appears (if the screen is blank, press Ctrl+Alt+F3).
# Log in there, run your benchmark, then run "sudo ./quiet.sh off" to bring GNOME back. Unsaved work in GNOME is lost.
#
# Nothing is disabled or masked and the default boot target is not changed, so a hard reboot also undoes everything.
# What "on" stopped is recorded in /run (tmpfs), which is wiped on reboot.
set -u

STATE=/run/quiet-bench.state

# Services (and the sockets/paths that would restart them) to stop. Only units that are active right now are touched,
# so names that do not exist on this machine are skipped silently. Edit freely.
NOISY=(
    snapd.service snapd.socket snapd.seeded.service
    unattended-upgrades.service packagekit.service
    cups.service cups.socket cups.path cups-browsed.service
    avahi-daemon.service avahi-daemon.socket
    bluetooth.service ModemManager.service
    fwupd.service irqbalance.service
    cron.service rsyslog.service
    udisks2.service accounts-daemon.service power-profiles-daemon.service
    docker.service docker.socket containerd.service
    multipathd.service
    whoopsie.service apport.service
)
# Deliberately NOT stopped: sshd, NetworkManager / systemd-networkd, systemd-resolved, dbus, udev, journald.

[ "$(id -u)" -eq 0 ] || { echo "run as root: sudo $0 on|off|status" >&2; exit 2; }

case ${1:-} in
on)
    [ -e "$STATE" ] && { echo "already on (state in $STATE); run '$0 off' first" >&2; exit 1; }
    self=$(readlink -f "$0")
    # IgnoreOnIsolate=yes lets this unit survive "systemctl isolate" so we can stop things AFTER isolating.
    systemd-run --unit=quiet-bench-on --no-block --collect -p IgnoreOnIsolate=yes "$self" _do_on || exit 1
    echo "Going to text mode in ~3 s: the desktop will close. Log in on the text console (Ctrl+Alt+F3 if blank)."
    echo "When done: sudo $0 off   (or just reboot)"
    ;;
_do_on)           # internal: runs as a detached transient unit so it survives the desktop going away
    sleep 3
    if systemctl is-active --quiet graphical.target; then target=graphical.target; else target=$(systemctl get-default); fi
    echo "target $target" > "$STATE"

    # 1. Drop to text mode FIRST: isolate (re)starts everything wanted by multi-user.target,
    #    so any stopping done before it would be undone. This unit has IgnoreOnIsolate=yes so it survives.
    systemctl isolate multi-user.target

    # 2. stop every active timer (stops scheduling only; anything already running is untouched)
    while read -r unit; do
        [ -n "$unit" ] || continue
        echo "timer $unit" >> "$STATE"; systemctl stop "$unit"
    done < <(systemctl list-units --type=timer --state=active --no-legend --plain | awk '{print $1}')

    # 3. stop sockets/paths first (so nothing re-activates the services), then the services
    for pass in '\.(socket|path)$' '\.service$'; do
        for unit in "${NOISY[@]}"; do
            [[ $unit =~ $pass ]] || continue
            systemctl is-active --quiet "$unit" || continue
            echo "unit $unit" >> "$STATE"; systemctl stop "$unit"
        done
    done

    # 4. Temporarily set every CPU frequency policy to the performance governor.
    # Save the original value first so "off" can restore it.
    for f in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor; do
        [ -r "$f" ] || continue
        policy=${f%/scaling_governor}
        policy=${policy##*/}
        old=$(cat "$f") || continue

        echo "governor $policy $old" >> "$STATE"
        if ! printf '%s\n' performance > "$f"; then
            echo "WARNING: failed to set $policy governor to performance" >&2
        fi
    done
    ;;
off)
    [ -r "$STATE" ] || { echo "not on (no $STATE); nothing to restore" >&2; exit 1; }
    target=$(awk '$1 == "target" {print $2}' "$STATE")
    systemctl isolate "${target:-graphical.target}"
    awk '$1 == "unit"  {print $2}' "$STATE" | while read -r u; do systemctl start "$u"; done
    awk '$1 == "timer" {print $2}' "$STATE" | while read -r u; do systemctl start "$u"; done

    # Restore the CPU governors recorded when quiet mode was enabled.
    awk '$1 == "governor" {print $2, $3}' "$STATE" |
    while read -r policy governor; do
        f="/sys/devices/system/cpu/cpufreq/$policy/scaling_governor"
        [ -w "$f" ] || continue
        printf '%s\n' "$governor" > "$f" ||
            echo "WARNING: failed to restore $policy governor" >&2
    done

    rm -f "$STATE"
    echo "restored: target ${target:-graphical.target}, stopped services and timers restarted"
    ;;
status)
    if [ -r "$STATE" ]; then echo "quiet mode: ON"; cat "$STATE"; else echo "quiet mode: off"; fi
    echo; echo "running services still up:"
    systemctl list-units --type=service --state=running --no-legend --plain | awk '{print "  " $1}'
    ;;
*)
    echo "usage: sudo $0 on|off|status" >&2; exit 2 ;;
esac
