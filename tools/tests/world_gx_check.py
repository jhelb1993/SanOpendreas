"""Compare DGXL packets with unstripped DMDL triangles from a local asset build."""
from pathlib import Path
from struct import unpack_from as read, iter_unpack, pack
import sys


def text(raw):
    return raw.split(b'\0', 1)[0].lower()


def signed(n, bits):
    return (n + (1 << (bits-1))) % (1 << bits) - (1 << (bits-1))


def packets(data, count):
    i = 1
    while i <= count:
        header, = read('<I', data, 4*i)
        i += 1
        for shift in range(0, 32, 8):
            op = (header >> shift) & 255
            if op == 0:
                continue
            arg, = read('<I', data, 4*i)
            z = read('<I', data, 4*i+4)[0] if op == 0x23 else None
            yield i, op, arg, z
            i += 2 if z is not None else 1
    assert i == count+1


def decode(data, model):
    checksum = int.from_bytes(b'DGXL', 'little') ^ model
    for word, in iter_unpack('<I', data[:-4]):
        checksum = ((checksum << 5) & 0xffffffff) ^ (checksum >> 27) ^ word
    assert checksum == read('<I', data, len(data)-4)[0]
    tris, np, words, unique, scale, hinge, nt, _ = read('<4H4B', data, 16)
    off = 28
    sizes = {}
    names = []
    for _ in range(nt):
        name, w, h = read('<32sHH', data, off)
        off += 36
        names.append(text(name))
        sizes[names[-1]] = (w, h)
    patches = {}
    for _ in range(np):
        word, index, palette = read('<HBB', data, off)
        off += 4
        assert word not in patches and palette in (0, 1)
        patches[word] = (names[index], palette)
    table = read(f'<{unique}I', data, off)
    off += 4*unique
    group = 4 if unique <= 256 else 3 if unique <= 1024 else 2
    bits = 32//group
    indices = [word >> (j*bits) & ((1 << bits)-1) for word, in iter_unpack('<I', data[off:-4])
               for j in range(group)]
    assert words <= len(indices) < words+group
    fifo = [table[i] for i in indices[:words]]
    count = fifo[0]
    assert count+1 == words
    data = pack(f'<{words}I', *fifo)
    result = []
    pos = [None]*3
    tex = color = alpha = primitive = None
    uv = 0
    for word, op, arg, z in packets(data, count):
        if op == 0x2a:
            tex, palette = patches.pop(word, (b'', 0))
            assert arg == palette == 0
        elif op == 0x2b:
            assert patches.pop(word) == (tex, 1) and not arg
        elif op == 0x29:
            alpha = arg >> 16
            assert (arg & 65535) == 0x8081
        elif op == 0x30:
            color = arg >> 16
        elif op == 0x40:
            assert arg in (0, 2)
            primitive, run = arg, []
        elif op == 0x22:
            uv = arg
        elif op == 0x21:
            assert arg == 511 << 10
        elif op == 0x31:
            assert arg == 0
        else:
            assert 0x23 <= op <= 0x28 and primitive is not None
            if op == 0x23:
                pos = [signed(arg, 16), signed(arg >> 16, 16), signed(z, 16)]
            elif op in (0x24, 0x28):
                v = [signed(arg >> k, 10) for k in (0, 10, 20)]
                pos = [d*64 for d in v] if op == 0x24 else [x+d for x,d in zip(pos,v)]
            else:
                a,b = [(0,1),(0,2),(1,2)][op-0x25]
                pos[a],pos[b] = signed(arg,16), signed(arg >> 16,16)
            run.append((tuple(pos), color, uv if tex else 0))
            if len(run) >= 3:
                a,b,c = run[-3:]
                result.append((tex,alpha,(b,a,c) if len(run)%2 == 0 else (a,b,c)))
                if primitive == 0:
                    run.clear()
    assert not patches and len(result) == tris
    return scale, sizes, result


