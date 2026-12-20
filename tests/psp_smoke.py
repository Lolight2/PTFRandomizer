"""Run the linked PSP code, with only external imports and the earlier handler mocked."""
import struct
import subprocess
import sys
from pathlib import Path
from hashlib import sha256
import unicorn as uc
from unicorn import mips_const as m

ELF=Path(sys.argv[1]).resolve()
DIR='ms0:/seplugins/PTFRandomizer/'
EF='ef0:/seplugins/PTFRandomizer/'
FLASH='flash1:/vsh/theme/custom_theme.dat'
VSN='flash1:/vsn/theme/custom_theme.dat'
BACKUP='flash1:/vsh/theme/ptr18.bak'
LOG,STATE=DIR+'PTFRandomizer.log',DIR+'last_theme.txt'
INDEX=DIR+'P19.idx'
A,B=DIR+'P19.A',DIR+'P19.B'
INI=DIR+'PTFRandomizer.ini'
MS='ms0:/PSP/THEME/'
def sample(i):
    data=bytearray(4099+i*64)
    data[:8]=b'\0PTF\0\1\0\0'
    struct.pack_into('<I',data,256,288)
    struct.pack_into('<III',data,288,0x30000,len(data)-320,320)
    data[8]=i
    return bytes(data)
FILES={FLASH:sample(0),INI:(ELF.parent/'PTFRandomizer.ini').read_bytes(),
       **{MS+str(i)+'.ptf':sample(i) for i in range(1,6)}}
names = subprocess.check_output(['psp-nm','-n',ELF],text=True)
syms = {name:int(a,16) for a,t,name in (line.split() for line in names.splitlines()
         if len(line.split())==3) if t in ('T','t')}
stubs = {v:k for k,v in syms.items() if k.startswith(('sce','sctrl')) or
         k in ('strcmp','memcpy','memcmp','memset')}
assembly = subprocess.check_output(['psp-objdump','-d',ELF],text=True)
REG = [getattr(m, 'UC_MIPS_REG_%d'%i) for i in range(32)]
BASE, MOD, OTHER, CHAIN, END = 0x08800000, 0x13000, 0x14000, 0x18000, 0x19000
SIZE, MENU, WALL = 0x556c0,0x450a8,0x45c44
strings = {0x4319c:'custom_theme_mode',0x431b0:FLASH,0x43d60:FLASH,
           0x45064:'flash0:/vsh/resource/custom_theme.dat',0x4508c:'flash3:/custom_theme.dat',
           MENU:FLASH,0x45c1c:'flash0:/vsh/resource/custom_theme.dat', WALL:FLASH,
           0x45c68:'flash1:/vsh/theme/wallpaper.bmp',0x45c88:'flash3:/custom_theme.dat'}
def cstr(s): return s.encode()+b'\0'
def p32(x): return struct.pack('<I',x)
RECORD=52
def current_index(data):
    """Decode both records independently of the PSP implementation."""
    records=[]
    for pos in (0,RECORD):
        blob=data[pos:pos+RECORD]
        if len(blob)!=RECORD:continue
        magic,active,pending,seq,*_,total=struct.unpack('<13I',blob)
        crc=2166136261
        for value in blob[:-4]: crc=((crc^value)*16777619)&0xffffffff
        if magic==0x33435450 and total==crc: records.append((seq,active,pending))
    assert records
    latest=records[-1] if ((records[-1][0]-records[0][0])&0xffffffff)==1 else records[0]
    return latest[1:]
def build(module):
    raw = module.read_bytes()
    entry, off = struct.unpack_from('<II',raw,24)
    assert entry==syms['module_start']
    stride,count=struct.unpack_from('<HH',raw,42)
    segments=[]
    for i in range(count):
        kind,start,vaddr,_,size=struct.unpack_from('<5I',raw,off+i*stride)
        if kind==1: segments.append((vaddr,raw[start:start+size]))
    return segments

