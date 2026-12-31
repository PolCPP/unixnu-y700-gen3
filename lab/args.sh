# kernel arguments per stage (docs/PORT-REFERENCE.md, "Stages")
A6a="native-ufs-root=1 native-source-storage=1 disable-watchdogd=1 sched_preemption_disable_debug_mode=0 interrupt-masked-debug-mode=0 apfs-boot-shim=1"
A6b="$A6a sheng-log=1"
A6c="$A6b sheng-data-persist=2"
A7c="$A6c aks=1 offline-key-events=1 initproc-trace=1 crash-trace=1"
DISP="offline-mobile-graphics-load=1 offline-legacy-register=1 offline-legacy-gop=1 offline-legacy-unit-scale=2 offline-legacy-pm=1 offline-legacy-validate=1 offline-legacy-transfer=1 offline-legacy-phase=4 offline-legacy-cpu-present=1 fb-half=2 vsync=60"
A7f="$A7c $DISP"
A7l="$A7f tb321fu-gpu=10 gpu-addon=1 tb321fu-logstream=1"
A7o="$A7l smp=1 armcpu-spi-ipi=1 armcpu-self-ipi=1 fb-half-rate=10"
A7p="$A7l smp=1 armcpu-spi-ipi=1 armcpu-self-ipi=1 fb-half-rate=20 tb321fu-gpu-level=8"
A7day="${A7p/ tb321fu-logstream=1/} tb321fu-pointer=1 tb321fu-touch=4 tb321fu-remote=1 wifi=5 acm_fastsim=1"   # everyday use
A7snd="${A7day/fb-half-rate=20/fb-half-rate=60 fb-half-helpers=3} adsp=2 audio=4"   # with sound and the shared screen copy
A7dpu1="$A7snd dpu-scanout=1 vmm-hide=WindowServer"   # 8-bit frames, the display block only read and logged
A7dpu="${A7snd/tb321fu-gpu-level=8/tb321fu-gpu-level=11} dpu-scanout=2 vmm-hide=WindowServer tb321fu-fast-cores=1 tb321fu-touch-screen=1 tb321fu-motion=1 tb321fu-fast-cache=1 tb321fu-bluetooth=1 bt_pcie_srs=2 bt-transport-override=3 cs-lazy=1 tb321fu-backlight=3 tb321fu-battery=2 aks-grace=-1 tb-sleep=1 tb-curve=2"    # the display fetches the compositor's frames itself
A7dpu120="${A7dpu/vsync=60/vsync=120}"                      # the same at the panel's 120 Hz
[ "$RATE" = 120 ] && A7dpu="$A7dpu120"; true   # RATE=120 ./pack-metal.sh
[ -n "$WIFI" ] && A7dpu=${A7dpu/wifi=5/wifi=$WIFI}; true   # WIFI=0 ./pack-metal.sh: a start without the Wi-Fi driver, for tests
for x in $(echo $SWAP); do y=${x%%:*}; z=${x#*:}; A7dpu="${A7dpu/$y/$z}"; done; true   # SWAP="smp=1:smp=0 adsp=2:adsp=0": other options for a test
[ -n "$CLOCK" ] && A7dpu="${A7dpu/initproc-trace=1 /} tb-clock=$CLOCK"; true   # CLOCK=1: the whole system at 24 MHz
