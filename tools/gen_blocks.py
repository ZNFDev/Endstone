#!/usr/bin/env python3
"""Generates the vanilla block table (src/world/VanillaBlocks.inc) from the decompiled 1.14 source.

usage: gen_blocks.py <minecraftjava/src/main/java/net/minecraft> > src/world/VanillaBlocks.inc

For every block in Blocks.java registration order: its class, Block.Properties (material, hardness, resistance, sound,
light, slipperiness, random ticks, blocks movement, no drops, variable opacity; Properties.from(X) copies X), its state
properties (StateContainer: sorted by name, values in vanilla order) and its default state. Iterating blocks in this
order and their states as the cartesian product of the sorted properties (last one fastest) gives vanilla's global
block state ids (Block.BLOCK_STATE_IDS).
"""
import os
import re
import sys

ROOT = sys.argv[1]
BLOCKDIR = os.path.join(ROOT, 'block')


def read(path):
    with open(path) as f:
        return f.read()


def match_paren(s, i):
    depth = 0
    for j in range(i, len(s)):
        if s[j] == '(':
            depth += 1
        elif s[j] == ')':
            depth -= 1
            if depth == 0:
                return j
    raise ValueError('unbalanced')


def split_args(s):
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


# ---------------------------------------------------------------- enums used by EnumProperty
ENUM_FILES = {}
for dirpath, _, files in os.walk(ROOT):
    for f in files:
        if f.endswith('.java'):
            ENUM_FILES.setdefault(f[:-5], os.path.join(dirpath, f))


def enum_values(name):
    """IStringSerializable enum constants (declaration order) -> serialized names"""
    if name == 'Direction':
        return ['down', 'up', 'north', 'south', 'west', 'east']
    if name in ('Direction.Axis', 'Axis'):
        return ['x', 'y', 'z']
    src = read(ENUM_FILES[name.split('.')[-1]])
    m = re.search(r'enum %s\b[^{]*\{(.*?);' % name.split('.')[-1], src, re.S)
    out = []
    for c in re.finditer(r'\b([A-Z_0-9]+)\s*\(\s*"([^"]+)"', m.group(1)):
        out.append(c.group(2))
    if not out:  # enums without a string argument use lower-case constant names
        out = [c.lower() for c in re.findall(r'\b([A-Z_0-9]+)\b', m.group(1))]
    return out


DIRS = ['down', 'up', 'north', 'south', 'west', 'east']
PLANE_HORIZONTAL = ['north', 'south', 'west', 'east']  # Direction.values() filtered by the Plane predicate


def parse_property(expr):
    """property factory expression -> (name, [values]) or None"""
    expr = expr.strip()
    m = re.match(r'BooleanProperty\.create\("(\w+)"\)', expr)
    if m:
        return (m.group(1), ['true', 'false'])
    m = re.match(r'IntegerProperty\.create\("(\w+)",\s*(\d+),\s*(\d+)\)', expr)
    if m:
        return (m.group(1), [str(i) for i in range(int(m.group(2)), int(m.group(3)) + 1)])
    m = re.match(r'DirectionProperty\.create\("(\w+)",\s*(.*)\)$', expr, re.S)
    if m:
        rest = m.group(2).strip()
        if rest.startswith('Direction.Plane.HORIZONTAL'):
            return (m.group(1), PLANE_HORIZONTAL)
        if rest.startswith('(') or 'p_' in rest:  # FACING_EXCEPT_UP style predicate: (d) -> d != Direction.UP
            excl = re.findall(r'!= Direction\.(\w+)', rest)
            return (m.group(1), [d for d in DIRS if d.upper() not in excl])
        return (m.group(1), [d.lower() for d in re.findall(r'Direction\.(\w+)', rest)])
    m = re.match(r'EnumProperty\.create\("(\w+)",\s*([\w.]+)\.class(.*)\)$', expr, re.S)
    if m:
        name, cls, rest = m.group(1), m.group(2), m.group(3).strip()
        vals = enum_values(cls)
        if rest.startswith(','):
            rest = rest[1:].strip()
            listed = re.findall(r'%s\.(\w+)' % re.escape(cls.split('.')[-1]), rest)
            if listed and '->' not in rest:
                order = [l.lower() for l in listed]
                return (name, order)
            # predicate filters such as RAIL_SHAPE_STRAIGHT: (s) -> s != RailShape.NORTH_EAST && ...
            excluded = [e.lower() for e in re.findall(r'!= \w+\.(\w+)', rest)]
            if excluded:
                return (name, [v for v in vals if v not in excluded])
        return (name, vals)
    return None


# ---------------------------------------------------------------- property constants (by class)
CLASS_SRC, CLASS_PARENT, CLASS_FIELDS = {}, {}, {}
PROPERTY_FILES = [os.path.join(ROOT, 'state', 'properties', 'BlockStateProperties.java')]
for f in os.listdir(BLOCKDIR):
    if f.endswith('.java'):
        PROPERTY_FILES.append(os.path.join(BLOCKDIR, f))