class Session:
    def __init__(self, files=None, **options):
        self.opt=options
        self.files=files if files is not None else FILES.copy()
        self.start_files=self.files.copy()
        self.clock=options.get('clock',4000001)
        self.thread=self.handler=self.chains=self.calls=self.used=0
        self.inside=False
        self.module_checks=[]
        self.vsh=options.get('present',False)
        self.done=False
        self.intr=False
        self.fds={}; self.dirs={};self.written=set();self.folder=options.get('folder',DIR)
        self.loader=options.get('loader',self.folder)
        self.flush=[]
        cpu=self.cpu=uc.Uc(uc.UC_ARCH_MIPS,uc.UC_MODE_MIPS32|uc.UC_MODE_LITTLE_ENDIAN)
        cpu.mem_map(0,0x40000)
        cpu.mem_map(BASE,0x60000)
        for loc,segment in code: cpu.mem_write(loc,segment)
        cpu.mem_write(CHAIN,p32(0x03e00008)+bytes(4))
        cpu.mem_write(MOD+8,cstr('vsh_module'))
        cpu.mem_write(MOD+36,p32(0x102))
        cpu.mem_write(MOD+108,p32(options.get('addr',BASE))+p32(0x40000))
        cpu.mem_write(MOD+124,p32(options.get('nseg',2))+p32(BASE))
        cpu.mem_write(MOD+144,p32(options.get('size',SIZE)))
        for pos,s in strings.items():
            if options.get('vsn') and s.startswith('flash1:/vsh/'):s=s.replace('/vsh/','/vsn/')
            cpu.mem_write(BASE+pos,cstr(s))
        if 'mismatch' in options: cpu.mem_write(BASE+options['mismatch'], b'!')
        self.initial=bytes(cpu.mem_read(BASE,SIZE))
        # As in the parent project, give Unicorn the semantics of Allegrex MIN.
        for line in assembly.splitlines():
            fields=line.split()
            if len(fields)>=3 and fields[2]=='min':
                address=int(fields[0].rstrip(':'),16)
                word=int.from_bytes(cpu.mem_read(address,4),'little')
                assert word==int(fields[1],16)
                cpu.mem_write(address,bytes(4))
                cpu.hook_add(uc.UC_HOOK_CODE,self.signed_min,word,begin=address,end=address)
        cpu.hook_add(uc.UC_HOOK_CODE,self.call,begin=min(stubs),end=max(stubs))
        cpu.hook_add(uc.UC_HOOK_CODE,self.chain,begin=CHAIN,end=CHAIN)
    def signed_min(self,cpu,pc,size,word):
        def signed(shift):
            v=cpu.reg_read(REG[(word>>shift)&31])
            return v if v<2**31 else v-2**32
        cpu.reg_write(REG[(word>>11)&31], min(signed(21),signed(16))&0xffffffff)
    def text(self,at):
        return bytes(self.cpu.mem_read(at,128)).split(b'\0',1)[0].decode()
    def chain(self,cpu,pc,size,data):
        assert self.inside
        self.chains+=1
        cpu.reg_write(REG[2],self.opt.get('prior',0)&0xffffffff)
    def call(self,cpu,pc,size,data):
        if pc not in stubs:return
        name=stubs[pc]
        values=[cpu.reg_read(REG[i]) for i in (4,5,6,7)]
        if cpu.reg_read(REG[31])==0xdeadbeef: raise AssertionError('bad return')
        r=self.api(name,*values)
        cpu.reg_write(REG[2],r&0xffffffff)
    def api(self,name,a,b,c,d):
        o=self.opt
        cpu=self.cpu
        if name=='memcmp':
            x,y=bytes(cpu.mem_read(a,c)),bytes(cpu.mem_read(b,c))
            return (x>y)-(x<y)
        if name=='strcmp':return int(self.text(a)!=self.text(b))
        if name=='memset': cpu.mem_write(a,bytes([b&255])*c);return a
        if name=='memcpy':
            if self.inside:
                assert a in (BASE+MENU,BASE+WALL) and c==len(cstr(FLASH))
                if o.get('partial') and a==BASE+WALL and self.text(b).startswith('ms0:'):return a
            cpu.mem_write(a,bytes(cpu.mem_read(b,c)));return a
        if name=='sceKernelGetSystemTimeLow':return self.clock
        if name=='sceKernelDcacheWritebackRange':
            assert self.inside
            self.flush.append((a,b));return 0
        if name=='sceKernelFindModuleByName':
            nm=self.text(a)
            if self.inside:
                # Only allow the final conflict check before a path is touched.
                assert self.inside=='vsh_module' and not self.flush
                assert nm in ('PTFTest','cxmb','CXMB','Cxmb')
                self.module_checks.append(nm)
            if nm=='vsh_module': return MOD if self.vsh else 0
            return OTHER if nm==o.get('loaded') or nm in ('impose_plugin_module','scePaf_Module') else 0
        assert not self.inside, ('unexpected API in module callback',name)
        if name in ('sceKernelApplicationType','sceKernelInitKeyConfig'):return o.get('key',0x100)
        if name=='sceKernelGetModel': return o.get('model',3)
        if name=='sceKernelDevkitVersion':return o.get('fw',0x06060010)
        if name=='sceKernelInitApitype':return o.get('api',0)
        if name=='sceKernelGetSystemStatus':return o.get('status',0x20000)
        if name=='sceKernelCpuSuspendIntr':self.intr=True;return 0x8123
        if name=='sceKernelCpuResumeIntr':assert self.intr and a==0x8123;self.intr=False;return 0
        if name=='sctrlHENSetStartModuleHandler':
            assert self.intr and not self.handler and a==syms['starting']
            self.handler=a
            return 0 if o.get('nochain') else CHAIN
        if name=='sceKernelUtilsMt19937Init':return 0
        if name=='sceKernelUtilsMt19937UInt':return self.clock%2147483647
        if name=='sceKernelCreateThread':
            assert b==syms['finish'] and d==0x1800
            return -5 if o.get('create') else 40
        if name=='sceKernelStartThread':
            assert a==40
            assert current_index(self.files[self.folder+'P19.idx'])[1] in (1,2)
            if o.get('start'):return -5
            self.thread=syms['finish'];return 0
        if name=='sceKernelDeleteThread':assert a==40;return 0
        if name=='sceKernelDelayThread':self.clock+=a;return 0
        if name=='sceKernelExitDeleteThread':self.done=True;return 0
        assert name.startswith('sceIo'),name
        assert cpu.reg_read(REG[27])==0
        self.calls+=1
        def stat(p,k):
            mode=0x1000 if k==o.get('dir') else 0x21ff
            cpu.mem_write(p,struct.pack('<IIq',mode,0x10 if mode==4096 else 0x20,len(self.files[k])))
        if name=='sceIoDopen':
            folder=self.text(a)+'/'
            keys=[k for k in self.files if k.startswith(folder) and '/' not in k[len(folder):]]
            if not keys:return 0x80010002
            self.dirs[100]=iter(keys)
            return 100
        if name=='sceIoDread':
            if o.get('scan'):return -1
            key=next(self.dirs[a],None)
            if not key:return 0
            stat(b,key)
            cpu.mem_write(b+88,cstr(key.rsplit('/',1)[1]))
            return 1
        if name=='sceIoDclose':del self.dirs[a];return 0
        if name=='sceIoGetstat':
            k=self.text(a)
            if k==o.get('vanish'):return 0x80010002
            if k==o.get('stat'):return -6
            if k not in self.files:return 0x80010002
            stat(b,k);return 0
        if name in ('sceIoOpen','sceIoRemove'):
            k=self.text(a)
            if name=='sceIoRemove' or b!=1:
                assert k.startswith(self.folder), (k,self.folder)
                assert k[len(self.folder):] in ('P19.A','P19.B','P19.idx','last_theme.txt','PTFRandomizer.log')
                self.written.add(k)
            if name=='sceIoRemove':
                assert k in self.files
                del self.files[k];return 0
            if k==o.get('open'):return -2
            if b&0x800:
                if o.get('excl'):return 0x80010086
                if k in self.files:return -3
            if k not in self.files:
                if not b&0x200:return 0x80010002
                self.files[k]=b''
            if b&0x400:self.files[k]=b''
            fd=max(self.fds,default=2)+1
            self.fds[fd]=[k,len(self.files[k]) if b&0x100 else 0,b]
            return fd
        k,pos,flags=self.fds[a]
        if name=='sceIoClose':
            del self.fds[a]
            return -8 if k==o.get('close') else 0
        if name=='sceIoLseek32':
            assert k==self.folder+'P19.idx' and flags==2 and c==0 and b==RECORD and b<=len(self.files[k])
            if o.get('seek'):return -5
            self.fds[a][1]=b
            return b
        if name=='sceIoRead':
            assert flags==1 and c<=4096
            if o.get('split') and k in (INI,STATE,INDEX): c=min(c,8)
            blob=self.files[k][pos:pos+c]
            if o.get('short')==k and blob:blob=blob[:-1]
            if blob:cpu.mem_write(b,blob)
            self.fds[a][1]+=len(blob);return len(blob)
        if name=='sceIoWrite':
            assert k in self.written and flags&2 and pos<=len(self.files[k])
            assert pos==len(self.files[k]) or k==self.folder+'P19.idx'
            blob=bytes(cpu.mem_read(b,c))
            if k==o.get('wfail'):return -4
            if k==INDEX and o.get('tear'):
                if pos%RECORD:return -4
                blob=blob[:17]
            self.files[k]=self.files[k][:pos]+blob+self.files[k][pos+len(blob):]
            self.fds[a][1]+=len(blob)
            return len(blob)
        raise AssertionError(name)
    def invoke(self,pc,a=0,b=0,k1=0):
        cpu=self.cpu
        for i,v in [(4,a),(5,b),(27,k1),(29,0x39000),(31,END)]:cpu.reg_write(REG[i],v)
        cpu.emu_start(pc,END,timeout=5000000)
        assert cpu.reg_read(m.UC_MIPS_REG_PC)==END,hex(cpu.reg_read(m.UC_MIPS_REG_PC))
        assert not self.fds and not self.dirs and not self.intr and cpu.reg_read(REG[27])==k1
        for k,old in self.start_files.items():
            if k not in self.written:assert self.files[k]==old, k
        return cpu.reg_read(REG[2])
    def boot(self):
        arg=cstr(self.loader+'PTFRandomizer.prx')
        self.cpu.mem_write(0x10000,arg)
        r=self.invoke(syms['module_start'],len(arg),0x10000,0x100000)
        assert r==(0 if self.handler else 1)
        if self.handler: assert self.thread
        else: assert not self.thread
        assert self.invoke(syms['module_stop'])==bool(self.handler)
        return bool(self.handler)
    def notify(self,nm):
        self.inside=nm
        before=self.chains
        if nm=='vsh_module':
            self.vsh=True
            at=MOD
        else:
            at=OTHER
            self.cpu.mem_write(at+8,cstr(nm))
        rc=self.invoke(self.handler,at)
        self.inside=False
        assert self.chains==before+(not self.opt.get('nochain'))
        assert rc==(self.opt.get('prior',0)&0xffffffff)
    def assert_paths(self,key=None):
        target=bytearray(self.initial)
        if key:
            for pos in (MENU,WALL):target[pos:pos+len(cstr(key))]=cstr(key)
            assert self.flush==[(BASE+pos,len(cstr(FLASH))) for pos in (MENU,WALL)]
        assert self.cpu.mem_read(BASE,SIZE)==target
    def report(self):
        self.invoke(self.thread)
        assert self.done
    def run(self):
        assert self.boot(),self.files.get(LOG)
        self.notify('scePaf_Module')
        self.assert_paths()
        self.notify('vsh_module')
        key=self.text(BASE+MENU)
        assert key in (self.folder+'P19.A',self.folder+'P19.B'),key
        self.assert_paths(key)
        self.notify('another_plugin')
        self.notify('vsh_module')
        self.assert_paths(key)
        self.report()
        chosen=self.files[self.folder+'last_theme.txt'].splitlines()[0].decode()
        assert self.files[key]==self.files[chosen]
        assert current_index(self.files[self.folder+'P19.idx'])==(1 if key.endswith('.A') else 2,0)
        return chosen

