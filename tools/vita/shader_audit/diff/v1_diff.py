#!/usr/bin/env python3
"""V1-2b: does the Cg render what the desktop SPIR-V renders? (diff/README.md)

NOT RETAIL. Reads vita-shader-audit --diff-dir output (each permutation's desktop SPIR-V and its Cg with
the uniform / texture-unit table) and, on lavapipe, runs every program twice: once from the desktop
module (the reference) and once from the Cg, parsed back as HLSL by glslang the way VkVita's
tests/spirv/difftest.py does (third_party/vkvita_spirv/tests/difftest.py: cg_to_hlsl, parse_table,
fill_cbuffer). Both get the same inputs: uniform buffers filled from one deterministic pattern, the same
8x8 textures, the same vertices.

  pixel programs:  a generated vertex shader feeds each varying a distinct ramp over a full-screen quad;
                   the 32x32 RGBA32F images are compared.
  vertex programs: 16 points with deterministic attributes; every output (position first, then each
                   location) is captured with transform feedback, patched into both modules alike, and
                   the captured values are compared. Nothing is rasterized, so a transform that throws
                   the points off screen is still compared.

  v1_diff.py <diff dir> <out dir> [--census <census.csv>] [--only <substring>] [--jobs N]

Writes <out dir>/v1_diff.csv (one row per permutation: ok / FAIL / ERROR, the largest difference, the
first error) and, with --census, <out dir>/census_with_diff.csv: the census rows plus pixel_diff and
pixel_max_diff. All of it is derived from the player's data and stays out of the tree.
"""
import csv
import json
import os
import struct
import subprocess
import sys
from multiprocessing import Pool

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'third_party', 'vkvita_spirv', 'tests'))
import difftest  # noqa: E402  VkVita's helpers, vendored unmodified

RENDER = os.environ.get('V1_RENDER', os.path.join(HERE, 'build', 'v1_render'))
ENV = dict(os.environ, VK_ICD_FILENAMES=os.environ.get('VK_ICD_FILENAMES', '/usr/share/vulkan/icd.d/lvp_icd.json'))
POINTS = 16
REL_TOL = 2e-3

# ---------------------------------------------------------------------------------------------------- inputs


def uniform_words(set_, binding, size):
    """The uniform pattern: floats in [-0.25, 1.0), distinct per word, the same for both renders."""
    out = bytearray()
    for k in range(size // 4):
        v = ((k * 37 + binding * 13 + set_ * 7) % 61) / 48.0 - 0.25
        out += struct.pack('<f', v)
    return out


def type_info(t):
    """(kind, components) of a spirv-cross reflection type: f / i / u."""
    kind = 'f'
    if t.startswith('ivec') or t == 'int':
        kind = 'i'
    elif t.startswith('uvec') or t == 'uint':
        kind = 'u'
    comps = int(t[-1]) if t[-1].isdigit() else 1
    return kind, comps


VK_FORMATS = {  # (kind, components) -> VkFormat, 32-bit per component
    ('f', 1): 100, ('f', 2): 103, ('f', 3): 106, ('f', 4): 109,
    ('u', 1): 98, ('u', 2): 101, ('u', 3): 104, ('u', 4): 107,
    ('i', 1): 99, ('i', 2): 102, ('i', 3): 105, ('i', 4): 108,
}


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, env=ENV, **kw)


def reflect(spv):
    r = run(['spirv-cross', spv, '--reflect'])
    if r.returncode:
        raise RuntimeError('spirv-cross: ' + r.stderr.strip()[:300])
    return json.loads(r.stdout)


# ------------------------------------------------------------------------------------- transform feedback

OP_CAPABILITY, OP_ENTRY_POINT, OP_EXECUTION_MODE = 17, 15, 16
OP_DECORATE, OP_MEMBER_DECORATE, OP_VARIABLE, OP_TYPE_POINTER, OP_TYPE_STRUCT = 71, 72, 59, 32, 30
DEC_BUILTIN, DEC_LOCATION, DEC_OFFSET, DEC_XFB_BUFFER, DEC_XFB_STRIDE = 11, 30, 35, 36, 37
CAP_TRANSFORM_FEEDBACK, MODE_XFB, BUILTIN_POSITION, STORAGE_OUTPUT = 53, 11, 0, 3


