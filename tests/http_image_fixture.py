"""Tiny public elf2bin-layout fixture; CRC cross-checked with pinned SDK elf2bin.

This is data, not executable firmware or a device acceptance image.
"""
import hashlib,struct

def valid_image():
 def image(segments,entry):
  b=bytearray(struct.pack('<BBBBI',0xe9,len(segments),0,0x40,entry));check=0xef
  for address,data in segments:
   b+=struct.pack('<II',address,len(data))+data
   for value in data:check^=value
  while len(b)%16!=15:b+=b'\0'
  return b+bytes([check])
 b=image([(0x4010f000,bytes(4)),(0x3fff20b8,bytes(4))],0x4010f000)
 b+=bytes([0xaa])*(4096-len(b))
 b+=image([(0x40201010,bytes(8)),(0x40100000,bytes(4)),(0x401001a8,bytes(4)),(0x3ffe8000,bytes(4)),(0x3ffe8e90,bytes(4))],0x40100000)
 b[4112:4120]=struct.pack('<II',4176,0xd29d2fa5)
 assert hashlib.sha256(b).hexdigest()=='287581329dfe38b546abf98f106b99eb7ac8de952091c45bb7be4f95db8681b4'
 return bytes(b)
