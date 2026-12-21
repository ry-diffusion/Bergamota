#!/bin/sh
# After backboardd restarts (an app crash made the UI respring), wake the display, unlock and go home,
# so the user does not meet a dark lock screen that only the power button wakes. ponytail: polling, 2 s.
T=/usr/local/bin/toybox
pid() { /bin/ps -Ao pid,comm | $T grep "$1" | $T grep -v grep | $T head -1 | $T tr -s ' ' | $T cut -d' ' -f2; }
sb() { pid SpringBoard.app/SpringBoard; }
last=$(pid /usr/libexec/backboardd)$(sb)
while :; do
  sleep 2
  bb=$(pid /usr/libexec/backboardd)$(sb)
  [ -z "$bb" ] && continue
  if [ -n "$last" ] && [ "$bb" != "$last" ]; then
    n=0; while [ -z "$(pid SpringBoard.app/SpringBoard)" ] && [ $n -lt 60 ]; do sleep 2; n=$((n+1)); done
    sleep 10
    for i in 1 2 3; do
      sweettouch home; sleep 2
      sweettouch swipe 187 800 187 150 300; sleep 3
    done
    sweettouch home
    echo "$($T date +%T) respring wake done ($last -> $bb)" >> /private/var/tmp/sweetwake.log
  fi
  last=$bb
done
