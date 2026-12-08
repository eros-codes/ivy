"""Tiny S-expression reader for KiCad library files."""
import re

_TOK = re.compile(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()]+')


def parse(text):
    stack = [[]]
    for m in _TOK.finditer(text):
        t = m.group(0)
        if t == "(":
            stack.append([])
        elif t == ")":
            top = stack.pop()
            stack[-1].append(top)
        else:
            stack[-1].append(t)
    return stack[0][0]


def dump(node, indent=0):
    if not isinstance(node, list):
        return node
    if all(not isinstance(x, list) for x in node):
        return "(" + " ".join(node) + ")"
    pad = "  " * (indent + 1)
    parts = []
    line = "(" + " ".join(x for x in node[:2] if not isinstance(x, list)) if node else "("
    head = []
    rest = []
    for i, x in enumerate(node):
        if isinstance(x, list):
            rest = node[i:]
            break
        head.append(x)
    out = "(" + " ".join(head)
    for x in rest:
        out += "\n" + pad + (dump(x, indent + 1) if isinstance(x, list) else x)
    return out + ")"


def find(node, key):
    return [x for x in node if isinstance(x, list) and x and x[0] == key]


def unq(s):
    return s[1:-1] if s.startswith('"') else s


def library_symbol(libfile, name):
    """Return the symbol node `name` from a .kicad_sym file, flattened if it extends another."""
    root = parse(open(libfile).read())
    syms = {unq(s[1]): s for s in find(root, "symbol")}
    s = syms[name]
    ext = find(s, "extends")
    if not ext:
        return s
    parent = syms[unq(ext[0][1])]
    pname = unq(parent[1])
    out = ["symbol", '"%s"' % name]
    for x in parent[2:]:
        if isinstance(x, list) and x[0] == "symbol":
            sub = list(x)
            sub[1] = '"%s"' % unq(sub[1]).replace(pname, name, 1)
            out.append(sub)
        elif isinstance(x, list) and x[0] == "property":
            continue
        else:
            out.append(x)
    for x in s[2:]:
        if isinstance(x, list) and x[0] == "property":
            out.append(x)
    return out
