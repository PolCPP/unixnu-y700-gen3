#!/bin/sh
# Exercise only the actual install-agent block, never the privileged installer.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
U=$(id -un)
cp app/local.pinlock.agent.plist "$tmp/"
awk '/^# Install the shipped sleep-lock agent/{take=1;next} take {print} take && /^fi$/{exit}' install.sh > "$tmp/install-agent.sh"
[ -s "$tmp/install-agent.sh" ]
cd "$tmp"
A="$tmp/fresh/Library/LaunchAgents/local.pinlock.agent.plist"
mkdir "$tmp/fresh"
. ./install-agent.sh
cmp local.pinlock.agent.plist "$A"
printf 'unchanged\n' > "$A"
. ./install-agent.sh
[ "$(cat "$A")" = unchanged ]
B="$tmp/fresh/Library/LaunchAgents/other"
ln -s "$B" "$A.link"
A="$A.link"
. ./install-agent.sh
[ -L "$A" ] && [ ! -e "$B" ]
echo '3 checks: first install, existing agent, dangling symlink; all passed'
