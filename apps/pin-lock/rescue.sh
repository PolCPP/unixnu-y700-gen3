#!/bin/sh
# From the Mac: puts the tablet's normal login back at once (PIN screen off, logs in by itself at the next start).
cd "$(dirname "$0")/.."; P=${ACCOUNT_FILES:?a folder with the files name and password of the tablet account}/password
perl -e 'alarm 30; exec @ARGV' ssh -F rsh/conf tab 'sudo -k -S -p "" sh -c "bash \"/Library/Application Support/org.unixnu.OPDUnlock/restore_authdb.sh\" --no-restart --keep-plugin --enable-autologin; killall -9 SecurityAgent SecurityAgentHelper-arm64"' < $P
