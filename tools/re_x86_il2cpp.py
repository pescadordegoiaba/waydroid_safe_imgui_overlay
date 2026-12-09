#!/usr/bin/env python3
import argparse, struct, json
from pathlib import Path

U16=lambda b,o: struct.unpack_from('<H',b,o)[0]
U32=lambda b,o: struct.unpack_from('<I',b,o)[0]
I32=lambda b,o: struct.unpack_from('<i',b,o)[0]
U64=lambda b,o: struct.unpack_from('<Q',b,o)[0]
I64=lambda b,o: struct.unpack_from('<q',b,o)[0]

class ELF64:
    def __init__(self,path):
        self.path=Path(path); self.b=self.path.read_bytes()
        if self.b[:4] != b'\x7fELF' or self.b[4]!=2 or self.b[5]!=1: raise ValueError('ELF64 LE expected')
        e_shoff=U64(self.b,0x28); ent=U16(self.b,0x3a); num=U16(self.b,0x3c); si=U16(self.b,0x3e)
        raw=[]
        for i in range(num):
            vals=struct.unpack_from('<IIQQQQIIQQ',self.b,e_shoff+i*ent)
            raw.append(vals)
        shstr=raw[si]; names=self.b[shstr[4]:shstr[4]+shstr[5]]
        def cstr(data,o):
            e=data.find(b'\0',o); return data[o:e].decode('utf-8','replace')
        self.sections=[]
        for v in raw:
            name=cstr(names,v[0]) if v[0]<len(names) else ''
            self.sections.append(dict(name=name,type=v[1],flags=v[2],addr=v[3],off=v[4],size=v[5],link=v[6],info=v[7],align=v[8],entsize=v[9]))
        self.byname={s['name']:s for s in self.sections}
        rs=self.byname.get('.rela.dyn')
        self.rel_by_addend={}; self.rel_by_offset={}
        if rs:
            for o in range(rs['off'],rs['off']+rs['size'],rs['entsize'] or 24):
                ro,ri,ra=struct.unpack_from('<QQq',self.b,o); typ=ri&0xffffffff
                if typ==8: # R_X86_64_RELATIVE
                    self.rel_by_addend.setdefault(ra,[]).append(ro)
                    self.rel_by_offset[ro]=ra
    def file_to_va(self,off):
        for s in self.sections:
            if s['size'] and s['off']<=off<s['off']+s['size']:
                return s['addr']+(off-s['off'])
        raise KeyError(hex(off))
    def va_to_file(self,va):
        for s in self.sections:
            if s['size'] and s['addr']<=va<s['addr']+s['size']:
                return s['off']+(va-s['addr'])
        raise KeyError(hex(va))
    def read_u32_va(self,va): return U32(self.b,self.va_to_file(va))
    def read_u64_va(self,va): return U64(self.b,self.va_to_file(va))
    def find_string_va(self,s):
        p=s.encode()+b'\0'; i=self.b.find(p)
        if i<0: raise KeyError(s)
        return self.file_to_va(i)
    def codegen_module(self,image):
        sva=self.find_string_va(image)
        refs=self.rel_by_addend.get(sva,[])
        for mod in refs:
            try:
                count=self.read_u32_va(mod+8)
                ptr=self.rel_by_offset.get(mod+0x10)
                if count and ptr and count<200000:
                    return dict(module=mod,count=count,method_ptrs=ptr,name_va=sva)
            except Exception: pass
        raise KeyError('CodeGenModule '+image)
    def method_rva(self,image,token):
        m=self.codegen_module(image); rid=token&0xffffff
        if rid<1 or rid>m['count']: raise KeyError(f'RID {rid} out of {m["count"]}')
        slot=m['method_ptrs']+(rid-1)*8
        rva=self.rel_by_offset.get(slot)
        if rva is None: raise KeyError(f'no relocation at {slot:#x}')
        return rva,slot,m

