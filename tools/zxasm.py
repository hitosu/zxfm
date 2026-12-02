# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""ZX/FM's Z80 assembler (specs/rom.md, "The assembler"): two passes, the Z80's documented instructions and the
undocumented IXH IXL IYH IYL, SLL, IN F,(C), OUT (C),0 and the DDCB forms that copy into a register; the image as a C
header: the array and a #define a global name.
  zxasm.py SRC.asm OUT.h [--bin OUT.bin] [--lst OUT.lst] [--name NAME] [--prefix PREFIX] [--size N] [--fill 0xFF]
           [-D NAME[=VALUE]]...
An error names its file and line and shows the line; after any error the exit status is 1 and nothing is written."""
import argparse
import os
import re
import sys

R8 = {"b": 0, "c": 1, "d": 2, "e": 3, "h": 4, "l": 5, "a": 7}
HALF = {"ixh": (0xDD, 4), "ixl": (0xDD, 5), "iyh": (0xFD, 4), "iyl": (0xFD, 5)}
RP = {"bc": 0, "de": 1, "hl": 2, "sp": 3}
RP2 = {"bc": 0, "de": 1, "hl": 2, "af": 3}
XY = {"ix": 0xDD, "iy": 0xFD}
CC = {"nz": 0, "z": 1, "nc": 2, "c": 3, "po": 4, "pe": 5, "p": 6, "m": 7}
WORDS = set(R8) | set(HALF) | set(RP) | set(XY) | set(CC) | {"af", "af'", "i", "r"}
ZERO = ("n", 0)

NAME = re.compile(r"\.?[A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)?")
LABEL = re.compile(r"\.?[A-Za-z_][A-Za-z0-9_]*")
IDENT = re.compile(r"[A-Za-z0-9_.]")
NUMBERS = [                             # tried in this order: 0FFh before 0b..., 01b after it
    (re.compile(r"0[xX]([0-9A-Fa-f]+)"), 16),
    (re.compile(r"([0-9][0-9A-Fa-f]*)[hH]"), 16),
    (re.compile(r"0[bB]([01]+)"), 2),
    (re.compile(r"([01]+)[bB]"), 2),
    (re.compile(r"\$([0-9A-Fa-f]+)"), 16),
    (re.compile(r"%([01]+)"), 2),
    (re.compile(r"([0-9]+)"), 10),
]
OPS = ["||", "&&", "==", "!=", "<=", ">=", "<<", ">>", "|", "^", "&", "<", ">", "+", "-", "*", "/", "%"]
LEVELS = [{"||"}, {"&&"}, {"|"}, {"^"}, {"&"}, {"==", "!="}, {"<", ">", "<=", ">="}, {"<<", ">>"}, {"+", "-"},
          {"*", "/", "%"}]
ESCAPES = {"\\": 0x5C, '"': 0x22, "'": 0x27, "0": 0, "n": 10, "r": 13, "t": 9}
AFQ = re.compile(r"(?<![\w.'])af\Z", re.I)


class AsmError(Exception):
    pass


class Undefined(AsmError):
    def __init__(self, name):
        super().__init__(f"undefined label '{name}'")
        self.name = name


class AsmFailed(Exception):
    """The errors, each "file:line: message" and the line's text."""
    def __init__(self, errors):
        super().__init__("\n".join(errors))
        self.errors = errors


# ---- the text: quotes, comments, commas ----

def code_mask(s, comment=False):
    """For each character: True outside strings and character literals (the quote of AF' is not one). With comment,
    it ends at the first ';' outside them (that ';' included), so that a quote in a comment is no error."""
    mask, q, esc = [], None, False
    for i, c in enumerate(s):
        if q:
            mask.append(False)
            if esc:
                esc = False
            elif c == "\\":
                esc = True
            elif c == q:
                q = None
        elif c == '"' or (c == "'" and not AFQ.search(s, 0, i)):
            mask.append(False)
            q = c
        else:
            mask.append(True)
            if comment and c == ";":
                return mask
    if q:
        raise AsmError("a quote is not closed")
    return mask


def strip_comment(s):
    mask = code_mask(s, True)
    return s[:len(mask) - 1] if mask and mask[-1] and s[len(mask) - 1] == ";" else s


def split_args(s):
    """The operands: split at the commas outside parentheses and quotes."""
    if not s.strip():
        return []
    mask, out, depth, start = code_mask(s), [], 0, 0
    for i, c in enumerate(s):
        if not mask[i]:
            continue
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == "," and depth == 0:
            out.append(s[start:i])
            start = i + 1
    out.append(s[start:])
    for a in out:
        if not a.strip():
            raise AsmError("an operand is missing")
    return [a.strip() for a in out]


def close_paren(s, i):
    """The index of the ')' that closes the '(' at i, or -1."""
    mask, depth = code_mask(s), 0
    for j in range(i, len(s)):
        if not mask[j]:
            continue
        if s[j] == "(":
            depth += 1
        elif s[j] == ")":
            depth -= 1
            if depth == 0:
                return j
    return -1


def parse_string(s, i):
    """The quoted string at s[i]: its bytes and the index after it. Characters are ASCII; \\xHH gives any byte."""
    q, j, out = s[i], i + 1, []
    while True:
        if j >= len(s):
            raise AsmError("a quote is not closed")
        c = s[j]
        if c == q:
            return out, j + 1
        if c == "\\":
            e = s[j + 1:j + 2]
            if e in ESCAPES:
                out.append(ESCAPES[e])
                j += 2
            elif e in ("x", "X") and re.fullmatch(r"[0-9A-Fa-f]{2}", s[j + 2:j + 4]):
                out.append(int(s[j + 2:j + 4], 16))
                j += 4
            else:
                raise AsmError(f"an unknown escape '\\{e}'")
            continue
        if ord(c) > 126 or ord(c) < 32:
            raise AsmError(f"'{c}' in a string: only printable ASCII (other bytes as numbers or \\xHH)")
        out.append(ord(c))
        j += 1