def expected(data, scale, sizes):
    nf, ng, na = read('<3H', data, 8)
    frames = [read('<h2x9h2x3i', data, 32+60*i+24) for i in range(nf)]
    start = 32+60*nf
    offsets = read(f'<{ng}I', data, start+4*na)
    for a in range(na):
        frame,g = read('<2H', data, start+a*4)
        matrix = [4096,0,0,0,4096,0,0,0,4096,0,0,0]
        for _ in range(nf):
            if not 0 <= frame < nf:
                break
            frame,*m = frames[frame]
            matrix = [(sum(matrix[k//3*3+j]*m[3*j+k%3] for j in range(3)) >> 12)
                      + (m[k] if k>=9 else 0) for k in range(12)]
        off = offsets[g]
        nv,nm,ni,flags,pe,ue,*origin = read('<HHIBbbx3i', data, off)
        mats = off+24
        off = mats+44*nm
        vertices = []
        for i in range(nv):
            xyz = read('<3h', data, off+i*6)
            p = [o+(v<<pe if pe>=0 else v>>-pe) for o,v in zip(origin,xyz)]
            vertices.append(tuple(((sum(p[j]*matrix[j*3+k] for j in range(3)) >> 12)
                                   + matrix[9+k]) >> scale for k in range(3)))
        off += (6*nv+3)&~3
        uv = off
        off += 4*nv*bool(flags&1)+4*nv*bool(flags&2)
        colors = read(f'<{nv}H',data,off) if flags&4 else [32767]*nv
        if flags&4:
            off += (2*nv+3)&~3
        idx = read(f'<{ni}H',data,off)
        for i in range(nm):
            key,tint,alpha,first,n = read('<32sHBxII',data,mats+44*i)
            key = text(key)
            for j in range(first,first+n-2,3):
                ids = idx[j:j+3]
                coords = [0]*3
                if key and flags&1:
                    for axis,size in enumerate(sizes[key]):
                        values = [(read('<h',data,uv+4*v+2*axis)[0]*size << max(0,min(ue,12))) >> 8 for v in ids]
                        base = min(values)//(16*size)*(16*size)
                        for k,value in enumerate(values):
                            coords[k] |= min(32767,value-base) << (16*axis)
                tri = []
                for v,c in zip(ids,coords):
                    shade = sum(((((colors[v]>>s)&31)*(((tint>>s)&31)+1))>>5)<<s for s in (0,5,10))
                    tri.append((vertices[v],shade,c))
                yield key, min(31,(alpha>>3)|1),tuple(tri)


def verify(root):
    world = (root/'data/world.dwld').read_bytes()
    cache = (root/'data/world.dgx').read_bytes()
    pack = (root/'models/gta3.dspk').read_bytes()
    total,names = read('<II',pack,8)
    directory = {}
    for i in range(total):
        name,offset,length = read('<III',pack,20+16*i)
        directory[text(pack[names+name:names+name+64])] = memoryview(pack)[offset:offset+length]
    magic,version,n,size = read('<4sHHI',cache)
    assert (magic,version,n,size) == (b'DGXL',2,read('<H',world,16)[0],len(cache))
    base, = read('<I',world,24)
    models = faces = 0
    for i in range(n):
        off,_,length,txd = read('<IIHH',cache,12+i*12)
        if not length:
            continue
        name,d = read('<24sH',world,base+36*i)
        assert d == txd
        scale,sizes,actual = decode(cache[off:off+length],i)
        ref = list(expected(directory[text(name)+b'.dff'],scale,sizes))
        assert len(actual) == len(ref), i
        for j,((kt,at,t),(kr,ar,r)) in enumerate(zip(actual,ref)):
            assert kt == kr and at == ar and any(t == r[k:]+r[:k] for k in range(3)), (i,name,j,t,r)
        models += 1
        faces += len(ref)
    assert models
    print(f'{models} models and {faces} triangles passed')


if __name__ == '__main__':
    verify(Path(sys.argv[1] if len(sys.argv)>1 else 'nitrofs'))
