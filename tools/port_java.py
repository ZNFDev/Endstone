#!/usr/bin/env python3
"""Mechanical Java -> C++ translation of a whole 1.14 structure-piece file (StrongholdPieces, OceanMonumentPieces...).

usage: port_java.py <XxxPieces.java> <statePrefix> > out.cpp.txt

Output is a starting point, not finished code: it targets the StructurePiece helpers in src/world/gen/Structures.hpp
and must be compiled and fixed up by hand. What it does:
  - drops imports, NBT constructors / readAdditional (save format is not needed)
  - folds constant block states (Blocks.X.getDefaultState().with(...)) into StructState constants
  - maps types (BlockState -> BlockId, MutableBoundingBox -> BoundingBox, Direction -> int (Face), IWorld -> World&, Random ->
    JavaRandom&, List<StructurePiece> -> PieceList&, boolean -> bool) and Direction constants to Face values
  - rewrites class headers / constructors (super(...) -> base initialiser), this.boundingBox -> box, casts, new BlockPos(...)
"""
import re
import sys

PROP = {'FACING': 'facing', 'HORIZONTAL_FACING': 'facing', 'SHAPE': 'shape', 'HALF': 'half', 'OPEN': 'open', 'NORTH': 'north',
        'EAST': 'east', 'SOUTH': 'south', 'WEST': 'west', 'UP': 'up', 'DOWN': 'down', 'ATTACHED': 'attached', 'POWERED': 'powered',
        'TYPE': 'type', 'AXIS': 'axis', 'HINGE': 'hinge', 'FACE': 'face', 'LEVEL': 'level', 'AGE': 'age', 'WATERLOGGED': 'waterlogged',
        'EYE': 'eye', 'LIT': 'lit', 'ROTATION': 'rotation', 'PART': 'part', 'MOISTURE': 'moisture', 'LAYERS': 'layers',
        'SNOWY': 'snowy', 'IN_WALL': 'in_wall', 'HANGING': 'hanging', 'DISTANCE': 'distance', 'PERSISTENT': 'persistent'}
DIRS = {'NORTH': 'FaceNorth', 'SOUTH': 'FaceSouth', 'EAST': 'FaceEast', 'WEST': 'FaceWest', 'UP': 'FaceUp', 'DOWN': 'FaceDown'}


def match_paren(s, i):
    """s[i] == '(' -> index of the matching ')'"""
    depth = 0
    for j in range(i, len(s)):
        if s[j] == '(':
            depth += 1
        elif s[j] == ')':
            depth -= 1
            if depth == 0:
                return j
    return -1


def match_brace(s, i):
    depth = 0
    for j in range(i, len(s)):
        if s[j] == '{':
            depth += 1
        elif s[j] == '}':
            depth -= 1
            if depth == 0:
                return j
    return -1


def drop_methods(src, pred):
    """removes method/constructor definitions whose header line matches pred"""
    out, i = [], 0
    for m in re.finditer(r'^[ \t]*(?:public |protected |private )?(?:static )?[\w<>.,\[\] ]*\([^;{]*\)\s*(?:throws [\w, ]+)?\{', src, re.M):
        pass
    lines = src.split('\n')
    res, skip_to = [], -1
    text = src
    pos = 0
    pattern = re.compile(r'^[ \t]*(?:@\w+\s*)?(?:public |protected |private )?(?:static )?(?:[\w<>.,\[\]]+ )?\w+\((?:[^()]|\([^()]*\))*\)\s*\{', re.M)
    result, last = [], 0
    for m in pattern.finditer(text):
        if m.start() < last:
            continue
        if pred(m.group(0)):
            end = match_brace(text, m.end() - 1)
            result.append(text[last:m.start()])
            last = end + 1
            # eat trailing newline
            if last < len(text) and text[last] == '\n':
                last += 1
    result.append(text[last:])
    return ''.join(result)


def state_of(expr):
    """Blocks.X.getDefaultState()(.with(P.Q, V))* -> 'x[q=v]' or None"""
    m = re.match(r'^Blocks\.(\w+)\.getDefaultState\(\)', expr)
    if not m:
        return None
    name, props, rest = m.group(1).lower(), {}, expr[m.end():]
    while rest:
        mm = re.match(r'^\.with\(\s*(?:\w+\.)?(\w+)\s*,\s*', rest)
        if not mm:
            return None
        start = rest.index('(')
        end = match_paren(rest, start)
        inner = rest[mm.end():end].strip()
        vm = re.match(r'^(?:Boolean|Integer)\.valueOf\((\w+)\)$', inner)
        if vm:
            val = vm.group(1)
        else:
            vm = re.match(r'^(?:\w+\.)*(\w+)$', inner)
            if not vm:
                return None
            val = vm.group(1).lower()
        props[PROP.get(mm.group(1), mm.group(1).lower())] = val
        rest = rest[end + 1:]
    return name + ('[' + ','.join('%s=%s' % kv for kv in sorted(props.items())) + ']' if props else '')


