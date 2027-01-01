#!/bin/sh
# On the tablet, as root, from the unpacked kit: puts the parts in place. Does not switch the PIN screen on.
set -e; cd "$(dirname "$0")"
D="/Library/Application Support/org.unixnu.OPDUnlock"; B="$D/backup"; L=/Library/LaunchDaemons/org.unixnu.opd-unlockd.plist; U=$(id -un 501); H=$(dscl . -read /Users/$U NFSHomeDirectory | awk '{print $2}')
mkdir -p "$D" "$B" /usr/local/bin /Library/Security/SecurityAgentPlugins; chmod 700 "$D" "$B"
for r in system.login.console system.login.screensaver; do
  [ -s "$B/$r.plist" ] || { security authorizationdb read $r > "$B/$r.new" 2>/dev/null; plutil -lint -s "$B/$r.new"; ! grep -q OPDUnlock "$B/$r.new"; chmod 600 "$B/$r.new"; mv "$B/$r.new" "$B/$r.plist"; }
  cp "$B/$r.plist" "$H/login-backup-$r.plist"; chown $U "$H/login-backup-$r.plist"
done
grep -q loginwindow:login "$B/system.login.console.plist"
launchctl bootout system/org.unixnu.opd-unlockd 2>/dev/null || true
P=/Library/Security/SecurityAgentPlugins/OPDUnlockPlugin.bundle; rm -rf $P; cp -R OPDUnlockPlugin.bundle $P
cp opd-unlockd restore_authdb.sh "$D/"; cp opd-unlock-ctl /usr/local/bin/; cp org.unixnu.opd-unlockd.plist $L
A="$H/Library/LaunchAgents/local.pinlock.agent.plist"; launchctl bootout gui/501/local.pinlock.agent 2>/dev/null || true; pkill -x pin-lock || true   # launchd refuses a changed program once, with a crash message
rm -rf "/Applications/PIN Lock.app"; cp -R "PIN Lock.app" /Applications/
chown -R root:wheel $P "$D" /usr/local/bin/opd-unlock-ctl $L "/Applications/PIN Lock.app"; chmod 755 "$D/opd-unlockd" "$D/restore_authdb.sh" /usr/local/bin/opd-unlock-ctl; chmod 644 $L
[ -e "$D/used" ] || touch "$D/trial"; rm -f "$D/rescued"
# Install the shipped sleep-lock agent on a fresh installation; preserve existing user settings.
if [ ! -e "$A" ] && [ ! -L "$A" ]; then
  [ -d "${A%/*}" ] || install -d -m 755 -o "$U" "${A%/*}"
  install -m 644 -o "$U" local.pinlock.agent.plist "$A"
fi
[ ! -e "$A" ] || launchctl bootstrap gui/501 "$A" || true
launchctl bootstrap system $L; sleep 1; launchctl print system/org.unixnu.opd-unlockd | grep -E 'state|pid' | head -2
ls -la "$D" "$B"; echo INSTALLED