def whole_string(s):
    """The bytes when s is one quoted string and nothing else, else None."""
    if s[:1] in ("'", '"'):
        b, end = parse_string(s, 0)
        if end == len(s):
            return b
    return None


# ---- expressions ----

class ExprParser:
    def __init__(self, s):
        self.s, self.i = s, 0

    def space(self):
        while self.i < len(self.s) and self.s[self.i] in " \t":
            self.i += 1

    def op(self, level):
        self.space()
        for o in OPS:                   # the longest that matches, so that | is never the start of ||
            if self.s.startswith(o, self.i):
                return o if o in LEVELS[level] else None
        return None

    def expr(self, level=0):
        if level == len(LEVELS):
            return self.unary()
        a = self.expr(level + 1)
        while True:
            o = self.op(level)
            if not o:
                return a
            self.i += len(o)
            a = ("bin", o, a, self.expr(level + 1))

    def unary(self):
        self.space()
        c = self.s[self.i:self.i + 1]
        if c in ("-", "+", "~", "!") and c:
            self.i += 1
            return ("un", c, self.unary())
        return self.primary()

    def primary(self):
        self.space()
        s, i = self.s, self.i
        if i >= len(s):
            raise AsmError("a value is missing")
        c = s[i]
        if c == "(":
            self.i += 1
            t = self.expr()
            self.space()
            if self.s[self.i:self.i + 1] != ")":
                raise AsmError("a ')' is missing")
            self.i += 1
            return t
        if c in ("'", '"'):
            b, self.i = parse_string(s, i)
            if len(b) != 1:
                raise AsmError("a string in an expression: only one character is a value")
            return ("n", b[0])
        for rx, base in NUMBERS:
            m = rx.match(s, i)
            if m:
                if m.end() < len(s) and IDENT.match(s[m.end()]):
                    raise AsmError(f"a bad number '{s[i:m.end() + 1]}'")
                self.i = m.end()
                return ("n", int(m.group(1), base))
        if c == "$":
            self.i += 1
            return ("pc",)
        m = NAME.match(s, i)
        if m:
            name = m.group(0)
            self.i = m.end()
            low = name.lower()
            if low in ("low", "high"):
                self.space()
                if self.s[self.i:self.i + 1] == "(":
                    self.i += 1
                    t = self.expr()
                    self.space()
                    if self.s[self.i:self.i + 1] != ")":
                        raise AsmError("a ')' is missing")
                    self.i += 1
                    return ("fn", low, t)
            if low in WORDS:
                raise AsmError(f"'{name}' is a register, not a value")
            return ("sym", name)
        raise AsmError(f"'{c}' in an expression")


def parse_expr(s):
    p = ExprParser(s)
    t = p.expr()
    p.space()
    if p.i != len(s):
        raise AsmError(f"'{s[p.i:]}' after an expression")
    return t


class Env:
    def __init__(self, syms, scope, pc):
        self.syms, self.scope, self.pc = syms, scope, pc

    def lookup(self, name):
        key = self.scope + name if name.startswith(".") else name
        if key in self.syms:
            return self.syms[key]
        raise Undefined(name)


def evaluate(t, env):
    k = t[0]
    if k == "n":
        return t[1]
    if k == "pc":
        return env.pc
    if k == "sym":
        return env.lookup(t[1])
    if k == "fn":
        v = evaluate(t[2], env)
        return v & 0xFF if t[1] == "low" else (v >> 8) & 0xFF
    if k == "un":
        v = evaluate(t[2], env)
        return {"-": -v, "+": v, "~": ~v, "!": int(not v)}[t[1]]
    o, a, b = t[1], evaluate(t[2], env), evaluate(t[3], env)
    if o in ("/", "%"):
        if b == 0:
            raise AsmError("a division by zero")
        q = abs(a) // abs(b) * (1 if (a < 0) == (b < 0) else -1)   # C's: toward zero
        return q if o == "/" else a - b * q
    if o in ("<<", ">>"):
        if not 0 <= b <= 64:
            raise AsmError(f"a shift by {b}")
        return a << b if o == "<<" else a >> b
    return {"+": a + b, "-": a - b, "*": a * b, "&": a & b, "|": a | b, "^": a ^ b, "==": int(a == b),
            "!=": int(a != b), "<": int(a < b), ">": int(a > b), "<=": int(a <= b), ">=": int(a >= b),
            "&&": int(bool(a) and bool(b)), "||": int(bool(a) or bool(b))}[o]


# ---- the instructions ----

class Op:
    __slots__ = ("kind", "name", "expr", "text")

    def __init__(self, kind, name=None, expr=None, text=""):
        self.kind, self.name, self.expr, self.text = kind, name, expr, text

    def reg(self):
        return self.name if self.kind == "reg" else None


def operand(t):
    """reg (a register or a condition), ind ((HL) (BC) (DE) (SP) (C) (IX) (IY)), idx ((IX+d)), mem ((nn)), imm."""
    low = t.lower()
    if low in WORDS:
        return Op("reg", low, text=t)
    if t[0] == "(" and close_paren(t, 0) == len(t) - 1:
        inner = t[1:-1].strip()
        il = inner.lower()
        if il in ("hl", "bc", "de", "sp", "c", "ix", "iy"):
            return Op("ind", il, text=t)
        m = re.match(r"(ix|iy)\s*[+-]", il)
        if m:
            return Op("idx", m.group(1), parse_expr(inner[m.end() - 1:]), t)
        return Op("mem", expr=parse_expr(inner), text=t)
    return Op("imm", expr=parse_expr(t), text=t)


