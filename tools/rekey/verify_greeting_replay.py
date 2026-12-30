from pathlib import Path
import json

correct = 'よろしくお願いします'
native = '夜惜しくお願いします'
raw = 'よおしくおねがいします'
layout_set = ('normal', 'live')
modes = ('max','strong','standard','weak','off','private','incognito','spelling_off','code')
allowed = {'f0','f1','cycle','history-after-opt-down'}

def parse(p):
    seq = [l.split('\t') for l in p.read_text().splitlines() if '\t' in l]
    assert seq and seq[0][0]=='rekey-session-v1', p
    assert sum(r[0]=='greeting' for r in seq) >= 29, (p, len(seq))
    return seq[1:]

def pick(seq, tag, name, stage, rank=None):
    out = [r[3:] for r in seq if r[:3] == [tag,name,stage] and
           (rank is None or int(r[3])==rank)]
    assert len(out)==1, (tag,name,stage,rank,out)
    return out[0]

report = {}
for layout in layout_set:
  for mode in modes:
    base = parse(Path(f'final-baseline-{layout}-{mode}.tsv'))
    cand = parse(Path(f'final-candidate-{layout}-{mode}.tsv'))
    choose = mode == 'max'
    if not choose:
      assert base==cand, (layout,mode,[(x,y) for x,y in zip(base,cand) if x!=y][:6])
    else:
      assert [r for r in base if r[1] not in allowed] == [r for r in cand if r[1] not in allowed], (layout,mode,'control delta')
    for name in ('f0','f1'):
      assert pick(cand,'greeting',name,'enter-without-space') == ['0','1','', native if layout=='live' else raw]
      assert pick(cand,'greeting',name,'space')[1] == '0', (layout,mode,name)
      assert pick(base,'row',name,'space',1)[1] == '夜'
      if choose:
        assert pick(cand,'row',name,'space',1) == ['1',correct,'Rekey 読み補正']
        assert pick(cand,'row',name,'space',2)[1:] == ['夜','']
        assert pick(cand,'greeting',name,'enter') == ['0','1','',correct]
        assert pick(cand,'window',name,'space') == ['0',correct,'1']
    if choose:
      assert pick(cand,'greeting','cycle','space2') == ['0','0',native,'']
      assert pick(cand,'greeting','cycle','enter') == ['0','1','',native]
    if mode in ('private','incognito','code','spelling_off','off','weak','standard'):
      assert not any(r[0]=='row' and r[-1]=='Rekey 読み補正' for r in cand)
    report[f'{layout}/{mode}'] = dict(baseline_rows=len(base),candidate_rows=len(cand),allowed_delta=choose)

for layout in layout_set:
  for lane in ('baseline','candidate'):
    cases = parse(Path(f'final-{lane}-{layout}-max.tsv'))
    for guard in ('quoted','space-context-password','committed-suffix'):
      assert pick(cases,'row',guard,'space',1)[1]=='夜'
      assert pick(cases,'greeting',guard,'space')[1]=='0'

print(json.dumps(report,ensure_ascii=False,indent=2))
