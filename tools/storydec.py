#!/usr/bin/env python3
"""Folds the original's story scripts (one unoptimised MSVC function per module, one
segment per story) into C++ for the port.

  storydec.py ASM NAMES.csv ID [ID...]      prints script_ID for each story
  storydec.py --calls ASM NAMES.csv ID...   the helpers they call, with counts

ASM is the output of ig2dis.py over 0x5e0800..0x641e30. Every value a script computes is
kept: registers and one-use temporaries are folded into the expression that uses them,
only where nothing in between could change them. A jump that fits no if, else or loop is
left as a goto.
"""
import collections, csv, re, struct, sys

M32 = 0xffffffff
def s32(x):
    x &= M32
    return x - (1 << 32) if x & 0x80000000 else x

# ---- expressions: tuples ('c',n) ('v',name) ('m',type,addr) ('+',(..),c) ('*',e,k) ...
def C(n): return ('c', s32(n))
def isc(e): return e[0] == 'c'
def add(a, b):
    ts, c = [], 0
    for e in (a, b):
        if isc(e): c += e[1]
        elif e[0] == '+': ts += list(e[1]); c += e[2]
        else: ts.append(e)
    # like terms: x*k1 + x*k2
    co = collections.OrderedDict()
    for t in ts:
        base, k = (t[1], t[2]) if t[0] == '*' else (t, 1)
        co[base] = co.get(base, 0) + k
    ts = [mul(b, k) for b, k in co.items() if k != 0]
    c = s32(c)
    if not ts: return C(c)
    if len(ts) == 1 and c == 0: return ts[0]
    return ('+', tuple(ts), c)
def mul(a, k):
    if isc(a): return C(a[1] * k)
    if k == 1: return a
    if a[0] == '*': return ('*', a[1], a[2] * k)
    if a[0] == '+':
        r = C(a[2] * k)
        for t in a[1]: r = add(r, mul(t, k))
        return r
    return ('*', a, k)
def neg(a): return mul(a, -1)
def walk(e):
    yield e
    for x in e[1:]:
        if isinstance(x, tuple):
            if x and isinstance(x[0], str): yield from walk(x)
            else:
                for y in x:
                    if isinstance(y, tuple): yield from walk(y)
def subst(e, f):
    r = f(e)
    if r is not None: return r
    if e[0] == '+':
        out = C(e[2])
        for t in e[1]: out = add(out, subst(t, f))
        return out
    if e[0] == '*': return mul(subst(e[1], f), e[2])
    out = []
    for x in e:
        if isinstance(x, tuple):
            if x and isinstance(x[0], str): out.append(subst(x, f))
            else: out.append(tuple(subst(y, f) if isinstance(y, tuple) else y for y in x))
        else: out.append(x)
    return tuple(out)
NEG = {'==': '!=', '!=': '==', '<': '>=', '>=': '<', '>': '<=', '<=': '>', 'u<': 'u>=', 'u>=': 'u<', 'u>': 'u<=', 'u<=': 'u>'}
def isbool(e): return e[0] in ('cmp', '&&', '||', '!') or (e[0] == 'call' and e[1] in BOOLS)
def notc(e):
    if e[0] == 'cmp':
        if e[4:] == ('f',): return ('!', e)
        return ('cmp', NEG[e[1]], e[2], e[3])
    if e[0] == '!': return e[1]
    if e[0] == '&&': return ('||', notc(e[1]), notc(e[2]))
    if e[0] == '||': return ('&&', notc(e[1]), notc(e[2]))
    if isc(e): return C(0 if e[1] else 1)
    return ('!', e)
def cmpe(op, a, b):
    if isc(a) and isc(b) and op[0] != 'u':
        x, y = a[1], b[1]
        return C(int({'==': x == y, '!=': x != y, '<': x < y, '>': x > y, '<=': x <= y, '>=': x >= y}[op]))
    if isc(b) and b[1] == 0 and op in ('==', '!='):
        x = a
        if x[0] in ('lo8',): x = x[1]
        if isbool(x): return x if op == '!=' else notc(x)
    return ('cmp', op, a, b)

BOOLS = set('''Story_IsRunning Story_JustStarted Story_IsSpecialEvent Planet_HasInfoTag StorySet_Contains StorySet_GetFlag
Story_GroundBattleEnded_At Story_GroundBattleStarted_At Story_SpaceBattleEnded_StoryFleet Story_SpaceBattleStarted_StoryFleet
Story_SpaceBattleWon_StoryFleet Story_SpaceBattleStarted_Fleet Story_SpaceBattleEnded_Fleet Story_FleetArrivedAtPlanet
Story_SpaceBattleLostBy Story_SpaceBattleStarted_Empire'''.split())
FTOL, THROW = 0x661cf4, 0x664ef0
REG8 = {'al': 'eax', 'cl': 'ecx', 'dl': 'edx', 'bl': 'ebx', 'ah': None}
REG32 = ('eax', 'ecx', 'edx', 'ebx', 'esi', 'edi')
REG16 = {'ax': 'eax', 'cx': 'ecx', 'dx': 'edx'}
STR = {'StringDestructor', 'StringConstructor', 'StringAssign', 'StringCopy', 'String_AppendCStr', 'String_AppendString',
       'StringConcatenate', 'AppendString', 'String_FromCStr', 'StrTab_GetString'}

def voff(n): return (int(n[1:]) + 1) * 4 if n[0] == 'p' else -int(n[1:], 16)

