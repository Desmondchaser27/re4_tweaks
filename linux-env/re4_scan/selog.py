#!/usr/bin/env python3
# Live logger for the RE4 sound queue (thunk 0x40add0). "run" hooks, logs until SIGTERM/timeout, then restores.
import struct,sys,time,signal,subprocess,os
pid=int(sys.argv[1]); out=sys.argv[2]
THUNK=0x40add0; PAGE=0x31b0000; CODE=PAGE+0xA00; IDX=PAGE+0xBF0; RING=PAGE+0xC00
f=open(f'/proc/{pid}/mem','r+b',0)
def r(a,n): f.seek(a); return f.read(n)
def w(a,b): f.seek(a); f.write(b)
orig=r(THUNK,5); assert orig[0]==0xE9
target=(THUNK+5+struct.unpack('<i',orig[1:])[0])&0xffffffff
assert target==0x96cea0, hex(target)
assert r(PAGE,1)==b'\x60' and not any(r(CODE,0x1600)), 'scratch area not free'
asm=f'''
.intel_syntax noprefix
start:
 pushfd
 pushad
 mov eax,1
 lock xadd dword ptr [{IDX}],eax
 mov ebx,eax
 and eax,127
 shl eax,5
 lea edi,[eax+{RING}]
 mov eax,dword ptr [0xc05f3c]
 mov eax,[eax+0x530c]
 mov [edi+4],eax
 mov eax,[esp+0x24]
 mov [edi+8],eax
 mov eax,[esp+0x28]
 mov [edi+12],eax
 mov eax,[esp+0x2c]
 mov [edi+16],eax
 xor ecx,ecx
 xor edx,edx
 mov esi,[esp+8]
 cmp esi,dword ptr fs:[8]
 jb done
 mov eax,dword ptr fs:[4]
 sub eax,8
 cmp esi,eax
 ja done
 mov ecx,[esi+4]
 mov ebp,[esi]
 cmp ebp,esi
 jbe done
 cmp ebp,eax
 ja done
 mov edx,[ebp+4]
done:
 mov [edi+20],ecx
 mov [edi+24],edx
 inc ebx
 mov [edi],ebx
 popad
 popfd
'''
open('stub.s','w').write(asm)
subprocess.run('as --32 -o stub.o stub.s && objcopy -O binary -j .text stub.o stub.bin',shell=True,check=True)
code=open('stub.bin','rb').read()
code+=b'\xE9'+struct.pack('<i',target-(CODE+len(code)+5))
assert len(code)<0x1F0
w(CODE,code); assert r(CODE,len(code))==code
stop=[False]
signal.signal(signal.SIGTERM,lambda *a:stop.__setitem__(0,True)); signal.signal(signal.SIGINT,lambda *a:stop.__setitem__(0,True))
w(THUNK+1,struct.pack('<i',CODE-(THUNK+5)))
log=open(out,'w',buffering=1); log.write('# seq frame bank cue caller parent grandparent\n')
seen=struct.unpack('<I',r(IDX,4))[0]; end=time.time()+3600
try:
    while not stop[0] and time.time()<end:
        n=struct.unpack('<I',r(IDX,4))[0]
        if n-seen>128: log.write(f'# lost {n-seen-128}\n'); seen=n-128
        while seen<n:
            s,fr,ret,a1,a2,p1,p2,_=struct.unpack('<8I',r(RING+(seen&127)*32,32))
            if s!=seen+1: break
            log.write(f'{s} {fr} {a1:#x} {a2:#x} {ret:#x} {p1:#x} {p2:#x}\n'); seen+=1
        time.sleep(0.003)
finally:
    w(THUNK,orig); log.write('# unhooked\n')