def r8(op):
    """An 8-bit operand as (prefix, code, displacement): B C D E H L (HL) A are 0-7, IXH IXL 4 5 after DD, (IX+d) 6."""
    if op.kind == "reg":
        if op.name in R8:
            return (None, R8[op.name], None)
        if op.name in HALF:
            return HALF[op.name] + (None,)
    elif op.kind == "ind":
        if op.name == "hl":
            return (None, 6, None)
        if op.name in XY:
            return (XY[op.name], 6, ZERO)
    elif op.kind == "idx":
        return (XY[op.name], 6, op.expr)
    return None


def half(x):
    return x[0] is not None and x[1] != 6


def emit(prefix, disp, opcode, *rest):
    return ([prefix] if prefix else []) + [opcode] + ([("d", disp)] if disp is not None else []) + list(rest)


class Bad(AsmError):
    pass


def bad(mn, ops):
    return Bad(f"'{mn.upper()} {','.join(o.text for o in ops)}' is not a Z80 instruction" if ops else
               f"'{mn.upper()}' takes operands")


def i_ld(mn, ops):
    if len(ops) != 2:
        raise bad(mn, ops)
    d, s = ops
    x, y = r8(d), r8(s)
    if x and y:
        if (x[0] and y[0] and x[0] != y[0]) or (x[1] == 6 and y[1] == 6):
            raise bad(mn, ops)
        for u, v in ((x, y), (y, x)):
            if u[0] and u[1] == 6 and (v[0] or v[1] == 6):          # (IX+d) with IXH, (HL)
                raise bad(mn, ops)
            if half(u) and v[0] is None and v[1] in (4, 5, 6):       # IXH with H, L, (HL)
                raise bad(mn, ops)
        return emit(x[0] or y[0], x[2] if x[2] is not None else y[2], 0x40 | x[1] << 3 | y[1])
    if x and s.kind == "imm":
        return emit(x[0], x[2], 0x06 | x[1] << 3, ("b", s.expr))
    dn, sn = d.reg(), s.reg()
    if dn == "a":
        if s.kind == "ind" and s.name in ("bc", "de"):
            return [0x0A | RP[s.name] << 4]
        if s.kind == "mem":
            return [0x3A, ("w", s.expr)]
        if sn in ("i", "r"):
            return [0xED, 0x57 if sn == "i" else 0x5F]
    if sn == "a":
        if d.kind == "ind" and d.name in ("bc", "de"):
            return [0x02 | RP[d.name] << 4]
        if d.kind == "mem":
            return [0x32, ("w", d.expr)]
        if dn in ("i", "r"):
            return [0xED, 0x47 if dn == "i" else 0x4F]
    if dn in RP or dn in XY:
        pre, code = ([XY[dn]], 2) if dn in XY else ([], RP[dn])
        if s.kind == "imm":
            return pre + [0x01 | code << 4, ("w", s.expr)]
        if s.kind == "mem":
            return (pre + [0x2A, ("w", s.expr)]) if code == 2 else [0xED, 0x4B | code << 4, ("w", s.expr)]
        if dn == "sp" and sn in ("hl", "ix", "iy"):
            return ([XY[sn]] if sn in XY else []) + [0xF9]
    if d.kind == "mem":
        if sn in ("hl", "ix", "iy"):
            return ([XY[sn]] if sn in XY else []) + [0x22, ("w", d.expr)]
        if sn in ("bc", "de", "sp"):
            return [0xED, 0x43 | RP[sn] << 4, ("w", d.expr)]
    raise bad(mn, ops)


ALU = {"add": 0, "adc": 1, "sub": 2, "sbc": 3, "and": 4, "xor": 5, "or": 6, "cp": 7}


def i_alu(mn, ops):
    if len(ops) == 2 and ops[0].reg() in ("hl", "ix", "iy") and mn in ("add", "adc", "sbc"):
        d, sn = ops[0].name, ops[1].reg()
        if mn == "add":
            if d == "hl" and sn in RP:
                return [0x09 | RP[sn] << 4]
            if d in XY and sn in ("bc", "de", "sp"):
                return [XY[d], 0x09 | RP[sn] << 4]
            if d in XY and sn == d:
                return [XY[d], 0x29]
        elif d == "hl" and sn in RP:
            return [0xED, (0x4A if mn == "adc" else 0x42) | RP[sn] << 4]
        raise bad(mn, ops)
    if len(ops) == 2 and ops[0].reg() == "a":
        s = ops[1]
    elif len(ops) == 1:
        s = ops[0]
    else:
        raise bad(mn, ops)
    o = ALU[mn] << 3
    x = r8(s)
    if x:
        return emit(x[0], x[2], 0x80 | o | x[1])
    if s.kind == "imm":
        return [0xC6 | o, ("b", s.expr)]
    raise bad(mn, ops)


def i_incdec(mn, ops):
    if len(ops) == 1:
        op, dec = ops[0], mn == "dec"
        x = r8(op)
        if x:
            return emit(x[0], x[2], (0x05 if dec else 0x04) | x[1] << 3)
        if op.reg() in RP:
            return [(0x0B if dec else 0x03) | RP[op.name] << 4]
        if op.reg() in XY:
            return [XY[op.name], 0x2B if dec else 0x23]
    raise bad(mn, ops)


ROT = {"rlc": 0, "rrc": 1, "rl": 2, "rr": 3, "sla": 4, "sra": 5, "sll": 6, "sl1": 6, "sli": 6, "srl": 7}


def plain(y):
    return y is not None and y[0] is None and y[1] != 6


def i_rot(mn, ops):
    o = ROT[mn] << 3
    x = r8(ops[0]) if ops else None
    if len(ops) == 1 and x and not half(x):
        return [x[0], 0xCB, ("d", x[2]), o | 6] if x[0] else [0xCB, o | x[1]]
    if len(ops) == 2 and x and x[0] and x[1] == 6 and plain(r8(ops[1])):     # (IX+d),r: the result into r too
        return [x[0], 0xCB, ("d", x[2]), o | r8(ops[1])[1]]
    raise bad(mn, ops)


