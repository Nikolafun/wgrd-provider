"""Makes the source for the Epic build of the game: every place in the program gets its number of that build.
python3 tools/epic/translate.py OUTDIR    then build.sh takes the source from there (see build.sh epic)."""
import os, re, sys, glob
here = os.path.dirname(os.path.abspath(__file__)); src = os.path.join(here, '..', '..', 'src'); out = sys.argv[1]; os.makedirs(out, exist_ok=True)
table = {int(a, 16): int(b, 16) for a, b in (l.split() for l in open(os.path.join(here, 'addresses.txt')) if l[0] != '#')}
LIMITS = {0x401000, 0x1880000, 0x1d00000}      # borders of a range, no places
left = {}
def one(m):
    v = int(m[1], 16)
    if v in table: return '0x%x%s' % (table[v], m[2])
    if 0x401000 <= v < 0x218dc58 and v not in LIMITS: left.setdefault(v, name)
    return m[0]
for f in sorted(glob.glob(os.path.join(src, '*'))):
    name = os.path.basename(f); s = open(f, encoding='utf8').read(); s = re.sub(r'\b0x([0-9a-fA-F]{6,7})(u?)\b', one, s)
    if name == 'card.cpp':                     # one place written as four bytes
        old = '0x90, 0xa9, 0x9b, 0x01'; assert s.count(old) == 1; s = s.replace(old, ', '.join('0x%02x' % b for b in table[0x19ba990].to_bytes(4, 'little')))
    open(os.path.join(out, name), 'w', encoding='utf8').write(s)
print('numbers left alone (colours):', {hex(k): v for k, v in left.items()})
