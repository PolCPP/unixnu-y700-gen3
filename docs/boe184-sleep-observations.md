<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Sleep entry traces on a BOE TB321FU, CN .184

These observations come from two local USB console captures on one 12 GB / 256 GB tablet. Both runs used a modified 7p profile, a single macOS partition alongside Android and the same panel. The comparison does not establish an upstream regression or general safety.

## What changed during sleep entry

The interesting interval starts at the power driver's "going to sleep" line and ends at `IOCPUSleepKernel enter`. It can include seconds of active work. The display log's **runs** field is useful here. Its **asked** field can still show the initial firmware request when the CPU governor has changed what the domain runs at.

| Local profile | Maximum sampled running MHz during entry, domains 0 / 1 / 2 / 3 | Highest reported chip sensor, whole capture | Observed outcome |
|---|---|---|---|
| A, restore firmware requests before parking | 1689 / 2956 / 3052 / 3148 | 71.3 °C | The local 65 °C guard requested a restart before the kernel sleep marker. |
| B, request a bounded table step before parking | 902 / 960 / 902 / 960 in each of four entries | 48.5 °C | Four paired kernel entries and exits. Each timer wake reported 12001 ms. Three had later watchdog pings. |

In the fourth cycle the host requested a test restart during the sleep transition. The watchdog logged its deadline before kernel sleep entry. The wake marker is present, but the fourth cycle lacks the later ping required by the strict check. Treat that capture as incomplete for this check.

The limits and observations above describe this particular test. Samples are intermittent. Temperatures are neither case temperatures nor a guaranteed maximum between samples.

- Both profiles used eight cores, the 20 Hz copy setting, a local CPU ceiling up to 1459200 kHz and light sleep. Deep sleep was off. They ran different workloads.
- In B the local clock thread selected the highest available row at or below 960000 kHz for each usable domain before parking. Foreground boost requests also kept the CPU policy active. The thermal stop remained in place.
- B also included the power queue fix from `bf4f2a5` and enabled ADSP and motion. This comparison cannot isolate the contribution of any single change. Retaining a clock request in deep sleep is untested.
- The accelerometer reported all four cardinal orientations. A person verified rotation at the login screen and on the desktop. The desktop was responsive to touch but visibly choppy. Long idle, deep sleep, external displays and other panels remain unverified.

## Follow-up display runs

Two separate boots on the same tablet kept the bounded sleep-entry policy. Each recorded one 12001 ms timer sleep, a later watchdog ping, and entry maxima of 902 / 960 / 902 / 960 MHz. Both passed the strict log check. The runs used different display paths and workloads.

| Display path | Duration requested by the test host | Peak chip sensor | What was observed |
|---|---:|---:|---|
| 60 Hz copy target, three helpers | 720 s | 49.3 °C | Finder started and the tablet returned to Android after testing. |
| 120 Hz direct scanout, fast cores enabled | 480 s | 50.4 °C | At the login window, direct flips resumed after wake. The last report before the restart request showed 5275 flips, zero map failures, zero copied frames and zero late latches. |

The two active panel interfaces measured about 119.6 and 119.4 Hz in the direct run. Flip totals include idle periods and say little about interactive frame rate. The direct run did not test desktop interaction.

## Reproduce the log check

Use a local capture of one boot. Do not post the capture. No firmware, identifiers, account files, sensor registry or device access are needed for these tests.

```sh
python3 tests/test-sleep-summary.py
python3 lab/sleep-summary.py --require-wake /path/to/local-capture
```

The summary skips previous-boot lines marked `before|` in both raw captures and the timestamped `console.log` from `lab/console.py`. When both markers have host timestamps, `entry_delay_ms` is the elapsed time between the sleep announcement and the first kernel entry. USB buffering can affect this interval. Raw logs, reversed timestamps and re-entries without another announcement yield `null`. The separate `sleep_ms` field comes from the device's wake report.

Each kernel entry and exit pair counts as a sleep, even if a brief wake leads straight back into deep sleep. The optional check accepts a later successful watchdog ping for all completed pairs under the same announcement. A new announcement cannot supply evidence for a previous one. An early end to a capture can fail the check even if the screen came back. Missing per-domain samples are shown as `null`. Verify the screen, touch input, storage and applications separately.

A follow-up experiment should hold the rest of the build fixed, use the same workload and record the duration from the sleep notification through entry. There is no reason to repeat the hot run on a daily device.

## A working watchdog with a stalled login window (2027-01-02)

Two further captures used local 120 Hz builds with Wi-Fi and Bluetooth enabled. All three wakes followed a power button press. The second build also had a short touch-triggered CPU frequency request. These are observations from one tablet.

| Sleep | Watchdog ping | Wi-Fi samples | Last station state | Power notification timeouts | Owner's check |
|---|---|---:|---|---:|---|
| 160.574 s | yes | 26 | UP | 0 | A new web page opened. |
| 996.690 s | no | 1 | IDLE | 1 | The login window showed a spinning pointer. |
| 1019.137 s | yes | 13 | IDLE | 0 | The login window showed a spinning pointer. |

The first capture includes the first two rows, then a new sleep announcement without a paired entry and exit. The table stops counting at that announcement. The second capture passes `--require-wake` even though the owner could not use the login window. The observations do not establish which service stalled first.

For full wakes on a known network, leave the capture running until station heartbeats arrive and try

```sh
python3 lab/sleep-summary.py --require-wifi-up /path/to/local-capture
```

This includes the `--require-wake` checks. After each kernel exit, `wifi_samples`, `wifi_last_sta` and `pm_timeouts` cover the interval up to the next sleep announcement, kernel re-entry or end of capture. The last observed `sta` must be `6` (`NW_STA_UP` in `drivers/Ath12kWifi/include/nw_abi.h`) for every pair. A missing heartbeat leaves `wifi_last_sta` null and fails this optional check. Power notification timeouts are counted for diagnosis only.

Skip this flag for offline tests and brief wakes that return straight to sleep. A short capture may end before reassociation, and a later manual connection can change the last sample. Check login, automatic reconnection and a fresh web request on the tablet separately.

## Reboot after a successful wake (2027-01-02)

On another local BOE build the owner unlocked the tablet and opened a web page after a 678.949 s sleep. The first 11 station samples ended in UP. A normal restart then produced a twelfth sample in IDLE. The Wi-Fi fields now stop at the first launchd `System shutdown initiated by` event in the current boot. The checker continues reading for timeouts and alerts. A capture missing the shutdown event still uses the last observed station sample.
