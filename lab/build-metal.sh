#!/bin/zsh
# build-metal.sh - build the graphics driver from ws/NativeMetal-preview (upstream pin + ws/device/patches/nativemetal) into ws/nmbuild/out/metal.
# Afterwards put it in the add-on (addon-replace.py) and its cdhash in the trust cache (trust-append-module.py), then stage.
cd ~/unixnu-tb321fu; . ./env.sh; export RUSTUP_HOME=$PWD/rust/rustup CARGO_HOME=$PWD/rust/cargo GITHUB_WORKSPACE=$PWD/ws/nmbuild
export PATH="$CARGO_HOME/bin:$PATH"; cd ws/nmbuild
[ -d out/metal ] && { rm -rf out/metal-old; mv out/metal out/metal-old; }
nice -n 5 bash build-metal.sh > build.log 2>&1; r=$?; tail -30 build.log | grep -E "PASS|cdhash|rror"; exit $r
