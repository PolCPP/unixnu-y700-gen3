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
wake = '[TB321FU-SLEEP] woke by test timer (reason 2) after 12001 ms; sleeps 1'
sample = 'tb321fu cpu: domain 3 ok, first row 31 asked 3148 MHz runs 960 MHz, busy 66'


class TestSummary(unittest.TestCase):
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


if __name__ == '__main__':
    unittest.main()
