#!/usr/bin/env python3
"""Converts the jigsaw pool registrations of the 1.14 source (village pools, pillager outpost) into JSON.

usage: gen_jigsaw_pools.py <minecraftjava/src/main/java/net/minecraft/world/gen/feature/structure> > src/world/gen/JigsawPools.inc

Parses the Java constructor expressions in the static blocks (JigsawPattern, SingleJigsawPiece, ListJigsawPiece,
FeatureJigsawPiece, EmptyJigsawPiece, RuleStructureProcessor + rule tests, IntegrityProcessor) and writes a C++ raw
string literal holding:
  {"processorLists": [[processor...]...], "patterns": [{"name", "fallback", "projection", "elements": [[piece, weight]...]}...]}
(a single piece's "processors" is an index into processorLists)
"""
import json
import os
import re
import sys

FILES = ['PlainsVillagePools.java', 'DesertVillagePools.java', 'SavannaVillagePools.java', 'TaigaVillagePools.java',
         'SnowyVillagePools.java', 'PillagerOutpostPieces.java']

PROP = {'FACING': 'facing', 'HORIZONTAL_FACING': 'facing', 'SHAPE': 'shape', 'HALF': 'half', 'OPEN': 'open', 'AXIS': 'axis',
        'TYPE': 'type', 'AGE': 'age', 'WATERLOGGED': 'waterlogged', 'LIT': 'lit', 'NORTH': 'north', 'EAST': 'east',
        'SOUTH': 'south', 'WEST': 'west', 'UP': 'up', 'LEVEL': 'level', 'MOISTURE': 'moisture', 'HANGING': 'hanging',
        'PERSISTENT': 'persistent', 'DISTANCE': 'distance', 'SNOWY': 'snowy', 'LAYERS': 'layers', 'ROTATION': 'rotation'}

TOKEN = re.compile(r'\s*(?:(\d+\.?\d*[FDL]?)|("(?:[^"\\]|\\.)*")|([A-Za-z_][\w]*)|(<>|<[\w.<>, ]*>)|(.))')


def tokenize(s):
    out, pos = [], 0
    while pos < len(s):
        m = TOKEN.match(s, pos)
        if not m or m.end() == pos:
            break
        pos = m.end()
        num, string, ident, generic, ch = m.groups()
        if num:
            out.append(('num', float(num.rstrip('FDL'))))
        elif string:
            out.append(('str', json.loads(string)))
        elif ident:
            out.append(('id', ident))
        elif generic:
            continue  # type arguments carry no information here
        elif ch and not ch.isspace():
            out.append(('ch', ch))
    return out


class Parser:
    def __init__(self, toks, env):
        self.t, self.i, self.env = toks, 0, env

    def peek(self, k=0):
        return self.t[self.i + k] if self.i + k < len(self.t) else (None, None)

    def take(self, kind=None, val=None):
        tok = self.peek()
        if (kind and tok[0] != kind) or (val is not None and tok[1] != val):
            raise ValueError('expected %s %s, got %s at %d' % (kind, val, tok, self.i))
        self.i += 1
        return tok

    def args(self):
        self.take('ch', '(')
        out = []
        if self.peek() == ('ch', ')'):
            self.take()
            return out
        while True:
            out.append(self.expr())
            if self.peek() == ('ch', ','):
                self.take()
                continue
            self.take('ch', ')')
            return out

    def expr(self):
        kind, val = self.peek()
        if kind == 'num':
            self.take()
            return val
        if kind == 'str':
            self.take()
            return val
        if kind == 'ch' and val == '-':
            self.take()
            return -self.expr()
        if kind == 'id' and val == 'new':
            self.take()
            name = self.take('id')[1]
            while self.peek() == ('ch', '.'):
                self.take()
                name = self.take('id')[1]
            return self.postfix({'new': name, 'args': self.args()})
        # dotted identifier / method call chain
        parts = [self.take('id')[1]]
        while self.peek() == ('ch', '.') and self.peek(1)[0] == 'id' and self.peek(2) != ('ch', '('):
            self.take()
            parts.append(self.take('id')[1])
        if self.peek() == ('ch', '.') and self.peek(1)[0] == 'id' and self.peek(2) == ('ch', '('):
            self.take()
            method = self.take('id')[1]
            return self.postfix({'call': '.'.join(parts) + '.' + method, 'args': self.args()})
        if len(parts) == 1 and parts[0] in self.env:
            return self.env[parts[0]]
        return {'id': '.'.join(parts)}

    def postfix(self, node):
        while self.peek() == ('ch', '.') and self.peek(1)[0] == 'id' and self.peek(2) == ('ch', '('):
            self.take()
            method = self.take('id')[1]
            node = {'call': method, 'on': node, 'args': self.args()}
        return node


