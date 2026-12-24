# repeatable scroll benchmark: fresh Settings, scroll 10x, screenshots b0/b1 prove it moves
S="ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o BatchMode=yes -o ConnectTimeout=8 -o LogLevel=ERROR root@PHONE_IP"
shot(){ $S '/usr/local/bin/sweetshot /private/var/tmp/shot.png 3 >/dev/null 2>&1; cat /private/var/tmp/shot.png' > /mnt/d/bergamota/$1; }
$S 'T=/usr/local/bin/toybox; for p in $(/bin/ps -Ao pid,comm | $T grep "/Preferences$" | $T cut -c1-5); do kill -9 $p; done; : > /private/var/tmp/bgmtl.perf; sweettouch home; sleep 2; sweettouch swipe 187 810 187 100 300; sleep 3; sweettouch home; sleep 2; sweetopen com.apple.Preferences >/dev/null; sleep 20'
shot b0.png
$S 'sweettouch swipe 187 600 187 250 300; sleep 2'; shot b1.png
$S 'cd /private/var/tmp; : > bgmtl.log; i=0; while [ $i -lt 10 ]; do sweettouch swipe 187 650 187 200 250; sweettouch swipe 187 200 187 650 250; i=$((i+1)); done; /usr/local/bin/toybox grep -E "perf:|frames:" bgmtl.log > bench.log; /usr/local/bin/toybox cat bench.log' > /mnt/d/bergamota/bench.log
python3 - <<'PY'
import re
L=open('/mnt/d/bergamota/bench.log').read().split('\n')
rows=[]
for l in L:
    m=re.search(r'perf: ([\d.]+) cbuf/s, ([\d.]+) draws.*encode (\d+) ms, submit (\d+) ms, gpu wait (\d+) ms, between (\d+)',l)
    if m and float(m[2])>20: rows.append([float(x) for x in m.groups()])
n=sum(r[0] for r in rows) or 1
print('busy windows',len(rows),'fps avg %.1f'%(n/max(len(rows),1)),'draws %.0f'%(sum(r[1] for r in rows)/max(len(rows),1)),
      'per frame ms: encode %.1f submit %.1f wait %.1f idle %.1f'%tuple(sum(r[i] for r in rows)/n for i in (2,3,4,5)))
PY
