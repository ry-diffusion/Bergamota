# ponytail: binary patch instead of a kernel rebuild; proper fix = GEM_MAX 4096 -> 16384 in BergamotaAdreno.cpp
# Raises the per-client GPU buffer-handle limit 4096 -> 16384 in a COPY of the kernel (original untouched).
import re, subprocess, sys
D='/mnt/d/bergamota/xnu-kernel-26.zip/xnu-kernel/'
SRC=D+'kernel.development.sweet'; DST=D+'kernel.development.sweet.gem'
BASE, OFF = 0xfffffe0007398000, 3751936
txt=subprocess.check_output(['llvm-objdump','-d','--no-show-raw-insn','--start-address=0xfffffe0007c796fc','--stop-address=0xfffffe0007c7c000',SRC],text=True).splitlines()
ins=[]
for l in txt:
    m=re.match(r'\s*([0-9a-f]{16}):\s+(.*)',l)
    if m: ins.append((int(m.group(1),16),re.sub(r'\s*;.*','',m.group(2)).strip()))
def asm(s):
    out=subprocess.check_output(['llvm-mc','-triple=arm64-apple-ios','-show-encoding'],input=s+'\n',text=True)
    return bytes(int(x,16) for x in re.search(r'encoding: \[([^\]]*)\]',out).group(1).replace('0x','').split(','))
k=bytearray(open(SRC,'rb').read()); sites=[]
def fo(va): return OFF+(va-BASE)
def patch(va,old,new):
    o,n=asm(old),asm(new); cur=bytes(k[fo(va):fo(va)+4])
    assert cur==o,(hex(va),old,cur.hex(),o.hex())
    k[fo(va):fo(va)+4]=n; sites.append((hex(va),old,new))
for i,(va,t) in enumerate(ins):
    m=re.fullmatch(r'mov\s+(w\d+), #-0x1001',t)
    if m:
        r=m.group(1); patch(va,t,f'mov {r}, #-0x4001')
        for va2,t2 in ins[i+1:i+14]:
            m2=re.fullmatch(r'cmn\s+(w\d+), #0x1, lsl #12',t2)
            if m2: patch(va2,t2,f'cmn {m2.group(1)}, #0x4, lsl #12'); break
        else: sys.exit('no cmn after '+hex(va))
    elif t=='mov\tw1, #0x60000' or re.fullmatch(r'mov\s+w1, #0x60000',t): patch(va,t,'mov w1, #0x180000')
    elif re.fullmatch(r'cmp\s+x20, #0x60, lsl #12',t): patch(va,t,'cmp x20, #0x180, lsl #12')
    elif re.fullmatch(r'mov\s+w11, #0x1000',t) and va in (0xfffffe0007c79fd0,0xfffffe0007c7b420): patch(va,t,'mov w11, #0x4000')
    elif re.fullmatch(r'and\s+w(25|26), w9, #0xfff',t) and va in (0xfffffe0007c79fdc,0xfffffe0007c7b428): patch(va,t,t.replace('0xfff','0x3fff'))
for s in sites: print(*s)
print(len(sites),'sites'); assert len(sites)==10*2+2+2+2+1, len(sites)
open(DST,'wb').write(k)
