# ponytail: binary graft = xnu patch 1132 for the sweet kernel (gem-patched copy in, scr copy out; originals untouched)
import re, subprocess, struct
D='/mnt/d/bergamota/xnu-kernel-26.zip/xnu-kernel/'
SRC=D+'kernel.development.sweet.gem'; DST=D+'kernel.development.sweet.scr'
BASE, OFF = 0xfffffe0007398000, 3751936
fo=lambda va: OFF+(va-BASE)
k=bytearray(open(SRC,'rb').read()); hook=open('/mnt/d/bergamota/scr/hook.bin','rb').read()
def asm(s):
    out=subprocess.check_output(['llvm-mc','-triple=arm64-apple-ios','-show-encoding'],input=s+'\n',text=True)
    return b''.join(bytes(int(x,16) for x in m.replace('0x','').split(',')) for m in re.findall(r'encoding: \[([^\]]*)\]',out))
def put(va,b,old=None):
    cur=bytes(k[fo(va):fo(va)+len(b)])
    assert old is None or cur==old,(hex(va),cur.hex(),old.hex()); k[fo(va):fo(va)+len(b)]=b
def B(pc,t,op=0x14000000): return struct.pack('<I',op|(((t-pc)>>2)&0x3ffffff))
HOOK,C2=0xfffffe0007d6f600,0xfffffe0007d6f800
put(HOOK,hook,bytes(len(hook)))                                    # cave must be empty
c2=asm('movz x17, #0xb740\nmovk x17, #0x821, lsl #16\nmovk x17, #0xfe00, lsl #32\nmovk x17, #0xffff, lsl #48\nldr x17, [x17]\ncmp x16, x17')
pc=C2+len(c2); beq=struct.pack('<I',0x54000000|((((0xfffffe0007639fb8-pc)>>2)&0x7ffff)<<5)); pc+=4
c2+=beq+asm('str x17, [x15, x14, lsl #3]'); pc=C2+len(c2)
c2+=B(pc,0xfffffe000763a05c)
put(C2,c2,bytes(len(c2)))
put(0xfffffe00076432fc,B(0xfffffe00076432fc,HOOK,0x94000000),B(0xfffffe00076432fc,0xfffffe000763b780,0x94000000))  # replaces: bl dma_alloc
put(0xfffffe000763a058,B(0xfffffe000763a058,C2),asm('str xzr, [x15, x14, lsl #3]'))
open(DST,'wb').write(k); print('ok',len(hook),len(c2))