def i_bit(mn, ops):
    base = {"bit": 0x40, "res": 0x80, "set": 0xC0}[mn]
    if len(ops) in (2, 3) and ops[0].kind == "imm":
        n, x = ops[0].expr, r8(ops[1])
        if x and not half(x):
            if len(ops) == 2:
                return [x[0], 0xCB, ("d", x[2]), ("bit", base | 6, n)] if x[0] else [0xCB, ("bit", base | x[1], n)]
            if mn != "bit" and x[0] and plain(r8(ops[2])):
                return [x[0], 0xCB, ("d", x[2]), ("bit", base | r8(ops[2])[1], n)]
    raise bad(mn, ops)


def cond(op, allowed=CC):
    return CC[op.name] if op.kind == "reg" and op.name in allowed else None


def i_jp(mn, ops):
    if len(ops) == 1:
        o = ops[0]
        if o.kind in ("reg", "ind") and o.name == "hl":
            return [0xE9]
        if o.kind in ("reg", "ind") and o.name in XY:
            return [XY[o.name], 0xE9]
        if o.kind == "imm":
            return [0xC3, ("w", o.expr)]
    elif len(ops) == 2 and cond(ops[0]) is not None and ops[1].kind == "imm":
        return [0xC2 | cond(ops[0]) << 3, ("w", ops[1].expr)]
    raise bad(mn, ops)


def i_jr(mn, ops):
    if len(ops) == 1 and ops[0].kind == "imm":
        return [0x18, ("rel", ops[0].expr, "JR")]
    if len(ops) == 2 and ops[1].kind == "imm" and cond(ops[0], ("nz", "z", "nc", "c")) is not None:
        return [0x20 | cond(ops[0]) << 3, ("rel", ops[1].expr, "JR")]
    raise bad(mn, ops)


def i_djnz(mn, ops):
    if len(ops) == 1 and ops[0].kind == "imm":
        return [0x10, ("rel", ops[0].expr, "DJNZ")]
    raise bad(mn, ops)


def i_call(mn, ops):
    if len(ops) == 1 and ops[0].kind == "imm":
        return [0xCD, ("w", ops[0].expr)]
    if len(ops) == 2 and cond(ops[0]) is not None and ops[1].kind == "imm":
        return [0xC4 | cond(ops[0]) << 3, ("w", ops[1].expr)]
    raise bad(mn, ops)


def i_ret(mn, ops):
    if not ops:
        return [0xC9]
    if len(ops) == 1 and cond(ops[0]) is not None:
        return [0xC0 | cond(ops[0]) << 3]
    raise bad(mn, ops)


def i_rst(mn, ops):
    if len(ops) == 1 and ops[0].kind == "imm":
        return [("rst", ops[0].expr)]
    raise bad(mn, ops)


def i_im(mn, ops):
    if len(ops) == 1 and ops[0].kind == "imm":
        return [0xED, ("im", ops[0].expr)]
    raise bad(mn, ops)


def i_stack(mn, ops):
    if len(ops) == 1:
        r = ops[0].reg()
        if r in RP2:
            return [(0xC5 if mn == "push" else 0xC1) | RP2[r] << 4]
        if r in XY:
            return [XY[r], 0xE5 if mn == "push" else 0xE1]
    raise bad(mn, ops)


def i_ex(mn, ops):
    if len(ops) == 2:
        a, b = [(o.kind, o.name) for o in ops]
        if {a, b} == {("reg", "de"), ("reg", "hl")}:
            return [0xEB]
        if a == ("reg", "af") and b in (("reg", "af'"), ("reg", "af")):
            return [0x08]
        if ("ind", "sp") in (a, b):
            o = b if a == ("ind", "sp") else a
            if o == ("reg", "hl"):
                return [0xE3]
            if o[0] == "reg" and o[1] in XY:
                return [XY[o[1]], 0xE3]
    raise bad(mn, ops)


def i_in(mn, ops):
    if len(ops) == 1 and ops[0].kind == "ind" and ops[0].name == "c":
        return [0xED, 0x70]
    if len(ops) == 2:
        d, s = ops
        if s.kind == "ind" and s.name == "c":
            if d.reg() in R8:
                return [0xED, 0x40 | R8[d.name] << 3]
            if d.text.lower() == "f":
                return [0xED, 0x70]
        if d.reg() == "a" and s.kind == "mem":
            return [0xDB, ("b", s.expr)]
    raise bad(mn, ops)


def i_out(mn, ops):
    if len(ops) == 2:
        d, s = ops
        if d.kind == "ind" and d.name == "c":
            if s.reg() in R8:
                return [0xED, 0x41 | R8[s.name] << 3]
            if s.kind == "imm":
                return [0xED, 0x71, ("zero", s.expr)]
        if d.kind == "mem" and s.reg() == "a":
            return [0xD3, ("b", d.expr)]
    raise bad(mn, ops)


SIMPLE = {
    "nop": [0x00], "rlca": [0x07], "rrca": [0x0F], "rla": [0x17], "rra": [0x1F], "daa": [0x27], "cpl": [0x2F],
    "scf": [0x37], "ccf": [0x3F], "halt": [0x76], "exx": [0xD9], "di": [0xF3], "ei": [0xFB],
    "neg": [0xED, 0x44], "retn": [0xED, 0x45], "reti": [0xED, 0x4D], "rrd": [0xED, 0x67], "rld": [0xED, 0x6F],
    "ldi": [0xED, 0xA0], "cpi": [0xED, 0xA1], "ini": [0xED, 0xA2], "outi": [0xED, 0xA3],
    "ldd": [0xED, 0xA8], "cpd": [0xED, 0xA9], "ind": [0xED, 0xAA], "outd": [0xED, 0xAB],
    "ldir": [0xED, 0xB0], "cpir": [0xED, 0xB1], "inir": [0xED, 0xB2], "otir": [0xED, 0xB3],
    "lddr": [0xED, 0xB8], "cpdr": [0xED, 0xB9], "indr": [0xED, 0xBA], "otdr": [0xED, 0xBB],
}


