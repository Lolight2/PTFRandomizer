"""Run the PSP ELF at its linked address with a minimal in-memory I/O model."""
from pathlib import Path
import struct
import subprocess
import sys
import unicorn as uc
from unicorn import mips_const as m

elf = Path(sys.argv[1])
raw = elf.read_bytes()
symbols = subprocess.check_output(["psp-nm", str(elf)], text=True)
assembly = subprocess.check_output(["psp-objdump", "-d", str(elf)], text=True)
stubs = {int(a, 16): name for a, t, name in
         (line.split() for line in symbols.splitlines() if len(line.split()) == 3)
         if t == "T" and name.startswith("sce")}
entry, phoff = struct.unpack_from("<II", raw, 24)
stride, count = struct.unpack_from("<HH", raw, 42)
reg = [getattr(m, "UC_MIPS_REG_%d" % i) for i in range(32)]
base = "ms0:/seplugins/PTFRandomizer/"
live = "flash1:/vsh/theme/custom_theme.dat"
state = base + "last_theme.txt"
ini = base + "PTFRandomizer.ini"
library = {f"{drive}:/PSP/THEME/{i}.ptf": b"\0PTF\0\1\0\0" + bytes([i])*5010
           for i, drive in enumerate(["ms0", "ms0", "ef0", "ms0", "ef0"])}
files = {**library, live: b"old", ini: (elf.parent / "PTFRandomizer.ini").read_bytes()}


def boot(number, fail=False, compat="", model=2, loader=base, expected=None):
    cpu = uc.Uc(uc.UC_ARCH_MIPS, uc.UC_MODE_MIPS32 | uc.UC_MODE_LITTLE_ENDIAN)
    cpu.mem_map(0, 0x40000)
    for i in range(count):
        kind, start, vaddr, _, size = struct.unpack_from("<5I", raw, phoff + i*stride)
        if kind == 1:
            cpu.mem_write(vaddr, raw[start:start+size])
    arg = (loader + "PTFRandomizer.prx").encode() + b"\0"
    cpu.mem_write(0x10000, arg)
    fds = {}
    dirs = {}

    def text(p):
        return bytes(cpu.mem_read(p, 256)).split(b"\0", 1)[0].decode()

    def stat(p, path):
        cpu.mem_write(p, struct.pack("<IIQ", 0, 16 if path == live.rsplit("/", 1)[0] or path.endswith("/PTFRandomizer") else 0,
                                     len(files.get(path, b""))) + bytes(72))

    def call(name, a, b, c):
        if name == "sceKernelGetModel":
            return model
        if name == "sceKernelGetSystemTimeLow":
            return 500 + number
        if name == "sceKernelInitApitype":
            return 0x210 if number % 2 else 0x100
        if name == "sceKernelUtilsMt19937Init":
            return 0
        if name == "sceKernelUtilsMt19937UInt":
            return (number * 2654435761) & 0xffffffff
        if name == "sceIoDopen":
            folder = text(a) + "/"
            dirs[10] = iter(k for k in list(library) if k.startswith(folder))
            return 10
        if name == "sceIoDread":
            key = next(dirs[a], None)
            if not key:
                return 0
            stat(b, key)
            cpu.mem_write(b+88, key.rsplit("/", 1)[1].encode()+b"\0")
            return 1
        if name == "sceIoDclose":
            del dirs[a]
            return 0
        if name == "sceIoGetstat":
            key = text(a)
            if key != live.rsplit("/", 1)[0] and key not in files:
                return 0x80010002
            stat(b, key)
            return 0
        if name == "sceIoOpen":
            key = text(a)
            if expected and b & 2 and not key.startswith("flash1:"):
                assert key in (expected+"last_theme.txt", expected+"PTFRandomizer.log"), key
            if b & 0x200:
                if key == live:
                    assert compat in ("rename", "both")
                    assert "flash1:/vsh/theme/ptr18.bak" in files
                    assert "flash1:/vsh/theme/ptr18.cpy" in files
                if b & 0x800 and compat in ("exclusive", "both"):
                    return 0x80010086
                if b & 0x800 and key in files:
                    return -1
                if key not in files or b & 0x400:
                    files[key] = b""
            if key not in files:
                return 0x80010002
            fd = max(fds, default=2) + 1
            fds[fd] = [key, 0]
            return fd
        if name == "sceIoClose":
            del fds[a]
            return 0
        if name == "sceIoRead":
            key, pos = fds[a]
            data = files[key][pos:pos+c]
            if data:
                cpu.mem_write(b, data)
            fds[a][1] += len(data)
            return len(data)
        if name == "sceIoWrite":
            key = fds[a][0]
            if fail and key.endswith(".tmp") and files[key]:
                return -5
            files[key] += bytes(cpu.mem_read(b, c))
            return c
        if name == "sceIoRemove":
            del files[text(a)]
            return 0
        if name == "sceIoRename":
            dest = text(b)
            if compat in ("rename", "both") or (compat == "rooted" and dest.startswith("flash1:")):
                return 0x80010086
            if dest.startswith("/"):
                dest = "flash1:" + dest
            assert dest not in files
            files[dest] = files.pop(text(a))
            return 0
        raise AssertionError(name)

    def hook(cpu, pc, size, data):
        assert cpu.reg_read(reg[27]) == 0 or not stubs[pc].startswith("sceIo")
        r = call(stubs[pc], *(cpu.reg_read(reg[i]) for i in range(4, 7)))
        cpu.reg_write(reg[2], r & 0xffffffff)
        cpu.reg_write(m.UC_MIPS_REG_PC, cpu.reg_read(reg[31]))

    cpu.hook_add(uc.UC_HOOK_CODE, hook, begin=min(stubs), end=max(stubs))
    # Generic MIPS32 lacks the Allegrex signed MIN emitted on a write error.
    # Only intercept instructions decoded as MIN by the PSP disassembler.
    def signed_min(cpu, pc, size, word):
        def signed(shift):
            u = cpu.reg_read(reg[(word >> shift) & 31])
            return u if u < 2**31 else u - 2**32
        cpu.reg_write(reg[(word >> 11) & 31], min(signed(21), signed(16)) & 0xffffffff)

    for line in assembly.splitlines():
        fields = line.split()
        if len(fields) >= 3 and fields[2] == "min":
            address = int(fields[0].rstrip(":"), 16)
            # Keep the branch delay slot. The callback computes the result
            # and Unicorn executes a NOP in its in-memory copy of that slot.
            word = int.from_bytes(cpu.mem_read(address, 4), "little")
            cpu.mem_write(address, bytes(4))
            cpu.hook_add(uc.UC_HOOK_CODE, signed_min, word, begin=address, end=address)
    for i, v in [(4, len(arg)), (5, 0x10000), (27, 0x100000), (29, 0x30000), (31, 0x31000)]:
        cpu.reg_write(reg[i], v)
    cpu.emu_start(entry, 0x31000, count=2000000)
    assert cpu.reg_read(m.UC_MIPS_REG_PC) == 0x31000 and cpu.reg_read(reg[2]) == 0
    assert cpu.reg_read(reg[27]) == 0x100000 and not fds and not dirs