def conflict_timing():
    for model,fw,folder in ((3,0x06060010,DIR),(4,0x06060110,EF)):
        opts=dict(model=model,fw=fw,folder=folder,loader=DIR)
        files=FILES.copy()
        if folder==EF:files[EF+'PTFRandomizer.ini']=files.pop(INI)
        history=folder+'last_theme.txt'
        index=folder+'P19.idx'
        Session(files,**opts).run()
        assert current_index(files[index])==(1,0)
        expected=Session(files.copy(),**opts).run()
        for name in ('cxmb','CXMB','Cxmb','PTFTest'):
            s=Session(files.copy(),loaded=name,**opts)
            assert not s.boot() and not s.written and not s.handler and not s.thread
            s.assert_paths()
            for when in ('announced','missed','late'):
                s=Session(files.copy(),**opts)
                assert s.boot()
                s.notify('ordinary_plugin')
                if when=='announced':
                    # Remember an event even when a later lookup finds nothing.
                    s.notify(name)
                elif when=='missed':
                    # No notification. Only the pre-redirect lookup can see it.
                    s.opt['loaded']=name
                s.notify('vsh_module')
                if when=='late':
                    s.opt['loaded']=name
                    s.notify(name)
                    s.assert_paths(folder+'P19.B')
                else:
                    s.assert_paths()
                    assert not s.flush
                    if when=='missed':assert name in s.module_checks
                    s.opt.pop('loaded',None)
                s.report()
                assert s.files[history]==files[history] and history not in s.written
                assert s.files[folder+'P19.A']==files[folder+'P19.A']
                assert current_index(s.files[index])==(1,0)
                s.assert_paths(folder+'P19.B' if when=='late' else None)
                assert Session(s.files,**opts).run()==expected
    print('3000 and Go conflict order, missed event, late load and next clean shuffle passed')

