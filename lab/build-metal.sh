#!/bin/zsh
# build-metal.sh - build the graphics driver from ws/NativeMetal-preview (upstream pin + ws/device/patches/nativemetal) into ws/nmbuild/out/metal.
# Afterwards put it in the add-on (addon-replace.py) and its cdhash in the trust cache (trust-append-module.py), then stage.
cd ~/unixnu-tb321fu; . ./env.sh; export RUSTUP_HOME=$PWD/rust/rustup CARGO_HOME=$PWD/rust/cargo GITHUB_WORKSPACE=$PWD/ws/nmbuild
export PATH="$CARGO_HOME/bin:$PATH"; cd ws/nmbuild
[ -d out/metal ] && { rm -rf out/metal-old; mv out/metal out/metal-old; }
# The recipe itself (order of the inputs, flags, IOGPU stub, signature) is the step "Metal bundle" of .github/workflows/package.yml and is taken from there, so there is only one.
# Mesa's archives must be there already: the steps "NativeMetal" and "Mesa" of the same workflow make them.
python3 -I - "$GITHUB_WORKSPACE/device/.github/workflows/package.yml" > build-metal.sh <<'E' || exit 1
import re, sys, textwrap
found = [step for step in re.split(r'\n      - ', open(sys.argv[1]).read()) if step.startswith('name: Metal bundle\n')]
if len(found) != 1: sys.exit('package.yml has no single step "Metal bundle"')
print('cd "$GITHUB_WORKSPACE"\n' + textwrap.dedent(found[0].split('run: |\n', 1)[1]))
E
nice -n 5 bash build-metal.sh > build.log 2>&1; r=$?; tail -30 build.log | grep -E "PASS|cdhash|rror"; exit $r