def i_simple(mn, ops):
    if ops:
        raise Bad(f"'{mn.upper()}' takes no operands")
    return list(SIMPLE[mn])


INSTRUCTIONS = {"ld": i_ld, "inc": i_incdec, "dec": i_incdec, "jp": i_jp, "jr": i_jr, "djnz": i_djnz,
                "call": i_call, "ret": i_ret, "rst": i_rst, "im": i_im, "push": i_stack, "pop": i_stack,
                "ex": i_ex, "in": i_in, "out": i_out, "bit": i_bit, "res": i_bit, "set": i_bit}
INSTRUCTIONS.update({k: i_alu for k in ALU})
INSTRUCTIONS.update({k: i_rot for k in ROT})
INSTRUCTIONS.update({k: i_simple for k in SIMPLE})
DIRECTIVES = {"org", "db", "defb", "byte", "dm", "defm", "dc", "dw", "defw", "word", "ds", "defs", "equ", "align",
              "assert", "incbin", "include", "if", "ifdef", "ifndef", "else", "endif", "end"}


def encode(mn, text):
    """An instruction's parts: bytes, and values that pass 2 fills in."""
    return INSTRUCTIONS[mn](mn, [operand(a) for a in split_args(text)])


# ---- a line: its label, its mnemonic, its operands ----

LABEL_COLON = re.compile(r"\s*(" + NAME.pattern + r")\s*:")
NAME_EQU = re.compile(r"\s*(" + NAME.pattern + r")\s*(=(?!=)|[Ee][Qq][Uu]\b)")


def split_line(text):
    """(label, mnemonic, operands): a label ends with ':' or starts at column 0; the mnemonic is lowercase; None when
    the line has none."""
    body = strip_comment(text).rstrip()
    if not body.strip():
        return None, None, ""
    label, rest = None, body
    m = LABEL_COLON.match(body) or NAME_EQU.match(body)
    if m:
        label, rest = m.group(1), body[m.end(1):].lstrip()
        if rest.startswith(":"):
            rest = rest[1:]
    elif not body[0].isspace():
        m = NAME.match(body)
        if not m:
            raise AsmError("a label or an instruction expected")
        if m.group(0).lower() not in INSTRUCTIONS and m.group(0).lower() not in DIRECTIVES:
            label, rest = m.group(0), body[m.end():]
    rest = rest.strip()
    if not rest:
        return label, None, ""
    if rest.startswith("=") and not rest.startswith("=="):
        return label, "equ", rest[1:].strip()
    m = re.match(r"([A-Za-z_][A-Za-z0-9_]*)(.*)$", rest, re.S)
    if not m or (m.group(2) and not m.group(2)[0].isspace() and m.group(2)[0] != "("):
        raise AsmError(f"'{rest.split()[0]}' is not an instruction")
    return label, m.group(1).lower(), m.group(2).strip()


# ---- the assembler ----

class Stmt:
    __slots__ = ("loc", "addr", "parts", "scope", "size", "out", "equ")

    def __init__(self, loc, addr, parts, scope, size):
        self.loc, self.addr, self.parts, self.scope, self.size = loc, addr, parts, scope, size
        self.out, self.equ = [], None


class Cond:
    __slots__ = ("parent", "cond", "in_else")

    def __init__(self, parent, c):
        self.parent, self.cond, self.in_else = parent, c, False

    def active(self):
        return self.parent and self.cond != self.in_else


def size_of(p):
    if isinstance(p, int):
        return 1
    k = p[0]
    if k == "w":
        return 2
    if k == "raw":
        return len(p[1])
    if k == "fill":
        return p[2]
    if k == "skip":
        return p[1]
    if k in ("zero", "assert"):
        return 0
    return 1


