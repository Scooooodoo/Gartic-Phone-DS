"""Lossless LZO1X M2/M3/M4 stream for the existing signed Download Station receiver.

The host binding record is forced into literals; matches may neither cover it
nor refer to it. The host can therefore bind the compressed copy directly.
No runtime compressor or external Python dependency is required.
"""
from collections import deque
import struct
MAGIC=b'LZOn\0/\xf1q'

def compress(data, protected=()):
    data=bytes(data);n=len(data);out=bytearray();table={};pending=0;pos=0;last_offset=None
    def protected_at(at):return any(a<=at<b for a,b in protected)
    def limit(at, length):
        for a,b in protected:
            if a<=at<b:return 0
            if at<a: length=min(length,a-at)
        return length
    def index(at):
        if at+3>n or protected_at(at):return
        key=data[at:at+3];chain=table.get(key)
        if chain is None:chain=table[key]=deque(maxlen=256)
        chain.append(at)
    def extension(value):
        while value>255:out.append(0);value-=255
        out.append(value)
    def literals(a,b):
        count=b-a
        if not count:return
        if not out and count<=238:out.append(17+count)
        elif count<=3:
            assert last_offset is not None
            out[last_offset]|=count
        elif count<=18:out.append(count-3)
        else:out.append(0);extension(count-18)
        out.extend(data[a:b])
    def match(pos):
        best_at=best_len=0;max_len=limit(pos,n-pos)
        if pos>=4 and max_len>=3:
            chain=table.get(data[pos:pos+3],())
            for at in reversed(chain):
                if pos-at>49151:break
                ceiling=limit(at,max_len)
                if ceiling<3 or ceiling<=best_len:continue
                length=3
                while length<ceiling and data[at+length]==data[pos+length]:length+=1
                if length==3 and pos-at>2048:continue
                if length>best_len:best_at,best_len=at,length
                if length==max_len:break
        return best_at,best_len
    while pos<n:
        best_at,best_len=match(pos)
        if 3<=best_len<16 and pos+1<n and match(pos+1)[1]>best_len+1:best_len=0
        if best_len<3:
            index(pos);pos+=1;continue
        literals(pending,pos)
        distance=pos-best_at-1
        if best_len<=8 and distance<2048:
            last_offset=len(out);out.extend(bytes([((best_len-1)<<5)|((distance&7)<<2),distance>>3]))
        else:
            if distance<16384:
                if best_len<=33:out.append(32+best_len-2)
                else:out.append(32);extension(best_len-33)
                encoded=distance<<2
            else:
                far=distance+1-16384;high=(far>>11)&8
                if best_len<=9:out.append(16|high|(best_len-2))
                else:out.append(16|high);extension(best_len-9)
                encoded=(far&16383)<<2
            last_offset=len(out);out.extend(struct.pack('<H',encoded))
        end=pos+best_len
        while pos<end:index(pos);pos+=1
        pending=pos
    literals(pending,n);out.extend(b'\x11\0\0')
    return bytes(out)

def decompress(stream, expected, trace=False):
    """Bounded independent M2/M3/M4 decoder for build validation and binding checks."""
    p=0;out=bytearray();literal_ranges=[];match_ranges=[]
    def byte():
        nonlocal p
        if p>=len(stream):raise ValueError('Truncated compressed stream')
        b=stream[p];p+=1;return b
    def ext(base):
        while True:
            b=byte()
            if b:return base+b
            base+=255
    def literal(count):
        nonlocal p
        if p+count>len(stream) or len(out)+count>expected:raise ValueError('Literal outside compressed buffer')
        literal_ranges.append((p,p+count,len(out)));out.extend(stream[p:p+count]);p+=count
    token=byte()
    if token>17:literal(token-17);token=byte()
    while True:
        if token<16:
            literal(token+3 if token else ext(18));token=byte()
        if token>=64:
            lo=token;distance=1+((token>>2)&7)+(byte()<<3);count=(token>>5)+1
        elif token>=32:
            count=(token&31)+2 if token&31 else ext(33)
            lo=byte();hi=byte();distance=1+(lo>>2)+(hi<<6)
        elif token>=16:
            count=(token&7)+2 if token&7 else ext(9)
            lo=byte();hi=byte();far=((token&8)<<11)+(lo>>2)+(hi<<6)
            if not far:
                if token!=17 or lo or hi or p!=len(stream) or len(out)!=expected:raise ValueError('Invalid compressed terminator')
                return (bytes(out),literal_ranges,match_ranges) if trace else bytes(out)
            distance=16384+far
        else:raise ValueError('Unsupported compressed token')
        if distance>len(out) or len(out)+count>expected:raise ValueError('Match outside output buffer')
        match_ranges.append((len(out)-distance,len(out)-distance+count,len(out),len(out)+count))
        for _ in range(count):out.append(out[-distance])
        trailing=lo&3
        if trailing:literal(trailing)
        token=byte()

def pack(data, protected=()):
    if not data or len(data)>1400*1024:raise ValueError('Invalid expanded input size')
    if any(a<0 or b<=a or b>len(data) for a,b in protected):raise ValueError('Invalid protected range')
    stream=compress(data,protected)
    if decompress(stream,len(data))!=data:raise ValueError('Lossless verification failed')
    result=MAGIC+struct.pack('>II',len(data),len(stream))+stream
    return result+bytes(len(result)&1)

def unpack(data, trace=False):
    if not data.startswith(MAGIC) or len(data)<20:raise ValueError('Invalid station compression header')
    expanded,packed=struct.unpack_from('>II',data,8)
    if expanded<1 or expanded>1400*1024 or packed<3 or (16+packed+1)&~1!=len(data):raise ValueError('Invalid station compression sizes')
    if len(data)&1 or any(data[16+packed:]):raise ValueError('Invalid station padding')
    return decompress(data[16:16+packed],expanded,trace)