def fold_states(src, prefix):
    states = {}

    def sid(text):
        if text in ('air', 'cave_air', 'void_air'):
            return 'BlockId::Air'
        if text not in states:
            states[text] = '%s%d' % (prefix, len(states))
        return states[text] + '()'

    out, i = [], 0
    while True:
        j = src.find('Blocks.', i)
        if j < 0:
            out.append(src[i:])
            break
        out.append(src[i:j])
        m = re.match(r'Blocks\.\w+\.getDefaultState\(\)', src[j:])
        if not m:
            out.append('Blocks.')
            i = j + 7
            continue
        end = j + m.end()
        while src.startswith('.with(', end):
            end = match_paren(src, end + 5) + 1
        expr = src[j:end]
        st = state_of(expr)
        out.append(sid(st) if st else expr)
        i = end
    return ''.join(out), states


def replace_calls(src, name, fmt):
    """name(args) -> fmt.format(args) with balanced parentheses"""
    out, i = [], 0
    while True:
        j = src.find(name + '(', i)
        if j < 0:
            out.append(src[i:])
            return ''.join(out)
        out.append(src[i:j])
        k = match_paren(src, j + len(name))
        out.append(fmt.format(src[j + len(name) + 1:k]))
        i = k + 1


def postfix_isair(src):
    """EXPR.isAir() -> (EXPR == BlockId::Air) where EXPR ends with a call or identifier"""
    while True:
        j = src.find('.isAir()')
        if j < 0:
            return src
        # walk back over a balanced call chain
        k = j
        if src[k - 1] == ')':
            depth = 0
            k -= 1
            while k >= 0:
                if src[k] == ')':
                    depth += 1
                elif src[k] == '(':
                    depth -= 1
                    if depth == 0:
                        break
                k -= 1
        while k > 0 and (src[k - 1].isalnum() or src[k - 1] in '_.>-'):
            k -= 1
        expr = src[k:j]
        src = src[:k] + '(' + expr + ' == BlockId::Air)' + src[j + len('.isAir()'):]