def matrix():
    conflict_timing()
    for model in (0,1,2,3,4,6,8,10):
        for fw in (0x06060010,0x06060110):
            files=FILES.copy()
            dest=EF if model==4 else DIR
            if model==4:files[EF+'PTFRandomizer.ini']=files[INI]
            s=Session(files,model=model,fw=fw,folder=dest,loader=DIR,excl=True)
            s.run();assert dest+'PTFRandomizer.log' not in files
    for loader in (DIR,EF):
        for mask in range(4):
            files={FLASH:sample(0),MS+'a.ptf':sample(1),'ef0:/PSP/THEME/b.ptf':sample(2)}
            if mask&1: files[INI]=b'Log=1\nScanEF0=0\n'
            if mask&2: files[EF+'PTFRandomizer.ini']=b'Log=1\nScanMS0=0\n'
            dest=EF if mask & 2 else DIR
            old=(EF if dest==DIR else DIR)+'last_theme.txt'
            files[old]=b'ms0:/PSP/THEME/old.ptf\n'
            name=Session(files,model=4,folder=dest,loader=loader).run()
            if mask:assert name.startswith(dest[:4])
            assert (dest+'PTFRandomizer.log' in files)==bool(mask)
            assert files[old].endswith(b'old.ptf\n')
    files={**FILES,VSN:sample(0)}
    del files[FLASH]
    Session(files,vsn=True).run()
    for opts in ({'loaded':'cxmb'},{'loaded':'PTFTest'},{'key':0x200},{'key':0x300},{'open':INI},
                 {'stat':BACKUP},{'stat':FLASH},{'create':1},{'start':1},{'scan':1},
                 {'close':A},{'wfail':A},{'wfail':INDEX},{'open':A},{'short':A}):
        s=Session(**opts)
        assert not s.boot(),opts
        s.assert_paths(); assert STATE not in s.files
    for opts in ({'size':SIZE-1},{'addr':0},{'addr':0xfffffffc},{'nseg':0},{'nseg':5},
                 {'nochain':True},{'prior':-1},{'partial':True}, *({'mismatch':i} for i in strings)):
        s=Session(**opts);assert s.boot()
        s.notify('vsh_module');s.assert_paths();s.report()
        assert STATE not in s.files
    s=Session();assert s.boot()
    s.clock+=9000000
    s.notify('vsh_module');s.assert_paths()
    s=Session();assert s.boot()
    s.report();s.notify('vsh_module');s.assert_paths();assert STATE not in s.files
    s=Session();assert s.boot()
    s.notify('vsh_module')
    assert not Session(s.files).boot() and STATE not in s.files
    files=FILES.copy()
    files[INI]=b'ChangeOnGameReturn=0\n'
    first=Session(files).run()
    before=files.copy()
    assert first==Session(files,api=0x210).run()
    # A reuse still arms and clears the interruption marker. The first
    # pending record predated activation. Both new records have that active
    # slot, with identical path IDs, stamps, block list and library.
    assert current_index(before[INDEX])==current_index(files[INDEX])==(1,0)
    for i in (0,RECORD):
        a,b=[f[INDEX][i:i+RECORD] for f in (before,files)]
        assert current_index(b)==(1,int(i==0)) and a[16:-4]==b[16:-4]
        assert int.from_bytes(b[12:16],'little')==int.from_bytes(a[12:16],'little')+2
    assert {k for k in before.keys() | files.keys() if before.get(k)!=files.get(k)}=={INDEX}
    print('8 model IDs x 2 firmware values, Go config matrix, VSN, skip, callback and error cases passed')

