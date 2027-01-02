# Patches

## Where each folder goes

| Folder | Applied to | By whom |
|---|---|---|
| `xnu-12377/` | the kernel, after UniXNU's own series | the build, in the order of `series` and `soc-series` |
| `ufs/` | ShengUfs | the build, in the order of `series` |
| `ramblock/` | UniXNU's `drivers/RamBlock` | the build, in the order of `series` |
| `nativemetal/` | NativeMetal | the package workflow, or you, before `lab/build-metal.sh` |
| `submodules/` | UniXNU's `drivers/NAME` | **you, by hand** |
| `gopframebuffer/`, `armcpu/` | UniXNU's `drivers/GopFramebuffer`, `drivers/ArmCpu` | the package workflow, **or** the file in `submodules/`, never both |
| `adreno740/` | UniXNU's `drivers/Adreno740` | **you, by hand** |
| `unixnu/` | UniXNU itself | **you, by hand** |

Tried on clean copies on 2026-12-26: every file below applies to the commit named here, in this way. `ArmCpu`, `GopFramebuffer` and `adreno740` again on 2026-12-28: they give exactly the source of the installed kernel.

```sh
cd UniXNU        # at the commit in upstream.toml, submodules checked out
D=$(cd ../device && pwd)      # this repository
git -C drivers/AppleKeyStoreState checkout 2051df32      # newer than UniXNU's own pin
for n in GopFramebuffer ArmCpu ArmDTPlatform AppleKeyStoreState; do git -C drivers/$n apply $D/patches/submodules/$n.patch; done
git -C drivers/Adreno740 apply $D/patches/adreno740/*.patch
git apply $D/patches/unixnu/{usb-power-and-user-ports,memory-9gib,mesa-upper-bound,kernel-file-names,nvram-room,rust-pac-rewrite-jump-tables}.patch
```

`kernel-file-names.patch` (2026-12-30, tried on the pinned commit) leaves the builder's folder out of the file names in the kernel's assertions. That gives about 30 KB back; without it this source may stop with "No room for ... bytes in __PRELINK_TEXT".

`nvram-room.patch` (2026-12-30, tried on the pinned commit) gives the made-up NVRAM 6 KiB in place of 2, because macOS's own settings go there now.

`usb-power-and-user-ports.patch` already contains `credential-manager-roots.patch` and `light-kext-root.patch`: all three change the same line. Use either
that one, or the other two (then without the webcam).

`submodules/GopFramebuffer.patch` holds **more** than `gopframebuffer/0001` to `0010`: other display sizes (`ScaledPicture.h`) and two tests. Until 2026-12-28 the copy here lacked `ScaledPicture.h` and could not be built. `submodules/ArmCpu.patch` holds **more** than `armcpu/`: system sleep is only there.

## xnu-12377

