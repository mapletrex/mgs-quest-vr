#!/usr/bin/env python3
"""Translate the PS1 GTE inline-assembly macros (inline_n.h / inline_x.h) to portable C.

Usage: gte_asm2c.py OUT.h IN.h [IN.h ...]
The output calls PsyCross's software GTE (MTC2/MFC2/CTC2/CFC2/doCOP2).
Generated at build time from a fetched checkout; do not commit the output.
"""
import re, sys

MASK = {"lw": "u32", "lh": "s16", "lhu": "u16", "lb": "s8", "lbu": "u8"}
STORE = {"sw": "u32", "sh": "u16", "sb": "u8"}

class Unsupported(Exception):
    pass

def macros(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"\\[ \t]*\n", " ", text)
    for line in text.splitlines():
        m = re.match(r"\s*#\s*define\s+(\w+)\s*(\([^)]*\))?\s*(.*)", line)
        if m:
            yield m[1], m[2], m[3].strip()

def translate(params, body):
    m = re.match(r"__asm__\s+(?:volatile\s*)?\((.*)\)\s*;?\s*$", body)
    if not m:
        raise Unsupported("not an asm statement")
    inner = m[1]
    # split into code : outputs : inputs : clobbers, ignoring colons in strings
    parts, cur, q = [], "", False
    for ch in inner:
        if ch == '"':
            q = not q
        if ch == ":" and not q:
            parts.append(cur); cur = ""
        else:
            cur += ch
    parts.append(cur)
    # A missing ';' between adjacent strings is a newline-less join in the source; treat as a break.
    code = ";".join(re.findall(r'"([^"]*)"', parts[0]))
    ops, out = [], []
    for sect, is_out in ((1, True), (2, False)):
        if len(parts) > sect:
            for c, e in re.findall(r'"([^"]*)"\s*\(\s*([^()]*(?:\([^()]*\)[^()]*)*)\)', parts[sect]):
                if is_out and "=" not in c or "m" in c.replace("memory", ""):
                    raise Unsupported("constraint " + c)
                ops.append((e.strip(), is_out))
    regs = set()
    def ref(tok):
        tok = tok.strip()
        if tok.startswith("%"):
            n = int(tok[1:])
            return "g_op%d" % n
        if re.fullmatch(r"\$(\d+|zero)", tok):
            if tok in ("$0", "$zero"):
                return "0u"
            regs.add(tok[1:]); return "g_r" + tok[1:]
        raise Unsupported("operand " + tok)
    def cop(tok):
        m2 = re.fullmatch(r"\$(\d+)", tok.strip())
        if not m2: raise Unsupported("cop reg " + tok)
        return m2[1]
    def imm(tok):
        try: return str(int(tok.strip(), 0))
        except ValueError: raise Unsupported("imm " + tok)
    def mem(tok, ty):
        m2 = re.fullmatch(r"\s*(-?\w*)\s*\(\s*(%\d+)\s*\)\s*", tok)
        if not m2: raise Unsupported("address " + tok)
        return "*(gte_%s *)(g_op%s + %s)" % (ty, m2[2][1:], m2[1] or "0")
    ptr = set(re.findall(r"\(\s*%(\d+)\s*\)", code))
    body_c = []
    for ins in code.split(";"):
        ins = ins.strip()
        if not ins or ins == "nop":
            continue
        op, _, rest = ins.partition(" ")
        a = [x.strip() for x in rest.split(",")]
        if op == "lwc2": s = "MTC2(%s, %s)" % (mem(a[1], "u32"), cop(a[0]))
        elif op == "swc2": s = "%s = MFC2(%s)" % (mem(a[1], "u32"), cop(a[0]))
        elif op == "mtc2": s = "MTC2(%s, %s)" % (ref(a[0]), cop(a[1]))
        elif op == "ctc2": s = "CTC2(%s, %s)" % (ref(a[0]), cop(a[1]))
        elif op == "mfc2": s = "%s = MFC2(%s)" % (ref(a[0]), cop(a[1]))
        elif op == "cfc2": s = "%s = CFC2(%s)" % (ref(a[0]), cop(a[1]))
        elif op in MASK: s = "%s = (gte_u32)%s%s" % (ref(a[0]), "(gte_s32)" if MASK[op][0] == "s" else "", mem(a[1], MASK[op]))
        elif op in STORE: s = "%s = (gte_%s)%s" % (mem(a[1], STORE[op]), STORE[op], ref(a[0]))
        elif op in ("sll", "srl"): s = "%s = %s %s %s" % (ref(a[0]), ref(a[1]), "<<" if op == "sll" else ">>", imm(a[2]))
        elif op == "sra": s = "%s = (gte_u32)((gte_s32)%s >> %s)" % (ref(a[0]), ref(a[1]), imm(a[2]))
        elif op in ("addu", "subu", "or", "and"):
            s = "%s = %s %s %s" % (ref(a[0]), ref(a[1]), {"addu": "+", "subu": "-", "or": "|", "and": "&"}[op], ref(a[2]))
        elif op in ("addi", "addiu"): s = "%s = %s + (gte_u32)%s" % (ref(a[0]), ref(a[1]), imm(a[2]))
        elif op == "cop2": s = "doCOP2(%s)" % (ref(a[0]) if a[0].startswith("%") else a[0])
        else: raise Unsupported("instruction " + op)
        body_c.append(s + ";")
    decl, tail = [], []
    for i, (e, is_out) in enumerate(ops):
        if is_out:
            decl.append("gte_u32 g_op%d = 0;" % i); tail.append("(%s) = g_op%d;" % (e, i))
        elif str(i) in ptr:
            decl.append("char *g_op%d = (char *)(%s);" % (i, e))
        else:
            decl.append("gte_u32 g_op%d = (gte_u32)(%s);" % (i, e))
    decl += ["gte_u32 g_r%s = 0;" % r for r in sorted(regs)]
    return "do { " + " ".join(decl + body_c + tail) + " } while (0)"

def main():
    out, bad = [], []
    for path in sys.argv[2:]:
        for name, params, body in macros(open(path, encoding="utf-8", errors="replace").read()):
            if "__asm__" in body:
                try: body = translate(params, body)
                except Unsupported as e:
                    bad.append("%s: %s" % (name, e)); continue
            elif not body:
                continue
            out.append("#undef %s\n#define %s%s %s" % (name, name, params or "", body))
    with open(sys.argv[1], "w") as f:
        f.write("/* Generated by tools/gte_asm2c.py. Do not edit or commit. */\n#ifndef GTE_PORTABLE_H\n#define GTE_PORTABLE_H\n"
                "typedef unsigned int gte_u32; typedef int gte_s32; typedef unsigned short gte_u16;\n"
                "typedef short gte_s16; typedef unsigned char gte_u8; typedef signed char gte_s8;\n"
                '#ifdef __cplusplus\nextern "C" {\n#endif\n'
                "void MTC2(unsigned int value, int reg); unsigned int MFC2(int reg);\n"
                "void CTC2(unsigned int value, int reg); unsigned int CFC2(int reg); int doCOP2(int op);\n"
                "#ifdef __cplusplus\n}\n#endif\n" + "\n".join(out) + "\n#endif\n")
    print("translated %d macros, %d unsupported" % (len(out), len(bad)))
    for b in bad: print("  UNSUPPORTED", b)

if __name__ == "__main__":
    main()