def fallback():
    files=FILES.copy()
    first=Session(files).run()
    start=files.copy()
    second=Session(files).run()
    third=Session(files).run()
    fourth=Session(files).run()
    assert len({first,second,third,fourth})==4
    for error in ('vanish','open','stat','short','close'):
        attempt=start.copy()
        assert Session(attempt,**{error:second}).run()==third
        assert attempt[second]==start[second] and attempt[A]==start[A]
    attempt=start.copy()
    del attempt[second]
    assert Session(attempt).run()==third
    attempt=start.copy()
    attempt[second]=b'junk'+attempt[second][4:]
    attempt[third]=attempt[third][:256]+p32(0xffffffff)+attempt[third][260:]
    assert Session(attempt).run()==fourth
    for ini in (b'ShuffleMode=0\n',b'ShuffleMode=1\n'):
        attempt={k:v for k,v in start.items() if not k.startswith(MS)}
        attempt[INI]=ini
        attempt[second]=bytes(1024)
        attempt[third]=sample(8)
        assert Session(attempt).run()==third
        attempt[third]=bytes(4096)
        original=attempt.copy()
        s=Session(attempt)
        assert not s.boot() and attempt==original
        s.assert_paths()
    attempt={FLASH:sample(0),INI:FILES[INI],first:sample(2)}
    interrupted=Session(attempt)
    assert interrupted.boot()
    interrupted.notify('vsh_module')
    assert not Session(attempt).boot() and not Session(attempt).boot()
    assert STATE not in attempt
    attempt[first]=sample(3)
    assert Session(attempt).run()==first
    attempt=start.copy()
    timed=Session(attempt,status=0)
    assert timed.boot()
    timed.notify('vsh_module')
    timed.assert_paths(B)
    timed.report()
    assert current_index(attempt[INDEX])==(1,2) and attempt[STATE]==start[STATE]
    clean=Session(attempt)
    assert not clean.boot() and attempt[STATE]==start[STATE]
    clean.assert_paths()
    assert Session(attempt).run()==third
    print('Unready XMB left history intact, took a clean start and skipped the failed theme')
    print('Missing, disappearing, unreadable, multiple corrupt, all bad and repaired themes passed')