| Patch | What it does |
|---|---|
| `sheng-kernel-stack-shift` | kernel stack size |
| `tb321fu-owner-root-open-gate` | owner check when opening files of the authenticated system volume |
| `tb321fu-exit-trace-gate` | condition of a trace in `kern_exit.c` |
| `tb321fu-uefi-watchdog` | the safety timer in the kernel |
| `tb321fu-prelink-text-hint` | no contiguous page hint where kernel text overlaps |
| `tb321fu-usb-console` | console over USB; now also keeps the newest 32 KB for a panic |
| `tb321fu-usb-input` | the cable also brings keys, pointer and switches |
| `tb321fu-usb-host` | hands the controller over for accessories |
| `tb321fu-usb-stuck` | notices a computer that resets the port again and again |
| `tb321fu-remote-deadline` | the safety time can be changed while running |
| `tb321fu-cpu-start-ttep` | write a page table address to memory before a core starts |
| `tb321fu-source-storage-start` | starts storage and key store after `vfsinit` |
| `tb321fu-boot-watchdog-policy` | keeps macOS's own watchdog job off |
| `sheng-user-va-47bit`, `tb321fu-user-va-width` | 47 bits of address space for programs, and saying so |
| `tb321fu-initproc-trace` | the traces of `initproc-trace` and `crash-trace` |
| `tb321fu-lockdown-mode-state-public` | a sysctl macOS asks for |
| `tb321fu-acm-platform-action-key` | a symbol Apple's credential manager needs |
| `tb321fu-vmm-present-proc-filter` | `vmm-hide` |
| `tb321fu-reset-hook` | a restart waits until the display gave its page tables back |
| `tb321fu-skip-wfi-cache-flush` | no cache flush each time a core idles |
| `tb321fu-strip-dev-sanitizers` | the slow checks of a development kernel are off |
| `optional/tb321fu-precise-cpu-accounting` | optional only, not in the default series; [separate user/kernel accounting for diagnostics](precise-cpu-accounting.md) |
| `tb321fu-arm64-inner-shareable` | normal memory is inner shareable |
| `erhai-vm-share-authenticated-cache-mappings` | programs share the signed system library pages |
| `erhai-vm-align-64bit-user-va-16k` | 16 KB alignment for programs on a 4 KB kernel |
| `erhai-vm-compressor-free-reserved-4k`, `xnuconfig-macos-pageout-balance` | memory reserves and balance as on a Mac |
| `tb321fu-lse-atomics` | the processor's own atomic instructions |
| `switch-dyld-shared-region-lazy-cow` | copy shared pages only when written |
| `tb321fu-4k-bootstrap` | more early page tables, needed above 6 GB |
| `tb321fu-platform-sleep` | system sleep; what a core needs after its power was off is written to memory first; the watchdog can be switched off for it |
| `tb321fu-pm-workloop-active-queues` | four power queues count as active on the work loop. Needed by kernels built with the open clang (Linux, WSL): without it the root domain stays at 0 of 4 and every sleep is refused. With Apple's clang nothing changes |
| `tb321fu-ccidx-cache-sizes` | right cache sizes |
| `tb321fu-data-volume-mark` | Data belongs to the system volume, so app paths are right |
| `tb321fu-library-validation-as-macos` | programs signed without Apple can load their libraries |
| `tb321fu-arm-crypto-isar0` | says that AES and SHA instructions exist |
| `tb321fu-necp-signing-identifier` | network rules that name only a signature |
| `tb321fu-hide-cpu-frequency` | no `hw.cpufrequency`, as on a Mac |
| `tb321fu-prime-core` | a lone busy thread moves to the fastest core |
| `tb321fu-memory-outside` | the last pieces of memory, as DRAM |
| `tb321fu-mac-compressor` | a Mac's sizes for compressed memory and swap |
| `tb321fu-app-cryptex-services` | programs that `launchd` starts from the App cryptex (Safari's disk) count as system services. Needed because of `ufs/0009`: at the hidden path launch constraints refused three Safari helpers every 10 s |
| `jetsam-thread-wake-guard` | from UniXNU (pull request 435), unchanged: no use of the memory watchdog's threads before they exist |
| `kqueue-wl-discover-only` | from UniXNU (pull request 435), unchanged: a question newer programs ask about the owner of a queue leaves nothing behind and wakes nobody. Before, a waiting program could go on too early |
| `tb321fu-shared-region-pager-interrupted-peek` | by ivkiwi, from Nothing1024/y700-gen3-macos (pull request 10), with a counter added here: an interrupted read of an earlier part of a 16 KB slide page is taken again and no longer ends the program with SIGBUS |
| `erhai-kmem-alloc-contig-ungobble` | from lenzhang/UniXNU-xiaomipad8pro by way of Nothing1024/y700-gen3-macos, code unchanged: a large contiguous allocation that fails gives its pages back clean; before, a later owner of such a page could panic |
| `tb321fu-exec-stand-in-launch-type` | UniXNU's kernel runs `unixnu-absentd` in place of the two services it refuses. `launchd` announces that job as one of the system's own, which our program may not be; with this patch it is checked like our other jobs, not let through unchecked. Without it the stand-in does not start |
| `tb321fu-game-mode` | counts the programs that macOS holds in its Game Mode; `package/power/Tb321fuClocks.cpp` keeps the graphics at full speed while there is one. Needs that file: the count lives there. Never tried with a real game |
| `tb321fu-timebase-lasting` | the changed clock routine in Apple's libraries stays changed: it is also found at the very end of a 4 KB page, its page is not noted as checked for good, and when a page's hash does not match it is computed once more with the signed bytes in place of our change, also in compressed files. The signature still decides. When the UniXNU pin moves past `a722990f`, most of it can go |
| `tb321fu-timebase-switch` | the start argument `tb-clock=1` for a clock of 24 MHz. Needs the one before |

Left out until 2026-12-31, now in the series unchanged: `erhai-persona-pidinfo-audit-token`. With a version of it that we had changed the desktop did not come up; the unchanged one started twice with a full desktop. [lessons.md](lessons.md#kernel), and [macOS runtime ABI](#macos-runtime-abi-2027-01-01) below.

`soc-series` takes two patches from the SM8650 repository in `feeds.toml`: `sm8650-platform-power` and `native-smp-secondary`.

### macOS runtime ABI (2027-01-01)

By pull request 7 of [ainexur68](https://github.com/ainexur68). These are previously published port fixes, retained as separate patches with their original mail headers and authors.

The first matters only for a kernel built with a clang that is not Apple's (on Linux): that compiler leaves block descriptors unsigned and does not know the feature `ptrauth_signed_block_descriptors`, so `__Block_copy` took the signed descriptor of a macOS kext for a plain address and stopped, seen in OSAction::SetAbortedHandler. Xcode's clang has the feature on with `-mkernel`; there our object code is the same with and without the patch. The fix authenticates a signed descriptor with ASDA and its address discriminator and re-signs it after a copy. It does not turn off pointer authentication.

- erhai-libkern-signed-block-descriptors: lateautumn233, Droid-VM-UniXNU/macOS-DroidVM patches/xnu-12377/0048, commit 1168d2bb801fa4d8c80f16da0879c7c493d872d3.
- erhai-persona-pidinfo-audit-token: yzddmr6; operation 10, audit-token version and authorization checks.
- erhai-k273-pipe2-retval-abi, erhai-k273-pipe2-clofork: Leo Zhang, [UniXNU-xiaomipad8pro e6b67916](https://github.com/lenzhang/UniXNU-xiaomipad8pro/tree/e6b679160c2bb81d7886ca931bb0d906323fd80b/patches/k273), pipe2 return registers and F_GETFD. Before, `pipe2` gave every program 0 and 0, and the two descriptors stayed open. UniXNU repairs the same inside its `darwin26-syscalls.patch` after our pin: drop erhai-k273-pipe2-retval-abi when the pin moves.
- erhai-bsd-darwin26-clofork-at-syscalls: yzddmr6; CLOFORK non-inheritance and Darwin 26 at-syscall flags.
- erhai-work-interval-macos-create2-priv, erhai-work-interval-release-tg-disposal: EnglandLobster and contributors; match the macOS interval admission rule and release owned thread groups. The EPERM that the first one describes cannot occur here, because UniXNU's `native-priv-work-interval.patch` grants the privilege to everybody; what changes is that wrong combinations now get EINVAL.

XNU-derived Erhai kernel patches retain APSL-2.0; see the [OnePlus port NOTICE](https://github.com/yzddmr6/onepluspad-2pro-macos/blob/main/NOTICE). The upstream Xiaomi patch-series exception retains BSD-2-Clause-Patent, see its [NOTICE at the pinned revision](https://github.com/lenzhang/UniXNU-xiaomipad8pro/blob/e6b679160c2bb81d7886ca931bb0d906323fd80b/NOTICE.md). Preserve the original SPDX, authors and XNU file licences; both licence texts are already in LICENSES. The new host test is BSD-2-Clause-Patent. No built kernel or Apple files are part of the contribution.

After preparing the XNU tree using the complete patch series, run:

    python3 scripts/test-tb321fu-runtime-abi.py --xnu-source /path/to/prepared/xnu

It runs on macOS and is written for Linux too, needs clang, and only compiles and runs small programs in a temporary folder. The six source-fragment tests exercise signed and unsigned block descriptors (including address-bound copy and invalid signature rejection), pipe return/error slots, CLOFORK/guard invariants, persona authorization and reference balance, and interval admission/disposal. ASan/UBSan tests are on host stubs; the PAC tag model is not hardware PAC. The final linked arm64e Block_copy was separately checked for authentication and re-signing instructions. With a kernel built on Linux, a 12/256 test tablet passed the previous Block-copy crash point, reached WindowServer and Wi-Fi association; it later stopped on the test-only RAM copy-on-write Data store guard. This does not establish a complete daily-use boot.

**On the tablet with a kernel built by Xcode** (2026-12-31, started from memory; a small program asks the kernel 16 questions, and a Mac with macOS 27.2 answers all 16 as expected):

| Image | Answers as on the Mac | Thread groups left behind by 100 work intervals | Start |
|---|---|---|---|
| `0a8d2877`, without these patches | 4 of 16 | 100 | |
| `7daa9418`, six of them, without persona | 13 of 16 | 0 | once: login, Finder, Dock and menu bar |
| `f0f4795d`, all seven | 14 of 16 | 0 | twice: login, Finder, Dock and menu bar both times; Calculator, TextEdit, Safari, Notes and Maps opened, no new crash report |

Both new images also slept deeply for 45 s, the memory at rest for 35 s of it. The calls did not get slower beyond the scatter of equal runs (one run before, three with each new image, on a calm tablet): F_GETFD 279 ns before and 282 to 292 with all seven, F_SETFD 280 and 289 to 301, `pipe` with two closes 1.95 us and 1.95 to 1.97; `pipe2` with two closes now 1.97 to 1.98 us; a work interval made and given back 2.6 us and 2.3 to 3.4.

**Two answers still differ from a Mac's:**

- Persona information asked by audit token for process 1 with a wrong version: error 3 (ESRCH) here, 1 (EPERM) on a Mac. The patch looks for the process first and asks for the right afterwards.
- A work interval of the compositor's type, asked for by a program without the entitlement: created here, error 1 on a Mac. That comes from `native-priv-work-interval.patch`, see above, and was so before.

## ufs

| Patch | What it does |
|---|---|
| `0001-tb321fu-mmio-single-access` | one plain load or store per register access |
| `0002-tb321fu-host-checks` | check power, clocks and mode of the host before use |
| `0003-tb321fu-probe-readout` | the read-only probes print more |
| `0004-tb321fu-host-lock-busy` | one user at a time, also after a panic |
| `0005-tb321fu-unixnu-partition` | macOS lives in the partition `unixnu` |
| `0006-tb321fu-dpu-scanout` | page tables for the display's own reads |
| `0007-tb321fu-data-extension` | second write window, in `unixnu_ext` |
| `0008-tb321fu-slots` | several commands at once. Since 2026-12-31 a finished command wakes waiting threads only when there are some: idea and patch of that part from pull request 4 by [ainexur68](https://github.com/ainexur68). The pull request's other part is in `package/gpu/Gpu.cpp` and `package/power/Tb321fuClocks.cpp`, see [state.md](state.md). Since 2027-01-02 a wait watches the controller about as long as a read of that size takes (`UfsWatch.h`, its test `tests/UfsWatch.cpp`). It asks `tb321fu_threads_wanting` (`package/power/Tb321fuCoreTimes.c`) and `tb321fu_bl_screen_off` (the backlight). Both are weak: without them the driver builds and keeps to 60 us. |
| `0009-tb321fu-internal-disks` | labels the read-only system disks as internal, and **only** that: with the interconnect type "Virtual Interface" beside it, as until 2027-01-02, APFS mounts them as removable, and after the first USB drive the sandbox refuses programs the system's own files ([WHAT-WORKS](../WHAT-WORKS.md)). Without it `diskarbitrationd` ejects the App cryptex (Safari) that the kernel mounted hidden and mounts it again in `/Volumes`, and the Finder shows both system disks. **Needs `tb321fu-app-cryptex-services`**, else macOS refuses Safari's helpers |

## ramblock

| Patch | What it does |
|---|---|
| `0001-tb321fu-store-write-through` | every write goes to the storage at once |
| `0002-tb321fu-store-stops-the-boot` | stop rather than run on without a good store |
| `0003-tb321fu-data-extension` | Data grows into the second partition |
| `0004-tb321fu-parallel-store` | several requests at once |

## gopframebuffer

| Patch | What it does |
|---|---|
| `0001-half-rows-by-hash` | the older way of copying frames: copy only rows that changed |
| `0002-half-copies-held` | the same: hold copies back to a chosen rate |
| `0003-half-copies-smp` | the same: safe with many cores |
| `0004-half-rate-cap` | the same: a higher top rate |
| `0005-held-copy-waits-for-gpu` | cured flicker: the copy waits for the graphics |
| `0006-half-copies-shared` | copies shared between cores |
| `0007-direct-scanout-from-boot-pipes` | no copies: the display reads macOS's frames |
| `0008-tell-touch-where-the-picture-is` | touches land right with the picture turned |
| `0009-steady-half-rate-and-its-check` | an even 60 when 120 cannot be held |
| `0010-half-rate-only-when-it-is-bad` | the even 60 only when more than half of the last 90 moving frames came unevenly, before 35 in 100. `native_legacy_steady` 3 is the old limit |

## armcpu, adreno740

| Patch | What it does |
|---|---|
| `armcpu/0001-smp-shared-counts`, `0002-ipi-route-halves` | safe counters and route reads with many cores |
| `adreno740/0001-display-waits-for-the-compositor` | the display can wait for a finished frame |
| `adreno740/0002-graphics-rest` | the board can take the graphics down for a sleep and bring them back |
| `adreno740/0003-hung-jobs-are-told` | the kernel keeps the numbers of a program's last seven hung jobs and tells the driver when asked (`nativemetal/0084`). Before, a restart of the graphics counted the lost job as finished |
| `adreno740/0004-memory-of-ended-programs` | the map that `removeMappingForDescriptor` returns is released for every kind of buffer, not only for views of the pool. Before, the graphics memory of each ended program stayed behind |

## submodules

| File | Beyond the series |
|---|---|
| `ArmCpu.patch` | sleep (`ArmCpuSleep.h`), also with the cores' power off; `platform-sleep` arguments. Since 2026-12-31 also calls between the cores by SGI (`ArmCpuIpi.h`), with a test of all cores and a watch, off by default: [what it is](../WHAT-WORKS.md#calls-between-the-cores). It corrects the driver's note that `ICC_SGI1R_EL1` does nothing "on this board" |
| `AppleKeyStoreState.patch` | password checks and wake without a password |
| `ArmDTPlatform.patch` | each USB device hangs below its controller in the power tree; `/options` stays the real NVRAM, so programs can write variables (memory only, lost at a restart) |
| `GopFramebuffer.patch` | the series in one file, and other display sizes |

## nativemetal

| Patch | What it does |
|---|---|
| `0001-executor-atomic-wait`, `0002-no-pass-cache`, `0003-one-thread-per-compile` | replace pieces of another project |
| `0004-long-function-names` | function names above 255 bytes |
| `0005-coreimage-headers` | shaders that Core Image builds from source; Preview needs it |
| `0006-clean-redrawn-surfaces` | cache care for shared pictures; cured streaks |
| `0007-opencl` | OpenCL |
| `0008-fmod-round-and-cache-per-build` | large: exact maths, more functions, big buffers, a shader cache per driver build |
| `0009-ray-tracing-in-software` | ray tracing in compute kernels, only with `NATIVE_METAL_RAY_TRACING=1`. MIT, all of it (its first line) |
| `0010-ray-tracing-boxes-and-intersection-functions` | bounding boxes, intersection functions and their tables |
| `0011-ray-tracing-in-render-passes` | rays from vertex and fragment functions; long passes are drawn in strips |
| `0012-hand-over-by-the-waiter` | when a program waits for each of its small jobs, its own thread hands them over, not a second one. Not about ray tracing |
| `0013-early-fragment-tests` | `[[early_fragment_tests]]`: hidden pixels do not run. Not about ray tracing |
| `0014-residency-sets-after-a-split` | a residency set counts for the whole command buffer, also after the driver split it. Not about ray tracing |
| `0015-instances-of-instances` | up to 32 levels |
| `0016-motion` | moving triangles, boxes and instances |
| `0017-curves` | curves: every basis, round and flat, all ends |
| `0018-xr10-client-fallback` | layers and pipelines of the 10-bit XR formats 552 to 555 become 8-bit ones; Photos needs it. By ainexur68 (BSD-2-Clause-Patent), changed by us |
| `0019-hardware-experiment` | the Adreno 750's own ray instruction, for a test program only; needs `NATIVE_METAL_RAY_HARDWARE=1` as well. See [ray-hardware.md](ray-hardware.md). MIT, with parts of Mesa (MIT), whose notice is in `cpp/ray/ray_hardware.metal` |
| `0020-curves-only-where-asked` | the longer walk with curves only in shaders that can ask for curves; all others are the same as without `0017` |
| `0021-ray-instruction` | the driver's own walk asks the chip's ray instruction: triangles |
| `0022-ray-instruction-instances` | the same for instances, instances of instances and bounding boxes |
| `0023-ray-registers-and-indirect` | cures ray programs that ran out of registers (also those in software), and indirect dispatches that were refused |
| `0024-ray-instruction-by-default` | boxes by the instruction without a second switch, once ray tracing is switched on |
| `0025-ray-tracing-for-chosen-apps` | ray tracing is reported to the apps on the user's list (`apps/raytracing`), and to no others; errors instead of rays after three stopped jobs; a structure or function table chosen between one and none is right |
| `0026-bfloat-barycentrics-interpolants` | `bfloat`, `[[barycentric_coord]]`, `interpolate_at_*`, `get_sample_position`; before, shaders with them were refused. Places in a pixel as in Mesa (MIT) |
| `0027-fence-wait-deadline` | a job that was fine was reported as failed (-10): the end of the waiting time was read from a stack frame that was gone. Our fault since `0009` |
| `0028-rust-jump-tables` | jumps in the Rust code no longer lose register x16. **Needs `unixnu/rust-pac-rewrite-jump-tables`**, and must be there before `0030` |
| `0029-indirect-commands` | indirect command buffers encoded by the processor, played through the ordinary calls. Off without `NATIVE_METAL_INDIRECT_COMMANDS=1`, until `0083` turned it on |
| `0030-draws-encoded-by-shaders` | the same encoded by a shader, which writes the finished packets; a range may come from a buffer. Behind the same switch. Packet and register numbers from Mesa (MIT) |
| `0031-structures-chosen-by-the-shader` | ray tracing: a shader may choose between structures and between tables of intersection functions, and keep them in local memory |
| `0032-ranges-of-many-commands` | a range from a buffer in up to 33,554,432 commands (32,768 before). The command processor calculates address and length once and jumps there, in place of a condition for every command; nothing outside the commands is run. Packet formats from Mesa (MIT) |
| `0033-structures-beside-other-pointers` | ray tracing: structures kept in a local struct beside buffers and textures, and nested choices. For every program: a struct with pointers, copied from a place known only at run time, no longer loses them |
| `0034-progress-between-calls` | encoded draws wait for the drawing after each 16,384 commands, so that a slow job no longer looks like one that hangs. A single piece of more than a second is still cut |
| `0035-watch-and-profile` | for looking for faults, off: `NATIVE_METAL_WATCH`, `NATIVE_METAL_PROFILE`, see [switches.md](switches.md#graphics-driver-environment) |
| `0036-watch-where-pointers-come-from` | corrects a false alarm of `0035`; a shader that uses private memory while none is reserved is refused, always |
| `0037-group-size-with-big-buffers` | the variant of a compute function for buffers above 128 MB had forgotten the size of the threadgroup and so had 12 registers in place of up to 48. Our fault since `0008` |
| `0038-ray-jobs-that-fill-the-chip` | jobs with rays no longer shrink to a few hundred threads: they fill the chip unless they take more than 30 ms |
| `0039-functions-that-run-per-sample` | `[[sample_id]]`, `[[sample_perspective]]`, `[[sample_no_perspective]]`, `[[color(n)]]` once per sample. Off without `NATIVE_METAL_PER_SAMPLE=1`, until `0083` turned it on. After Mesa (MIT) |
| `0040-tessellation` | `[[patch]]` functions and the four ways to draw patches. Off without `NATIVE_METAL_TESSELLATION=1`, until `0083` turned it on. Stages, registers and packets after Mesa (MIT) |
| `0041-pointers-in-variables` | a struct of pointers copied from memory keeps them all, also when one is replaced under a condition. A pointer of an unexpected kind gave an error, also in some functions that mix nothing; `0047` cures that |
| `0042-ray-jobs-own-time` | the time of a job with rays no longer counts what it waited for others; what each part of the picture cost is remembered for the next dispatch |
| `0043-sample-mask-per-sample` | `[[sample_mask]]` in a function that runs per sample holds all covered samples of the pixel. Within about 1/500 pixel of an edge it may differ from what was drawn |
| `0044-more-group-sizes-for-big-buffers` | `0037` for up to eight group sizes of a function in place of four; the ninth is right but slow |
| `0045-lost-address-space` | after a page fault the kernel gives the program no memory for the graphics any more. The driver asked 200,000 times a second; now at most ten, and the error names the cause. The program must be started again |
| `0046-encoders-for-every-buffer` | `newArgumentEncoderWithBufferIndex:` answers for unused and for plain buffers too, as on a Mac |
| `0047-pointers-to-both-memories` | one variable may hold a pointer to device memory at one time and one to threadgroup memory at another. The type at each access says which is meant, with a branch where only the run can tell. If the kinds cannot be known, or a kernel is too large to compile otherwise, it is translated again with every pointer as a number. Only kernels: one of our random fragment functions without optimisation is now refused as too large |
| `0048-who-reads-address-zero` | for looking for faults, off: `NATIVE_METAL_WATCH=3` and `NATIVE_METAL_BASES`, see [switches.md](switches.md#graphics-driver-environment) |
| `0049-raster-order-groups` | `[[raster_order_group(n)]]` is kept; before, such functions ran unordered. The driver still says no to `rasterOrderGroupsSupported` |
| `0050-image-blocks-of-kernels` | image blocks in compute functions; they were refused. After a change in NativeMetal `2ff51c4` (BSD-2-Clause-Patent) |
| `0051-tile-functions` | functions for whole tiles in a render pass, only with `NATIVE_METAL_TILE_SHADING=1`. The pass is drawn in parts |
| `0052-passes-without-attachments` | render passes that draw into no picture |
| `0053-packed-pixels` | packed pixel types; `pack` and `unpack` for sRGB counted the colours as linear, 12 other types were refused |
| `0054-image-blocks-of-fragment-functions` | up to 64 bytes a pixel, with the switch of `0051` |
| `0055-questions-that-ended-the-program` | asking a heap for `allocatedSize` and a few other questions ended the program |
| `0056-depth-textures-with-levels` | depth and stencil textures with levels. Several layers of one at once: refused |
| `0057-depth-and-stencil-resolve` | resolving depth and stencil, single slices of multisampled arrays. Needs `0056` |
| `0058-sampler-min-max-and-bias` | a sampler's `min_lod`, `max_lod` and bias were ignored |
| `0059-kernels-with-stage-in` | compute functions with `[[stage_in]]`. Refused: a stride given while encoding, together with an image block, a region inside an indirect command buffer |
| `0060-binary-archives` | `NATIVE_METAL_BINARY_ARCHIVES=1`: archives that hold names only |
| `0061-gpu-timestamps` | `NATIVE_METAL_TIMESTAMPS=1`: counter samples with the GPU's time |
| `0062-vertex-format-rg11b10` | that vertex format; RGB9E5 (55) is refused by name |
| `0063-only-pipelines-for-indirect-commands-pay` | only pipelines made for indirect command buffers keep room for their numbers |
| `0064-asking-for-mesh-functions-is-an-error` | an error in place of the end of the program |
| `0065-copies-of-rgb9e5` | **repair:** every copy into RGB9E5 hung the graphics. Drawing into it is refused, as on a Mac |
| `0066-every-layer-of-a-pass` | **repair:** a pass into several layers cleared and stored only the first |
| `0067-thin-lines` | **repair:** lines and wireframes cover the pixels Metal covers, with one sample |
| `0068-clear-values-within-the-format` | **repair:** clear values outside the range of a whole-number format |
| `0069-mipmaps-of-3d-textures` | **repair:** the levels of 3D textures |
| `0070-fast-loading` | **repair:** loading files with MTLIO never finished |
| `0071-function-tables-without-rays` | **repair:** visible function tables without the ray tracing switch. `supportsFunctionPointers` stays no |
| `0072-ordered-and-fenced-texture-reads` | **repair:** a `read_write` texture read after `fence()` gave the old value |
| `0073-writes-to-texture-buffers` | **repair:** what a kernel wrote to a texture buffer was lost |
| `0074-pixels-of-cube-faces` | **repair:** pixels read from a face of a cube. Sampled and read by pixels in one function: an error |
| `0075-loads-before-later-stores` | **repair:** exchanging two values of a buffer could give one of them twice |
| `0076-signed-colours-of-image-blocks` | corrects `0051`: signed colours |
| `0077-etc2-eac-astc-textures` | ETC2, EAC and all 14 block sizes of ASTC, linear, sRGB and HDR. Its switch is turned on by `0096` |
| `0078-intersection-results-in-place` | ray tracing: a function reads the intersection's result where it lies |
| `0079-intersection-function-buffers` | ray tracing: intersection functions from a buffer |
| `0080-rays-from-indirect-commands` | rays in functions called from an indirect command buffer |
| `0081-dispatches-by-a-shader` | a shader puts dispatches into an indirect command buffer |
| `0082-patches-by-a-shader` | patches in indirect command buffers, by the processor or a shader |
| `0083-defaults` | once per sample, indirect command buffers and tessellation are on; `=0` switches each off |
| `0084-hung-jobs-are-told` | a program gets `MTLCommandBufferErrorTimeout` for a job that hung. Needs `adreno740/0003` in the kernel |
| `0085-layers-with-samples` | corrects `0066` for several samples |
| `0086-texture-buffers-of-any-length` | corrects `0073` for lengths that are no multiple of 64 bytes |
| `0087-copies-of-rgb10a2uint` | **repair:** copies of that format came out 0 |
| `0088-levels-of-wide-formats` | **repair:** for some widths the chip looked for levels in the wrong place. Some textures grow, those with 8 bytes a pixel by 12 % at most, with 16 by 25 % |
| `0089-sizes-of-encoded-dispatches` | corrects `0081`: the function is told its sizes |
| `0090-reset-by-a-blit` | corrects `0082`: a command reset by a blit encoder was still written to |
| `0091-depth-of-an-instance` | corrects `0078`: the number of levels above an instance |
| `0092-jobs-say-what-is-bound` | for looking for faults: `NATIVE_METAL_WATCH=3` also says what is bound. Needs `0048` |
| `0093-dispatches-wait-for-their-test` | dispatches in indirect command buffers get a switch of their own |
| `0094-window-server-is-not-told` | the window server is not told of its own hung jobs; what it would do is not known |
| `0095-dispatches-on` | the switch of `0093` is on: 53 of 53 on the tablet |
| `0096-mobile-textures-on` | the switch of `0077` is on: 658 of 658 on the tablet |
| `0097-wait-for-room` | with 256 jobs on their way the next one was refused and lost; now the driver waits. `NATIVE_METAL_WAIT_FOR_ROOM=0` is the old way |
| `0098-where-the-time-goes` | measures where the time of a picture goes in the window server, and has the switch for the savings below |
| `0099-early-first-job` | the first of a picture's two jobs is handed to the kernel by a second thread. Needs `0098` |
| `0100-wait-for-the-ring` | the same as `0097` for the kernel's ring, which all programs share: pauses of 0.5 to 4 ms, 10 s at most. Comes after `0097`, same switch |
| `0101-plans-without-the-lock` | that second thread plans from a copy, without the device's lock. Needs `0098` to `0100` |
| `0102-tables-cleared-where-written` | of a table of descriptors only the written places of 64 bytes are cleared, not all 10 KB. Needs `0098` |
| `0103-window-server-savings-on` | `0099`, `0101` and `0102` are on from the start |
| `0104-what-long-pictures-do` | measuring only, with bit 8 of the switch: what usual and long pictures have more of, and the clock of the cores |
| `0105-notes-of-long-rays` | messages about rays that take many steps, and a limit to try: `NATIVE_METAL_RAY_NOTES`, `NATIVE_METAL_RAY_STEPS`. Off |
| `0106-things-far-away` | the box tree orders things of the same cell by their exact places, not by number. One thing far away no longer makes every ray slow |
| `0107-jobs-near-one-that-hangs` | with `NATIVE_METAL_PROFILE=1`: the last 64 jobs when one does not end, told after 3.5 s in place of 6 |
| `0108-who-wrote-what` | messages: what a program hands over, in its order (`NATIVE_METAL_ORDER`), and the box of each structure of instances. Off |
| `0109-no-ray-near-the-limit` | a ray ends after 32,768 steps, not 65,536, and the driver says so once. Such rays can have wrong answers, as before. Needs `0105` |
| `0110-imports-later` | the window server gets the address of a program's own memory at once, and the kernel is asked on another thread; no job goes to the kernel before the memory is there. **Off: no gain measured.** Needs `0098` to `0104` |
| `0111-second-job-ahead` | the window server prepares a picture's second job while the first is on its way. **Off: no gain measured, and its own work took 0.50 ms longer.** Needs `0099`, `0101`, `0110` |
| `0112-half-of-that-again` | a ray ends after 16,384 steps. With 32,768 single jobs still took 0.92 s now and then. Rays that need more steps can now be wrong, which were right before. Needs `0109` |

They apply one after the other to the commit in `upstream.toml` (all 112 tried on 2027-01-01, without a reject, only `0100` with lines moved by up to 48; the result is the tree our driver was built from). `0010` to `0017` and `0019` to `0093`, `0095` and `0097` to `0112` are MIT (their first lines), `0094` and `0096` BSD-2-Clause-Patent; `0021` has parts of Mesa (MIT) like `0019`, with the notice in `cpp/ray/ray_chip.metal`. `ray_walk.inc` and `ray_build.inc` are lists of bytes, compiled from `cpp/ray/ray_format.metal`, `ray_walk.metal`, `ray_build.metal` and, since `0021`, `ray_chip.metal`. `0009`, `0010`, `0011`, `0015`, `0016`, `0017`, `0021`, `0022`, `0105`, `0106` and `0109` change them, so apply the whole series before you make them again.
`python3 cpp/ray/make.py PATH/TO/cg` makes them again, with `cg` built from `tests/gpu/translator/cg.m`; on macOS 27.2.1 that gave the same bytes. Another version of Apple's compiler may give others.

## unixnu

| Patch | What it does |
|---|---|
| `usb-power-and-user-ports` | which Apple drivers go into the kernel, with USB devices made by programs. Contains the next two |
| `credential-manager-roots`, `light-kext-root` | the same list without that |
| `memory-9gib` | lets the board own up to 10 GiB in one window |
| `mesa-upper-bound` | fixes in the shader compiler Mesa |
| `rust-pac-rewrite-jump-tables` | UniXNU's script that rewrites the Rust code's jumps: other helpers for jumps than for calls. Belongs to `nativemetal/0028`. The new script refuses a driver without `0028`; **the old script does not refuse one with it**, so check each build with `tests/gpu/x16.py` |
| `seed-floor-1gib` | small empty data volume, for stages 6a and 6b |

## Adding one

1. Change the source, make the diff against the pinned commit, put a line on top that says why.
2. Name its licence and where the idea came from.
3. Add it to the `series` file. For `ufs`, the build also compares each patch with a list of allowed changes (`ALLOWED` in `scripts/build-tb321fu-source-storage.py`).
4. Add a line here.
