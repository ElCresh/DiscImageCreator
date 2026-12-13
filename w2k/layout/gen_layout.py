#!/usr/bin/env python3
"""Write the layout checks of w2k/layout_check.cpp from MSVC's own layout.

  gen_layout.py locals    -> w2k/layout/local_types.h
      the structure types DiscImageCreator declares inside functions
      (execScsiCmdforFileSystem.cpp), copied verbatim, so that MSVC and
      MinGW can both see them
  msvc_layout.cmd         (Windows, MSVC) all of the following:
    cl /d1reportAllClassLayout probe.cpp -> build/layout/msvc_layout.full.txt
    gen_layout.py clang-probe   -> build/layout/clang_probe.cpp
    clang-cl -fdump-record-layouts       -> build/layout/clang_layout.txt
    gen_layout.py nested-probe  -> build/layout/nested_probe.cpp
    cl nested_probe.cpp, run it -> build/layout/msvc_nested.full.txt
    gen_layout.py asserts build/layout/msvc_layout.full.txt build/layout/msvc_nested.full.txt
                          -> w2k/layout/msvc_layout.txt (the classes used),
                             w2k/layout/msvc_nested.txt,
                             w2k/layout_check.inc, w2k/layout_check_rt.inc

cl's report does not tell which nested class belongs to a named member of
an unnamed type (DEVICE_MEDIA_INFO.DeviceSpecific.DiskInfo...): clang only
lists those members (names, not numbers), and a program compiled by cl
prints their offsets and bit positions.

`asserts` without arguments reads msvc_layout.txt and msvc_nested.txt, so the
checks can be written again without MSVC. See README.txt.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FORK = os.path.normpath(os.path.join(HERE, '..', '..'))
DIC = os.path.join(FORK, 'DiscImageCreator')
W2K = os.path.join(FORK, 'w2k')

# Headers whose structures DiscImageCreator sends to the drive or gets back
# (SCSI pass-through, DeviceIoControl), and its own struct.h. MinGW's
# winioctl.h, ntddstor.h, ntddscsi.h and ntddcdvd.h are compared with the
# SDK's through the tags of DiscImageCreator's _linux copies and of
# mingw/include/ntddcdvd.h: a tag counts if one of these declares it.
TAG_HEADERS = [
    'DiscImageCreator/_linux/scsi.h', 'DiscImageCreator/_linux/ntddcdrm.h',
    'DiscImageCreator/_linux/ntddmmc.h', 'DiscImageCreator/_linux/defineForLinux.h',
    'mingw/include/ntddcdvd.h', 'DiscImageCreator/struct.h',
]
LOCAL_SOURCE = 'DiscImageCreator/execScsiCmdforFileSystem.cpp'
# The tags of winioctl.h, ntddscsi.h and ntddstor.h that DiscImageCreator
# uses (defineForLinux.h does not have them all).
EXTRA_TAGS = {
    '_SCSI_PASS_THROUGH_DIRECT', '_SCSI_ADDRESS', '_DISK_GEOMETRY',
    '_DISK_GEOMETRY_EX', '_DISK_PARTITION_INFO', '_DISK_DETECTION_INFO',
    '_DISK_INT13_INFO', '_DISK_EX_INT13_INFO', '_GET_MEDIA_TYPES',
    '_DEVICE_MEDIA_INFO', '_STORAGE_PROPERTY_QUERY', '_STORAGE_DESCRIPTOR_HEADER',
    '_STORAGE_ADAPTER_DESCRIPTOR', '_STORAGE_DEVICE_DESCRIPTOR',
    '_TAPE_GET_DRIVE_PARAMETERS', '_TAPE_GET_MEDIA_PARAMETERS',
    '_TAPE_SET_MEDIA_PARAMETERS', '_LARGE_INTEGER',
}
# Sizes MinGW cannot match and that do not matter, with the reason.
SIZE_EXCEPTIONS = {
    '_DVD_BCA_DESCRIPTOR':
        'only a zero-length array: MSVC says 1 byte, GCC 0. DiscImageCreator '
        'uses it only as a pointer into a buffer, never its sizeof',
}

# Types not checked at all, with the reason.
EXCLUDED_TYPES = {
    '_CDB::_PLAY_CD':
        'not used by DiscImageCreator. Its _linux/scsi.h has the LBA/MSF union '
        'of the WDK under #if 0 (4 bytes here and in MSVC with that text; the '
        'scsi.h of SDK 10.0.26100 gives 12). sizeof(CDB) is 16 either way',
}
# Bit-fields checked at run time although the type has no union: GCC 13
# cannot evaluate __builtin_bit_cast on it ("the argument cannot be
# interpreted"), with the reason.
RUNTIME_TYPES = {
    '_FEATURE_DATA_INCREMENTAL_STREAMING_WRITABLE':
        'zero-length array LinkSize[0] right after the bit-fields',
}

HDR = re.compile(r'^class (\S+)\tsize\((\d+)\):$')
MEM = re.compile(r'^\s*(\d+)(\.?)\t\| (.*)$')
BITS = re.compile(r'^(\S+) \(bitstart=(\d+),nbits=(\d+)\)$')


def parse(path):
    """cl /d1reportAllClassLayout -> {class: (size, [(off, name, bit, nbits, type)])}"""
    out, cur = {}, None
    for line in open(path, encoding='latin-1'):
        line = line.rstrip('\r\n')
        m = HDR.match(line)
        if m:
            cur = (int(m.group(2)), [])
            out[m.group(1)] = cur
            continue
        if cur is None:
            continue
        if not line.strip():
            cur = None
            continue
        m = MEM.match(line)
        if not m or m.group(3).startswith('<alignment member>'):
            continue
        off, rest = int(m.group(1)), m.group(3)
        b = BITS.match(rest)
        if b:
            cur[1].append((off, b.group(1), int(b.group(2)), int(b.group(3)), None))
        else:
            parts = rest.rsplit(' ', 1)
            cur[1].append((off, parts[-1], None, None, parts[0] if len(parts) == 2 else None))
    return out


def read(rel):
    return open(os.path.join(FORK, rel), encoding='latin-1').read()


def extract_locals():
    """The typedef struct/union blocks declared inside functions, with the
    #pragma pack lines among them, verbatim."""
    lines = read(LOCAL_SOURCE).split('\n')
    out, i = [], 0
    while i < len(lines):
        s = lines[i].strip()
        if s.startswith('#pragma pack'):
            out.append(s)
            i += 1
            continue
        if (re.match(r'typedef\s+(struct|union)\b', s) and '{' in s
                and lines[i].startswith(('\t', ' '))):
            block, depth = [], 0
            while True:
                block.append(lines[i].strip())
                depth += lines[i].count('{') - lines[i].count('}')
                i += 1
                if depth == 0:
                    break
            out.append('\n'.join(block))
            continue
        i += 1
    names = re.findall(r'\}\s*(\w+)', '\n'.join(b for b in out if not b.startswith('#')))
    dup = sorted(set(n for n in names if names.count(n) > 1))
    if dup:
        sys.exit('duplicate local type names: %s' % ', '.join(dup))
    return out