last = None
for cycle in range(3):
    chosen = set()
    for i in range(5):
        boot(5*cycle+i)
        name = files[state].splitlines()[0].decode()
        assert name != last and files[live] == library[name]
        chosen.add(name)
        last = name
    assert chosen == set(library)
previous = files.copy()
boot(15, fail=True)
assert previous == files
files[ini] = b"ChangeOnGameReturn=0\n"
previous = files.copy()
boot(17)
assert previous == files
print("PSP ELF passed 3 cycles on two volumes, write failure, disabled game return and K1 checks")

for mode in ("exclusive", "rooted", "rename", "both"):
    files[ini] = b"Log=1\nChangeOnGameReturn=1\n"
    files[base + "PTFRandomizer.log"] = b""
    previous = files[state]
    boot(19, compat=mode)
    log = files[base + "PTFRandomizer.log"]
    assert b"1.8-rc2" in log and b"80010086" in log and b"theme installed" in log, log
    assert (b"checked copy" in log) == (mode in ("rename", "both"))
    assert files[state] != previous and files[live] == library[files[state].splitlines()[0].decode()]
    assert not any("/ptr18." in key for key in files)
    print("PSP ELF game return passed with", mode)

# Run the actual linked MIPS code with each loader and INI layout.
internal = "ef0:" + base[4:]
for loader in (base, internal):
    for mask in range(4):
        target = internal if mask & 1 else base if mask & 2 else internal
        other = base if target == internal else internal
        files = {**library, live:b"old", internal.rstrip("/"):b""}
        for bit, root in ((1,internal),(2,base)):
            if mask & bit:
                files[root+"PTFRandomizer.ini"] = (b"Log=1\n" if root == target
                                                   else b"ChangeOnBoot=0\n")
        old = next(iter(library))
        files[other+"last_theme.txt"] = old.encode()+b"\n"
        before = files.copy()
        boot(20, model=4, loader=loader, expected=target)
        new = files[target+"last_theme.txt"].splitlines()[0].decode()
        assert new != old and files[live] == library[new]
        assert all(files[k] == v for k,v in before.items() if k != live)
        assert (target+"PTFRandomizer.log" in files) == bool(mask)
        if mask == 3:
            files[internal+"PTFRandomizer.ini"] = b"ChangeOnGameReturn=0\n"
            files[ini] = b"ChangeOnGameReturn=1\n"
            snapshot = files.copy()
            boot(21, model=4, loader=loader, expected=target)
            assert files == snapshot
for loader in (base, "ms0:/custom/"):
    files = {**library, live:b"old", loader+"PTFRandomizer.ini":b"Log=1\n",
             internal+"PTFRandomizer.ini":b"ChangeOnBoot=0\n"}
    boot(22, model=2, loader=loader, expected=loader)
    assert loader+"last_theme.txt" in files and loader+"PTFRandomizer.log" in files
print("PSP ELF passed Go shared storage, legacy fallback, Off and local/custom installs")