def state_of(node):
    """Blocks.X.getDefaultState()(.with(P, V))* -> 'x[p=v]'"""
    props = {}
    while node.get('call') == 'with':
        key = node['args'][0]['id'].split('.')[-1]
        val = node['args'][1]
        if isinstance(val, dict) and 'call' in val:  # Boolean.valueOf(x) / Integer.valueOf(x)
            val = val['args'][0]
            val = val['id'] if isinstance(val, dict) else (str(int(val)) if isinstance(val, float) else str(val))
        elif isinstance(val, dict):
            val = val['id'].split('.')[-1]
        props.setdefault(PROP.get(key, key.lower()), str(val).lower())
        node = node['on']
    m = re.match(r'Blocks\.(\w+)\.getDefaultState$', node.get('call', ''))
    if not m:
        raise ValueError('not a state: %s' % node)
    name = m.group(1).lower()
    return name + ('[' + ','.join('%s=%s' % kv for kv in sorted(props.items())) + ']' if props else '')


def block_of(node):
    return node['id'].split('.')[-1].lower()


def rule_test(node):
    if 'id' in node and node['id'].endswith('AlwaysTrueRuleTest.INSTANCE'):
        return {'type': 'always'}
    n, a = node['new'], node['args']
    if n == 'RandomBlockMatchRuleTest':
        return {'type': 'random_block', 'block': block_of(a[0]), 'p': a[1]}
    if n == 'BlockMatchRuleTest':
        return {'type': 'block', 'block': block_of(a[0])}
    if n == 'TagMatchRuleTest':
        return {'type': 'tag', 'tag': block_of(a[0])}
    if n == 'BlockStateMatchRuleTest':
        return {'type': 'state', 'state': state_of(a[0])}
    if n == 'RandomBlockStateMatchRuleTest':
        return {'type': 'random_state', 'state': state_of(a[0]), 'p': a[1]}
    raise ValueError('rule test %s' % n)


def processor(node):
    if node['new'] == 'RuleStructureProcessor':
        rules = []
        for r in as_list(node['args'][0]):
            rules.append({'input': rule_test(r['args'][0]), 'location': rule_test(r['args'][1]), 'output': state_of(r['args'][2])})
        return {'type': 'rule', 'rules': rules}
    if node['new'] == 'IntegrityProcessor':
        return {'type': 'integrity', 'value': node['args'][0]}
    raise ValueError('processor %s' % node['new'])


def as_list(node):
    if isinstance(node, list):
        return node
    if node.get('call') == 'ImmutableList.of':
        return node['args']
    raise ValueError('not a list: %s' % node)


def piece(node):
    if 'id' in node and node['id'].endswith('EmptyJigsawPiece.INSTANCE'):
        return {'type': 'empty'}
    n, a = node['new'], node['args']
    if n == 'SingleJigsawPiece':
        procs = [processor(p) for p in as_list(a[1])] if len(a) > 1 else []
        return {'type': 'single', 'location': a[0], 'processors': procs}
    if n == 'ListJigsawPiece':
        return {'type': 'list', 'elements': [piece(p) for p in as_list(a[0])]}
    if n == 'FeatureJigsawPiece':
        return {'type': 'feature', 'feature': a[0]['args'][0]['id'].split('.')[-1]}
    raise ValueError('piece %s' % n)


def pattern(node):
    a = node['args']
    elements = []
    for pair in as_list(a[2]):
        args = pair['args']
        elements.append([piece(args[0]), int(args[1])])
    return {'name': a[0]['args'][0], 'fallback': a[1]['args'][0], 'elements': elements,
            'projection': a[3]['id'].split('.')[-1].lower()}


def main():
    base = sys.argv[1]
    patterns = []
    for f in FILES:
        src = open(os.path.join(base, f)).read()
        body = src[src.index('static {'):]
        env = {}
        for stmt in re.split(r';\s*\n', body):
            stmt = stmt.strip()
            m = re.match(r'(?:static \{\s*)?ImmutableList<StructureProcessor> (\w+) = (.*)$', stmt, re.S)
            if m:
                env[m.group(1)] = Parser(tokenize(m.group(2)), env).expr()
                continue
            m = re.search(r'JigsawManager\.field_214891_a\.register\((.*)\)$', stmt, re.S)
            if m:
                patterns.append(pattern(Parser(tokenize(m.group(1)), env).expr()))
    # processor lists are shared between many pieces: store each once and refer to it by index
    lists, index = [], {}
    def dedupe(pc):
        if pc['type'] == 'single':
            key = json.dumps(pc['processors'], sort_keys=True)
            if key not in index:
                index[key] = len(lists)
                lists.append(pc['processors'])
            pc['processors'] = index[key]
        elif pc['type'] == 'list':
            for e in pc['elements']:
                dedupe(e)
    for pat in patterns:
        for e in pat['elements']:
            dedupe(e[0])
    text = json.dumps({'processorLists': lists, 'patterns': patterns}, separators=(',', ':'))
    print('// Generated by tools/gen_jigsaw_pools.py from the 1.14 *VillagePools / PillagerOutpostPieces sources.')
    # MSVC limits string literals; split into chunks that are concatenated
    chunks = [text[i:i + 12000] for i in range(0, len(text), 12000)]
    print('static const char* const kJigsawPoolsJson[] = {')
    for c in chunks:
        print('    R"JSON(%s)JSON",' % c)
    print('};')


if __name__ == '__main__':
    main()
