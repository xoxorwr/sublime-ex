#!/usr/bin/env python3
"""List vtables of named C++ classes in a stripped x86-64 PIE, using RTTI."""
import re, struct, sys

path, wanted = sys.argv[1], set(sys.argv[2:])
data = open(path, "rb").read()
shoff = struct.unpack_from("<Q", data, 0x28)[0]
shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x3A)
raw = [struct.unpack_from("<IIQQQQIIQQ", data, shoff + i * shentsize) for i in range(shnum)]
stroff = raw[shstrndx][4]
sec = {}
for s in raw:
    a = stroff + s[0]
    sec[data[a:data.index(b"\0", a)].decode()] = s
text, ro = sec[".text"], sec[".rodata"]
ptrs = {}
for s in raw:
    if s[1] == 4:  # SHT_RELA
        for o in range(s[4], s[4] + s[5], 24):
            off, info, add = struct.unpack_from("<QQq", data, o)
            if info & 0xFFFFFFFF == 8:  # R_X86_64_RELATIVE
                ptrs[off] = add
names = {}
blob = data[ro[4]:ro[4] + ro[5]]
for m in re.finditer(rb"(?<![0-9A-Za-z_])(\d+)([a-z_][a-z_0-9]*)\0", blob):
    if int(m[1]) == len(m[2]):
        names[ro[3] + m.start()] = m[2].decode()
types = {off - 8: names[v] for off, v in ptrs.items() if v in names}
is_code = lambda v: v is not None and text[3] <= v < text[3] + text[5]
for off in sorted(ptrs):
    name = types.get(ptrs[off])
    if name and (not wanted or name in wanted) and is_code(ptrs.get(off + 8)):
        fns, p = [], off + 8
        while is_code(ptrs.get(p)):
            fns.append(ptrs[p]); p += 8
        print(f"{name} vtable={off + 8:#x} slots={len(fns)}")
        print("   " + " ".join(f"{i}:{f:#x}" for i, f in enumerate(fns)))
