P=/sys/bus/platform; ls $P/drivers | grep -iE "dummy|virtual|reg-|alarm|simple" | tr '\n' ' '; echo
cd /sys/devices/platform/soc
for d in aa00000.qcom,vidc ac13000.qcom,cam-cpas b0000000.qcom,cnss-kiwi 1de0000.qcedev 3d00000.qcom,kgsl-3d0; do
 for drv in snd-soc-dummy reg-dummy; do [ -e $P/drivers/$drv ] || continue; echo $drv > $d/driver_override; echo $d > $P/drivers_probe; [ -e $d/driver ] && break; done
 echo "$d -> $(readlink $d/driver)"; done
sleep 1; for i in *interconnect*; do echo "$i $(cat $i/state_synced)"; done
grep -E "^(qns_gemnoc_sf|qns_a1noc_snoc|qns_a2noc_snoc|qnm_aggre1_noc|qnm_aggre2_noc|qnm_snoc_sf|ebi |llcc_mc |chm_apps)" /sys/kernel/debug/interconnect/interconnect_summary
dmesg | tail -15