def main():
    path, prefix = sys.argv[1], sys.argv[2]
    src = open(path).read()
    src = re.sub(r'^(import|package) .*\n', '', src, flags=re.M)
    src = drop_methods(src, lambda h: 'CompoundNBT' in h or 'readAdditional' in h)
    src, states = fold_states(src, prefix)
    src = src.replace('CAVE_AIR', 'BlockId::Air')
    src = re.sub(r'@Nullable\s*', '', src)
    src = re.sub(r'@Override\s*', '', src)
    # classes
    src = re.sub(r'(public |protected |private )?(abstract )?(static )?class (\w+) extends (?:\w+\.)*(\w+) \{',
                 r'class \4 : PUBLIC_INHERIT \5 {\nPUBLIC_SECTION:', src)
    src = re.sub(r'(public |protected |private )?(static )?enum (\w+) \{', r'enum class \3 {', src)
    # constructors: Name(params) { super(IStructurePieceType.X, a...);  ->  Name(params) : Base(a...) {
    def ctor(m):
        return m.group(1) + '(' + m.group(2) + ') : BASE(' + m.group(3) + ') {'
    src = re.sub(r'(?:public |protected |private )(\w+)\(([^()]*)\) \{\s*super\(IStructurePieceType\.\w+(?:, )?([^;]*)\);', ctor, src)
    # modifiers
    src = re.sub(r'\b(public|private|protected) (?=[\w<])', '', src)
    src = re.sub(r'\bfinal ', '', src)
    # types
    src = re.sub(r'\bList<StructurePiece> (\w+)(?=[,)])', r'PieceList& \1', src)
    src = re.sub(r'\bIWorld (\w+)', r'World& \1', src)
    src = re.sub(r'\bIWorldReader (\w+)', r'World& \1', src)
    src = re.sub(r'\bIBlockReader (\w+)', r'World& \1', src)
    src = re.sub(r'\bRandom (\w+)(?=[,)])', r'JavaRandom& \1', src)
    src = re.sub(r'\bMutableBoundingBox (\w+)(?=[,)])', r'const BoundingBox& \1', src)
    src = re.sub(r'\bStructurePiece (\w+)(?=[,)])', r'StructurePiece* \1', src)
    src = re.sub(r'\bBlockState\b', 'BlockId', src)
    src = re.sub(r'\bMutableBoundingBox\b', 'BoundingBox', src)
    src = re.sub(r'\bboolean\b', 'bool', src)
    src = re.sub(r'\bDirection\.(NORTH|SOUTH|EAST|WEST|UP|DOWN)\b', lambda m: DIRS[m.group(1)], src)
    src = re.sub(r'\bcase (NORTH|SOUTH|EAST|WEST|UP|DOWN):', lambda m: 'case %s:' % DIRS[m.group(1)], src)
    src = re.sub(r'\bDirection (\w+)', r'int \1', src)
    src = re.sub(r'(\d)F\b', r'\1f', src)
    src = re.sub(r'(\d)D\b', r'\1', src)
    # members / calls
    src = src.replace('this.boundingBox', 'box').replace('.getBoundingBox()', '->box')
    src = src.replace('this.getCoordBaseMode()', 'coordBaseMode()').replace('this.getComponentType()', 'componentType')
    src = src.replace('this.', '')
    src = src.replace('Math.abs', 'std::abs').replace('Math.min', 'std::min').replace('Math.max', 'std::max')
    src = src.replace('MutableBoundingBox.getComponentToAddBoundingBox(', 'componentBox(').replace('BoundingBox.getComponentToAddBoundingBox(', 'componentBox(')
    src = replace_calls(src, 'new BlockPos', 'BlockPos{{{0}}}')
    src = replace_calls(src, 'new BoundingBox', 'BoundingBox{{{0}}}')
    src = re.sub(r'\.isVecInside\(', '.contains(', src)
    src = re.sub(r'\((?:\w+\.)*(\w+)\)(\w+)', r'static_cast<\1*>(\2)', src)  # casts
    src = re.sub(r'\bnew (?:\w+\.)+(\w+)\(', r'new \1(', src)
    src = re.sub(r'\b(?:\w+Pieces\.)(\w+)\(', r'\1(', src)
    src = re.sub(r'\b\w+Pieces\.', '', src)
    src = re.sub(r'\bnull\b', 'nullptr', src)
    src = postfix_isair(src)
    # Direction / Rotation helpers (see dirs:: in Structures.hpp)
    src = re.sub(r'(\w+)\.getXOffset\(\)', r'kFaceDx[\1]', src)
    src = re.sub(r'(\w+)\.getYOffset\(\)', r'kFaceDy[\1]', src)
    src = re.sub(r'(\w+)\.getZOffset\(\)', r'kFaceDz[\1]', src)
    src = re.sub(r'(\w+)\.rotateYCCW\(\)', r'dirs::rotateYCcw(\1)', src)
    src = re.sub(r'(\w+)\.rotateY\(\)', r'dirs::rotateY(\1)', src)
    src = re.sub(r'(\w+)\.getOpposite\(\)', r'(\1 ^ 1)', src)
    src = re.sub(r'Direction\.byHorizontalIndex\(', 'dirs::byHorizontalIndex(', src)
    src = src.replace('Direction.Plane.HORIZONTAL', 'dirs::kHorizontal')
    src = re.sub(r'(\w+)\.rotate\((\w+)\)', r'dirs::rotate(\1, \2)', src)
    src = re.sub(r'(\w+)\.add\((Rotation::\w+)\)', r'dirs::add(\1, \2)', src)
    src = re.sub(r'Rotation\.(NONE)', 'Rotation::None', src)
    src = re.sub(r'Rotation\.CLOCKWISE_90', 'Rotation::Cw90', src)
    src = re.sub(r'Rotation\.CLOCKWISE_180', 'Rotation::Cw180', src)
    src = re.sub(r'Rotation\.COUNTERCLOCKWISE_90', 'Rotation::Ccw90', src)
    src = re.sub(r'Mirror\.LEFT_RIGHT', 'Mirror::LeftRight', src)
    src = re.sub(r'Mirror\.FRONT_BACK', 'Mirror::FrontBack', src)
    src = re.sub(r'Mirror\.NONE', 'Mirror::None', src)
    src = re.sub(r'\bString\b', 'std::string', src)
    src = re.sub(r'\.getXSize\(\)', '.xSize()', src)
    src = re.sub(r'\.getYSize\(\)', '.ySize()', src)
    src = re.sub(r'\.getZSize\(\)', '.zSize()', src)
    src = src.replace('PUBLIC_INHERIT', 'public').replace('PUBLIC_SECTION', 'public')
    # BASE -> the base class of the enclosing class
    lines, base = src.split('\n'), 'StructurePiece'
    for i, line in enumerate(lines):
        m = re.search(r'class \w+ : public (\w+)', line)
        if m:
            base = m.group(1)
        lines[i] = line.replace(': BASE(', ': %s(' % base)
    src = '\n'.join(lines)
    for t, n in states.items():
        print('const StructState %s("%s");' % (n, t))
    print(src)


if __name__ == '__main__':
    main()