for path in PROPERTY_FILES:
    src = read(path)
    cls = os.path.basename(path)[:-5]
    CLASS_SRC[cls] = src
    m = re.search(r'class %s(?:<[^>]*>)?\s+extends\s+([\w.]+)' % cls, src)
    CLASS_PARENT[cls] = m.group(1).split('.')[-1] if m else None
    fields = {}
    for fm in re.finditer(r'static final (?:\w+Property(?:<[^>]*>)?) (\w+) = ', src):
        j, depth = fm.end(), 0
        while j < len(src) and not (src[j] == ';' and depth == 0):
            if src[j] in '({':
                depth += 1
            elif src[j] in ')}':
                depth -= 1
            j += 1
        fields[fm.group(1)] = src[fm.end():j].strip()
    CLASS_FIELDS[cls] = fields


def resolve_property(cls, ident, depth=0):
    if depth > 20:
        raise ValueError('loop resolving %s.%s' % (cls, ident))
    am = re.match(r'(\w+)\[(\d+)\]$', ident)  # BrewingStandBlock.HAS_BOTTLE[i] -> HAS_BOTTLE_i
    if am:
        return resolve_property('BlockStateProperties', '%s_%s' % (am.group(1), am.group(2)), depth + 1)
    if '.' in ident:
        c, i = ident.split('.')[-2], ident.split('.')[-1]
        return resolve_property(c, i, depth + 1)
    c = cls
    while c:
        f = CLASS_FIELDS.get(c, {})
        if ident in f:
            expr = f[ident]
            p = parse_property(expr)
            if p:
                return p
            if re.match(r'^[\w.]+$', expr):
                return resolve_property(c, expr, depth + 1)
            raise ValueError('cannot parse property %s.%s = %s' % (c, ident, expr))
        c = CLASS_PARENT.get(c)
    # interfaces / BlockStateProperties
    if ident in CLASS_FIELDS['BlockStateProperties']:
        return resolve_property('BlockStateProperties', ident, depth + 1)
    raise ValueError('unknown property %s in %s' % (ident, cls))


def state_props(cls):
    """(declaring class, property identifier) added by fillStateContainer, walking up the class hierarchy"""
    c = cls
    while c:
        src = CLASS_SRC.get(c)
        if src:
            m = re.search(r'void fillStateContainer\([^)]*\)\s*\{(.*?)\n   \}', src, re.S)
            if m:
                body = m.group(1)
                props = []
                if 'super.fillStateContainer' in body:
                    props += state_props(CLASS_PARENT.get(c))
                for add in re.finditer(r'\.add\(([^;]*)\);', body):
                    props += [(c, x.strip()) for x in split_args(add.group(1))]
                return props
        c = CLASS_PARENT.get(c)
    return []


def default_assignments(cls):
    """setDefaultState(...with(P, V)...) of the nearest class that sets one"""
    c = cls
    while c:
        src = CLASS_SRC.get(c)
        if src:
            m = re.search(r'this\.setDefaultState\(this\.(stateContainer\.getBaseState|getDefaultState)\(\)(.*?)\);\n', src, re.S)
            if m:
                # getDefaultState(): modifies the inherited default
                out = default_assignments(CLASS_PARENT.get(c)) if m.group(1) == 'getDefaultState' else {}
                chain = m.group(2)
                for w in re.finditer(r'\.with\(([\w.]+),\s*', chain):
                    start = w.end()
                    depth, j = 1, start
                    while depth:
                        if chain[j] == '(':
                            depth += 1
                        elif chain[j] == ')':
                            depth -= 1
                        j += 1
                    val = chain[start:j - 1].strip()
                    vm = re.match(r'(?:Boolean|Integer)\.valueOf\((\w+)\)', val)
                    if vm:
                        val = vm.group(1)
                    else:
                        val = val.split('.')[-1].lower()
                    out[(c, w.group(1))] = val
                return out
        c = CLASS_PARENT.get(c)
    return {}


# ---------------------------------------------------------------- materials
MATERIALS = {}
for m in re.finditer(r'public static final Material (\w+) = \(new Material\.Builder\([^)]*\)\)(.*?)\.build\(\);', read(os.path.join(BLOCKDIR, 'material', 'Material.java'))):
    chain = m.group(2)
    MATERIALS[m.group(1)] = {
        'blocksMovement': 'doesNotBlockMovement()' not in chain, 'opaque': 'notOpaque()' not in chain, 'solid': 'notSolid()' not in chain,
        'liquid': 'liquid()' in chain, 'replaceable': 'replaceable()' in chain, 'flammable': 'flammable()' in chain,
        'requiresTool': 'requiresTool()' in chain, 'pushDestroys': 'pushDestroys()' in chain}

