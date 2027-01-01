#!/bin/zsh
# SPDX-License-Identifier: BSD-2-Clause-Patent
# run.sh   core-calls and install.sh in made-up homes with a made-up kernel; all cases at once, some seconds
T0=${0:A:h}; cd $T0; P=${T0:h}; W=$(mktemp -d /tmp/core-calls-test.XXXXXX); PATH=$T0/fake:$PATH
no() { print "  NOT: $*" >> $FAKE/bad }
must() { eval "$2" || no "$1" }
world() { export FAKE=$W/$1/kernel STATE=$W/$1/state; mkdir -p $FAKE; cp $P/core-calls $W/$1/; C=$W/$1/core-calls; print AAAAAAAA-1 > $FAKE/boot; print 0 > $FAKE/mode; report 1 0 5 600 }
report() { print "ipi way=sgi strikes=$2\nprobe runs=1\ncore 0 sent=1000 sgi_sent=400 x=1/2\ncore 1 sent=1000 sgi_sent=600\nauto wanted=1 state=on sets=1 probes=$3 ons=$1 refused=0 gaveup=0 struck=0 sleeps=2 wakes=2 on_s=$4 last=0 next_ms=0" > $FAKE/report }
lines() { grep -cE "$1" $FAKE/log 2>/dev/null || true }
upto() { local i; for i in {1..200}; do eval "$1" && return; sleep .05; done; no "ten seconds without: $1" }      # waits for what must come, not for a time
login() { touch $FAKE/log; local w="asked the kernel|Stays off|has no|refused"; local b=$(lines $w); CORE_CALLS_TICK=$1 $C >> $FAKE/log 2>&1 & job=$!; upto "(( \$(lines '$w') > $b ))"; [[ -z $2 ]] || upto "$2" }
saved() { upto "[[ ! -e \$STATE/mark ]] && grep -q '$1' \$STATE/now" }
logout() { kill $job; wait $job 2>/dev/null }
crash() { kill -9 $job; wait $job 2>/dev/null; pkill -9 -P $job 2>/dev/null; print $1 > $FAKE/boot; print 0 > $FAKE/mode; report 0 0 0 0 }
orders() { cat $FAKE/orders 2>/dev/null | tr '\n' ';' }
usual() { world usual; login 2; must "a mark before the ten minutes are over" '[[ -s $STATE/mark ]]'; must "the mark is on the disk before 1 is set" '[[ $(orders) == "set 1 mark=yes synced=yes;" ]]'; upto '[[ ! -e $STATE/mark ]]'; logout
  must "0 at the end" '[[ $(orders) == *"set 0 "* ]]'; must "clean" 'grep -q "end=clean" $STATE/now'; must "nothing told" '[[ ! -e $FAKE/told ]]'; must "good" '$C status | grep -q "^GOOD so far"' }
crashed() { world crashed; login 100 '[[ -s $STATE/now ]]'; crash BBBBBBBB-2; login 1; sleep 2; must "held" '[[ -s $STATE/held && ! -e $STATE/mark ]]'; must "not switched on" '[[ $(orders) == "set 1 mark=yes synced=yes;" ]]'; must "said once" '[[ $(wc -l < $FAKE/told) -eq 1 ]]'; must "status says so" '$C status | grep -q "^HELD" && $C status | grep -q "^LOOK"'
  logout; print CCCCCCCC-3 > $FAKE/boot; login 1; must "held at the login after that too" '[[ -s $STATE/held && $(orders) == "set 1 mark=yes synced=yes;" ]]'; print 1 > $FAKE/local.core-calls.again; upto '[[ $(orders) == *";set 1 "* ]]'; must "again: on" '[[ $(orders) == *";set 1 "* && ! -e $STATE/held ]]'; must "the wish is used up" '[[ $(cat $FAKE/local.core-calls.again) == 0 ]]'; logout }
