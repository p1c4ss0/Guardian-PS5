import struct,zlib,math
def chunk(t,d):
 return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
def pixel(x,y):
 a=abs(x-64)
 if math.hypot(x-64,y-64)>63:return (0,0,0,0)
 if a<41 and 11+a*.34<y<116-a*.53-a**3*.00068:
  if 36<x<91 and abs(y-(79-abs(x-56)*.94))<7:return (15,19,20,255)
  return (198,252,82,255)
 return (15,19,20,255)
def row(y):
 out=bytearray([0])
 for x in range(128):
  vals=[pixel(x+i/4,y+j/4) for i in range(4) for j in range(4)]
  out.extend(sum(v)//16 for v in zip(*vals))
 return out
open('console/shield.png','wb').write(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',128,128,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(map(row,range(128))),9))+chunk(b'IEND',b''))