def cmd_locals():
    body = extract_locals()
    text = ('/* Written by w2k/layout/gen_layout.py from %s: the structure\n'
            '   types it declares inside functions (PARAM.SFO and SACD tables read\n'
            '   from the disc), verbatim. Do not edit. */\n'
            '#pragma once\nnamespace w2k_local {\n%s\n} // namespace w2k_local\n'
            % (os.path.basename(LOCAL_SOURCE), '\n'.join(body)))
    write('w2k/layout/local_types.h', text)


def write(rel, text):
    with open(os.path.join(FORK, rel), 'w', newline='\n') as f:
        f.write(text)


def used_names():
    src = []
    for d in (DIC, os.path.join(DIC, '_external', 'ps3auth')):
        for f in sorted(os.listdir(d)):
            if f.endswith(('.cpp', '.h', '.c')):
                src.append(open(os.path.join(d, f), encoding='latin-1').read())
    return set(re.findall(r'\w+', '\n'.join(src)))


def select(layout):
    tags = set(EXTRA_TAGS)
    for h in TAG_HEADERS:
        tags |= set(re.findall(r'\b(?:struct|union)\s+(_\w+)\s*\{', read(h)))
    idents = used_names()

    def used(name):
        parts = name.split('::')
        if any('<' in p for p in parts):
            return False
        if parts[0] == 'w2k_local':
            return True
        if parts[0] not in tags:
            return False
        last = parts[-1]
        if len(parts) > 1:
            return last in idents
        base = last[1:]
        return bool({last, base, 'P' + base, 'LP' + base} & idents)

    sel = set(n for n in layout if used(n))
    changed = True
    while changed:  # the types of their members too
        changed = False
        for n in list(sel):
            for m in layout[n][1]:
                if not m[4]:
                    continue
                for cand in (m[4], n.split('::')[0] + '::' + m[4]):
                    if cand in layout and cand not in sel and '<' not in cand:
                        sel.add(cand)
                        changed = True
    return sel