# ---------------------------------------------------------------- Blocks.java
blocks_src = read(os.path.join(BLOCKDIR, 'Blocks.java'))
BLOCKS, BY_FIELD = [], {}
for m in re.finditer(r'public static final Block (\w+) = register\("(\w+)", new ([\w.]+)\(', blocks_src):
    field, name, cls = m.group(1), m.group(2), m.group(3).split('.')[-1]
    args = blocks_src[m.end() - 1:match_paren(blocks_src, m.end() - 1) + 1][1:-1]
    pm = re.search(r'Block\.Properties\.(create|from)\(', args)
    props = {'material': 'AIR', 'hardness': 0.0, 'resistance': 0.0, 'sound': 'STONE', 'light': 0, 'slip': 0.6, 'ticks': False,
             'blocksMovement': True, 'noDrops': False, 'variableOpacity': False}
    rest = ''
    if pm:
        start = pm.end() - 1
        end = match_paren(args, start)
        inner = args[start + 1:end]
        if pm.group(1) == 'create':
            props['material'] = inner.split(',')[0].strip().split('.')[-1]
        else:
            src_block = BY_FIELD[inner.strip()]
            props = dict(src_block['props'])
            props['noDrops'] = False
        rest = args[end + 1:]
    for cm in re.finditer(r'\.(\w+)\(([^()]*)\)', rest):
        meth, a = cm.group(1), [x.strip().rstrip('F').rstrip('f') for x in cm.group(2).split(',') if x.strip()]
        if meth == 'hardnessAndResistance':
            props['hardness'] = float(a[0])
            props['resistance'] = max(0.0, float(a[1] if len(a) > 1 else a[0]))
        elif meth == 'zeroHardnessAndResistance':
            props['hardness'] = props['resistance'] = 0.0
        elif meth == 'sound':
            props['sound'] = a[0].split('.')[-1]
        elif meth == 'lightValue':
            props['light'] = int(a[0])
        elif meth == 'slipperiness':
            props['slip'] = float(a[0])
        elif meth == 'tickRandomly':
            props['ticks'] = True
        elif meth == 'doesNotBlockMovement':
            props['blocksMovement'] = False
        elif meth == 'noDrops':
            props['noDrops'] = True
        elif meth == 'variableOpacity':
            props['variableOpacity'] = True
    b = {'field': field, 'name': name, 'cls': cls, 'props': props}
    BLOCKS.append(b)
    BY_FIELD[field] = b

# ---------------------------------------------------------------- states
PROPERTY_TABLE, PROPERTY_INDEX = [], {}
out_blocks = []
state_id = 0
for b in BLOCKS:
    ids = state_props(b['cls'])
    resolved = {}
    for owner, ident in ids:
        name, vals = resolve_property(owner, ident)
        resolved[name] = (ident, vals)
    names = sorted(resolved)
    pidx = []
    for n in names:
        key = (n, tuple(resolved[n][1]))
        if key not in PROPERTY_INDEX:
            PROPERTY_INDEX[key] = len(PROPERTY_TABLE)
            PROPERTY_TABLE.append(key)
        pidx.append(PROPERTY_INDEX[key])
    # default state: base state (first values) overridden by setDefaultState
    defaults = {n: resolved[n][1][0] for n in names}
    for (owner, ident), val in default_assignments(b['cls']).items():
        try:
            pname, vals = resolve_property(owner, ident)
        except ValueError:
            continue
        if pname in defaults and val in vals:
            defaults[pname] = val
    # index of the default state in the cartesian product (last property fastest)
    index, mult = 0, 1
    for n in reversed(names):
        vals = resolved[n][1]
        index += vals.index(defaults[n]) * mult
        mult *= len(vals)
    count = mult
    out_blocks.append((b, pidx, index, count, state_id))
    state_id += count

print('// Generated by tools/gen_blocks.py from the 1.14 Blocks.java / block classes / Material.java. Do not edit.')
print('// %d blocks, %d block states (vanilla global state ids).' % (len(out_blocks), state_id))
print('#define VANILLA_STATE_COUNT %d' % state_id)
print('static const VanillaProperty kVanillaProperties[] = {')
for name, vals in PROPERTY_TABLE:
    print('    {"%s", {%s}},' % (name, ', '.join('"%s"' % v for v in vals)))
print('};')
print('static const VanillaMaterial kVanillaMaterials[] = {')
mat_index = {}
for i, (name, f) in enumerate(MATERIALS.items()):
    mat_index[name] = i
    print('    {"%s", %s, %s, %s, %s, %s, %s, %s, %s},' % (name, *['true' if f[k] else 'false' for k in (
        'blocksMovement', 'opaque', 'solid', 'liquid', 'replaceable', 'flammable', 'requiresTool', 'pushDestroys')]))
print('};')
print('// class = the block class followed by its superclasses ("FlowerBlock BushBlock Block")')
print('static const VanillaBlock kVanillaBlocks[] = {')
for b, pidx, didx, count, base in out_blocks:
    p = b['props']
    chain, c = [], b['cls']
    while c:
        chain.append(c)
        c = CLASS_PARENT.get(c)
    print('    {"%s", "%s", %d, %.2ff, %.2ff, "%s", %d, %.3ff, %s, %s, %s, %s, {%s}, %d, %d, %d},' % (
        b['name'], ' '.join(chain), mat_index[p['material']], p['hardness'], p['resistance'], p['sound'], p['light'], p['slip'],
        'true' if p['ticks'] else 'false', 'true' if p['blocksMovement'] else 'false', 'true' if p['noDrops'] else 'false',
        'true' if p['variableOpacity'] else 'false', ', '.join(str(x) for x in pidx), len(pidx), didx, base))
print('};')
