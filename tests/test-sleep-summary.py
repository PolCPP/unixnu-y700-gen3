#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Synthetic tests for lab/sleep-summary.py. No USB access or private files."""
import json
from pathlib import Path
import runpy
import unittest

module = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'lab/sleep-summary.py'))
summarize, complete = module['summarize'], module['complete']
start = '[TB321FU-SLEEP] going to sleep, power button ready'
enter = 'IOCPUSleepKernel enter'
exit_line = 'IOCPUSleepKernel exit'
ping = 'tb321fu watchdog: ping 31 at 300 s, result 0'
idle = 'TB710FU Wifi: heartbeat stage=4 sta=1 bss=4 scans=84'
up = idle.replace('sta=1', 'sta=6')
timeout = 'PM notification timeout (pid 123, private_name)'
wifi_up = module['wifi_up']
wake = '[TB321FU-SLEEP] woke by test timer (reason 2) after 12001 ms; sleeps 1'
sample = 'tb321fu cpu: domain 3 ok, first row 31 asked 3148 MHz runs 960 MHz, busy 66'


class TestSummary(unittest.TestCase):
    def test_shutdown_disconnect(self):
        for marker in ('[System Event] [123] [INFO] [Subsystem: launchd] [Event: system] ',
                       'com.apple.xpc.launchd|2000-01-01 12:00:00.000000 (system) <Notice>: '):
            shutdown = marker + 'System shutdown initiated by: shutdown[123]'
            lines = [start, enter, exit_line, ping]
            report = summarize(lines + [up, '  99.321 ' + shutdown, idle, timeout])
            self.assertTrue(wifi_up(report))
            self.assertEqual(report['cycles'][0]['wifi_samples'], 1)
            self.assertEqual(report['cycles'][0]['pm_timeouts'], 1)
            self.assertFalse(wifi_up(summarize(lines + [idle, shutdown, up])))
            self.assertFalse(wifi_up(summarize(lines + [shutdown, up])))
            self.assertFalse(wifi_up(summarize(lines + [up, shutdown, 'panic(cpu 0)'])))
            self.assertFalse(wifi_up(summarize(lines + [up, ' 1.001 before|' + shutdown, idle])))
            self.assertFalse(wifi_up(summarize(lines + [up, 'service shutdown', idle])))

    def test_ping_with_idle_station(self):
        report = summarize([up, start, up, enter, up, exit_line, idle, ping,
                            '  0.150 before|' + up, 'before|' + timeout, timeout])
        self.assertTrue(complete(report))
        self.assertFalse(wifi_up(report))
        cycle, = report['cycles']
        self.assertEqual((cycle['wifi_samples'], cycle['wifi_last_sta'], cycle['pm_timeouts']), (1, 1, 1))
        self.assertNotIn('private_name', json.dumps(report))

    def test_station_last_sample(self):
        lines = [start, enter, exit_line, ping]
        self.assertTrue(wifi_up(summarize(lines + [idle, '  12.987 ' + up])))
        self.assertFalse(wifi_up(summarize(lines + [up, idle])))
        self.assertFalse(wifi_up(summarize(lines + [up, 'panic(cpu 0)'])))
        self.assertFalse(wifi_up(summarize([start, enter, exit_line, up])))
        self.assertFalse(wifi_up(summarize([])))

    def test_no_station_sample(self):
        report = summarize([start, enter, exit_line, ping, 'TB710FU Wifi: heartbeat stage=4 sta=6'])
        self.assertTrue(complete(report))
        self.assertFalse(wifi_up(report))
        self.assertIsNone(report['cycles'][0]['wifi_last_sta'])

    def test_station_does_not_cross_cycles(self):
        for entry in ([enter], [start, enter]):
            lines = [start, enter, exit_line, timeout, ping, *entry, exit_line, up, ping]
            report = summarize(lines)
            self.assertTrue(complete(report))
            self.assertFalse(wifi_up(report))
            self.assertEqual([c['pm_timeouts'] for c in report['cycles']], [1, 0])
            self.assertTrue(wifi_up(summarize(lines[:3] + [up] + lines[3:])))

    def test_capture(self):
        result = summarize(['before|TB321 test: STOP', 'private synthetic marker',
                            'tb321fu motion: held 270, x 7000', start, sample,
                            enter, exit_line, wake, sample.replace('960', '3148'), ping])
        self.assertTrue(complete(result))
        self.assertEqual(result['orientations'], [270])
        self.assertEqual(result['cycles'][0]['sleep_ms'], 12001)
        self.assertEqual(result['cycles'][0]['entry_max_mhz'], [None, None, None, 960])
        self.assertNotIn('private', json.dumps(result))

    def test_incomplete(self):
        for lines in ([], [start], [start, exit_line, ping], [start, enter, ping, exit_line],
                      [start, enter, exit_line, 'before|' + ping],
                      [start, enter, exit_line, ping, start, enter],
                      [start, enter, exit_line, ping, 'TB321 test: STOP'],
                      [start, enter, exit_line, ping, 'panic(cpu 0)']):
            self.assertFalse(complete(summarize(lines)), lines)

    def test_multiple(self):
        report = summarize([start, sample, enter, exit_line, ping] * 2)
        self.assertTrue(complete(report))
        self.assertEqual(len(report['cycles']), 2)

    def test_previous_boot(self):
        cpu = 'tb321fu cpu: fast cores 1, 44 sensors, hottest 30.1 C, peak '
        for prefix in ('before|', '   0.069 before|', ' 1234.567  before|'):
            old = [prefix + s for s in (cpu + '91.7 C', start, enter, exit_line,
                                        'panic(cpu 1)', 'tb321fu motion: held 90,')]
            result = summarize([*old, '   1.001 ' + cpu + '44.6 C', start, enter,
                                exit_line, prefix + ping])
            self.assertEqual(result['peak_c'], 44.6)
            self.assertEqual(result['orientations'], [])
            self.assertEqual(result['alerts'], [])
            self.assertEqual(len(result['cycles']), 1)
            self.assertFalse(complete(result))

    def test_reentry(self):
        result = summarize(['  20.006 ' + start, sample, '  20.105 ' + enter,
                            exit_line, wake, '  32.120 ' + enter, exit_line,
                            wake.replace('12001', '5000'), ping])
        self.assertTrue(complete(result))
        first, second = result['cycles']
        self.assertEqual(first['entry_delay_ms'], 99)
        self.assertEqual(first['sleep_ms'], 12001)
        self.assertEqual(second['sleep_ms'], 5000)
        self.assertIsNone(second['entry_delay_ms'])
        self.assertEqual(second['entry_max_mhz'], [None] * 4)

    def test_missing_or_backwards_time(self):
        for a, b in [(start, enter), (' 2.070 ' + start, enter),
                     (start, ' 3.010 ' + enter), (' 2.000 ' + start, ' 1.999 ' + enter)]:
            result = summarize([a, b, exit_line, ping])
            self.assertTrue(complete(result))
            self.assertIsNone(result['cycles'][0]['entry_delay_ms'])

    def test_missing_evidence(self):
        for lines in ([start, enter, enter, exit_line, ping],
                      [start, enter, exit_line, exit_line, ping],
                      [start, enter, exit_line, start, enter, exit_line, ping],
                      [start, enter, exit_line, ping, enter, exit_line],
                      [start, enter, exit_line, enter, ping, exit_line]):
            self.assertFalse(complete(summarize(lines)), lines)


if __name__ == '__main__':
    unittest.main()
