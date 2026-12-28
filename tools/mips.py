"""mips.py EXE FROM [N]: the console's instructions (run with ~/tools/recomp-venv/bin/python)"""
import sys,struct,capstone
b=open(sys.argv[1],'rb').read(); base=struct.unpack_from('<I',b,24)[0]; a=int(sys.argv[2],16); n=int(sys.argv[3]) if len(sys.argv)>3 else 40
m=capstone.Cs(capstone.CS_ARCH_MIPS,capstone.CS_MODE_MIPS32|capstone.CS_MODE_LITTLE_ENDIAN); m.skipdata=True
for i in m.disasm(b[2048+a-base:2048+a-base+4*n],a): print('%x %s %s'%(i.address,i.mnemonic,i.op_str))
