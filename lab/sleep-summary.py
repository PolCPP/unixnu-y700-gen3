#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Summarize a single TB321FU USB console capture without emitting raw lines.

Sources: package/Display.cpp, power/Tb321fuSleep.cpp and the XNU sleep trace.
Run offline with Python 3.10+. The input may contain private information.
"""
import argparse
import json
import re
import sys
from decimal import Decimal

PREFIX = re.compile(r'^\s*(?:(\d+\.\d+)\s+)?')
DOMAIN = re.compile(r'tb321fu cpu: domain ([0-3]) ok, .*? runs (\d{1,5}) MHz')
PEAK = re.compile(r'tb321fu cpu: fast cores \d+, \d+ sensors, hottest [\d.]+ C, peak (\d{1,3}\.\d) C')
HELD = re.compile(r'tb321fu motion: held (0|90|180|270),')
WAKE = re.compile(r'\[TB321FU-SLEEP\] woke by .*? after (\d{1,10}) ms;')
PING = re.compile(r'tb321fu watchdog: ping \d+ at \d+ s, result 0\b')


def new_cycle():
    return dict(entry_max_mhz=[None] * 4, entered=False, exited=False,
                entry_delay_ms=None, sleep_ms=None, watchdog_after_exit=False)


def summarize(lines):
    result = dict(cycles=[], orientations=[], peak_c=None, alerts=[])
    cycle = None
    announced = None
    pending = []
    for line in lines:
        # lab/console.py prefixes console.log lines with the host's elapsed seconds.
        prefix = PREFIX.match(line)
        if line.startswith('before|', prefix.end()):
            continue
        for marker, name in (('panic(cpu', 'panic'), ('TB321 test: STOP', 'thermal_guard'),
                             ('DARWINBOOT: boot refused', 'refused')):
            if marker in line and name not in result['alerts']:
                result['alerts'].append(name)
        if match := PEAK.search(line):
            result['peak_c'] = max(result['peak_c'] or 0, float(match[1]))
        if match := HELD.search(line):
            angle = int(match[1])
            if angle not in result['orientations']:
                result['orientations'].append(angle)
        if '[TB321FU-SLEEP] going to sleep' in line:
            # Only a ping within this announcement can confirm its wake(s).
            pending.clear()
            announced = Decimal(prefix[1]) if prefix[1] else None
            cycle = new_cycle()
            result['cycles'].append(cycle)
        if cycle and not cycle['entered'] and (match := DOMAIN.search(line)):
            index = int(match[1])
            speeds = cycle['entry_max_mhz']
            speeds[index] = max(speeds[index] or 0, int(match[2]))
        if 'IOCPUSleepKernel enter' in line:
            if cycle is None or cycle['exited']:
                # A brief deep-sleep wake can go straight back to sleep.
                cycle = new_cycle()
                result['cycles'].append(cycle)
            elif cycle['entered']:
                result['alerts'].append('duplicate_entry')
            if prefix[1] and announced is not None:
                delay = Decimal(prefix[1]) - announced
                if delay >= 0:
                    cycle['entry_delay_ms'] = int(delay * 1000)
            announced = None
            cycle['entered'] = True
        if 'IOCPUSleepKernel exit' in line:
            if not cycle or not cycle['entered'] or cycle['exited']:
                result['alerts'].append('unpaired_exit')
                continue
            cycle['exited'] = True
            pending.append(cycle)
        if cycle and cycle['exited']:
            if match := WAKE.search(line):
                cycle['sleep_ms'] = int(match[1])
            if PING.search(line):
                for completed in pending:
                    completed['watchdog_after_exit'] = True
                pending.clear()
    return result


def complete(report):
    """Require paired markers and a later watchdog ping for each recorded cycle."""
    return bool(report['cycles']) and not report['alerts'] and all(
        c['entered'] and c['exited'] and c['watchdog_after_exit'] for c in report['cycles'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', help='one boot, including any before| records')
    parser.add_argument('--require-wake', action='store_true',
                        help='exit 1 on missing wake evidence or a recorded alert')
    args = parser.parse_args()
    with open(args.capture, encoding='utf-8', errors='replace') as stream:
        report = summarize(stream)
    print(json.dumps(report, indent=2))
    if args.require_wake and not complete(report):
        sys.exit(1)