class Assembler:
    def __init__(self, defines=()):
        self.syms, self.kinds, self.where, self.order = {}, {}, {}, []
        self.pending, self.deferred = {}, []
        self.errors, self.stmts = [], []
        self.pc, self.scope, self.ifs, self.ended = 0, "", [], False
        self.mem, self.owner, self.top = bytearray(0x10000), [None] * 0x10000, 0
        for name, value in defines:
            self.syms[name], self.kinds[name], self.where[name] = value, "define", ("-D", 0, "")

    def error(self, loc, msg):
        self.errors.append(f"{loc[0]}:{loc[1]}: {msg}\n    {loc[2].strip()}" if loc[1] else f"{loc[0]}: {msg}")

    # -- pass 1: the addresses and the labels --

    def file(self, path, depth=0, text=None):
        if text is None:
            try:
                with open(path, encoding="utf-8") as f:
                    text = f.read()
            except (OSError, UnicodeDecodeError) as e:
                raise AsmError(f"cannot read {path}: {e}")
        lines = text.split("\n")
        if lines and lines[-1] == "":
            lines.pop()
        ifs = len(self.ifs)
        n = 0
        for n, line in enumerate(lines, 1):
            if self.ended:
                return
            loc = (path, n, line.rstrip("\r"))
            try:
                self.line(loc, depth)
            except AsmError as e:
                self.error(loc, str(e))
        if len(self.ifs) > ifs:
            self.error((path, n, lines[-1] if lines else ""), "IF without ENDIF")
            del self.ifs[ifs:]

    def active(self):
        return not self.ifs or self.ifs[-1].active()

    def line(self, loc, depth):
        if not self.active():
            try:
                label, mn, ops = split_line(loc[2])
            except AsmError:
                return
            if mn in ("if", "ifdef", "ifndef"):
                self.ifs.append(Cond(False, False))
            elif mn in ("else", "endif"):
                self.cond_end(mn)
            return
        label, mn, ops = split_line(loc[2])
        if mn in ("if", "ifdef", "ifndef", "else", "endif"):
            if label:
                raise AsmError(f"a label on {mn.upper()}")
            if mn == "if":
                c = Cond(True, False)
                self.ifs.append(c)              # opened even when its value fails: its ENDIF still closes it
                c.cond = self.value1(ops) != 0
            elif mn in ("ifdef", "ifndef"):
                if not LABEL.fullmatch(ops):
                    raise AsmError(f"{mn.upper()} takes a name")
                k = self.key(ops)
                self.ifs.append(Cond(True, (k in self.syms or k in self.pending) == (mn == "ifdef")))
            else:
                self.cond_end(mn)
            return
        if mn == "equ":
            if not label:
                raise AsmError("EQU needs a name")
            self.equ(label, ops, loc)
            return
        if mn == "org":
            v = self.value1(ops)
            if not 0 <= v <= 0xFFFF:
                raise AsmError(f"ORG {v}: outside 0-0xFFFF")
            self.pc = v
            if label:
                self.define(label, self.pc, "label", loc)
            self.stmt(loc, [])
            return
        if mn == "align":
            args = split_args(ops)
            if len(args) not in (1, 2):
                raise AsmError("ALIGN takes a size and, optionally, a fill")
            n = self.value1(args[0])
            if not 1 <= n <= 0x10000:
                raise AsmError(f"ALIGN {n}: outside 1-65536")
            pad = -self.pc % n
            self.stmt(loc, [("fill", parse_expr(args[1]), pad)] if len(args) == 2 else [("skip", pad)])
            if label:
                self.define(label, self.pc, "label", loc)
            return
        if label:
            self.define(label, self.pc, "label", loc)
        if mn is None:
            self.stmt(loc, [])
        elif mn == "end":
            self.stmt(loc, [])
            self.ended = True
        elif mn == "include":
            name = self.path_arg(ops, "INCLUDE")
            self.stmt(loc, [])
            if depth >= 16:
                raise AsmError("INCLUDE: nested too deep")
            path = os.path.join(os.path.dirname(loc[0]), name)
            if not os.path.isfile(path):
                raise AsmError(f"INCLUDE: no file {path}")
            self.file(path, depth + 1)
        elif mn in DIRECTIVES:
            self.stmt(loc, self.data(mn, ops, loc))
        elif mn in INSTRUCTIONS:
            self.stmt(loc, encode(mn, ops))
        else:
            raise AsmError(f"'{mn.upper()}' is not an instruction")

    def cond_end(self, mn):
        if not self.ifs:
            raise AsmError(f"{mn.upper()} without IF")
        if mn == "endif":
            self.ifs.pop()
        elif self.ifs[-1].in_else:
            raise AsmError("a second ELSE")
        else:
            self.ifs[-1].in_else = True

    def stmt(self, loc, parts):
        n = sum(size_of(p) for p in parts)
        if self.pc + n > 0x10000:
            raise AsmError("past 0xFFFF")
        st = Stmt(loc, self.pc, parts, self.scope, n)
        self.stmts.append(st)
        self.pc += n
        return st

    def key(self, name):
        return self.scope + name if name.startswith(".") else name

    def define(self, name, value, kind, loc):
        if not LABEL.fullmatch(name):
            raise AsmError(f"'{name}': a label is a name, or .name for a local one")
        if name.lower() in WORDS:
            raise AsmError(f"'{name}' is a register's name")
        k = self.key(name)
        if k in self.syms or k in self.pending:
            w = self.where.get(k) or self.pending.get(k)
            raise AsmError(f"'{name}' is already defined ({w[0]}:{w[1]})")
        if kind is not None:
            self.syms[k], self.kinds[k], self.where[k] = value, kind, loc
            self.order.append(k)
        if kind == "label" and not name.startswith("."):
            self.scope = name
        return k

    def equ(self, name, text, loc):
        e = parse_expr(text)
        st = self.stmt(loc, [])
        try:
            v = evaluate(e, Env(self.syms, self.scope, self.pc))
        except Undefined:
            k = self.define(name, None, None, loc)
            self.pending[k] = loc
            self.order.append(k)
            self.deferred.append((k, e, self.scope, self.pc, loc))
            st.equ = k
            return
        st.equ = self.define(name, v, "equ", loc)

    def value1(self, text):
        """A value pass 1 needs: from names defined above (an EQU above that named what came after it included)."""
        e = parse_expr(text)
        for again in (True, False):
            try:
                return evaluate(e, Env(self.syms, self.scope, self.pc))
            except Undefined as u:
                if not (again and self.deferred and self.settle()):
                    raise AsmError(f"'{u.name}' is not known here: ORG, DS, ALIGN, IF and INCBIN take values defined "
                                   "above them")

    def path_arg(self, text, what):
        args = split_args(text)
        b = whole_string(args[0]) if args else None
        if b is None:
            raise AsmError(f"{what} takes a file's name in quotes")
        return bytes(b).decode("latin-1")

    def data(self, mn, ops, loc):
        args = split_args(ops)
        if mn in ("db", "defb", "byte", "dm", "defm", "dc"):
            if not args:
                raise AsmError(f"{mn.upper()} takes values")
            parts = []
            for a in args:
                b = whole_string(a)
                if b is None:
                    parts.append(("b", parse_expr(a)))
                    continue
                if mn == "dc":
                    if not b:
                        raise AsmError("DC: an empty string")
                    b[-1] |= 0x80
                parts.append(("raw", bytes(b)))
            return parts
        if mn in ("dw", "defw", "word"):
            if not args:
                raise AsmError(f"{mn.upper()} takes values")
            return [("w", parse_expr(a)) for a in args]
        if mn in ("ds", "defs"):
            if len(args) not in (1, 2):
                raise AsmError(f"{mn.upper()} takes a count and, optionally, a fill")
            n = self.value1(args[0])
            if not 0 <= n <= 0x10000:
                raise AsmError(f"{mn.upper()} {n}: outside 0-65536")
            return [("fill", parse_expr(args[1]) if len(args) == 2 else ZERO, n)]
        if mn == "assert":
            if len(args) not in (1, 2):
                raise AsmError("ASSERT takes a value and, optionally, a message")
            msg = args[0]
            if len(args) == 2:
                b = whole_string(args[1])
                if b is None:
                    raise AsmError("ASSERT's message is a string")
                msg = bytes(b).decode("latin-1")
            return [("assert", parse_expr(args[0]), msg)]
        if mn == "incbin":
            if len(args) not in (1, 2, 3):
                raise AsmError("INCBIN takes a file's name and, optionally, an offset and a length")
            path = os.path.join(os.path.dirname(loc[0]), self.path_arg(ops, "INCBIN"))
            try:
                with open(path, "rb") as f:
                    data = f.read()
            except OSError as e:
                raise AsmError(f"INCBIN: cannot read {path}: {e.strerror}")
            off = self.value1(args[1]) if len(args) > 1 else 0
            n = self.value1(args[2]) if len(args) > 2 else len(data) - off
            if not (0 <= off <= len(data) and 0 <= n <= len(data) - off):
                raise AsmError(f"INCBIN: {path} has {len(data)} bytes")
            return [("raw", data[off:off + n])]
        raise AsmError(f"'{mn.upper()}' is not an instruction")

    # -- between the passes: EQUs that name what comes below them --

    def settle(self):
        """The deferred EQUs whose names are known now; True when any was."""
        progress, any_done = True, False
        while self.deferred and progress:
            progress = False
            for d in list(self.deferred):
                k, e, scope, pc, loc = d
                try:
                    v = evaluate(e, Env(self.syms, scope, pc))
                except Undefined:
                    continue
                except AsmError as err:
                    self.error(loc, str(err))
                    v = 0
                self.syms[k], self.kinds[k], self.where[k] = v, "equ", loc
                del self.pending[k]
                self.deferred.remove(d)
                progress = any_done = True
        return any_done

    def resolve(self):
        self.settle()
        for k, e, scope, pc, loc in self.deferred:
            try:
                evaluate(e, Env(self.syms, scope, pc))
            except Undefined as u:
                circle = (scope + u.name if u.name.startswith(".") else u.name) in self.pending
                self.error(loc, f"'{u.name}': EQUs that name each other in a circle" if circle else str(u))

    # -- pass 2: the bytes --

    def emit(self, st):
        env = Env(self.syms, st.scope, st.addr)
        a, end = st.addr, st.addr + st.size
        for p in st.parts:
            if isinstance(p, int):
                bs = [p]
            else:
                k = p[0]
                if k == "skip":
                    a += p[1]
                    continue
                if k == "raw":
                    bs = p[1]
                elif k == "fill":
                    bs = bytes([byte(evaluate(p[1], env))]) * p[2]
                elif k == "b":
                    bs = [byte(evaluate(p[1], env))]
                elif k == "w":
                    v = evaluate(p[1], env)
                    if not -0x8000 <= v <= 0xFFFF:
                        raise AsmError(f"{v} does not fit a word")
                    bs = [v & 0xFF, (v >> 8) & 0xFF]
                elif k == "d":
                    v = evaluate(p[1], env)
                    if not -128 <= v <= 127:
                        raise AsmError(f"(IX+d) out of range: d = {v} (-128..127)")
                    bs = [v & 0xFF]
                elif k == "rel":
                    t = evaluate(p[1], env)
                    if not 0 <= t <= 0xFFFF:
                        raise AsmError(f"{p[2]} to {t}: outside 0-0xFFFF")
                    e = t - end
                    e = e - 0x10000 if e > 0x7FFF else e + 0x10000 if e < -0x8000 else e
                    if not -128 <= e <= 127:
                        raise AsmError(f"{p[2]} out of range: the target is {e:+d} bytes away (-128..+127)")
                    bs = [e & 0xFF]
                elif k == "rst":
                    v = evaluate(p[1], env)
                    if v not in range(0, 0x40, 8):
                        raise AsmError(f"RST {v}: RST takes 0x00 0x08 0x10 0x18 0x20 0x28 0x30 0x38")
                    bs = [0xC7 | v]
                elif k == "im":
                    v = evaluate(p[1], env)
                    if v not in (0, 1, 2):
                        raise AsmError(f"IM {v}: IM takes 0, 1 or 2")
                    bs = [(0x46, 0x56, 0x5E)[v]]
                elif k == "bit":
                    v = evaluate(p[2], env)
                    if not 0 <= v <= 7:
                        raise AsmError(f"bit {v}: a bit is 0-7")
                    bs = [p[1] | v << 3]
                elif k == "zero":
                    if evaluate(p[1], env) != 0:
                        raise AsmError("OUT (C),n sends only 0")
                    continue
                elif k == "assert":
                    if not evaluate(p[1], env):
                        raise AsmError(f"ASSERT failed: {p[2]}")
                    continue
                else:
                    raise AssertionError(k)
            for b in bs:
                o = self.owner[a]
                if o is not None:
                    raise AsmError(f"0x{a:04X} is written twice: first by {o.loc[0]}:{o.loc[1]}")
                self.mem[a], self.owner[a] = b, st
                st.out.append(b)
                a += 1
                self.top = max(self.top, a)

    def run(self, path, text=None):
        try:
            self.file(path, 0, text)
        except AsmError as e:
            self.errors.append(f"{path}: {e}")
        if self.errors:
            return False
        self.resolve()
        if self.errors:
            return False
        for st in self.stmts:
            try:
                self.emit(st)
            except AsmError as e:
                self.error(st.loc, str(e))
        return not self.errors

    def image(self, size=None, fill=0xFF):
        if size is None:
            size = self.top
            if not size:
                raise AsmFailed(["nothing assembled: no bytes"])
        if not 1 <= size <= 0x10000:
            raise AsmFailed([f"--size {size}: outside 1-65536"])
        if self.top > size:
            a = next(i for i in range(size, 0x10000) if self.owner[i])
            st = self.owner[a]
            raise AsmFailed([f"{st.loc[0]}:{st.loc[1]}: 0x{a:04X} is past the image's {size} bytes\n    "
                             f"{st.loc[2].strip()}"])
        img = bytearray([fill]) * size
        for a in range(size):
            if self.owner[a]:
                img[a] = self.mem[a]
        return bytes(img)

    def exports(self):
        """The global names (labels and EQUs; not -D's), as C names, in the source's order."""
        out, seen = [], {}
        for k in self.order:
            if "." in k or self.kinds.get(k) not in ("label", "equ"):
                continue
            c = re.sub(r"[^A-Za-z0-9]", "_", k).upper()
            if c in seen:
                raise AsmFailed([f"'{seen[c]}' and '{k}' give the same name {c} in the header"])
            seen[c] = k
            out.append((k, c, self.syms[k]))
        return out

    def listing(self):
        rows = []
        for st in self.stmts:
            text = st.loc[2]
            if st.equ is not None:
                v = self.syms.get(st.equ)
                rows.append(f"{'= ' + format_value(v) if v is not None else '':<19}{text}")
                continue
            b = st.out
            first = True
            for i in range(0, max(len(b), 1), 4):
                if i >= 16:
                    rows.append(f"{'':6}... ({len(b)} bytes)")
                    break
                chunk = " ".join(f"{x:02X}" for x in b[i:i + 4])
                rows.append(f"{st.addr + i:04X}  {chunk:<11}  {text if first else ''}".rstrip())
                first = False
        return "\n".join(rows) + "\n"


