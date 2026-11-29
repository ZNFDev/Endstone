#!/usr/bin/env python3
"""Mechanical Java -> C++ translation of 1.14 StructurePiece code (used while porting structures).

usage: port_piece.py <File.java> <methodName> <prefix>

Prints the method body translated to the C++ StructurePiece helpers, plus `ST(...)` declarations for every block
state it uses. Block state expressions (Blocks.X.getDefaultState().with(P, V)...) and local BlockState variables are
constant-folded into state strings. Anything it does not understand is left as-is and must be fixed by hand.
"""
import re
import sys

PROP = {
    'FACING': 'facing', 'HORIZONTAL_FACING': 'facing', 'SHAPE': 'shape', 'HALF': 'half', 'OPEN': 'open', 'NORTH': 'north',
    'EAST': 'east', 'SOUTH': 'south', 'WEST': 'west', 'UP': 'up', 'DOWN': 'down', 'ATTACHED': 'attached', 'POWERED': 'powered',
    'TYPE': 'type', 'AXIS': 'axis', 'HINGE': 'hinge', 'FACE': 'face', 'LEVEL': 'level', 'DELAY': 'delay', 'AGE': 'age',
    'WATERLOGGED': 'waterlogged', 'RAIL_SHAPE': 'shape', 'MOISTURE': 'moisture', 'LIT': 'lit', 'TRIGGERED': 'triggered',
    'HANGING': 'hanging', 'ROTATION': 'rotation', 'PART': 'part', 'LAYERS': 'layers', 'PICKLES': 'pickles', 'IN_WALL': 'in_wall',
    'DISARMED': 'disarmed', 'EYE': 'eye',
}


def snake(s):
    return s.lower()


def parse_state(expr, env):
    """Return (name, props) for a constant BlockState expression, or None."""
    expr = expr.strip()
    m = re.match(r'^Blocks\.(\w+)\.getDefaultState\(\)', expr)
    if m:
        name, props, rest = snake(m.group(1)), {}, expr[m.end():]
    else:
        m = re.match(r'^(\w+)', expr)
        if not m or m.group(1) not in env:
            return None
        name, props = env[m.group(1)][0], dict(env[m.group(1)][1])
        rest = expr[m.end():]
    while rest:
        m = re.match(r'^\s*\.with\(\s*(?:\w+\.)?(\w+)\s*,\s*(.+?)\)(?=\s*(\.with|$))', rest)
        if not m:
            return None
        key = PROP.get(m.group(1), m.group(1).lower())
        val = m.group(2).strip()
        vm = re.match(r'^(?:Boolean|Integer)\.valueOf\((\w+)\)$', val)
        if vm:
            val = vm.group(1)
        else:
            vm = re.match(r'^(?:\w+\.)*(\w+)$', val)
            if not vm:
                return None
            val = vm.group(1).lower()
        props[key] = val
        rest = rest[m.end():]
    return name, props


def state_text(name, props):
    return name + ('[' + ','.join('%s=%s' % kv for kv in sorted(props.items())) + ']' if props else '')


def main():
    path, method, prefix = sys.argv[1], sys.argv[2], sys.argv[3]
    src = open(path).read()
    i = src.index(method + '(')
    i = src.index('{', i)
    depth, j = 0, i
    while True:
        if src[j] == '{':
            depth += 1
        elif src[j] == '}':
            depth -= 1
            if depth == 0:
                break
        j += 1
    body = src[i + 1:j]
    env, states = {}, {}

    def sid(name, props):
        t = state_text(name, props)
        if t not in states:
            states[t] = '%s%d' % (prefix, len(states))
        return states[t] + '()'

    out = []
    for line in body.split('\n'):
        s = line
        # local BlockState declarations are folded
        m = re.match(r'^\s*BlockState (\w+) = (.+);\s*$', s)
        if m:
            st = parse_state(m.group(2), env)
            if st:
                env[m.group(1)] = st
                continue
        # replace state expressions (longest first): Blocks.X.getDefaultState()(.with(...))*  and  var.with(...)
        def repl_blocks(mm):
            st = parse_state(mm.group(0), env)
            return sid(*st) if st else mm.group(0)
        s = re.sub(r'Blocks\.\w+\.getDefaultState\(\)(?:\.with\((?:[^()]|\([^()]*\))*\))*', repl_blocks, s)
        for var in sorted(env, key=len, reverse=True):
            s = re.sub(r'\b%s\b(?:\.with\((?:[^()]|\([^()]*\))*\))*' % var, lambda mm: sid(*parse_state(mm.group(0), env)) if parse_state(mm.group(0), env) else mm.group(0), s)
        s = s.replace('this.', '')
        s = re.sub(r'\b(worldIn|p_\d+_1_)\b', 'w', s)
        s = re.sub(r'\b(structureBoundingBoxIn|p_\d+_3_|structurebb|boundingBoxIn)\b', 'bb', s)
        s = re.sub(r'\b(randomIn|rand|p_\d+_2_)\b', 'rand', s)
        s = re.sub(r'\bwidth\b', 'width_', s)
        s = re.sub(r'\bdepth\b', 'depth_', s)
        s = re.sub(r'\bheight\b', 'height_', s)
        s = s.replace('Blocks.AIR.getDefaultState()', 'BlockId::Air')
        out.append(s)
    for t, n in states.items():
        print('ST(%s, "%s");' % (n, t))
    print('// ---- body')
    print('\n'.join(out))


if __name__ == '__main__':
    main()