def instructions(words):
    i = 5
    while i < len(words):
        n = words[i] >> 16
        if n == 0:
            raise RuntimeError('bad SPIR-V')
        yield i, words[i] & 0xFFFF, words[i:i + n]
        i += n


def patch_xfb(path, locations):
    """Captures the position into slot 0 and output location L into slot 1 + locations.index(L) of
    transform-feedback buffer 0 (16 bytes a slot, component C at +4C). Returns the stride."""
    words = list(struct.unpack('<%dI' % (os.path.getsize(path) // 4), open(path, 'rb').read()))
    stride = 16 * (1 + len(locations))
    interface, entry, outputs = set(), None, {}
    builtin_var, builtin_member, location, component = {}, {}, {}, {}
    pointers, first_dec, last_entry = {}, None, None
    for at, op, ins in instructions(words):
        if op == OP_ENTRY_POINT:
            entry = ins[2]
            k = 3  # the name: a nul-terminated string padded to whole words
            while k < len(ins):
                w = ins[k]
                k += 1
                if any(((w >> s) & 0xFF) == 0 for s in (0, 8, 16, 24)):
                    break
            interface.update(ins[k:])
            last_entry = at + len(ins)
        elif op in (OP_DECORATE, OP_MEMBER_DECORATE) and first_dec is None:
            first_dec = at
        if op == OP_DECORATE and ins[2] == DEC_BUILTIN and ins[3] == BUILTIN_POSITION:
            builtin_var[ins[1]] = True
        elif op == OP_DECORATE and ins[2] == DEC_LOCATION:
            location[ins[1]] = ins[3]
        elif op == OP_DECORATE and ins[2] == 31:  # Component
            component[ins[1]] = ins[3]
        elif op == OP_MEMBER_DECORATE and ins[3] == DEC_BUILTIN and ins[4] == BUILTIN_POSITION:
            builtin_member[ins[1]] = ins[2]
        elif op == OP_TYPE_POINTER:
            pointers[ins[1]] = (ins[2], ins[3])
        elif op == OP_VARIABLE and ins[3] == STORAGE_OUTPUT:
            outputs[ins[2]] = ins[1]
    if entry is None or first_dec is None:
        raise RuntimeError('xfb patch: no entry point or decorations')
    decs = []
    for var, ptr in outputs.items():
        if var not in interface:
            continue
        pointee = pointers.get(ptr, (0, 0))[1]
        offset = None
        if var in builtin_var:
            offset = 0
        elif var in location and location[var] in locations:
            offset = 16 * (1 + locations.index(location[var])) + 4 * component.get(var, 0)
        elif pointee in builtin_member:
            decs.append([(5 << 16) | OP_MEMBER_DECORATE, pointee, builtin_member[pointee], DEC_OFFSET, 0])
            offset = -1
        if offset is None:
            continue
        decs.append([(4 << 16) | OP_DECORATE, var, DEC_XFB_BUFFER, 0])
        decs.append([(4 << 16) | OP_DECORATE, var, DEC_XFB_STRIDE, stride])
        if offset >= 0:
            decs.append([(4 << 16) | OP_DECORATE, var, DEC_OFFSET, offset])
    flat = [w for d in decs for w in d]
    mode = [(3 << 16) | OP_EXECUTION_MODE, entry, MODE_XFB]
    cap = [(2 << 16) | OP_CAPABILITY, CAP_TRANSFORM_FEEDBACK]
    # Insert back to front so the earlier offsets stay valid.
    words[first_dec:first_dec] = flat
    words[last_entry:last_entry] = mode
    words[5:5] = cap
    with open(path, 'wb') as f:
        f.write(struct.pack('<%dI' % len(words), *words))
    return stride


DEC_COMPONENT = 31
OP_NAME, OP_TYPE_INT, OP_TYPE_FLOAT, OP_TYPE_VECTOR = 5, 21, 22, 23
STORAGE_INPUT = 1


def interface(path, storage):
    """A module's located Input (1) or Output (3) variables: [{location, component, kind, comps}],
    kind f / i / u. Read from the module itself, since reflection drops the Component decoration."""
    words = struct.unpack('<%dI' % (os.path.getsize(path) // 4), open(path, 'rb').read())
    loc, comp, types, pointers, out = {}, {}, {}, {}, []
    for _, op, ins in instructions(words):
        if op == OP_DECORATE and ins[2] == DEC_LOCATION:
            loc[ins[1]] = ins[3]
        elif op == OP_DECORATE and ins[2] == DEC_COMPONENT:
            comp[ins[1]] = ins[3]
        elif op == OP_TYPE_FLOAT:
            types[ins[1]] = ('f', 1)
        elif op == OP_TYPE_INT:
            types[ins[1]] = ('i' if ins[3] else 'u', 1)
        elif op == OP_TYPE_VECTOR and ins[2] in types:
            types[ins[1]] = (types[ins[2]][0], ins[3])
        elif op == OP_TYPE_POINTER:
            pointers[ins[1]] = ins[3]
        elif op == OP_VARIABLE and ins[3] == storage and ins[2] in loc:
            kind, comps = types.get(pointers.get(ins[1]), ('?', 0))
            if kind == '?':
                raise RuntimeError('interface variable of an unhandled type at location %d' % loc[ins[2]])
            out.append({'location': loc[ins[2]], 'component': comp.get(ins[2], 0), 'kind': kind, 'comps': comps})
    return sorted(out, key=lambda v: (v['location'], v['component']))


DREF_OPS = (89, 90, 93, 94, 96)  # OpImageSample{,Proj}Dref{Implicit,Explicit}Lod, OpImageDrefGather
DEC_BINDING = 33
# Ops a sampled image passes through on its way from its variable, and which operand is its source.
TRACE = {61: 3, 83: 3, 65: 3, 86: 3, 100: 3}  # OpLoad, OpCopyObject, OpAccessChain, OpSampledImage, OpImage


def compare_bindings(path):
    """The bindings the module samples with a depth compare (VkVita emulates those with vkv_compare,
    reading the compare op from vkv_texinfo; the reference needs a compare sampler)."""
    words = struct.unpack('<%dI' % (os.path.getsize(path) // 4), open(path, 'rb').read())
    defs, binding, uses = {}, {}, []
    for _, op, ins in instructions(words):
        if op == OP_DECORATE and ins[2] == DEC_BINDING:
            binding[ins[1]] = ins[3]
        if op in TRACE or op == OP_VARIABLE:
            defs[ins[2]] = (op, ins)
        if op in DREF_OPS:
            uses.append(ins[3])
    out = set()
    for id_ in uses:
        for _ in range(16):
            if id_ in binding:
                out.add(binding[id_])
                break
            if id_ not in defs or defs[id_][0] == OP_VARIABLE:
                break
            op, ins = defs[id_]
            id_ = ins[TRACE[op]]
    return out


# ---------------------------------------------------------------------------------------- one permutation


def glsl_type(kind, comps):
    if comps == 1:
        return {'f': 'float', 'i': 'int', 'u': 'uint'}[kind]
    return {'f': 'vec', 'i': 'ivec', 'u': 'uvec'}[kind] + str(comps)


def passthrough_vs(inputs, path):
    """The pixel test's vertex shader: a full-screen quad, a distinct ramp into each varying (each
    location and component, so packed varyings get different values)."""
    lines = ['#version 450', 'layout(location = 0) in vec2 inPos;', 'layout(location = 1) in vec2 inUv;']
    body = ['    gl_Position = vec4(inPos, 0.0, 1.0);']
    for io in inputs:
        loc, first, kind, comps = io['location'], io['component'], io['kind'], io['comps']
        ty = glsl_type(kind, comps)
        name = 'v%d_%d' % (loc, first)
        if kind == 'f':
            lines.append('layout(location = %d, component = %d) out %s %s;' % (loc, first, ty, name))
            base = 'vec4(inUv.x, inUv.y, 1.0 - 0.5 * inUv.x, 0.25 + 0.5 * inUv.y) * %.3f + %.3f' % (
                1.0 + 0.25 * loc + 0.5 * first, -0.1 * loc - 0.2 * first)
            body.append('    %s = %s((%s).%s);' % (name, ty, base, 'xyzw'[first:first + comps]))
        else:
            lines.append('layout(location = %d, component = %d) flat out %s %s;' % (loc, first, ty, name))
            vals = ', '.join(str((loc + first + c) % 4) for c in range(comps))
            body.append('    %s = %s(%s);' % (name, ty, vals))
    open(path, 'w').write('\n'.join(lines) + '\nvoid main()\n{\n' + '\n'.join(body) + '\n}\n')


def quad_buffer(path):
    v = [(-1, -1, 0, 0), (1, -1, 1, 0), (-1, 1, 0, 1), (-1, 1, 0, 1), (1, -1, 1, 0), (1, 1, 1, 1)]
    open(path, 'wb').write(b''.join(struct.pack('<4f', *p) for p in v))
    return ['vbuf %s 16' % path, 'attr 0 103 0', 'attr 1 103 8', 'vcount 6']


def point_buffer(inputs, path):
    by_loc = {}
    for io in inputs:  # one attribute a location, wide enough for every component read from it
        kind, width = by_loc.get(io['location'], (io['kind'], 0))
        by_loc[io['location']] = (kind, max(width, io['component'] + io['comps']))
    attrs, stride = [], 0
    for loc in sorted(by_loc):
        kind, comps = by_loc[loc]
        attrs.append((loc, kind, comps, stride))
        stride += 4 * comps
    data = bytearray()
    for v in range(POINTS):
        for loc, kind, comps, _ in attrs:
            for c in range(comps):
                if kind == 'f':
                    data += struct.pack('<f', ((v * 7 + c * 3 + loc * 5) % 17) / 16.0 - 0.3)
                else:
                    data += struct.pack('<i', (v + c + loc) % 4)
    open(path, 'wb').write(bytes(data) or b'\0' * 16)
    spec = ['vcount %d' % POINTS]
    if attrs:
        spec.append('vbuf %s %d' % (path, stride))
        spec += ['attr %d %d %d' % (loc, VK_FORMATS[(kind, comps)], off) for loc, kind, comps, off in attrs]
    return spec


def render(spec_lines, tmp, tag):
    spec = os.path.join(tmp, tag + '.spec')
    open(spec, 'w').write('\n'.join(spec_lines) + '\n')
    out = os.path.join(tmp, tag + '.raw')
    r = run([RENDER, spec, out])
    if r.returncode:
        raise RuntimeError('render %s: %s' % (tag, (r.stderr or r.stdout).strip()[-400:]))
    return open(out, 'rb').read()


def compare(a, b, kinds):
    """Largest relative difference; kinds gives each 32-bit word's type ('f' or 'i'), None for all floats."""
    n = min(len(a), len(b)) // 4
    fa = struct.unpack('<%df' % n, a[:n * 4])
    fb = struct.unpack('<%df' % n, b[:n * 4])
    ia = struct.unpack('<%dI' % n, a[:n * 4])
    ib = struct.unpack('<%dI' % n, b[:n * 4])
    worst = 0.0
    for k in range(n):
        if kinds is not None and kinds[k] != 'f':
            if ia[k] != ib[k]:
                worst = max(worst, 1.0)
            continue
        x, y = fa[k], fb[k]
        if x != x and y != y:
            continue
        if x != x or y != y:
            worst = max(worst, float('inf'))
            continue
        if x in (float('inf'), float('-inf')) or y in (float('inf'), float('-inf')):
            if x != y:
                worst = max(worst, float('inf'))
            continue
        worst = max(worst, abs(x - y) / max(1.0, abs(x), abs(y)))
    return worst if len(a) == len(b) else float('inf')


def test(item):
    stem, diff_dir, out_dir = item
    vertex = stem.endswith('.vert')
    st = 'vert' if vertex else 'frag'
    i = 0 if vertex else 1
    tmp = os.path.join(out_dir, 'work', stem)
    os.makedirs(tmp, exist_ok=True)
    ref_spv = os.path.join(diff_dir, stem + '.spv')
    cg = open(os.path.join(diff_dir, stem + '.cg')).read()
    refl = reflect(ref_spv)

    # Uniforms: the reference's buffers, the candidate's cbuffer filled from them through the table.
    unis, tex_units = difftest.parse_table(cg)
    hl, cb, texs = difftest.cg_to_hlsl(cg, st, i, 2 + i)
    ubo = {}
    for u in refl.get('ubos', []):
        ubo[u['binding']] = uniform_words(u['set'], u['binding'], u['block_size'])
    for name, ty, reg, rows, comps, count in cb:
        if name not in unis:
            continue
        (key, stride, kind) = unis[name]
        if kind not in ('int', 'uint') or key[0] == 'pc' or key[1] not in ubo:
            continue
        buf = ubo[key[1]]
        for k in range(max(count, 1)):
            for r_ in range(rows):
                for c in range(comps):
                    s = key[2] + k * (stride or rows * 16) + (r_ * 16 if rows > 1 else 0) + c * 4
                    if s + 4 <= len(buf):
                        buf[s:s + 4] = struct.pack('<i', (k + c) % 4)
    ref_spec, cand_spec = [], []
    for u in refl.get('ubos', []):
        p = os.path.join(tmp, 'ubo%d_%d.bin' % (u['set'], u['binding']))
        open(p, 'wb').write(bytes(ubo[u['binding']]))
        ref_spec.append('ubo %d %d %s' % (u['set'], u['binding'], p))
    if refl.get('push_constants'):
        raise RuntimeError('push constants: not fed by this harness')
    # Texture info as VkVita feeds it, two float4 a unit: (width, height, levels, compare op + 1), (LOD bias...).
    # Compare-sampled units get LESS_OR_EQUAL (3) and nearest filtering on both sides: VkVita's
    # vkv_compare tests one texel, so the reference's sampler filters nearest too (no PCF; diff/README.md).
    compared = compare_bindings(ref_spv)
    info = bytearray(512)
    for unit, b in tex_units.items():
        info[unit * 32:unit * 32 + 32] = struct.pack('<8f', 8, 8, 1, 4 if b in compared else 0, 0, 1, 1, 0)
    if cb:
        p = os.path.join(tmp, 'cb.bin')
        open(p, 'wb').write(difftest.fill_cbuffer(cb, unis, {b: bytes(v) for b, v in ubo.items()}, b'', bytes(info)))
        cand_spec.append('ubo 1 %d %s' % (i, p))

    # Textures: pattern = the reference binding, so both sides sample the same image.
    for t in refl.get('textures', []):
        dim = 'cube' if t['type'] == 'samplerCube' else '2d'
        ref_spec.append('tex %d %d %d %s %s' % (t['set'], t['binding'], t['binding'], dim,
                                                'compare' if t['binding'] in compared else 'linear'))
    cube_units = set()
    for line in cg.splitlines():
        if line.startswith('uniform samplerCUBE') and 'TEXUNIT' in line:
            cube_units.add(int(line.rsplit('TEXUNIT', 1)[1].rstrip(';')))
    for unit, _ in texs:
        b = tex_units.get(unit, unit)
        cand_spec.append('tex %d %d %d %s %s' % (2 + i, unit, b, 'cube' if unit in cube_units else '2d',
                                                 'nearest' if b in compared else 'linear'))

    hp = os.path.join(tmp, 'cand.hlsl')
    open(hp, 'w').write(hl)
    cand_spv = os.path.join(tmp, 'cand.spv')
    r = run(['glslangValidator', '-V', '-D', '-S', st, '-e', 'main', '-o', cand_spv, hp])
    if r.returncode:
        raise RuntimeError('hlsl: ' + (r.stdout + r.stderr).strip()[-400:])

    if vertex:
        outputs = interface(ref_spv, STORAGE_OUTPUT)
        locations = sorted({o['location'] for o in outputs})
        ref_x = os.path.join(tmp, 'ref.xfb.spv')
        open(ref_x, 'wb').write(open(ref_spv, 'rb').read())
        stride = patch_xfb(ref_x, locations)
        patch_xfb(cand_spv, locations)
        geometry = point_buffer(interface(ref_spv, STORAGE_INPUT), os.path.join(tmp, 'points.bin'))
        a = render(['vert ' + ref_x, 'xfb %d' % stride] + geometry + ref_spec, tmp, 'ref')
        b = render(['vert ' + cand_spv, 'xfb %d' % stride] + geometry + cand_spec, tmp, 'cand')
        slot_kinds = ['f'] * (4 * (1 + len(locations)))
        for o in outputs:
            at = 4 * (1 + locations.index(o['location'])) + o['component']
            for c in range(o['comps']):
                slot_kinds[at + c] = 'f' if o['kind'] == 'f' else 'i'
        return compare(a, b, slot_kinds * POINTS)

    vs = os.path.join(tmp, 'pass.vert')
    passthrough_vs(interface(ref_spv, STORAGE_INPUT), vs)
    vs_spv = os.path.join(tmp, 'pass.vert.spv')
    r = run(['glslangValidator', '-V', '-o', vs_spv, vs])
    if r.returncode:
        raise RuntimeError('passthrough: ' + (r.stdout + r.stderr).strip()[-300:])
    geometry = quad_buffer(os.path.join(tmp, 'quad.bin'))
    a = render(['vert ' + vs_spv, 'frag ' + ref_spv] + geometry + ref_spec, tmp, 'ref')
    b = render(['vert ' + vs_spv, 'frag ' + cand_spv] + geometry + cand_spec, tmp, 'cand')
    return compare(a, b, None)


def worker(item):
    try:
        worst = test(item)
        return item[0], ('ok' if worst <= REL_TOL else 'FAIL'), worst, ''
    except Exception as e:  # noqa: BLE001  one row per permutation, whatever broke
        return item[0], 'ERROR', None, str(e).replace('\n', ' ')[:400]


def main():
    args = sys.argv[1:]
    opts = {'--census': None, '--only': None, '--jobs': str(os.cpu_count() or 4)}
    pos = []
    while args:
        a = args.pop(0)
        if a in opts and args:
            opts[a] = args.pop(0)
        else:
            pos.append(a)
    if len(pos) != 2:
        print(__doc__)
        sys.exit(2)
    diff_dir, out_dir = pos
    os.makedirs(out_dir, exist_ok=True)
    index = [l.rstrip('\n').split('\t') for l in open(os.path.join(diff_dir, 'index.tsv')) if l.strip()]
    if opts['--only']:
        index = [row for row in index if opts['--only'] in row[0]]
    with Pool(int(opts['--jobs'])) as pool:
        results = {stem: (res, worst, err) for stem, res, worst, err in
                   pool.imap_unordered(worker, [(row[0], diff_dir, out_dir) for row in index])}

    counts = {}
    with open(os.path.join(out_dir, 'v1_diff.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['package', 'entry', 'permutation', 'stage', 'pixel_diff', 'pixel_max_diff', 'detail'])
        for stem, package, entry, perm, stage in index:
            res, worst, err = results[stem]
            counts[(stage, res)] = counts.get((stage, res), 0) + 1
            w.writerow([package, entry, perm, stage, res, '' if worst is None else '%.6g' % worst, err])
    for stage in ('vert', 'frag'):
        n = sum(v for (s, _), v in counts.items() if s == stage)
        parts = ', '.join('%s %d' % (r, counts[(stage, r)]) for r in ('ok', 'FAIL', 'ERROR') if (stage, r) in counts)
        print('%s: %d permutations: %s' % (stage, n, parts))
    errors = {}
    for stem, (res, worst, err) in results.items():
        if res == 'ERROR':
            key = err[:90]
            errors[key] = errors.get(key, 0) + 1
    for key, n in sorted(errors.items(), key=lambda x: -x[1])[:15]:
        print('  %4d  %s' % (n, key))

    if opts['--census']:
        by_key = {}
        for stem, package, entry, perm, stage in index:
            res, worst, err = results[stem]
            by_key[(package, entry, perm, 'vertex' if stage == 'vert' else 'pixel')] = (
                res, '' if worst is None else '%.6g' % worst)
        with open(opts['--census'], newline='') as f:
            rows = list(csv.reader(f))
        head = rows[0]
        col = {name: k for k, name in enumerate(head)}
        with open(os.path.join(out_dir, 'census_with_diff.csv'), 'w', newline='') as f:
            w = csv.writer(f)
            w.writerow(head + ['pixel_diff', 'pixel_max_diff'])
            for row in rows[1:]:
                key = (row[col['package']], row[col['entry']], row[col['permutation']], row[col['stage']])
                w.writerow(row + list(by_key.get(key, ('', ''))))
    bad = sum(v for (s, r), v in counts.items() if r != 'ok')
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