class Dec:
    def __init__(self, lines, names, consts):
        self.lines, self.names, self.consts = lines, names, consts
        self.items, self.n, self.warn = [], 0, []
        self.types = collections.defaultdict(set)
        self.arr, self.taken = {}, set()

    def new(self, p='r'):
        self.n += 1
        return f'{p}{self.n}'

    # ---- operands
    def scan(self):
        direct_l, direct_s = set(), set()
        for a, op, args, _ in self.lines:
            for m in re.finditer(r'\[([^\]]*)\]', args):
                t = m.group(1)
                if not t.startswith('ebp'): continue
                off = re.search(r'([+-]0x[0-9a-f]+)$', t)
                off = int(off.group(1), 16) if off else 0
                if re.match(r'ebp\+e', t): self.arr[off] = 1
                elif op == 'lea': self.taken.add(off)
                elif op == 'mov' and args.startswith(('[', 'dword [', 'byte [', 'word [')) : direct_s.add(off)
                else: direct_l.add(off)
        for b in list(self.arr):   # its extent: the initialisers after it
            n = 1
            while b + 4 * n in direct_s and b + 4 * n not in direct_l and b + 4 * n not in self.arr and b + 4 * n < -4: n += 1
            self.arr[b] = n
    def addr(self, t):
        """an address expression, or ('L',off) / ('LA',off,index)"""
        t = re.sub(r'\b(fs|es|ds):', '', t)
        parts = re.findall(r'([+-]?)([^+-]+)', t)
        e, off, bp = C(0), 0, False
        for sg, p in parts:
            if p == 'ebp': bp = True; continue
            m = re.fullmatch(r'(e..)\*(\d+)', p)
            if m: x = mul(self.reg(m.group(1)), int(m.group(2)))
            elif re.fullmatch(r'e..', p):
                x = self.reg(p)
            else: x = C(int(p, 16) * (-1 if sg == '-' else 1))
            e = add(e, x)
        if bp:
            if isc(e): return ('L', e[1])
            if e[0] == '+': return ('LA', e[2], ('+', e[1], 0) if len(e[1]) > 1 else e[1][0])
            return ('LA', 0, e)
        return e
    def reg(self, r):
        v = self.r.get(r)
        if v is None:
            self.warn.append(f'{self.a:X} reads {r}, unknown'); return ('v', f'UNKNOWN_{r}')
        return v
    def lname(self, off, kind):
        for b, n in self.arr.items():
            if b <= off < b + 4 * n: return ('ael', f'a{-b:x}', C((off - b) // 4))
        self.types[off].add(kind)
        return ('v', f'p{off // 4 - 1}' if off > 0 else f'v{-off:x}')
    def load(self, t, kind):
        a = self.addr(t)
        if a[0] == 'L':
            if a[1] == 0 and False: pass
            if a[1] in self.strs and kind == 'i32': return ('cstr', self.strs[a[1]])
            return self.lname(a[1], kind)
        if a[0] == 'LA':
            idx = a[2]
            if a[1] in self.arr and idx[0] == '*' and idx[2] % 4 == 0: return ('ael', f'a{-a[1]:x}', mul(idx[1], idx[2] // 4))
            self.warn.append(f'{self.a:X} indexes a local oddly'); return ('v', 'UNKNOWN_local')
        if a[0] == 'strobj': return ('cstr', a[1])
        if a[0] == 'laddr': return self.lname(a[1], kind)
        return ('m', kind, a)
    def operand(self, t, size=None):
        t = t.strip()
        m = re.fullmatch(r'(?:(dword|byte|word|qword|tword) )?\[(.*)\]', t)
        if m:
            s = m.group(1) or size
            return self.load(m.group(2), {'dword': 'i32', 'byte': 'u8', 'word': 'i16', 'qword': 'f64'}[s])
        if t in REG8:
            if t == 'ah': return ('ah',)
            v = self.reg(REG8[t]); return v if isbool(v) or v[0] == 'c' or self.narrow(v) else ('lo8', v)
        if t in REG16: return ('lo16', self.reg(REG16[t]))
        if t == 'esp': return ('esp',)
        if re.fullmatch(r'e..', t): return self.reg(t)
        t = re.sub(r'^(dword|byte|word) ', '', t)
        return C(int(t, 16))
    def narrow(self, v): return (v[0] == 'm' and v[1] == 'u8') or (v[0] == 'v' and v[1][0] in 'vp' and self.types[voff(v[1])] == {'u8'})

    # ---- state
    def emit(self, *s): self.items.append([self.a, *s])
    def reads(self, e):
        """what an expression depends on: 'mem' and variable names"""
        out = set()
        for x in walk(e):
            if x[0] in ('m',): out.add('mem')
            elif x[0] in ('v', 'ael'): out.add(x[1])
            elif x[0] == 'cstr': out.add(x[1])
        return out
    def spill(self, what):
        """values held in registers and on the stack that a write to `what` would change"""
        def f(v):
            if isinstance(v, tuple) and v[0] not in ('c', 'esp') and self.reads(v) & what:
                key = v
                if key not in done:
                    n = self.new('t'); self.emit('set', ('v', n), v); done[key] = ('v', n)
                return done[key]
            return v
        done = {}
        for k in list(self.r): 
            if self.r[k] is not None: self.r[k] = f(self.r[k])
        self.st = [f(v) for v in self.st]
        self.fp = [f(v) for v in self.fp]
    def store(self, dst, val):
        d = dst
        if val[0] == 'strobj' or val[0] == 'cstr' or val[0] == 'laddr':
            if d[0] == 'v': self.alias[d[1]] = val; return
        if d[0] == 'v': self.alias.pop(d[1], None)
        w = {d[1]} if d[0] in ('v', 'ael') else {'mem'}
        keep = {k: v for k, v in self.r.items() if v == val}
        for k in keep: self.r[k] = None
        self.spill(w)
        self.emit('set', d, val)
        for k in keep: self.r[k] = d if d[0] != 'm' or d[1] == 'i32' else val if not (self.reads(val) & w) else d
    def val(self, e):
        if e[0] == 'v' and e[1] in self.alias: return self.alias[e[1]]
        return e

    def premod(self):
        L, i = self.lines, 0
        while i + 4 < len(L):
            if L[i][1] == 'and' and L[i + 1][1] == 'jns' and L[i + 2][1] == 'dec' and L[i + 3][1] == 'or' and L[i + 4][1] == 'inc':
                r, k = L[i][2].split(','); k = int(k, 16) & 0x7fffffff
                L[i] = (L[i][0], 'smod', f'{r},{k + 1:#x}', ''); del L[i + 1:i + 5]
            i += 1
        self.index = {l[0]: i for i, l in enumerate(L)}
    def run(self):
        self.premod()
        self.seh = any('fs' in l[2] for l in self.lines[:8])
        self.scan()
        self.r, self.st, self.fp, self.alias, self.strs = {}, [], [], {}, {}
        self.flags = None
        if self.func: self.r = {'ecx': ('v', 'p0')}
        self.epi = {}
        if self.func:    # addresses from which only the epilogue follows
            for i in range(len(self.lines) - 1, -1, -1):
                a, op, args, _ = self.lines[i]
                self.epi[a] = op in ('ret', 'leave') or (op == 'pop' or op == 'mov' and args.startswith(('esp', 'fs', 'dword [fs', '[fs', 'ecx,[ebp-0xc]', 'eax,[ebp-0xc]')) or op == 'add' and args.startswith('esp')) and i + 1 < len(self.lines) and self.epi[self.lines[i + 1][0]]
        targets = set()
        for a, op, args, _ in self.lines:
            if op[0] == 'j' and args.startswith('0x'): targets.add(int(args.split()[0], 16))
        self.targets = targets
        saved, dead = {}, False
        prev_end = None
        for a, op, args, cm in self.lines:
            self.a = a
            if a in targets:
                if not dead: self.keep_ret(a)
                st = saved.get(a, (self.st, self.fp) if not dead else ([], []))
                self.st, self.fp = list(st[0]), list(st[1])
                self.r = {}; dead = False
                self.emit('label', a)
            if dead: continue
            if op[0] == 'j':
                if op != 'jmp':
                    c = self.cond(op)
                    self.flush()
                    t = int(args.split()[0], 16); saved.setdefault(t, (list(self.st), list(self.fp)))
                    if isc(c):
                        if c[1]: self.emit('j', t); dead = True
                    else: self.emit('cj', c, t)
                    continue
                self.flush()
                if args.startswith('0x'):
                    t = int(args.split()[0], 16); self.keep_ret(t); saved.setdefault(t, (list(self.st), list(self.fp))); self.emit('j', t)
                else:
                    self.warn.append(f'{a:X} jmp {args} (a switch)'); self.emit('raw', f'SWITCH({args})')
                dead = True; continue
            if op == 'ret':
                if self.func and self.fp: self.emit('retv', self.fp.pop())
                elif self.func and self.retv: self.emit('retv', ('v', 'ret'))
                elif self.func and self.r.get('eax') is not None: self.emit('retv', self.r['eax'])
                else: self.emit('ret')
                dead = True; continue
            try: self.step(op, args, cm)
            except Exception as ex:
                raise RuntimeError(f'{a:X} {op} {args}: {ex!r}') from ex
        return self

    retv = False
    def keep_ret(self, t):
        if self.func and self.epi.get(t) and self.r.get('eax') is not None: self.retv = True; self.emit('set', ('v', 'ret'), self.r['eax'])
    def flush(self):
        pass

    def cond(self, op):
        f = self.flags
        if f is None: self.warn.append(f'{self.a:X} {op} without flags'); return ('v', 'UNKNOWN_flags')
        k, a, b = f
        if k == 'fpu':   # test ah,mask after fcomp
            x, y = b
            lt, eq = ('cmp', '<', x, y, 'f'), ('cmp', '==', x, y, 'f')
            le = ('cmp', '<=', x, y, 'f')
            e = {1: lt, 0x40: eq, 0x41: le}[a]
            return e if op == 'jnz' else notc(e)
        o = {'jz': '==', 'jnz': '!=', 'jl': '<', 'jnl': '>=', 'jg': '>', 'jng': '<=', 'ja': 'u>', 'jna': 'u<=', 'jc': 'u<', 'jnc': 'u>=', 'js': '<', 'jns': '>='}[op]
        if k == 'test':
            if a == b: return cmpe(o, a, C(0))
            return cmpe(o, ('&', a, b), C(0))
        if k == 'cmp': return cmpe(o, a, b)
        return cmpe(o, a, C(0))

    def setreg(self, r, v):
        self.r[r] = v

    def step(self, op, args, cm):
        r = self.r
        ar = [x.strip() for x in re.split(r',(?![^\[]*\])', args)] if args else []
        if self.func and (op == 'push' and ar[0] in ('ebp', 'esi', 'edi', 'ebx') or op == 'pop' or op == 'sub' and ar[0] == 'esp' and self.index[self.a] < 9 and not self.items): return
        if op == 'mov':
            d, s = ar
            if d in ('ebp', 'esp') or d.startswith('fs') or 'fs:' in args: return
            if d.startswith('['): pass
            m = re.fullmatch(r'(?:(dword|byte|word) )?\[(.*)\]', d)
            if m:
                size = m.group(1) or ('byte' if s in REG8 else 'word' if s in REG16 else 'dword')
                if m.group(2) == 'ebp-0x4' and (not self.func or self.seh): return            # the exception state
                if s == 'esp':
                    return
                v = self.val(self.operand(s, size))
                kind = {'dword': 'i32', 'byte': 'u8', 'word': 'i16'}[size]
                if v[0] == 'lo8' or v[0] == 'lo16': v = v[1] if kind != 'i32' else v
                self.store(self.load(m.group(2), kind), v)
                return
            if d in REG8:
                v = self.val(self.operand(s, 'byte'))
                was = r.get(REG8[d])
                r[REG8[d]] = v if was == C(0) or isbool(v) else ('lo8', v[1] if v[0] == 'lo8' else v)
                return
            if d in REG16:
                v = self.val(self.operand(s, 'word')); r[REG16[d]] = ('lo16', v); return
            if s == 'esp': r[d] = ('esp',); return
            v = self.val(self.operand(s, 'dword'))
            if v[0] == 'v' and v[1][0] in 'vp' and self.types[voff(v[1])] >= {'u8'} and 'u8' in self.types[voff(v[1])]:
                self.types[voff(v[1])].discard('i32'); v = ('lo8', v)
            self.setreg(d, v); return
        if op == 'lea':
            m = re.fullmatch(r'\[(.*)\]', ar[1]); a = self.addr(m.group(1))
            if a[0] == 'L': a = ('strobj', self.strs[a[1]]) if a[1] in self.strs else ('laddr', a[1])
            r[ar[0]] = a; return
        if op == 'push':
            if ar[0] in r and r[ar[0]] is None or ar[0] == 'ecx' and 'ecx' not in r: self.st.append(('junk',)); return
            v = self.val(self.operand(ar[0], 'dword')); self.st.append(v); return
        if op == 'pop': r[ar[0]] = self.st.pop() if self.st else None; return
        if op in ('add', 'sub') and ar[0] == 'esp':
            n = int(re.sub(r'^\w+ (?=0x)', '', ar[1]), 16) // 4
            if op == 'add':
                for _ in range(n): self.st and self.st.pop()
            else: self.st += [('junk',)] * n
            return
        if op == 'xor' and ar[0] == ar[1]: r[ar[0]] = C(0); return
        if op == 'or' and ar[0] in REG32 and ar[1].endswith('0xffffffffffffffff'): r[ar[0]] = C(-1); return
        if op in ('rep', 'stosb') : self.emit('raw', f'COPY({op} {args}: to {self.show(r.get("edi"))} from {self.show(r.get("esi"))}, n {self.show(r.get("ecx"))});'); return
        if op == 'smod': k = int(ar[1], 16); r[ar[0]] = ('%', r[ar[0]], C(k)); return
        if op == 'cdq': r['edx'] = ('sign', r['eax']); return
        if op == 'movsx' or op == 'movzx':
            v = self.operand(ar[1], 'word')
            if v[0] == 'm' and v[1] == 'u8' and op == 'movsx': v = ('m', 'i8', v[2])
            r[ar[0]] = v[1] if v[0] in ('lo16',) else v; return
        if op == 'cwde': return
        if op == 'imul':
            a = self.val(self.operand(ar[1], 'dword')) if len(ar) > 1 else None
            if len(ar) == 3: r[ar[0]] = mul(a, int(ar[2], 16) if len(ar[2]) < 11 else s32(int(ar[2], 16)))
            else:
                x = r[ar[0]]; r[ar[0]] = mul(x, a[1]) if isc(a) else mul(a, x[1]) if isc(x) else ('mul', x, a)
            self.flags = None; return
        if op == 'idiv':
            b = self.val(self.operand(ar[0], 'dword')); a = r['eax']
            r['eax'], r['edx'] = ('/', a, b), ('%', a, b); return
        if op == 'neg':
            a = r[ar[0]]; r[ar[0]] = neg(a); self.flags = ('neg', a, None); return
        if op == 'sbb':
            if ar[0] == ar[1]:
                f = self.flags
                if f[0] == 'neg': r[ar[0]] = ('mask', cmpe('!=', f[1], C(0)))
                elif f[0] == 'cmp': r[ar[0]] = ('mask', ('cmp', 'u<', f[1], f[2]))
                else: raise ValueError('sbb')
                return
            raise ValueError('sbb')
        if op in ('add', 'sub', 'and', 'or', 'shl', 'sar', 'shr', 'inc', 'dec', 'xor'):
            m = re.fullmatch(r'(?:(dword|byte|word) )?\[(.*)\]', ar[0])
            size = 'byte' if ar[0] in REG8 or (len(ar) > 1 and ar[1] in REG8) else None
            if m: size = m.group(1) or size or 'dword'
            a = self.val(self.operand(ar[0], size or 'dword'))
            b = self.val(self.operand(ar[1], size or 'dword')) if len(ar) > 1 else C(1)
            if op in ('or', 'and') and size == 'byte' and isc(b): b = C(b[1] & 0xff)
            full = r.get(REG8[ar[0]]) if ar[0] in REG8 and ar[0][1] == 'l' and op in ('or', 'and') and isc(b) else None
            if full and full[0] != 'lo8' and not self.narrow(full):       # the low byte of a whole value: the rest stays
                r[REG8[ar[0]]] = v = self.alu(op, full, C(b[1] | -256) if op == 'and' else b)
                self.flags = ('res', ('lo8', v), None); return
            v = self.alu(op, a, b)
            self.flags = ('res', v, None)
            if m: self.store(self.load(m.group(2), {'dword': 'i32', 'byte': 'u8', 'word': 'i16'}[size]), v); self.flags = ('res', v, None)
            elif ar[0] in REG8: r[REG8[ar[0]]] = ('lo8', v)
            else: r[ar[0]] = v
            return
        if op == 'cmp' or op == 'test':
            size = 'byte' if ar[0] in REG8 or ar[1] in REG8 else 'word' if ar[0] in REG16 or ar[1] in REG16 else 'dword'
            if ar[0] == 'ah':
                self.flags = ('fpu', int(re.sub(r'^\w+ ', '', ar[1]), 16), self.fcmp); return
            a, b = (self.val(self.operand(x, size)) for x in ar)
            self.flags = (op, a, b); return
        if op.startswith('set'):
            o = {'setl': 'jl', 'setng': 'jng', 'setz': 'jz', 'setnz': 'jnz', 'setg': 'jg', 'setnl': 'jnl'}[op]
            r[REG8[ar[0]]] = self.cond(o); return
        # ---- x87
        if op in ('fld', 'fild'):
            if op == 'fild': v = ('i2d', self.val(self.operand(ar[0], 'dword')))
            else: v = self.fmem(ar[0])
            self.fp.append(v); return
        if op in ('fstp', 'fst'):
            v = self.fp[-1]
            if op == 'fstp': self.fp.pop()
            m = re.fullmatch(r'(dword|qword) \[(.*)\]', ar[0])
            if m.group(2) == 'esp':
                if m.group(1) == 'qword': self.st[-1], self.st[-2] = ('f64lo', v), ('junk',)
                else: self.st[-1] = ('f32', v)
                return
            k = 'f32' if m.group(1) == 'dword' else 'f64'
            self.store(self.load(m.group(2), k), v); return
        if args == 'st0,st0' and op == 'fadd': a = self.fp.pop(); self.fp.append(('f+', a, a)); return
        if op in ('fadd', 'fsub', 'fmul', 'fdiv', 'fsubr', 'fdivr'):
            v = self.fmem(ar[0]); a = self.fp.pop()
            if op[-1] == 'r' and op != 'fadd': a, v = v, a
            self.fp.append(('f' + {'a': '+', 's': '-', 'm': '*', 'd': '/'}[op[1]], a, v)); return
        if op in ('faddp', 'fmulp', 'fsubp', 'fdivp', 'fdivrp', 'fsubrp'):
            b = self.fp.pop(); a = self.fp.pop()
            if op.endswith('rp'): a, b = b, a
            self.fp.append(('f' + {'a': '+', 's': '-', 'm': '*', 'd': '/'}[op[1]], a, b)); return
        if op == 'fchs': self.fp.append(('fneg', self.fp.pop())); return
        if op == 'fcomp': b = self.fmem(ar[0]); a = self.fp.pop(); self.fcmp = (a, b); return
        if op == 'fcompp': a = self.fp.pop(); b = self.fp.pop(); self.fcmp = (a, b); return
        if op == 'fnstsw': return
        if op == 'call': self.call(args, cm); return
        if op == 'int3': return
        self.warn.append(f'{self.a:X} {op} {args}'); self.emit('raw', f'ASM("{op} {args}")')

    def fmem(self, t):
        m = re.fullmatch(r'(dword|qword) \[(.*)\]', t)
        k = 'f32' if m.group(1) == 'dword' else 'f64'
        v = self.val(self.load(m.group(2), k))
        if v[0] == 'm' and isc(v[2]) and 0x67e000 <= v[2][1] < 0x694000 and EXE:
            import ig2dis
            return ('fc', struct.unpack('<f' if k == 'f32' else '<d', ig2dis.read(EXE[0], v[2][1], 4 if k == 'f32' else 8))[0], k)
        return v

    def show(self, e): return repr(e)
    def alu(self, op, a, b):
        if op == 'add':
            if a[0] == 'pickm' and isc(b): return ('?', a[1], C(a[2] + b[1]), b)
            return add(a, b)
        if op == 'inc': return add(a, C(1))
        if op == 'dec': return add(a, C(-1))
        if op == 'sub':
            if b == ('sign', a): return ('halfadj', a)
            return add(a, neg(b))
        if op == 'shl': return mul(a, 1 << b[1])
        if op == 'sar' and a[0] == 'halfadj': return ('/', a[1], C(2))
        if op == 'and' and a[0] == 'mask' and isc(b): return ('pickm', a[1], b[1])
        if op == 'and' and b == C(0xff):
            if a[0] == 'lo8': return a[1] if self.narrow(a[1]) or isbool(a[1]) or a[1][0] == 'call' or a[1][0] == 'v' else ('&', a[1], b)
            if self.narrow(a) or isbool(a) or a[0] == 'c': return a
            if a[0] == 'v': return ('lo8', a)
        if op == 'and' and b == C(0xffff) and a[0] == 'lo16': return ('&', a[1], b)
        if op == 'and': return ('&', a, b)
        if op == 'or': return C(-1) if b == C(-1) else ('|', a, b)
        if op == 'xor': return ('^', a, b)
        if op == 'sar': return ('>>', a, b)
        if op == 'shr': return ('u>>', a, b)
        raise ValueError(op)

    # ---- calls
    def call(self, args, cm):
        if not args.startswith('0x'):
            self.warn.append(f'{self.a:X} call {args}'); self.emit('raw', f'CALL({args})'); self.r = {}; return
        t = int(args.split()[0], 16); name = self.names.get(t, f'f_{t:x}')
        r = self.r
        if t == FTOL:
            v = self.fp.pop(); keep = ('ftol', v); r['eax'] = keep
            return
        if t == THROW: self.emit('raw', 'throw StoryCheckFailed("check");'); return
        if t in (0x661a34, 0x661ba4, 0x661af4, 0x664314):   # (double) -> st0
            v = self.st[-1]; self.fp.append(('fcall', name, v[1] if v[0] == 'f64lo' else v)); return
        this = r.get('ecx')
        if name in STR:
            return self.string_call(name, this)
        na = self.nargs(self.a)
        a = list(reversed(self.st[-na:])) if na else []
        if len(a) < na: self.warn.append(f'{self.a:X} {name}: {na} args, {len(a)} on the stack')
        # doubles take two slots
        aa, i = [], 0
        while i < len(a):
            if a[i][0] == 'f64lo': aa.append(a[i][1]); i += 2
            else: aa.append(a[i]); i += 1
        if name in ('Multiplayer_Sprintf', 'sprintf'):
            d = aa[0]; st = d[1] if d[0] == 'strobj' else f's{-d[1]:x}'
            if d[0] == 'laddr': self.strs[d[1]] = st
            for x in ('eax', 'ecx', 'edx'): r[x] = None
            self.emit('set', ('s', st), ('fmt', aa[1], tuple(aa[2:]))); return
        base = len(self.st) - na
        popped = self.st[base:]; self.st = self.st[:base]
        if name in SIG: popped = []       # a method: it takes its own arguments off
        this_arg = ()
        for x in ('eax', 'ecx', 'edx'): r[x] = None
        self.spill({'mem'} | {x[1] and f'v{-x[1]:x}' for x in aa if x[0] == 'laddr'})
        self.st += popped
        e = ('call', name, tuple(aa))
        if name in THIS: e = ('call', name, (this,) + tuple(aa))
        if name in ('Mission_Log', 'GameLog', 'LogCheckError', 'LogError') and t != THROW: r['eax'] = ('v', 'UNKNOWN_log'); return
        n = self.new(); self.emit('set', ('v', n), e)
        r['eax'] = ('v', n)
        self.last = n
        # a floating result: the next x87 instruction takes it off the stack
        i = self.index[self.a] + 1
        while i < len(self.lines) and self.lines[i][1] in ('add', 'push', 'lea') : i += 1
        if name in FLOATS or not self.fp and self.lines[i][1] in ('fstp', 'fmul', 'fadd', 'fsub', 'fdiv', 'fcomp', 'fdivr', 'fsubr'):
            self.fp.append(('v', n)); self.fvars.add(n)
    fvars = set(); func = False

    def nargs(self, a):
        """the arguments a call takes: the caller's add esp after it, as shared with the
        ones after (looked up in SIG first)"""
        i = self.index[a]
        t = int(self.lines[i][2].split()[0], 16); name = self.names.get(t, '')
        if name in SIG: return SIG[name]
        for a2, op, args, _ in self.lines[i + 1:i + 3]:
            if op == 'add' and args.startswith('esp'): return int(args.split(',')[1].split()[-1], 16) // 4
        return 0

    def string_call(self, name, this):
        r = self.r
        def text(e):
            if e[0] in ('cstr', 'strobj'): return ('cstr', e[1])
            if e[0] == 'laddr': return ('cstr', self.strs[e[1]]) if e[1] in self.strs else ('cbuf', e[1])
            return ('text', e)
        def dest(e):
            if e[0] == 'laddr':
                s = f's{-e[1]:x}'; self.strs[e[1]] = s; return s
            if e[0] == 'strobj': return e[1]
            return None
        if name == 'StringDestructor': r['eax'] = r['ecx'] = r['edx'] = None; return
        if name == 'StrTab_GetString':
            d, tab, sid = self.st[-1], self.st[-2], self.st[-3]
            s = dest(d); v = ('call', name, (tab, sid)); pops = 0
        elif name in ('AppendString', 'StringConcatenate'):        # operator+(destination, a, b)
            d, a, b = self.st[-1], self.st[-2], self.st[-3]
            v = ('s+', text(a), text(b)); s = None if d == ('esp',) else dest(d)
        elif name == 'StringConstructor': s = dest(this); v = ('empty',)
        else:
            src = self.st.pop(); v = ('itoa', src) if name == 'StringAssign' else text(src)
            if this == ('esp',):       # a string passed by value: the slot made for it
                self.st[-1] = v; r['eax'] = r['ecx'] = r['edx'] = None; return
            s = dest(this)
            if name in ('String_AppendCStr', 'String_AppendString') and s: v = ('s+', ('cstr', s), v)    # String_Append
        if s is None and self.st and self.st[-1] == ('esp',):    # built in the callee's slot
            self.st[-4] = v; r['eax'] = r['ecx'] = r['edx'] = None; return
        if s is None:
            self.warn.append(f'{self.a:X} {name}: destination {this}'); s = 'UNKNOWN_string'
        for x in ('eax', 'ecx', 'edx'): r[x] = None
        self.spill({'mem', s} if name == 'StrTab_GetString' else {s})
        self.emit('set', ('s', s), v)
        r['eax'] = ('strobj', s)

THIS = {'f_641ce0', 'RandomPick_Offer', 'StorySet_Contains', 'StorySet_GetFlag', 'GetPlanetObjectStatus', 'SetPlanetObjectFlag', 'ClearUnitScriptFlag', 'SendMissionSignal_Story'}
FLOATS = {'GetEmpireMoney'}
SIG = dict.fromkeys(('f_641ce0', 'RandomPick_Offer', 'StorySet_Contains', 'StorySet_GetFlag', 'SetPlanetObjectFlag'), 1) | dict(GetPlanetObjectStatus=0, ClearUnitScriptFlag=0, SendMissionSignal_Story=2)

# ---- passes over the item list
def uses(e, name): return sum(1 for x in walk(e) if x[0] in ('v', 'cstr') and x[1] == name)
def exprs(it):
    if it[1] == 'set': return [it[3]] + ([it[2]] if it[2][0] in ('m', 'ael') else [])
    if it[1] in ('cj', 'retv'): return [it[2]]
    return []
def has_call(e): return any(x[0] in ('call', 'fcall') for x in walk(e))
def fold(items, fvars):
    changed = True
    while changed:
        changed = False
        nd, nu = collections.Counter(), collections.Counter()
        lab = collections.Counter()
        for it in items:
            if it[1] == 'set' and it[2][0] in ('v', 's'): nd[it[2][1]] += 1
            for e in exprs(it):
                for x in walk(e):
                    if x[0] in ('v', 'cstr'): nu[x[1]] += 1
            if it[1] in ('cj', 'j'): lab[it[-1]] += 1
        # labels nobody jumps to
        n = [it for it in items if not (it[1] == 'label' and lab[it[2]] == 0)]
        if len(n) != len(items): items = n; changed = True; continue
        for i, it in enumerate(items):
            # bool materialised: cj c F; t=1; j G; F: t=0; G:
            if it[1] == 'cj' and i + 5 < len(items):
                w = items[i + 1:i + 6]
                if (w[0][1] == 'set' and w[1][1] == 'j' and w[2][1] == 'label' and w[3][1] == 'set' and w[4][1] == 'label' and
                        w[2][2] == it[3] and w[1][2] == w[4][2] and w[0][2] == w[3][2] and w[0][2][0] == 'v' and lab[it[3]] == 1):
                    a, b = w[0][3], w[3][3]
                    v = notc(it[2]) if (a, b) == (C(1), C(0)) else it[2] if (a, b) == (C(0), C(1)) else None
                    if v is None and not has_call(a) and not has_call(b): v = ('?', notc(it[2]), a, b)
                    if v is not None:
                        items[i:i + 5] = [[it[0], 'set', it_t(w[0][2]), v]]; changed = True; break
            if it[1] == 'cj' and i + 1 < len(items):
                b = items[i + 1]
                if b[1] == 'cj' and b[3] == it[3]:
                    items[i:i + 2] = [[it[0], 'cj', ('||', it[2], b[2]), it[3]]]; changed = True; break
                if b[1] == 'cj' and i + 2 < len(items) and items[i + 2][1] == 'label' and items[i + 2][2] == it[3]:
                    items[i:i + 2] = [[it[0], 'cj', ('&&', notc(it[2]), b[2]), b[3]]]; changed = True; break
                if b[1] == 'label' and b[2] == it[3]: 
                    items[i:i + 1] = [[it[0], 'set', ('v', 'discard'), it[2]]] if has_call(it[2]) else []; changed = True; break
            if it[1] == 'j' and i + 1 < len(items) and items[i + 1][1] == 'label' and items[i + 1][2] == it[2]:
                del items[i]; changed = True; break
            if it[1] == 'set' and it[2][0] in ('v', 's'):
                n = it[2][1]; v = it[3]
                if nu[n] == 0 and n != 'discard':
                    if has_call(v):
                        if it[2][1] != 'discard': items[i] = [it[0], 'set', ('v', 'discard'), v]; changed = True; break
                    else: del items[i]; changed = True; break
                simple = v[0] in ('c', 'fc')
                if n != 'discard' and nd[n] == 1 and (nu[n] == 1 or simple):
                    j = i + 1; dep = set(); callv = has_call(v)
                    for x in walk(v):
                        if x[0] == 'm': dep.add('mem')
                        if x[0] in ('v', 'ael', 'cstr'): dep.add(x[1])
                    ok = False
                    while j < len(items):
                        q = items[j]
                        if any(uses(e, n) for e in exprs(q)): ok = True; break
                        if q[1] in ('cj',) :
                            if callv or has_call(q[2]): break
                            j += 1; continue
                        if q[1] in ('label', 'j', 'ret', 'raw'): break
                        if q[1] == 'set':
                            if callv or (has_call(q[3]) and ('mem' in dep)): break
                            if q[2][0] in ('m',) and 'mem' in dep: break
                            if q[2][0] in ('v', 's', 'ael') and q[2][1] in dep: break
                        j += 1
                    # a call moved into an expression: nothing with a call may come before it there
                    if ok and callv and items[j][1] != 'label':
                        es = exprs(items[j])
                        if any(has_call(e) for e in es):
                            # only when it is an argument of the one call, or first in && / ||
                            if not first_eval(es[0], n): ok = False
                        if ok and 1:
                            # a short circuit may skip it
                            if not always_eval(es, n): ok = False
                    if ok:
                        rep = lambda e: v if e == ('v', n) else (('cstrv', v) if e == ('cstr', n) else None)
                        for q in items[j:j + 1] if nu[n] == 1 else [q for q in items if q is not it]:      # a constant: every use
                            if q[1] == 'set': q[3] = subst(q[3], rep); q[2] = subst(q[2], rep) if q[2][0] in ('m', 'ael') else q[2]
                            elif q[1] in ('cj', 'retv'): q[2] = simp(subst(q[2], rep)) if q[1] == 'cj' else subst(q[2], rep)
                        del items[i]; changed = True; break
    return items
PTRS = (0x999b70, 0x993e24)
def ptr_expr(e, bptr):
    """a pointer into a record the port keeps outside the image"""
    if e[0] not in ('+', 'm'): return False
    for t in (e[1] if e[0] == '+' else (e,)):
        if t[0] == 'm' and t[1] == 'i32':
            if t[2] in [C(p) for p in PTRS]: return True
            o = t[2][2] if t[2][0] == '+' else 0
            if o and (o == bptr or 0x990a00 <= o < 0x990a40): return True
    return False
def pointers(items, bptr):
    """locals that only hold such a pointer: replaced by it"""
    while True:
        nd = collections.Counter(it[2][1] for it in items if it[1] == 'set' and it[2][0] == 'v')
        for i, it in enumerate(items):
            if it[1] == 'set' and it[2][0] == 'v' and nd[it[2][1]] == 1 and ptr_expr(it[3], bptr):
                d, v = it[2], it[3]; rep = lambda e: v if e == d else None
                for q in items:
                    if q[1] == 'set' and q is not it: q[3] = subst(q[3], rep); q[2] = subst(q[2], rep) if q[2][0] in ('m', 'ael') else q[2]
                    elif q[1] in ('cj', 'retv'): q[2] = subst(q[2], rep)
                del items[i]; break
        else: return items
def it_t(x): return x
def simp(e):
    if e[0] == 'cmp' and e[1] in ('==', '!=') and e[3] == C(0) and len(e) == 4: return cmpe(e[1], e[2], e[3])
    if e[0] in ('&&', '||'): return (e[0], simp(e[1]), simp(e[2]))
    if e[0] == '!': return notc(simp(e[1]))
    return e
def first_eval(e, n):
    """is variable n evaluated before any call in e finishes?"""
    order = []
    def go(x):
        if x[0] in ('v', 'cstr'):
            if x[1] == n: order.append('n')
            return
        for y in x[1:]:
            if isinstance(y, tuple):
                if y and isinstance(y[0], str): go(y)
                else:
                    for z in y:
                        if isinstance(z, tuple): go(z)
        if x[0] in ('call', 'fcall'): order.append('c')
    go(e)
    # inside a call's arguments with a sibling call, C++ leaves the order open
    def sib(x):
        if x[0] == 'call':
            inn = [any(uses(a, n) for _ in (0,)) for a in x[2]]
            cal = [has_call(a) for a in x[2]]
            if any(inn) and any(c for c, i in zip(cal, inn) if not i): return True
        return any(sib(y) for y in walk(x) if y is not x and y[0] == 'call') if x[0] != 'call' else False
    return order and order[0] == 'n' and not sib(e)
def always_eval(es, n):
    def go(e):
        if e[0] in ('&&', '||'): return go(e[1])
        if e[0] == '?': return go(e[1])
        return uses(e, n) > 0
    return any(go(e) for e in es)

# ---- structure
class Struct:
    def __init__(self, items, end):
        self.it, self.end = items, end
        self.pos = {x[2]: i for i, x in enumerate(items) if x[1] == 'label'}
        self.pos[end] = len(items)
        self.used = set()
    def body(self, i, j, brk, cont, nxt):
        """items i..j as nested statements; nxt: labels equal to falling out of it"""
        out = []
        it = self.it
        while i < j:
            x = it[i]
            if x[1] == 'label':
                L = x[2]
                # a loop: the last jump back to L before j
                back = [k for k in range(i, j) if it[k][1] == 'j' and it[k][2] == L]
                if back and it[i + 1][1] == 'cj' and it[i + 1][3] in self.pos and self.pos[it[i + 1][3]] == back[-1] + 1:
                    e = it[i + 1][3]
                    out.append(['while', notc(it[i + 1][2]), self.body(i + 2, back[-1], {e}, {L}, {L}), None]); i = back[-1] + 1; continue
                out.append(['label', L]); i += 1; continue
            if x[1] == 'j':
                t = x[2]
                # for: j COND; INC: inc; COND: cj c END; body; j INC; END:
                if t in self.pos and self.pos[t] > i and i + 1 < j and it[i + 1][1] == 'label':
                    inc = it[i + 1][2]; pc = self.pos[t]
                    back = [k for k in range(pc, j) if it[k][1] == 'j' and it[k][2] == inc]
                    # the test may need statements of its own: allow only a plain one
                    if back and pc + 1 < j and it[pc + 1][1] == 'cj' and self.pos.get(it[pc + 1][3]) == back[-1] + 1 and all(q[1] == 'set' for q in it[i + 2:pc]):
                        e = it[pc + 1][3]
                        out.append(['while', notc(it[pc + 1][2]), self.body(pc + 2, back[-1], {e}, {inc}, {inc}), it[i + 2:pc]])
                        i = back[-1] + 1; continue
                    if back and all(q[1] == 'set' for q in it[i + 2:pc]):     # for (;; inc) with a computed test
                        k = back[-1]
                        e = it[k + 1][2] if k + 1 < len(it) and it[k + 1][1] == 'label' else self.end if k + 1 == len(it) else None
                        out.append(['while', C(1), self.body(pc + 1, k, {e}, {inc}, {inc}), it[i + 2:pc]]); i = k + 1; continue
                if t in nxt and i == j - 1: pass
                elif t in brk: out.append(['break'])
                elif t in cont: out.append(['continue'])
                elif t == self.end: out.append(['return'])
                else: out.append(['goto', t]); self.used.add(t)
                i += 1; continue
            if x[1] == 'cj':
                t = x[3]; p = self.pos.get(t)
                if t in brk and not (p is not None and i < p <= j): out.append(['if', x[2], [['break']], []]); i += 1; continue
                if p is not None and i < p <= j or (t in nxt):
                    q = p if p is not None and i < p <= j else j
                    els, k = [], q
                    if q - 1 > i and it[q - 1][1] == 'j' and q <= j:
                        t2 = it[q - 1][2]; p2 = self.pos.get(t2)
                        if q < j and p2 is not None and q < p2 <= j and t2 not in brk:
                            th = self.body(i + 1, q - 1, brk, cont, {t2}); els = self.body(q + 1 if it[q][1] == 'label' and self.only(q, i) else q, p2, brk, cont, {t2} | (nxt if p2 == j else set())); k = p2
                            out.append(['if', notc(x[2]), th, els]); i = k; continue
                        if q < j and t2 in nxt and t2 not in brk and t2 not in cont:
                            th = self.body(i + 1, q - 1, brk, cont, nxt); els = self.body(q + 1 if it[q][1] == 'label' and self.only(q, i) else q, j, brk, cont, nxt)
                            out.append(['if', notc(x[2]), th, els]); i = j; continue
                    th = self.body(i + 1, q, brk, cont, {t} | (nxt if q == j else set()))
                    out.append(['if', notc(x[2]), th, []]); i = q; continue
                if t in cont: out.append(['if', x[2], [['continue']], []])
                elif t == self.end: out.append(['if', x[2], [['return']], []])
                else: out.append(['if', x[2], [['goto', t]], []]); self.used.add(t)
                i += 1; continue
            if x[1] == 'retv': out.append(['st', x]); i += 1; continue
            if x[1] == 'ret': out.append(['return']); i += 1; continue
            out.append(['st', x]); i += 1
        return out
    def only(self, q, i):
        return sum(1 for y in self.it if y[1] in ('j', 'cj') and y[-1] == self.it[q][2]) == 1

# ---- C++
def globals_header(csvf, files):
    """story_globals.h: the addresses of the g_ names the files use"""
    used = set()
    for f in files: used |= set(re.findall(r'\bg_\w+', re.sub(r'//.*', '', open(f).read())))
    adr = {r[1]: int(re.sub('.*_', '', r[0]), 16) for r in csv.reader(open(csvf)) if len(r) > 2 and r[1] in used}
    if used - set(adr): sys.exit(f'not in {csvf}: {sorted(used - set(adr))}')
    print("""// Where the original keeps the globals the story code names (ig2source's names), made
// by tools/storydec.py --globals names.csv FILES.
#pragma once

#include <cstdint>

namespace ig2 {
""")
    for n in sorted(adr): print(f'inline constexpr uint32_t {n} = {adr[n]:#x};')
    print('\n} // namespace ig2')
def f32lit(x):
    for p in range(1, 12):
        t = f'{x:.{p}g}'
        if struct.pack('<f', float(t)) == struct.pack('<f', x): break
    if 'e' in t and 1e-4 < abs(x) < 1e7: t = repr(float(t))
    return (t if '.' in t or 'e' in t else t + '.0') + 'f'
def self_narrow(e): return e[0] == 'm' and e[1] == 'u8' or e[0] == '&' and isc(e[2]) and 0 <= e[2][1] < 256
def strip8(e):
    """an expression of which only the low byte counts"""
    if e[0] == 'lo8': return strip8(e[1])
    if e[0] in ('&', '|', '^'):
        a, b = strip8(e[1]), strip8(e[2])
        return (e[0], a, b)
    if e[0] == '*': return ('*', strip8(e[1]), e[2])
    return e
class Emit:
    CT = {'i32': 'int32_t', 'u8': 'uint8_t', 'i8': 'int8_t', 'i16': 'int16_t', 'f32': 'float', 'f64': 'double'}
    def __init__(self, names, fvars): self.names, self.fvars, self.syms, self.called = names, fvars, {}, collections.Counter()
    bptr = 0
    def num(self, n):
        if -10 < n < 10: return str(n)
        return f'-0x{-n:x}' if n < 0 else f'0x{n:x}'
    def ad(self, a):
        """an address: symbol + index"""
        if isc(a): ts, c = (), a[1]
        elif a[0] == '+': ts, c = a[1], a[2]
        else: ts, c = (a,), 0
        s = []
        if c & M32 in self.names and c > 0x600000:
            n = self.names[c & M32]; self.syms[n] = c; s.append(n)
        elif c or not ts: s.append(f'0x{c:x}' if c >= 0 else f'-0x{-c:x}')
        for t in ts: s.append(self.x(t, 5))
        return s
    def mem(self, k, a, wr=None):
        T = self.CT[k]
        ts = list(a[1]) if a[0] == '+' else [a] if not isc(a) else []
        off = a[2] if a[0] == '+' else a[1] if isc(a) else 0
        def ptr(p): return next((t for t in ts if t[0] == 'm' and t[1] == 'i32' and t[2] == C(p)), None)
        def rest(p, size):
            r = C(off)
            for t in ts:
                if t is not p: r = add(r, t)
            o = r[2] if r[0] == '+' else r[1] if isc(r) else 0
            e = add(r, C(-o)); i, o2 = divmod(o, size)
            if o2 >= size: pass
            q = C(i)
            for t in (e[1] if e[0] == '+' else [e]):
                if isc(t): continue
                if t[0] != '*' or t[2] % size: return None
                q = add(q, mul(t[1], t[2] // size))
            return q, o2
        obj = None
        for t in ts:     # a building: g_Planet_Buildings[planet] + slot * 0x20
            if t[0] == 'm' and t[1] == 'i32' and (b := add(t[2], C(-0x99e2d0 if False else -self.bptr))) and (b[0] == '*' and b[2] == 4) and (z := rest(t, 0x20)):
                obj = f'building(game, {self.x(b[1])}, {self.x(z[0])})', z[1]
        for p, size, fn in ((0x999b70, 0x80, 'game.fleet'), (0x993e24, 6, 'game.fleet_unit')):
            t = ptr(p)
            if t and (z := rest(t, size)): obj = f'{fn}({self.x(z[0])})', z[1]
        for t in ts:
            if t[0] == 'm' and t[1] == 'i32' and t[2][0] in ('+', '*', 'c'):
                b = t[2]; o = b[2] if b[0] == '+' else 0 if b[0] == '*' else b[1]
                for base, size, fn in ((0x990a00, 0x84, 'unit_design'), (0x99e2d0 - 0, 0, '')):
                    if o == base and size and (z := rest(t, size)):
                        e = add(b, C(-base)); emp = e[1] if e[0] == '*' and e[2] == 4 else None
                        if emp is not None: obj = f'{fn}(game, {self.x(emp)}, {self.x(z[0])})', z[1]
                        elif isc(e): obj = f'{fn}(game, {e[1] // 4}, {self.x(z[0])})', z[1]
        if obj:
            if wr is not None: return f'put<{T}>({obj[0]} + {self.num(obj[1])}, {wr})'
            return f'get<{T}>({obj[0]} + {self.num(obj[1])})'
        if ts:
            A = add(a, C(-off)); nm = self.ad(C(off))[0]
            if wr is not None: return f'at<{T}>(m, {nm}, {self.x(A)}) = {wr}'
            return f'at<{T}>(m, {nm}, {self.x(A)})'
        inner = self.ad(a)[0]
        if wr is not None: return f'm.at<{T}>({inner}) = {wr}'
        return f'm.at<{T}>({inner})'
    def x(self, e, p=0):
        """p: 0 top, 1 ||, 2 &&, 3 cmp, 4 +, 5 *, 6 unary"""
        def w(s, q): return f'({s})' if p > q else s
        k = e[0]
        if k == 'c': return self.num(e[1])
        if k == 'v': return e[1]
        if k == 'ael': return f'{e[1]}[{self.x(e[2])}]'
        if k == 'm': return self.mem(e[1], e[2])
        if k == '+':
            s = ''
            for t in sorted(e[1], key=lambda t: t[0] == '*' and t[2] < 0):
                if t[0] == '*' and t[2] < 0: s += (' - ' if s else '-') + self.x(mul(t, -1), 5)
                else: s += (' + ' if s else '') + self.x(t, 4)
            if e[2]: s += f' - {self.num(-e[2])}' if e[2] < 0 else f' + {self.num(e[2])}'
            return w(s, 4)
        if k == '*' and e[2] == 1: return self.x(e[1], p)
        if k == '*': return w('-' + self.x(e[1], 6) if e[2] == -1 else f'{self.x(e[1], 5)} * {self.num(e[2])}', 5)
        if k in ('mul', '/', '%'): return w(f'{self.x(e[1], 5)} {"*" if k == "mul" else k} {self.x(e[2], 6)}', 5)
        if k == '&' and e[1][0] == 'mask' and isc(e[2]): return f'({self.x(e[1][1])} ? {self.x(e[2])} : 0)'
        if k in ('&', '|', '^', '>>'): return f'({self.x(e[1], 6)} {k} {self.x(e[2], 6)})'
        if k == 'cmp':
            o = e[1]
            if o[0] == 'u': return w(f'static_cast<uint32_t>({self.x(e[2])}) {o[1:]} static_cast<uint32_t>({self.x(e[3])})', 3)
            X = self.fx if self.isf(e[2]) or self.isf(e[3]) else self.x
            return w(f'{X(e[2], 4)} {o} {X(e[3], 4)}', 3)
        if k == '&&': return w(f'{self.x(e[1], 2)} && {self.x(e[2], 2)}', 2)
        if k == '||': return w(' || '.join(self.x(y, 1 if y[0] == '||' else 3) for y in e[1:]), 1)
        if k == '!': return '!' + self.x(e[1], 6)
        if k == '?':
            if e[1] == ('cmp', '!=', add(('m', 'i32', C(0x712664)), C(-3)), C(0)) or e[1] == ('cmp', '!=', ('m', 'i32', C(0x712664)), C(3)):
                if isc(e[2]) and isc(e[3]) and e[3][1] == e[2][1] + 3000: return f'race_message(m, {self.num(e[2][1])})'
            return f'({self.x(e[1], 1)} ? {self.x(e[2], 1)} : {self.x(e[3], 1)})'
        if k == 'mask': return f'({self.x(e[1])} ? -1 : 0)'
        if k == 'u>>': return f'({self.x(strip8(e[1]), 6)} >> {self.x(e[2], 6)})'
        if k == 'lo8': e = ('lo8', strip8(e[1]))
        if k == 'lo8': return self.x(e[1], p) if self_narrow(e[1]) or e[1][0] in ('v', 'call') or isbool(e[1]) else f'static_cast<uint8_t>({self.x(e[1])})'
        if k == 'lo16': return f'static_cast<int16_t>({self.x(e[1])})'
        if k == 'i2d': return f'static_cast<double>({self.x(e[1])})'
        if k == 'ftol': return f'ftol({self.fx(e[1])})'
        if k == 'fc': return f32lit(e[1]) if e[2] == 'f32' else repr(e[1])
        if k == 'f32': return f'static_cast<float>({self.fx(e[1])})'
        if k == 'fneg': return '-' + self.fx(e[1], 6)
        if k in ('f+', 'f-'): return w(f'{self.fx(e[1], 4)} {k[1]} {self.fx(e[2], 5)}', 4)
        if k in ('f*', 'f/'): return w(f'{self.fx(e[1], 5)} {k[1]} {self.fx(e[2], 6)}', 5)
        if k == 'fcall': return f'std::{e[1]}({self.fx(e[2])})'
        if k == 'cstr': return e[1]
        if k == 'cstrv': return self.x(e[1])
        if k == 'itoa': return f'std::to_string({self.x(e[1])})'
        if k == 'fmt':
            def arg(a):
                t = self.text(a) if a[0] in ('+', 'm') else self.x(a)
                return f'{t}.c_str()' if t.split('(')[0] in ('race_name', 'planet_name', 'item_name', 'fleet_text') or a[0] in ('cstr', 'cstrv') else self.x(a)
            f = self.x(e[1]) if e[1][0] in ('cstr', 'cstrv') else self.text(e[1])
            return f'text_format({", ".join([f] + [arg(a) for a in e[2]])})'
        if k == 'empty': return 'std::string()'
        if k == 'text': return self.text(e[1])
        if k == 's+': return f'{self.x(e[1], 4)} + {self.x(e[2], 4)}'
        if k == 'laddr': return f'&v{-e[1]:x}'
        if k == 'strobj': return e[1]
        if k == 'call': return self.call(e)
        return f'UNKNOWN<{e}>'
    def text(self, e):
        """a char* into the game's memory"""
        a = self.x(e)
        if e[0] == '+' and e[2] == 0x96f520 and len(e[1]) == 1 and e[1][0][0] == '*' and e[1][0][2] == 0x188: return f'planet_name(game, {self.x(e[1][0][1])})'
        z = storydec_calls.install.fleet_of(self, e)
        if z is not None: return f'fleet_text(game, {self.x(z)})'
        if e == ('m', 'i32', C(0x982d30)): return 'default_fleet_name(game)'
        if e[0] == 'm' and e[2][0] in ('+', '*'):          # g_Empire_RaceNames_Array[empire]
            q = add(e[2], C(-0x9939c8))
            if q[0] == '*' and q[2] == 4: return f'race_name(game, {self.x(q[1])})'
        if e[0] == '+' and len(e[1]) == 1 and e[1][0][0] == '*':
            t, o = e[1][0], e[2]
            if t[2] == 0x114 and o == 0x982d38: return f'item_name(game, {self.x(t[1])})'
        if e[0] == '+' and e[2] == 0:
            z = add(e, C(0))
            for t in e[1]:
                if t[0] == 'm' and t[2][0] in ('+', '*') and (b := add(t[2], C(-0x990a00)))[0] == '*' and b[2] == 4:
                    r = [y for y in e[1] if y != t]
                    if len(r) == 1 and r[0][0] == '*' and r[0][2] == 0x84: return f'design_text(game, {self.x(b[1])}, {self.x(r[0][1])})'
        if isc(e) and TEXT.get(e[1]): return TEXT[e[1]]
        return f'text_at(m, {a})'
    def call(self, e):
        n, a = e[1], e[2]
        self.called[n] += 1
        f = CALLS.get(n)
        if callable(f): return f(self, a)
        X = [self.x(t) for t in a]
        if f is None: return f'{n}({", ".join(["game"] + X)})'
        fn, first = f if isinstance(f, tuple) else (f, 'game')
        return f'{fn}({", ".join(([first] if first else []) + X)})'
    ftypes = {}
    def isf(self, v):
        return v[0] == 'v' and self.ftypes.get(v[1]) == 'float' or v[0] in ('f+', 'f-', 'f*', 'f/', 'fneg', 'i2d', 'fcall', 'fc') or v[0] == 'm' and v[1] in ('f32', 'f64')
    def retype(self, d, v):
        if d[0] == 'v' and self.ftypes.get(d[1]) == 'float' or d[0] == 'm' and d[1] == 'f32':
            if v[0] == 'm' and v[1] == 'i32': return ('m', 'f32', v[2])
            if isc(v): return ('fc', struct.unpack('<f', struct.pack('<i', v[1]))[0], 'f32')
            if not self.isf(v) and v[0] not in ('call', '?'): raise ValueError(f'an int {v} into float {d}')
        return v
    def fx(self, v, p=0):
        """an x87 operand: a whole word loaded as one is a float's bits"""
        if isc(v): v = ('fc', struct.unpack('<f', struct.pack('<i', v[1]))[0], 'f32')
        elif v[0] == 'm' and v[1] == 'i32': v = ('m', 'f32', v[2])
        return self.x(v, p)
    def F(self, v):
        """a float argument"""
        if isc(v): v = ('fc', struct.unpack('<f', struct.pack('<i', v[1]))[0], 'f32')
        elif v[0] == 'm' and v[1] == 'i32': v = ('m', 'f32', v[2])
        elif v[0] == '?': return f'({self.x(v[1], 1)} ? {self.F(v[2])} : {self.F(v[3])})'
        return self.x(v)
    def stmts(self, body, ind, out, used):
        t = '    ' * ind
        for s in body:
            if s[0] == 'st':
                it = s[1]
                if it[1] == 'raw': out.append(t + it[2]); continue
                if it[1] == 'retv': out.append(f'{t}return {self.x(it[2])};'); continue
                d, v = it[2], self.retype(it[2], it[3])
                if d[0] == 'm' and d[1] == 'i32' and self.isf(v): d = ('m', 'f32', d[2])
                if d[0] == 'v' and d[1] == 'discard': out.append(f'{t}{self.x(v)};')
                elif d[0] == 'm':
                    rhs = self.x(v)
                    if d[1] == 'u8': v = strip8(v); rhs = self.x(v)
                    if d[1] == 'i16' and isc(v) and v[1] > 0x7fff: v = C(v[1] - 0x10000); rhs = self.x(v)
                    if d[1] == 'i16' and v[0] == 'lo16': v = v[1]; rhs = self.x(v)
                    if d[1] in ('u8', 'i16', 'f32') : rhs = f'static_cast<{self.CT[d[1]]}>({rhs})' if not isc(v) else rhs
                    out.append(f'{t}{self.mem(d[1], d[2], rhs)};')
                elif d[0] == 'v' and v[0] == '+' and v[1] == (d,) : out.append(f'{t}{d[1]}++;' if v[2] == 1 else f'{t}{d[1]} += {self.num(v[2])};')
                elif d[0] == 's' and v[0] == 's+' and v[1] == ('cstr', d[1]): out.append(f'{t}{d[1]} += {self.x(v[2])};')
                else: out.append(f'{t}{self.x(d) if d[0] != "s" else d[1]} = {self.x(v)};')
            elif s[0] == 'if':
                c, a, b = s[1], s[2], s[3]
                while not b and len(a) == 1 and a[0][0] == 'if' and not a[0][3]: c, a = ('&&', c, a[0][1]), a[0][2]
                if not a and b: c, a, b = notc(c), b, []
                out.append(f'{t}if ({self.x(simp(c))}) {{'); self.stmts(a, ind + 1, out, used)
                while b and len(b) == 1 and b[0][0] == 'if':
                    c, a, b = b[0][1], b[0][2], b[0][3]
                    out.append(f'{t}}} else if ({self.x(simp(c))}) {{'); self.stmts(a, ind + 1, out, used)
                if b: out.append(f'{t}}} else {{'); self.stmts(b, ind + 1, out, used)
                out.append(t + '}')
            elif s[0] == 'while':
                if s[3]:
                    inc = []; self.stmts([['st', q] for q in s[3]], 0, inc, used)
                    out.append(f'{t}for (; {self.x(simp(s[1])) if s[1] != C(1) else ""}; {", ".join(i.rstrip(";") for i in inc)}) {{')
                else: out.append(f'{t}while ({self.x(simp(s[1]))}) {{')
                self.stmts(s[2], ind + 1, out, used); out.append(t + '}')
            elif s[0] == 'label':
                if s[1] in used: out.append(f'L{s[1]:x}:;')
            elif s[0] == 'goto': out.append(f'{t}goto L{s[1]:x};')
            else: out.append(f'{t}{s[0]};')

CALLS, TEXT, EXE = {}, {}, []
try:
    import storydec_calls
    storydec_calls.install(CALLS, SIG, C, isc)
except ImportError: pass

def literals(path, lines):
    """the text constants the scripts push, from the exe"""
    sys.path.insert(0, __file__.rsplit('/', 1)[0]); import ig2dis
    exe = ig2dis.load_exe(path); EXE.append(exe)
    for a, op, args, _ in lines:
        m = re.search(r'\b0x(7[01][0-9a-f]{4})\b', args)
        if op == 'push' and m:
            t = ig2dis.read(exe, int(m.group(1), 16), 80).split(b'\0')[0]
            if t.isascii() and t.isprintable() if hasattr(t, 'isprintable') else t.isascii(): TEXT[int(m.group(1), 16)] = 'std::string("' + t.decode().replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '")'

def load(asm, csvf):
    names = {}
    for r in csv.reader(open(csvf)):
        if len(r) > 1:
            m = re.fullmatch(r'\w*?_([0-9a-fA-F]{6,8})', r[0])
            if m: names[int(m.group(1), 16)] = re.sub(r'^story_|^_', '', r[1])
    names.update({0x641ce0: 'f_641ce0', 0x664800: 'f_664800', 0x466880: 'StringCopy', 0x664710: 'strcpy', 0x6629c2: 'sprintf', 0x661a34: 'sqrt', 0x661ba4: 'sin', 0x661af4: 'cos', 0x664314: 'acos'})
    lines = []
    for l in open(asm):
        l = l.rstrip('\n'); b, _, cm = l.partition('   ;')
        p = b.split(None, 2)
        lines.append((int(p[0], 16), p[1], p[2].strip() if len(p) > 2 else '', cm.strip()))
    return names, lines

# the first story of each module sits at the module's own start
MODULES = dict(StoryModule_Begin=1, StoryModule_Rnd=101, StoryModule_Brnd=220, StoryModule_Fable=301, StoryModule_Scen=360,
               StoryModule_Line=501, StoryModule_Elem=801, StoryModule_Net=1001)
def segments(names, lines):
    seg = [(a, int(n.rsplit('_', 1)[1])) for a, n in names.items() if re.fullmatch(r'(Script_|StoryScript_)\d+', n)]
    return sorted(seg + [(a, MODULES[n]) for a, n in names.items() if n in MODULES])

COND = [
    (r'm\.at<uint8_t>\(g_StoryTrig_TimerExpired\) != 0 && m\.at<int32_t>\(g_StoryTrig_TimerID\) == (\w+)', r'timer_expired(m, \1)'),
    (r'm\.at<uint8_t>\(g_StoryTrig_MessageAnswered\) != 0 && m\.at<int32_t>\(g_StoryTrig_MessageID\) == (\w+) && m\.at<int32_t>\(g_StoryTrig_MessageValue\) == (\w+)', r'message_answered(m, \1, \2)'),
    (r'm\.at<uint8_t>\(g_StoryTrig_MessageExpired\) != 0 && m\.at<int32_t>\(g_StoryTrig_MessageID\) == (\w+)', r'message_expired(m, \1)'),
    (r'm\.at<uint8_t>\(g_StoryTrig_MessageViewed\) != 0 && m\.at<int32_t>\(g_StoryTrig_MessageID\) == (\w+)', r'message_viewed(m, \1)'),
    (r'm\.at<uint8_t>\(g_StoryTrig_(\w+)\) != 0', r'trig(m, g_StoryTrig_\1)'),
    (r'm\.at<uint8_t>\(g_StoryTrig_(\w+)\) == 0', r'!trig(m, g_StoryTrig_\1)'),
    (r'm\.at<int32_t>\(g_Player_EmpireID\)', 'player(m)'),
    (r'm\.at<int32_t>\(g_SelectedRaceIndex\)', 'race(m)'),
    (r'\(player\(m\) \* 0x3dc \+ ', '(player(m) * 0x3dc + '),
    (r'at<int32_t>\(m, -0x8, (text\d*)\) != 0', r'!\1.empty()'),
    (r'at<int32_t>\(m, -0x8, (text\d*)\) == 0', r'\1.empty()'),
    (r' \* 1\b(?!\.)', ''),
    (r'static_cast<int16_t>\(static_cast<int16_t>\((.*)\)\)\)', r'static_cast<int16_t>(\1))'),
    (r'(\w+) = std::string\(\);\n( *)\1 = ', r'\1 = '),
]
# Story_SpaceBattleEnded_StoryFleet, compiled into the scripts
ENDED = re.compile(r'( *)if \(!trig\(m, g_StoryTrig_SpaceBattleEnded\)\) \{\n *(\w+) = 0;\n *\} else if \(m\.at<int32_t>\(g_StoryActiveObjectType\) > 2\) \{\n *\2 = battle_side_of_story\(m, (\w+)\);\n *\} else \{\n *\2 = \(at<int32_t>\(m, 0x24, .*\n *\}')
VNAME = dict(Story_ResolvePlanet='planet', Story_ResolveFleet='fleet', Story_NewFleet='fleet', CreateFleet='fleet', SetEventStatus='empire',
             Story_GetOrAddRaceDesign='design', UnitDesign_AllocateSlot='design', Story_GetVar='value', Story_GetValue='amount', GetRandom='roll',
             Empire_PickRandomAtPeace='empire', Empire_PickRandomBelowPeace='empire', CountUnitsInFleets='empire', Story_FindNearestFleet='fleet',
             Story_FindDesignInFleets='fleet', StoryTimer_DaysLeft='days', Story_RevealNearestHiddenPlanet='planet', FindNearestFleetToPlanet='fleet',
             Story_PickFreePlanetAtDistance='planet', Story_FindPlayerPlanetMostFortified='planet', CreateNewSpy='spy', FindRandomActiveEmpire='empire',
             Empire_FindStrongestKnownExceptTop='empire', FindBuildingByType='slot', GetNearestObject='planet', GetEmpireMoney='money')
def decompile(sid, names, lines, exe=None):
    seg = segments(names, lines); k = next(i for i, s in enumerate(seg) if s[1] == sid)
    a0 = seg[k][0]; a1 = seg[k + 1][0] if k + 1 < len(seg) else END_918
    ls = [l for l in lines if a0 <= l[0] < a1]
    if sid in MODULES.values() and names.get(a0) in MODULES:      # past the prologue
        ls = ls[max(i for i, l in enumerate(ls[:40]) if l[1] in ('mov', 'call', 'sub', 'push') and ('esp' in l[2] or 'CRT_chkstk' in l[3] or l[2] in ('ebx', 'esi', 'edi'))) + 1:]
    cut = next((i for i, l in enumerate(ls) if l[1] == 'pop' and l[2] == 'ebp'), None)      # the module's end
    if cut is not None: ls = ls[:cut]
    d = Dec(ls, names, exe or {}); d.index = {l[0]: i for i, l in enumerate(ls)}; d.fvars = set()
    d.run()
    end = a1            # jumps to the segment's end or past it all leave the script
    for it in d.items:
        if it[1] in ('cj', 'j') and it[-1] >= a1: it[-1] = end
    bptr = next(a for a, n in names.items() if n == 'g_Planet_Buildings'); Emit.bptr = bptr
    items = fold(pointers(fold(d.items, d.fvars), bptr), d.fvars)
    # the whole script sits in if (Story_IsRunning(id, 1)): the runner's own test
    st = Struct(items, end); body = st.body(0, len(items), set(), set(), {end})
    if len(body) == 1 and body[0][0] == 'if' and 'Story_IsRunning' in repr(body[0][1])[:80] and not body[0][3]: body = body[0][2]
    vs, picks, points = {}, set(), set()
    names_, first = {}, {}
    for it in items:
        es = [it[2], it[3]] if it[1] == 'set' else [it[2]] if it[1] == 'cj' else []
        if it[1] == 'set' and it[2][0] == 's': vs[it[2][1]] = 'std::string'
        for e in es:
            for x in walk(e):
                if x[0] == 'v' and x[1] != 'discard' and not x[1].startswith('UNKNOWN'): vs.setdefault(x[1], None)
                if x[0] == 'laddr': vs.setdefault(f'v{-x[1]:x}', None)
                if x[0] == 'call' and x[1] in ('f_641ce0',) and x[2][0][0] == 'laddr': picks.add(f'v{-x[2][0][1]:x}')
                if x[0] == 'call' and x[1] == 'CalculatePointOnLine': points |= {f'v{-y[1]:x}' for y in x[2][:2] if y[0] == 'laddr'}
        if it[1] == 'set' and it[2][0] == 'v': first.setdefault(it[2][1], it[3])
    for v in vs:
        if vs[v] is None:
            ty = d.types.get(voff(v)) if v[0] == 'v' else None
            vs[v] = 'OfferPick' if v in picks else 'float' if v in points else 'double' if v in d.fvars or ty and 'f64' in ty else 'float' if ty and 'f32' in ty else 'uint8_t' if ty == {'u8'} else 'int16_t' if ty == {'i16'} else 'int32_t'
    em = Emit(names, d.fvars); em.ftypes = vs; out = []
    em.stmts(body, 1, out, st.used)
    txt = '\n'.join(out)
    # helpers compiled into the scripts: the story sets are the port's own lists
    cur = r'(?P<i> *)(?P<n>\w+) = 0;\n *if \((?P=n) == 0\) \{\n *(?P=n) = m\.at<int32_t>\(g_CurrentMissionID\);\n *\}\n'
    find = r'(?:.*\n){1,2}? *for \(; .*\n *\}\n'
    txt = re.sub(cur + r'(?P<k>.*)StorySet_GetFlag\(game, (?P=n) \* 0xc \+ 0xba27f0, (?P=n)\)', lambda m: m['k'] + 'story_just_started(game, 0)', txt)
    txt = re.sub(cur + r' *(?P<t>\w+) = (?P=n) \* 0xc \+ 0xba27f0;\n *if \(at<int32_t>\(m, 0x0, (?P=t)\) == 0\) \{\n *(?P<r>\w+) = 0;\n *\} else \{\n' + find + r' *(?P=r) = .*\n *\}\n', lambda m: f"{m['i']}{m['r']} = story_just_started(game, 0);\n", txt)
    txt = re.sub(cur + r' *(?P<t>\w+) = (?P=n) \* 0xc \+ 0xba27f0;\n *if \(at<int32_t>\(m, 0x0, (?P=t)\) != 0\) \{\n' + find + r' *\}\n', '', txt)
    txt = re.sub(r'( *)(\w+) = (\w+) \* 0xc \+ 0xba27f0;\n *if \(at<int32_t>\(m, 0x0, \2\) == 0\) \{\n *(\w+) = 0;\n *\} else \{\n' + find + r' *\4 = .*\n *\}\n', r'\1\4 = story_is_running(game, \3, false);\n', txt)
    txt = re.sub(r'( *)if \(m\.at<int32_t>\(g_StoryHistoryIDs\) == 0\) \{\n *(\w+) = 0;\n *\} else \{\n(?:.*\n){1,2}?.*g_StoryHistoryIDs\).* != (\w+); .*\n *\}\n *\2 = .*\n *\}\n', r'\1\2 = story_in_history(game, \3);\n', txt)
    txt = re.sub(r'\A(?:(?!    if \(\w+ != 0\)).*\n)*?    if \((?:\w+ != 0|StorySet_Contains.*)\) \{\n        m\.at<int32_t>\(g_CurrentMissionID\) = .*\n        (\w+) = 1;\n    \} else \{\n        \1 = 0;\n    \}\n    if \(\1 != 0\) \{\n((?:.*\n)*?)    \}((?:\nL\w+:;)*)\Z', lambda m: re.sub('(?m)^    ', '', m.group(2)).rstrip('\n') + m.group(3), txt)
    # a value used once, in the test right after it
    txt = re.sub(r'( *)(\w+) = (story_\w+\(game, \w+(?:, false)?\));\n( *if \((?:.*\|\| )?)\2 (!=|==) 0', lambda m: m.group(4) + ('' if m.group(5) == '!=' else '!') + m.group(3) if len(re.findall(rf'\b{m.group(2)}\b', txt)) == 2 else m.group(0), txt)
    # names: after what first fills a variable
    loops = set(re.findall(r'for \(; [^\n]*; (v\w+)\+\+\)', txt))
    count = collections.Counter()
    for v in sorted((v for v in vs if v[0] in 'vtr' and v in txt), key=lambda v: txt.index(v)):
        e = first.get(v); b = None
        if v in loops: b = 'i'
        elif vs[v] == 'OfferPick': b = 'pick'
        elif e and e[0] == 'call': b = VNAME.get(e[1])
        elif vs[v] == 'std::string': b = 'text'
        b = b or 'n'; count[b] += 1; names_[v] = b if count[b] == 1 else f'{b}{count[b]}'
    for v in vs:
        if v[0] == 's': count['text'] += 1; names_[v] = 'text' if count['text'] == 1 else f'text{count["text"]}'
    alln = re.compile(r'\b(' + '|'.join(map(re.escape, names_)) + r')\b') if names_ else None
    if alln: txt = alln.sub(lambda m: names_[m.group(1)], txt)
    for a, b in COND: txt = re.sub(a, b, txt)
    txt = ENDED.sub(lambda m: f'{m.group(1)}{m.group(2)} = story_space_battle_ended(m, {m.group(3)});', txt)
    pt = r'm\.at<int32_t>\(g_StoryActiveObjectPtr\)'
    txt = re.sub(r'\(!trig\(m, g_StoryTrig_SpaceBattleEnded\) \? 0 : \(at<int32_t>\(m, 0x18, ' + pt + r'\) == (player\(m\)|\w+) \? 1 : \(at<int32_t>\(m, 0x48, ' + pt + r'\) == \1 \? 2 : \(m\.at<int32_t>\(g_StoryActiveObjectType\) > 2 && at<int32_t>\(m, 0x78, ' + pt + r'\) == \1 \? 3 : 0\)\)\)\)', r'space_battle_ended_empire(m, \1)', txt)
    txt = re.sub(r'( *)if \(!trig\(m, g_StoryTrig_SpaceBattleEnded\)\) \{\n *(\w+) = 0;\n *\} else \{\n *\2 = 1;\n *goto (\w+);\n(?:.*\n){6}\3:;\n', r'\1\2 = trig(m, g_StoryTrig_SpaceBattleEnded);\n', txt)
    txt = re.sub(r'( *)if \(!trig\(m, g_StoryTrig_SpaceBattleEnded\)\) \{\n *(\w+) = 0;\n *\} else if \((\w+) == 0\) \{\n *\2 = 1;\n *\} else if .*\n *\2 = battle_side_of_story\(m, \3\);\n *\} else \{\n.*\n *\}\n', r'\1\2 = story_space_battle_ended(m, \3);\n', txt)
    txt = re.sub(r'( *)if \(m\.at<int32_t>\(0x\w+\) == 0\) \{\n *(\w+) = 0;\n *\} else \{\n *(\w+) = 0;\n *for \(; \3 < .* != (\w+); \3\+\+\) \{\n *\}\n *\2 = \3 < .*\n *\}\n', r'\1\2 = story_is_running(game, \4, false);\n', txt)
    txt = re.sub(r'\((fleet_text\([^?\n]*?\)) != 0 \? -1 : 0\) \+ 1 != 0', r'\1 == 0', txt)
    txt = re.sub(r'(?m)^( *)(\w+) = 0;\n( *\2 = 0;\n)', r'\3', txt)
    txt = re.sub(r'(?m)^( *)(\w+) = ([^;\n]+);\n\1for \(; (.*\b\2\b.*)$', r'\1for (\2 = \3; \4', txt)
    txt = re.sub(r'\(\((.*?) & (\w)\) & 0xff\) (==|!=) 0', r'(\1 & \2) \3 0', txt)
    txt = re.sub(r'\b(\w+) \+= -1\b(?=[;)])', r'\1--', txt)
    ow = r'(?:static_cast<int32_t>\()?at<int16_t>\(m, g_TankStacks_Owner, (\w+) \* 8\)'
    txt = re.sub(r'\(' + ow + r' > 0 \? get<uint8_t>\(game\.fleet\(' + ow + r'\) \+ 0x15\) : at<uint8_t>\(m, g_PlanetOwnerIDs, ' + ow + r' \* -0x188\)\)', r'side_owner(game, at<int16_t>(m, g_TankStacks_Owner, \1 * 8))', txt)
    decl = collections.defaultdict(list)
    for v, t in vs.items():
        if v in names_ and re.search(rf'\b{names_[v]}\b', txt): decl[t].append(names_[v])
    ds = [f'    {t} {", ".join(v + ("" if t in ("std::string", "OfferPick") else " = 0") for v in v_)};' for t, v_ in decl.items()]
    for b, n in d.arr.items(): ds.append(f'    int32_t a{-b:x}[{n}] = {{}};')
    head = f'// {sid} (0x{a0:x})\nvoid script_{sid}(Game& game)\n{{\n' + ('    auto& m = game.mem;\n' if re.search(r'\bm\b', txt) else '')
    return head + '\n'.join(ds) + ('\n' if ds else '') + txt + '\n}\n', d.warn, em

END_918 = 0x6411b0
def function(addr, names, lines):
    """a whole function (its parameters p1, p2, ...)"""
    ls = lines[:]
    d = Dec(ls, names, {}); d.index = {l[0]: i for i, l in enumerate(ls)}; d.fvars = set(); d.func = True
    d.run(); bptr = next(a for a, n in names.items() if n == 'g_Planet_Buildings'); Emit.bptr = bptr
    items = fold(pointers(fold(d.items, d.fvars), bptr), d.fvars)
    st = Struct(items, 0); body = st.body(0, len(items), set(), set(), {0})
    em = Emit(names, d.fvars); out = []; em.stmts(body, 1, out, st.used)
    return f'// {names.get(addr)} (0x{addr:x})\n' + '\n'.join(out) + '\n', d.warn, em

def consts(exe):
    """float constants of .rdata by address, for both sizes"""
    return exe

if __name__ == '__main__':
    av = sys.argv[1:]
    if av[0] == '--func':
        names, lines = load(av[1], av[2]); t, w, em = function(lines[0][0], names, lines); print(t); [print('//!', x) for x in w]; sys.exit()
    if av[0] == '--globals': globals_header(av[1], av[2:]); sys.exit()
    calls = av[0] == '--calls'
    if calls: av = av[1:]
    names, lines = load(av[0], av[1]); tot = collections.Counter()
    for i in map(int, av[2:]):
        t, w, em = decompile(i, names, lines)
        tot += em.called
        if not calls: print(t); [print('//!', x) for x in w]
    if calls:
        for n, c in tot.most_common(): print(c, n, '' if n in CALLS else '(no port name)')
