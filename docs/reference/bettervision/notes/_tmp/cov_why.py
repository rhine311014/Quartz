# -*- coding: utf-8 -*-
# 20261005 ZJH 覆盖率解释器：python cov_why.py <相对路径> <函数名子串>，打印命中证据与命中的笔记行
import sys, os, re, json, collections
sys.path.insert(0, os.path.dirname(__file__))
import coverage as cv

P, SUB = sys.argv[1], sys.argv[2]
manifest = json.load(open(cv.MANIFEST, encoding='utf-8'))
notes = cv.load_notes()
all_notes = list(notes.values())
shards = []
for s in manifest:
    for fe in s['files']:
        if fe['path'] == P:
            shards.append((s['id'], fe.get('start'), fe.get('end')))
raw = cv.read_source(os.path.join(cv.ROOT, P))
funcs, bal = cv.extract_functions(cv.clean_source(raw))
stem = os.path.splitext(os.path.basename(P))[0]
fext = os.path.splitext(P)[1].lower()
own = [notes[s[0]] for s in shards if s[0] in notes]
own_single = {s['id']: (len(s['files']) == 1) for s in manifest}
for f in funcs:
    if SUB not in f['qname']:
        continue
    ctx = {'shard_nsrc': 99, 'name_cls_count': {}, 'own_single': own_single}
    ev = cv.match(f, P, own, all_notes, ctx)
    print(f['qname'], f['start'], f['end'], cv.classify(f), sorted(ev))
    for n in all_notes:
        keys = cv.note_keys(n, f['cls'], stem)
        isown = n in own
        for row in n.rows:
            hitn = f['name'] in row.toks and bool(keys & row.keys)
            hitr = False
            for (a, b, hs, he) in row.ranges:
                if a <= f['start'] + 2 and b >= f['start'] and cv._ext_ok(he, fext):
                    if hs is not None and hs.lower() != stem.lower():
                        continue
                    if hs is None and not (isown and (own_single.get(n.id) or keys & row.keys)):
                        continue
                    hitr = (a, b, hs, he)
            if hitn or hitr:
                print('   ', n.id, 'name' if hitn else '', hitr or '', '|', ' '.join(sorted(row.toks))[:150])