def has_anonymous(layout, n, seen=()):
    """Anonymous members (unions, in practice) or such a member type: then
    __builtin_bit_cast is not a constant expression for it."""
    if any(k.startswith(n + '::<') for k in layout):
        return True
    for m in layout[n][1]:
        for cand in ((m[4], n.split('::')[0] + '::' + m[4]) if m[4] else ()):
            if cand in layout and cand not in seen and has_anonymous(layout, cand, seen + (n,)):
                return True
    return False


def cmd_asserts(dump, nested_dump):
    full = parse(dump) if dump else None
    small = os.path.join(HERE, 'msvc_layout.txt')
    nested_small = os.path.join(HERE, 'msvc_nested.txt')
    if nested_dump:
        write('w2k/layout/msvc_nested.txt',
              '# Printed by build/layout/nested_probe.exe (cl.exe, 32-bit): offsets and\n'
              '# bit-fields (byte, bit, bits) of the members of unnamed types; written by\n'
              '# gen_layout.py from msvc_layout.cmd.\n'
              + open(nested_dump, encoding='latin-1').read().replace('\r\n', '\n'))
    nested = {}
    for t, p, o, b, nb in parse_nested(nested_small):
        nested.setdefault(t, []).append((o, p, b, nb))
    if full is not None:
        sel = select(full)
        keep = sel | set(k for k in full if any(k.startswith(s + '::<') for s in sel))
        lines = []
        for line_block in dump_blocks(dump, keep):
            lines.append(line_block)
        write('w2k/layout/msvc_layout.txt',
              '# cl.exe /d1reportAllClassLayout (32-bit), only the classes checked by\n'
              '# w2k/layout_check.cpp; written by gen_layout.py from msvc_layout.cmd.\n\n'
              + '\n'.join(lines))
    layout = parse(small)
    sel = select(layout)
    ct, rt = [], []
    counts = {'size': 0, 'off': 0, 'bits': 0, 'rtbits': 0}
    for n in sorted(sel):
        size, members = layout[n]
        ct.append('')
        if n in EXCLUDED_TYPES:
            ct.append('/* %s not checked: %s */' % (n, EXCLUDED_TYPES[n]))
            continue
        if n in SIZE_EXCEPTIONS:
            ct.append('/* sizeof(%s) not checked: %s */' % (n, SIZE_EXCEPTIONS[n]))
        else:
            ct.append('W2K_SIZE(%s, %d);' % (n, size))
            counts['size'] += 1
        runtime = has_anonymous(layout, n) or n in RUNTIME_TYPES
        for off, name, bit, nbits, typ in members:
            fields = [(off, name, bit, nbits)]
            if typ and typ.startswith('<unnamed-type-'):
                fields += [(o, p, b, nb) for o, p, b, nb in nested.get(n, [])
                           if p.split('.')[0] == name and p != name]
            for o, nm, b, nb in fields:
                if b is None:
                    ct.append('W2K_OFF(%s, %s, %d);' % (n, nm, o))
                    counts['off'] += 1
                elif runtime:
                    rt.append('W2K_RT_BITS(%s, %s, %d, %d, %d);' % (n, nm, o, b, nb))
                    counts['rtbits'] += 1
                else:
                    ct.append('W2K_BITS(%s, %s, %d, %d, %d);' % (n, nm, o, b, nb))
                    counts['bits'] += 1
    head = ('/* Written by w2k/layout/gen_layout.py from w2k/layout/msvc_layout.txt.\n'
            '   Do not edit. %d types: %d sizes, %d member offsets, %d bit-fields%s */\n')
    write('w2k/layout_check.inc', head % (
        len(sel), counts['size'], counts['off'], counts['bits'], '') + '\n'.join(ct) + '\n')
    write('w2k/layout_check_rt.inc', head % (
        len(sel), 0, 0, counts['rtbits'], ' (checked at run time: types with a union)')
        + '\n'.join(rt) + '\n')
    print('%d types: %d sizes, %d offsets, %d bit-fields at compile time, %d at run time'
          % (len(sel), counts['size'], counts['off'], counts['bits'], counts['rtbits']))


def unnamed_members(layout):
    """(type, member) of the members of an unnamed type, in the types checked"""
    out = []
    for n in sorted(select(layout)):
        if n in EXCLUDED_TYPES:
            continue
        for m in layout[n][1]:
            if m[4] and m[4].startswith('<unnamed-type-'):
                out.append((n, m[1]))
    return out


def cmd_clang_probe(dump):
    """clang lays out (and dumps) only the records a program needs"""
    layout = parse(dump)
    types = sorted(set(t for t, _ in unnamed_members(layout)))
    write('build/layout/clang_probe.cpp',
          '#include "stdafx.h"\n#include "struct.h"\n#include "local_types.h"\n'
          'unsigned w2k_sizes[] = {\n%s\n};\n'
          % '\n'.join('\t(unsigned)sizeof(%s),' % t for t in types))


