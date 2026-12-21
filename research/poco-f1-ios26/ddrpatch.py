# ponytail: binary patch instead of a kernel rebuild; proper fix = the same rh_cmds call in sweet_rpmh.c.
# Hooks the touch thread's ldoc11 vote and adds full MC0+SH0 bandwidth votes (SDM845, cmd-db addresses of this phone).
import struct, subprocess, sys
K='/mnt/d/bergamota/xnu-kernel-26.zip/xnu-kernel/kernel.development.sweet'
BASE, OFF, SIZE = 0xfffffe0007398000, 3751936, 10321920
SITE, VREG, CMDS = 0xfffffe00076488ec, 0xfffffe000762f514, 0xfffffe000762e728  # first ARC vote of the modem boot
asm='''stp x29,x30,[sp,#-16]!
mov x29,sp
nop
str x0,[sp,#-16]!
adr x0,addrs
adr x1,vals
mov w2,#2
nop
ldr x0,[sp],#16
ldp x29,x30,[sp],#16
ret
addrs: .word 0x50000, 0x5003c
vals: .word 0x6fffffff, 0x6fffffff
'''
open('/tmp/t.s','w').write(asm)
subprocess.run(['llvm-mc','-triple=arm64-apple-ios','-filetype=obj','/tmp/t.s','-o','/tmp/t.o'],check=True)
subprocess.run(['llvm-objcopy','--dump-section=__TEXT,__text=/tmp/t.bin','/tmp/t.o','/tmp/t.out'],check=True)
code=bytearray(open('/tmp/t.bin','rb').read())
k=bytearray(open(K,'rb').read())
seg=k[OFF:OFF+SIZE]
end=len(seg.rstrip(b'\0')); cave=(end+0x40)&~15
assert cave+len(code)<=SIZE, 'no cave: %d free'%(SIZE-end)
cva=BASE+cave
bl=lambda pc,t: struct.pack('<I',0x94000000|(((t-pc)>>2)&0x3ffffff))
so=OFF+SITE-BASE
assert bytes(k[so:so+4])==bl(SITE,VREG), 'call site mismatch'
code[8:12]=bl(cva+8,VREG); code[28:32]=bl(cva+28,CMDS)
k[OFF+cave:OFF+cave+len(code)]=code
k[so:so+4]=bl(SITE,cva)
open(K+'.ddr','wb').write(k)
print('cave',hex(cva),'len',len(code),'free',SIZE-end)
