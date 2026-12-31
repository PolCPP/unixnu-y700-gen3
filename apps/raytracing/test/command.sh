#!/bin/zsh -f
# SPDX-License-Identifier: MIT
# command.sh - the command raytracing with a preferences file of its own, never the user's list
cd ${0:A:h}/..; T=$(mktemp -d); export RAYTRACING_DOMAIN=$T/list.plist; bad=0 n=0
ck() { (( n++ )); if [[ $2 == ${~3} ]]; then print "ok  $1"; else print "BAD $1: $2"; (( bad++ )); fi }
r() { ./raytracing "$@" 2>&1; print "=$?" }
app() { mkdir -p "$T/$1/Contents"; /usr/bin/plutil -create xml1 "$T/$1/Contents/Info.plist"; [[ -n $2 ]] && /usr/bin/plutil -insert CFBundleIdentifier -string $2 "$T/$1/Contents/Info.plist"; }
app "My Game.app" org.example.game; app None.app ""
ck "empty list" "$(r list)" "No app is chosen.*=0"
ck "on, by identifier" "$(r on org.a.One)" "org.a.One gets*=0"
ck "on, by place, a space in it" "$(r on "$T/My Game.app")" "org.example.game gets*=0"
ck "on, place with a slash at the end" "$(r on "$T/My Game.app/")" "*chosen already*=0"
ck "on again, other letters" "$(r on ORG.A.one)" "*chosen already*=0"
ck "list" "$(r list)" $'org.a.One\norg.example.game\n=0'
ck "the file holds an array" "$(plutil -extract NativeMetalRayTracingApps json -o - $T/list.plist)" '\["org.a.One","org.example.game"\]'
ck "off" "$(r off org.a.one)" "*no longer*=0"
ck "off what was not chosen" "$(r off org.z.z)" "*was not chosen*=0"
ck "list after off" "$(r list)" $'org.example.game\n=0'
ck "no such app" "$(r on Nosuchapp)" "*no app named*=1"
ck "no such place" "$(r on /nowhere/A.app)" "*no app at*=1"
ck "an app without identifier" "$(r on $T/None.app)" "*=1"
ck "an app of the system" "$(r on /System/Applications/Chess.app)" "*belongs to macOS*=1"
ck "WebKit's helper" "$(r on com.apple.WebKit.GPU)" "*never*=1"
ck "signs that do not belong there" "$(r on 'org.a.b;rm')" "*=1"
ck "a dash in front" "$(r on -array.x)" "*=1"
ck "no words" "$(r)" "*on APP*=2"; ck "one word too few" "$(r on)" "*on APP*=2"; ck "unknown word" "$(r maybe x)" "*on APP*=2"
ck "list unchanged" "$(r list)" $'org.example.game\n=0'
/usr/bin/defaults write $T/list NativeMetalRayTracingApps -string org.one.word; ck "one word instead of a list" "$(r list)" $'org.one.word\n=0'
ck "and one more" "$(r on org.two)" "*gets*=0"; ck "makes a list" "$(r list)" $'org.one.word\norg.two\n=0'
r off org.two > /dev/null; r off org.one.word > /dev/null; ck "empty again" "$(r list)" "No app is chosen.*=0"
/usr/bin/defaults write $T/list Other -string stays; r on org.a.b > /dev/null; ck "other keys stay" "$(defaults read $T/list Other)" stays
print "RESULT: $n checks, $bad wrong"; rm -rf $T; exit $(( bad != 0 ))