def byte(v):
    if not -128 <= v <= 255:
        raise AsmError(f"{v} does not fit a byte")
    return v & 0xFF


def format_value(v):
    return f"0x{v:04X}u" if v >= 0 else f"({v})"


def assemble(path, text=None, defines=()):
    """An Assembler that has run both passes; AsmFailed with the errors."""
    asm = Assembler(defines)
    if not asm.run(path, text):
        raise AsmFailed(asm.errors)
    return asm


def header(asm, img, name, prefix, src):
    rows = ["/* SPDX-License-Identifier: GPL-3.0-only",
            " * Copyright (C) 2026 Vasily Kazantsev */",
            f"/* generated by tools/zxasm.py from {os.path.basename(src)}: do not edit */",
            f"static const uint8_t {name}[{len(img)}] = {{"]
    for i in range(0, len(img), 16):
        rows.append("    " + ", ".join(f"0x{b:02X}" for b in img[i:i + 16]) + ",")
    rows.append("};")
    rows += [f"#define {prefix}{c} {format_value(v)}" for _, c, v in asm.exports()]
    return "\n".join(rows) + "\n"


def number(s):
    t = s.strip()
    k = 1024 if t[-1:] in ("k", "K") else 1
    return int(t[:-1] if k > 1 else t, 0) * k


