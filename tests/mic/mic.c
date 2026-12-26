// SPDX-License-Identifier: BSD-2-Clause-Patent
// mic [seconds] - how loud the default microphone hears: per half second and channel the average and the highest level in dB, and how many samples were exactly 0.
// Nothing is kept or written.
#include <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static volatile double sum[2]; static volatile float top[2]; static volatile unsigned long all, zero, calls; static volatile double mean[2];
static OSStatus hear(AudioObjectID d, const AudioTimeStamp *n, const AudioBufferList *in, const AudioTimeStamp *t, AudioBufferList *out, const AudioTimeStamp *o, void *c)
{
    (void)d; (void)n; (void)t; (void)out; (void)o; (void)c; calls++;
    for (UInt32 b = 0; b < in->mNumberBuffers; b++) {
        const float *s = in->mBuffers[b].mData; const UInt32 ch = in->mBuffers[b].mNumberChannels, k = in->mBuffers[b].mDataByteSize / 4;
        for (UInt32 i = 0; i < k; i++) { const unsigned c2 = (b + i % ch) & 1; const float v = s[i]; sum[c2] += v * v; mean[c2] += v; if (fabsf(v) > top[c2]) top[c2] = fabsf(v); all++; zero += v == 0; }
    }
    return 0;
}
int main(int argc, char **argv)
{
    const int seconds = argc > 1 ? atoi(argv[1]) : 3;
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    AudioObjectID d = 0; UInt32 size = sizeof d; OSStatus e = AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &size, &d);
    if (e || !d) { printf("no microphone (%d)\n", (int)e); return 1; }
    AudioDeviceIOProcID id; e = AudioDeviceCreateIOProcID(d, hear, NULL, &id); if (!e) e = AudioDeviceStart(d, id);
    if (e) { printf("does not start (%d)\n", (int)e); return 1; }
    for (int i = 0; i < seconds * 2; i++) {
        usleep(500000); const double n = all / 2.0 + 1e-9;
        printf("%4.1f s, %lu calls, %lu samples, zero %lu; left %.1f dB, top %.1f, offset %.4f; right %.1f dB, top %.1f, offset %.4f\n", i / 2.0 + 0.5, calls, all, zero, 10 * log10(sum[0] / n + 1e-20), 20 * log10(top[0] + 1e-10), mean[0] / n,
               10 * log10(sum[1] / n + 1e-20), 20 * log10(top[1] + 1e-10), mean[1] / n);
        all = zero = 0; sum[0] = sum[1] = mean[0] = mean[1] = 0; top[0] = top[1] = 0;
    }
    AudioDeviceStop(d, id); return 0;
}