def recovery():
    disabled={**FILES,INI:b'[PTFRandomizer]\nChangeOnBoot=0\nChangeOnGameReturn=0\n'}
    s=Session(disabled,split=True)
    assert not s.boot() and not s.written
    for path in (INI,STATE):
        files={**FILES,STATE:b'ms0:/PSP/THEME/old.ptf\n'}
        s=Session(files,short=path)
        assert not s.boot() and not s.written
    initial=FILES.copy()
    Session(initial).run()
    expected=initial.copy()
    Session(expected).run()
    files=initial.copy()
    Session(files,split=True).run()
    assert files==expected
    for base in (FILES, initial, expected):
        for fault in ({'wfail':INDEX},{'open':INDEX},{'tear':True}):
            files=base.copy()
            s=Session(files,**fault)
            assert not s.boot()
            assert files.get(STATE)==base.get(STATE)
            assert files[FLASH]==base[FLASH]
            if INDEX in base:assert current_index(files[INDEX])==current_index(base[INDEX])
            for _ in range(3):Session(files).run()
    files=initial.copy()
    s=Session(files,seek=True)
    assert s.boot()
    s.notify('vsh_module');s.report()
    assert current_index(files[INDEX])[1]
    assert not Session(files).boot()  # A pending record forces one clean start.
    Session(files).run()
    for k in (A,INDEX,STATE):
        files=FILES.copy()
        s=Session(files)
        assert s.boot()
        s.notify('vsh_module')
        files[k]=b'changed externally'
        s.report()
        assert files[k]==b'changed externally' and (k==STATE or STATE not in files)
    print('Split reads, torn/failed index writes, clean retries and external changes passed')

for image in (ELF,ELF.with_suffix('.prx')):
    code=build(image)
    print(image.name,sha256(image.read_bytes()).hexdigest(),flush=True)
    matrix()
    fallback()
    recovery()