def main(argv=None):
    ap = argparse.ArgumentParser(prog="zxasm.py", description="ZX/FM's Z80 assembler: SRC.asm into a C header.")
    ap.add_argument("src")
    ap.add_argument("out", help="the C header")
    ap.add_argument("--bin", help="the raw image too")
    ap.add_argument("--lst", help="a listing: addresses, bytes, lines")
    ap.add_argument("--name", help="the array's name (default: OUT's file name)")
    ap.add_argument("--prefix", help="the #defines' prefix (default: NAME in capitals and _)")
    ap.add_argument("--size", type=number, help="the image's size (default: up to the last byte written)")
    ap.add_argument("--fill", type=number, default=0xFF, help="the bytes never written (default 0xFF)")
    ap.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME[=VALUE]",
                    help="a name for IF, IFDEF and expressions (default value 1)")
    a = ap.parse_args(argv)
    name = a.name or re.sub(r"[^A-Za-z0-9_]", "_", os.path.splitext(os.path.basename(a.out))[0]).lower()
    if re.match(r"[0-9]", name):
        name = "_" + name
    prefix = a.prefix if a.prefix is not None else name.upper() + "_"
    try:
        if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", name) or not re.fullmatch(r"[A-Za-z0-9_]*", prefix):
            raise AsmFailed([f"--name {name} / --prefix {prefix}: not a C name"])
        if not 0 <= a.fill <= 255:
            raise AsmFailed([f"--fill {a.fill}: not a byte"])
        defines = []
        for d in a.defines:
            n, _, v = d.partition("=")
            if not LABEL.fullmatch(n) or n.startswith("."):
                raise AsmFailed([f"-D {d}: not a name"])
            try:
                defines.append((n, evaluate(parse_expr(v), Env({}, "", 0)) if v else 1))
            except AsmError as e:
                raise AsmFailed([f"-D {d}: {e}"])
        asm = assemble(a.src, defines=defines)
        img = asm.image(a.size, a.fill)
        text = header(asm, img, name, prefix, a.src)
    except AsmFailed as e:
        for m in e.errors[:100]:
            print(m, file=sys.stderr)
        if len(e.errors) > 100:
            print(f"... {len(e.errors) - 100} errors more", file=sys.stderr)
        print(f"zxasm: {len(e.errors)} error{'s' if len(e.errors) != 1 else ''}, nothing written", file=sys.stderr)
        return 1
    with open(a.out, "w") as f:
        f.write(text)
    if a.bin:
        with open(a.bin, "wb") as f:
            f.write(img)
    if a.lst:
        with open(a.lst, "w") as f:
            f.write(asm.listing())
    return 0


if __name__ == "__main__":
    sys.exit(main())