CLANG_REC = re.compile(r'^\s*\d+ \| (?:struct|union|class) (\S+)$')
CLANG_FIELD = re.compile(r'^\s*(\d+)(?::(\d+)-(\d+))? \|( +)(.*)$')


def clang_paths(path, wanted):
    """Leaf members under the named members of unnamed type: {type: [(path, is_bits)]}"""
    out, cur, stack = {}, None, []
    for line in open(path, encoding='latin-1'):
        line = line.rstrip('\r\n')
        m = CLANG_REC.match(line)
        if m:
            name = m.group(1)
            cur = name if name in wanted and name not in out else None
            if cur:
                out[cur] = []
            stack = []
            continue
        if cur is None:
            continue
        f = CLANG_FIELD.match(line)
        if not f:
            if line.strip().startswith('| [sizeof'):
                cur = None
            continue
        depth = len(f.group(4)) // 2
        decl = f.group(5)
        unnamed = '(unnamed' in decl or '(anonymous' in decl
        # an anonymous member has no name after its type
        field = '' if decl.endswith(' ') else decl.rsplit(' ', 1)[-1]
        stack = stack[:depth - 1]
        stack.append((field, unnamed))
        names = [s[0] for s in stack if s[0]]
        # below a named member of unnamed type, and not inside a member of a
        # named type (that type is checked on its own)
        if (len(stack) >= 2 and field and all(s[1] for s in stack[:-1])
                and names[0] in wanted[cur]):
            out[cur].append(('.'.join(names), f.group(2) is not None))
    return out


def cmd_nested_probe(dump, clang_dump):
    layout = parse(dump)
    wanted = {}
    for t, m in unnamed_members(layout):
        wanted.setdefault(t, set()).add(m)
    paths = clang_paths(clang_dump, wanted)
    missing = sorted(set(wanted) - set(paths))
    if missing:
        sys.exit('clang did not dump: %s' % ', '.join(missing))
    body = []
    for t in sorted(paths):
        for p, is_bits in paths[t]:
            body.append('\t%s(%s, %s);' % ('BITS' if is_bits else 'OFF', t, p))
    write('build/layout/nested_probe.cpp', NESTED_PROBE % '\n'.join(body))


NESTED_PROBE = r'''/* Written by gen_layout.py nested-probe; compiled by cl.exe. */
#include "stdafx.h"
#include "struct.h"
#include "local_types.h"
#define OFF(T, p) printf("OFF %%s %%s %%u\n", #T, #p, (unsigned)offsetof(T, p))
#define BITS(T, p) do { \
	T t; unsigned char b[sizeof(T)]; unsigned i, first = 0, n = 0; \
	memset(&t, 0, sizeof(t)); t.p = -1; memcpy(b, &t, sizeof(t)); \
	for (i = sizeof(T) * 8; i-- > 0; ) if (b[i / 8] >> (i %% 8) & 1) { first = i; n++; } \
	printf("BITS %%s %%s %%u %%u %%u\n", #T, #p, first / 8, first %% 8, n); } while (0)
int main()
{
%s
	return 0;
}
'''


def parse_nested(path):
    out = []
    for line in open(path, encoding='latin-1'):
        f = line.split()
        if f and f[0] == 'OFF':
            out.append((f[1], f[2], int(f[3]), None, None))
        elif f and f[0] == 'BITS':
            out.append((f[1], f[2], int(f[3]), int(f[4]), int(f[5])))
    return out


def dump_blocks(path, keep):
    block, name = [], None
    for line in open(path, encoding='latin-1'):
        line = line.rstrip('\r\n')
        m = HDR.match(line)
        if m:
            block, name = [line], m.group(1)
            continue
        if name is None:
            continue
        block.append(line)
        if not line.strip():
            if name in keep:
                yield '\n'.join(block)
            block, name = [], None


if __name__ == '__main__':
    if len(sys.argv) >= 2 and sys.argv[1] == 'locals':
        cmd_locals()
    elif len(sys.argv) == 3 and sys.argv[1] == 'clang-probe':
        cmd_clang_probe(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == 'nested-probe':
        cmd_nested_probe(sys.argv[2], sys.argv[3])
    elif len(sys.argv) in (2, 4) and sys.argv[1] == 'asserts':
        cmd_asserts(*(sys.argv[2:4] if len(sys.argv) == 4 else (None, None)))
    else:
        sys.exit(__doc__)
