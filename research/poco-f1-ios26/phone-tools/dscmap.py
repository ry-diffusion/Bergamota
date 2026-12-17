import struct,bisect,sys
f=open('D:/bergamota/dsc/dyld_shared_cache_arm64e','rb').read()
io,ic=struct.unpack_from('<II',f,0x1c0)
if not ic: io,ic=struct.unpack_from('<II',f,0x18)
im=[]
for i in range(ic):
    a,_,_,po,_=struct.unpack_from('<QQQII',f,io+i*32)
    p=f[po:f.index(b'\0',po)].decode()
    im.append((a,p))
im.sort(); ad=[a for a,_ in im]
def lk(x):
    i=bisect.bisect_right(ad,x)-1
    return im[i][1].split('/')[-1], hex(x-im[i][0])
SL=0
for x in sys.argv[1:]:
    u=int(x,16)-SL; n,o=lk(u); print(x,n,o)