again() { world again; login 100; crash BBBBBBBB-2; login 1; logout; $C again > /dev/null; login 100; must "on after again" '[[ $(orders) == *";set 1 "* ]]'; logout }
killed() { world killed; login 100; kill -9 $job; login 100; must "killed without a restart of the tablet: no crash" '[[ ! -e $STATE/held && $(orders) == *";set 1 "* ]]'; logout }
late() { world late; login 1 '[[ ! -e $STATE/mark ]]'; crash BBBBBBBB-2; login 100; must "a crash after ten good minutes does not hold it" '[[ ! -e $STATE/held && $(orders) == *";set 1 "* ]]'; must "but status shows it" '$C status | grep -q "ended without a word.*20" && $C status | grep -q "^LOOK"'; logout }
strike() { world strike; login 1; print 2 > $FAKE/mode; report 1 1 5 600; upto '[[ -s $FAKE/told ]]'; sleep 2; must "told once" '[[ $(wc -l < $FAKE/told) -eq 1 ]]'; logout; must "status" '$C status | grep -q "strikes 1" && $C status | grep -q "^Starts with a strike: 20" && $C status | grep -q "^LOOK"' }
older() { world older; rm $FAKE/mode; login 1; sleep .5; must "an older kernel: ends, no mark" '! kill -0 $job 2>/dev/null && [[ ! -e $STATE/mark ]] && grep -q "has no" $FAKE/log'; must "status too" '$C status | grep -q "has no"' }
refuses() { world refuses; touch $FAKE/refuses; login 1; sleep .5; must "refused: no mark, said" '[[ ! -e $STATE/mark && -s $FAKE/told ]] && ! kill -0 $job 2>/dev/null' }
byhand() { world byhand; login 1; print 0 > $FAKE/mode; upto 'grep -q somebody $FAKE/log'; sleep 1.5; must "0 by hand stays" '[[ $(orders) == "set 1 mark=yes synced=yes;" ]] && grep -q somebody $FAKE/log'; logout }
early() { world early; CORE_CALLS_TICK=100 $C >> $FAKE/log 2>&1 & job=$!; upto '[[ -e $STATE/mark || -e $STATE/mark.new ]]'; logout; sleep .5; must "ended while it starts: no mark is left" '[[ ! -e $STATE/mark && -d $STATE ]] && ! kill -0 $job 2>/dev/null' }
sums() { world sums; login 1; report 3 0 4 7200; saved ons=3; logout; report 4 0 4 7300; login 100; logout; print BBBBBBBB-2 > $FAKE/boot; report 2 0 3 3600; login 1; saved ons=2; s=$($C status); logout; must "sums by start, not by login: $s" '[[ $s == *"2 starts of the tablet since 20"*", 3.0 hours on"*"probes 7, switched on 6,"*"sleeps 4,"*"50 % of the calls"*"GOOD so far"* ]]'; print $s > $W/status-example.txt }
# what launchd would start: the words of ProgramArguments, one a line, and nothing else
words() { local i n=$(plutil -extract ProgramArguments raw "$1"); for ((i = 0; i < n; i++)) { plutil -extract ProgramArguments.$i raw "$1" } }
asplist() { local a; a=("${(@f)$(words "$D/agent.plist")}"); must "$1: one word in ProgramArguments, the program" '[[ $(plutil -extract ProgramArguments raw "$D/agent.plist") == 1 && ${a[1]} == "$D/core-calls" && -x ${a[1]} ]]'
  : > $FAKE/log; rm -f $FAKE/orders; CORE_CALLS_TICK=100 "${a[@]}" >> $FAKE/log 2>&1 & job=$!; upto '[[ -s $FAKE/orders ]] || ! kill -0 $job 2>/dev/null'; must "$1: started as launchd does it switches on, no usage text" 'kill -0 $job 2>/dev/null && [[ $(orders) == "set 1 mark=yes "* ]] && ! grep -q "core-calls status" $FAKE/log'; logout }
installs() { world installs; export HOME=$W/installs/home; T="$HOME/Library/Application Support/Tablet Controls"; D="$T/Add-ons/Core Calls"; export STATE="$D/state"; off=$FAKE/local.tablet-controls.AddOnsOff
  $P/install.sh > $FAKE/out; must "not without the panel" 'grep -q "not installed" $FAKE/out'; mkdir -p "$T/Parts"; $P/install.sh > $FAKE/out || no "install"; must "there, and not switched off" '[[ -x "$D/core-calls" && ! -s $off ]]'; asplist first
  $P/install.sh > $FAKE/out || no "a second time"; must "again: stays switched on, keeps its notes" '[[ ! -s $off && -d $STATE ]]'; asplist again
  cp $P/agent.plist "$D/agent.plist"; plutil -insert ProgramArguments.0 -string "$D/core-calls" "$D/agent.plist"; must "the faulty file of before has two words" '[[ $(plutil -extract ProgramArguments raw "$D/agent.plist") == 2 ]]'; $P/install.sh > $FAKE/out || no "over the faulty one"; asplist repaired
  print '"Core Calls"' > $off; $P/install.sh > $FAKE/out || no "switched off"; must "somebody switched it off: stays off" '[[ $(cat $off) == "\"Core Calls\"" ]]'; rm -rf "$D"; $P/install.sh > $FAKE/out; must "off also when its folder was gone" '[[ $(cat $off) == "\"Core Calls\"" && -x "$D/core-calls" ]]'
  [[ -z $PANEL ]] || { print 'import Foundation\nlet all = AddOn.all(in: URL(fileURLWithPath: CommandLine.arguments[1]), stored: { _, _ in nil })\nprint(all.map { "\\($0.id)|\\($0.title)|\\($0.job)|\\($0.settings.count)" })' > $W/main.swift; swiftc -Onone $PANEL/src/AddOn.swift $W/main.swift -o $W/look 2>$FAKE/swift; must "the panel's own reader takes it" '$W/look "$T/Add-ons" | grep -qF "Core Calls|Quicker core calls|local.core-calls|1"' } }
all=(usual crashed again killed late strike older refuses byhand early sums installs); for c in $all; do ( $c ) & done 2>/dev/null; wait
n=0; for c in $all; do if [[ -s $W/$c/kernel/bad ]]; then print "BAD $c"; cat $W/$c/kernel/bad; tail -3 $W/$c/kernel/log 2>/dev/null; ((n++)); else print "ok  $c"; fi; done; print "kept in $W"; exit $((n > 0))