class Meta30:
    def __init__(self,path):
        self.path=Path(path); self.b=self.path.read_bytes()
        if U32(self.b,0)!=0xFAB11BAF: raise ValueError('bad metadata magic')
        self.version=I32(self.b,4)
        self.tbl=[]
        for i in range(31): self.tbl.append((U32(self.b,8+i*12),U32(self.b,12+i*12),U32(self.b,16+i*12)))
        self.str_off,self.str_size,_=self.tbl[2]
        self.image_off,self.image_size,_=self.tbl[4]; self.image_rows=self.image_size//36
        self.field_off,self.field_size,_=self.tbl[5]; self.field_rows=self.field_size//10
        self.method_off,self.method_size,_=self.tbl[8]; self.method_rows=self.method_size//30
        self.type_off,self.type_size,_=self.tbl[27]; self.type_rows=self.type_size//76
    def string(self,idx):
        if idx<0 or idx>=self.str_size: return f'<str:{idx}>'
        o=self.str_off+idx; e=self.b.find(b'\0',o,self.str_off+self.str_size)
        return self.b[o:e].decode('utf-8','replace')
    def type(self,i):
        o=self.type_off+i*76
        return dict(index=i,name=self.string(U32(self.b,o)),namespace=self.string(U32(self.b,o+4)),fieldStart=I32(self.b,o+0x14),methodStart=I32(self.b,o+0x18),method_count=U16(self.b,o+0x34),property_count=U16(self.b,o+0x36),field_count=U16(self.b,o+0x38),event_count=U16(self.b,o+0x3a),token=U32(self.b,o+0x48))
    def method(self,i):
        o=self.method_off+i*30
        return dict(index=i,name=self.string(U32(self.b,o)),declaringType=U16(self.b,o+4),returnType=U16(self.b,o+6),returnParameterToken=U32(self.b,o+8),parameterStart=I32(self.b,o+12),genericContainer=U16(self.b,o+16),token=U32(self.b,o+18),flags=U16(self.b,o+22),iflags=U16(self.b,o+24),slot=U16(self.b,o+26),parameter_count=U16(self.b,o+28))
    def field(self,i):
        o=self.field_off+i*10
        return dict(index=i,name=self.string(U32(self.b,o)),typeIndex=U16(self.b,o+4),token=U32(self.b,o+6))
    def image(self,i):
        o=self.image_off+i*36
        return dict(index=i,name=self.string(U32(self.b,o)),assemblyIndex=U32(self.b,o+4),typeStart=U16(self.b,o+8),typeCount=U32(self.b,o+10),exportedTypeStart=U16(self.b,o+14))
    def image_for_type(self,ti):
        for i in range(self.image_rows):
            im=self.image(i)
            if im['typeStart']<=ti<im['typeStart']+im['typeCount']: return im
        return None
    def find_types(self,namespace,name):
        out=[]
        for i in range(self.type_rows):
            t=self.type(i)
            if t['namespace']==namespace and t['name']==name: out.append(t)
        return out
    def methods_of(self,t): return [self.method(i) for i in range(t['methodStart'],t['methodStart']+t['method_count'])]
    def fields_of(self,t): return [self.field(i) for i in range(t['fieldStart'],t['fieldStart']+t['field_count'])]
    def find_method(self,namespace,typename,methodname):
        out=[]
        for t in self.find_types(namespace,typename):
            for m in self.methods_of(t):
                if m['name']==methodname: out.append((t,m,self.image_for_type(t['index'])))
        return out

if __name__=='__main__':
    ap=argparse.ArgumentParser(); ap.add_argument('--metadata',required=True); ap.add_argument('--il2cpp',required=True); ap.add_argument('--namespace'); ap.add_argument('--type'); ap.add_argument('--method'); ap.add_argument('--json',action='store_true')
    a=ap.parse_args(); meta=Meta30(a.metadata); elf=ELF64(a.il2cpp)
    if a.namespace is not None and a.type:
        ts=meta.find_types(a.namespace,a.type)
        result=[]
        for t in ts:
            im=meta.image_for_type(t['index']); item={'type':t,'image':im,'fields':meta.fields_of(t),'methods':[]}
            for m in meta.methods_of(t):
                if a.method and m['name']!=a.method: continue
                mm=dict(m)
                try: mm['rva'],mm['pointer_slot'],_ = elf.method_rva(im['name'],m['token'])
                except Exception as e: mm['resolve_error']=str(e)
                item['methods'].append(mm)
            result.append(item)
        if a.json: print(json.dumps(result,indent=2))
        else:
            for x in result:
                print(f"{x['type']['namespace']}.{x['type']['name']} type={x['type']['index']} image={x['image']['name']} token={x['type']['token']:#x}")
                for f in x['fields']: print(f"  FIELD {f['index']} {f['name']} token={f['token']:#x} type={f['typeIndex']}")
                for m in x['methods']:
                    print(f"  METHOD {m['index']} {m['name']} token={m['token']:#x} params={m['parameter_count']} rva={m.get('rva',0):#x}")
