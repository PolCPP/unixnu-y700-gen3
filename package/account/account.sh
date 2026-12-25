# SPDX-License-Identifier: GPL-2.0-or-later
# Once: make the owner's local account with macOS's own tools and mark Setup Assistant done, which never draws a window on
# this tablet. names, hash.plist and skip.plist are made on the owner's computer; hash.plist
# holds a salted hash, never the password.
exec >/dev/console 2>&1
say() { echo "tb321fu account: $*"; }
K=/private/var/ngpu/account
done_mark=/private/var/db/.AppleSetupDone
[ -f $K/names ] || exit 0
{ read -r user; read -r real; read -r zone; } < $K/names
case "$user" in ""|*[!a-z0-9]*) say "bad short name"; exit 0;; esac
fail() { say "failed: $*"; exit 0; }
hide() { sed "s/$user/NAME/g" | cut -c1-200 | while read -r line; do say "$1 $line"; done; }
known() { /usr/bin/id -u "$user" >/dev/null 2>&1; }
limited() { "$@" & p=$!; ( sleep 40; kill -9 $p ) >/dev/null 2>&1 & w=$!; wait $p; r=$?; kill $w 2>/dev/null; return $r; }
# macOS sets a password only with the security chip, which this tablet lacks, and takes one whose salted hash the record holds.
password() {
    /usr/bin/osascript -l JavaScript $K/hash.js "$user" $K/hash.plist 2>&1 | hide hash:
}
if [ -e $done_mark ]; then
    known && password; rm -f $K/names $K/hash.plist; sync; say "done, setup was finished before"; exit 0
fi
H=/Users/$user
if [ -e "$H" ] && ! [ -e "$H/.skipbuddy" ]; then fail "a home of that name exists"; fi
if ! known; then
    limited /usr/sbin/sysadminctl -addUser "$user" -fullName "$real" -UID 501 -home "$H" -shell /bin/zsh -admin 2>&1 | hide sysadminctl:
fi
if ! known; then
    say "sysadminctl made no record, dscl next"
    R=/Users/$user
    { /usr/bin/dscl . -create $R && /usr/bin/dscl . -create $R RealName "$real" && /usr/bin/dscl . -create $R UniqueID 501 &&
      /usr/bin/dscl . -create $R PrimaryGroupID 20 && /usr/bin/dscl . -create $R NFSHomeDirectory "$H" &&
      /usr/bin/dscl . -create $R UserShell /bin/zsh; } 2>&1 | hide dscl:
fi
known || fail "no record"
/usr/sbin/dseditgroup -o edit -a "$user" -t user admin 2>&1 | hide dseditgroup:
password
T="/System/Library/Templates/Data/Library/User Template"
mkdir -p "$H" || fail "home"
for part in Non_localized English.lproj; do [ -d "$T/$part" ] && { /usr/bin/ditto "$T/$part" "$H" || fail "home $part"; }; done
touch "$H/.skipbuddy"
chown -R 501:20 "$H"; chmod 750 "$H"
for d in Desktop Documents Downloads Library Movies Music Pictures; do [ -d "$H/$d" ] && chmod 700 "$H/$d"; done
[ -d "$H/Public" ] && chmod 755 "$H/Public"; [ -d "$H/Public/Drop Box" ] && chmod 733 "$H/Public/Drop Box"
M="/Library/Managed Preferences"
mkdir -p "$M" && install -o root -g wheel -m 644 $K/skip.plist "$M/com.apple.SetupAssistant.managed.plist" || say "no managed skip list"
/usr/bin/defaults write /Library/Preferences/.GlobalPreferences AppleLanguages -array en-ES
/usr/bin/defaults write /Library/Preferences/.GlobalPreferences AppleLocale en_ES
[ -e "/var/db/timezone/zoneinfo/$zone" ] && ln -sfh "/var/db/timezone/zoneinfo/$zone" /private/var/db/timezone/localtime
/usr/bin/id "$user" 2>&1 | hide id:
touch $done_mark && chmod 644 $done_mark || fail "mark"
rm -f $K/names $K/hash.plist
sync; sync; sleep 1
say "done, restart now"
