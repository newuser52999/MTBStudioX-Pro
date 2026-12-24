#!/usr/bin/env python3
"""Checks the main window's controls the way they are created in main.cpp.

Reports controls that overlap, controls past the right edge of the client
area, and command ids used by two different controls. Run from WindowsNext:

    python3 tools/check_window_layout.py

Exits 1 when it finds a problem. Controls created inside simple for loops are
expanded; anything placed by a helper with runtime arguments is skipped.
"""
import collections, re, sys

SOURCE = 'Source/AppShell/main.cpp'
CLIENT_WIDTH = 600  # 636 px window less the vertical scrollbar and border

def split_args(body):
    parts, depth, cur, k = [], 0, '', 0
    while k < len(body):
        c = body[k]
        if c == '"':
            cur += c; k += 1
            while k < len(body) and body[k] != '"':
                if body[k] == '\\':
                    cur += body[k]; k += 1
                cur += body[k]; k += 1
            cur += '"'
        elif c in '([': depth += 1; cur += c
        elif c in ')]': depth -= 1; cur += c
        elif c == ',' and depth == 0: parts.append(cur.strip()); cur = ''
        else: cur += c
        k += 1
    parts.append(cur.strip())
    return parts

def main():
    src = open(SOURCE, encoding='utf-8', errors='replace').read()
    lines = src.split('\n')
    consts = {k: int(v) for k, v in re.findall(r'static constexpr (?:int|UINT) (\w+)=(\d+);', src)}
    controls = []
    for m in re.finditer(r'CreateWindowW\(', src):
        i, depth, start = m.end(), 1, m.end()
        while depth and i < len(src):
            c = src[i]
            if c == '"':
                i += 1
                while i < len(src) and src[i] != '"':
                    i += 2 if src[i] == '\\' else 1
            elif c == '(': depth += 1
            elif c == ')': depth -= 1
            i += 1
        a = split_args(src[start:i - 1])
        if len(a) < 10:
            continue
        line = src.count('\n', 0, m.start()) + 1
        context = ' '.join(lines[max(0, line - 4):line])
        loops = {v: int(n) for v, n in re.findall(r'for\s*\(\s*(?:unsigned|int)\s+(\w+)\s*=\s*0\s*;\s*\w+\s*<\s*(\d+)', context)}
        probe = ','.join(a[3:9])
        used = [v for v in loops if re.search(r'\b' + v + r'\b', probe)]
        combos = [{}]
        for v in used:
            combos = [dict(c, **{v: k}) for c in combos for k in range(loops[v])]
        for combo in combos:
            def value(expr):
                for k, v in consts.items():
                    expr = re.sub(r'\b' + k + r'\b', str(v), expr)
                for k, v in combo.items():
                    expr = re.sub(r'\b' + k + r'\b', str(v), expr)
                expr = expr.replace('static_cast<INT_PTR>', '').replace('reinterpret_cast<HMENU>', '')
                return eval(expr) if re.fullmatch(r'[\d\s+*()\-]+', expr) else None
            x, y, w, h = (value(e) for e in a[3:7])
            id_expr = a[8]
            cid = None if 'nullptr' in id_expr else value(id_expr)
            if None in (x, y, w, h):
                continue
            if a[0] == 'L"COMBOBOX"':
                h = 24  # the given height is the open list
            controls.append((line, a[0], a[1][:30], x, y, w, h, cid))
    problems = 0
    for n, (l1, c1, t1, x1, y1, w1, h1, _) in enumerate(controls):
        if x1 + w1 > CLIENT_WIDTH:
            print(f'past the right edge: line {l1} {c1} {t1} ends at {x1 + w1}'); problems += 1
        for (l2, c2, t2, x2, y2, w2, h2, _) in controls[n + 1:]:
            if x1 < x2 + w2 and x2 < x1 + w1 and y1 < y2 + h2 and y2 < y1 + h1:
                print(f'overlap: line {l1} {t1} and line {l2} {t2}'); problems += 1
    owners = collections.defaultdict(set)
    for line, _, _, _, _, _, _, cid in controls:
        if cid is not None:
            owners[cid].add(line)
    for cid, at in sorted(owners.items()):
        if len(at) > 1:
            print(f'id {cid} is used by controls on lines {sorted(at)}'); problems += 1
    print(f'{len(controls)} controls checked, {problems} problems')
    return 1 if problems else 0

if __name__ == '__main__':
    sys.exit(main())
