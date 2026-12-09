import numpy as np, struct, sys
pid = int(sys.argv[1])
magic = 0xFAB11BAF
targets = np.uint64(magic)

regions = []
with open(f'/proc/{pid}/maps') as f:
    for line in f:
        p = line.split()
        if len(p) < 2 or 'r' not in p[1][:3]: continue
        a, b = p[0].split('-')
        regions.append((int(a,16), int(b,16), p[5] if len(p)>=6 else ''))

CH = 64*1024*1024
hits = []
with open(f'/proc/{pid}/mem','rb',buffering=0) as mem:
    for start,end,name in regions:
        size=end-start; o=0
        while o<size:
            n=min(CH,size-o); n8=n-(n%4)
            try: mem.seek(start+o); data=mem.read(n8)
            except Exception: break
            if len(data)<4: break
            arr=np.frombuffer(data,dtype='<u4')
            idx=np.nonzero(arr==np.uint32(magic))[0]
            for i in idx:
                va=start+o+int(i)*4
                ver=int(arr[i+1]) if i+1<len(arr) else -1
                print(f'MAGIC @ {va:#x} ver={ver} region={name}', flush=True)
                hits.append(va)
            o+=n8
print('total',len(hits))
