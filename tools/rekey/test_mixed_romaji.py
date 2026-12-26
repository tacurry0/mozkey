"""Synthetic missing-vowel cases using the actual Mozc Roman table.
The independent parser exercises table rules, not the Windows TSF host.
"""
from pathlib import Path
import re,sys,tempfile,unittest,itertools

def generate(src,header,out, double=False):
    rules=[]
    for l in src.read_text(encoding="utf8").splitlines():
        parts=l.split("\t")
        if len(parts) not in (2,3):continue
        raw,kana=parts[:2]
        if re.fullmatch("[a-z]{1,4}",raw) and re.fullmatch("[ぁ-ゖ]{1,3}",kana):
            rules.append((raw,kana,parts[2] if len(parts)==3 else ""))
    rules.sort(key=lambda r:-len(r[0]))
    def parse(raw):
        result=""
        for _ in range(300):
            if not raw:return result
            for key,kana,pending in rules:
                if raw.startswith(key):
                    result+=kana;raw=pending+raw[len(key):];break
            else:
                result+=raw[0];raw=raw[1:]
        raise ValueError("parser loop")
    prefer={"し":"shi","ち":"chi","つ":"tsu","ん":"nn","っ":"xtu","じ":"ji","を":"wo"}
    reverse={}
    for key,kana,pending in rules:
        if not pending and kana not in reverse:reverse[kana]=key
        elif not pending and len(key)<len(reverse[kana]):reverse[kana]=key
    reverse.update(prefer)
    def encode(kana):
        tokens=[]
        while kana:
            for n in (3,2,1):
                if kana[:n] in reverse:
                    k=kana[:n];tokens.append((reverse[k],k));kana=kana[len(k):];break
            else: raise ValueError(kana)
        return tokens
    def phrases(name):
        s=header.read_text(encoding="utf8").split("k"+name+"[]={",1)[1].split("};",1)[0]
        return re.findall(r'\{"([^"]+)","([^"]+)"\}',s)
    p=phrases("Greetings")+[(a+c,b+d) for a,b in phrases("Actions") for c,d in phrases("Endings")]
    rows={}
    clean=0
    for reading,surface in p:
        tokens=encode(reading)
        raw="".join(x for x,_ in tokens)
        if parse(raw)!=reading:continue
        clean+=1
        eligible=[]
        for i,(r,k) in enumerate(tokens[:-1]):
            if len(r)==2:
                if r[0] not in "bcdfghjkmprstwyz" or r[1] not in "aiueo" or len(k)!=1:continue
            elif len(r)==3:
                if r[:2] not in {"sh","ch","ts","ky","gy","hy","my","ry","ny","by","py","sy","ty","zy","dy"} or r[2] not in "aiueo" or len(k) not in (1,2):continue
            else:continue
            eligible.append(i)
        for changed in itertools.combinations(eligible,2 if double else 1):
            if double and changed[1]-changed[0]<3:continue
            typos="".join(r[:-1] if i in changed else r for i,(r,k) in enumerate(tokens))
            mixed="".join(r[:-1] if i in changed else k for i,(r,k) in enumerate(tokens))
            if double and (len(mixed.encode())<24 or len(typos)<12):continue
            if parse(typos)!=mixed:continue
            rows.setdefault((mixed,typos),set()).add(surface)
    with out.open("w",encoding="utf8") as f:
        for (reading,raw),surfaces in sorted(rows.items()):
            f.write(f"{reading}\t{raw}\t{'|'.join(sorted(surfaces))}\n")
    return clean,len(rows)


class MixedRomajiTableTest(unittest.TestCase):
    def test_fixture_is_reproducible(self):
        root=Path(__file__).resolve().parents[2]
        source=root/"src/data/preedit/romanji-hiragana.tsv"
        header=root/"src/engine/rekey_mixed_romaji.h"
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/"cases.tsv"
            clean,total=generate(source,header,out)
            rows=out.read_text(encoding="utf8").splitlines()
            self.assertGreaterEqual(clean,400)
            self.assertGreaterEqual(total,1500)
            self.assertEqual(total,len(rows))
            self.assertEqual(len(rows),len(set(rows)))
            self.assertTrue(any(row=="yろしく\tyroshiku\tよろしく" for row in rows))
            self.assertTrue(any("sh" in row.split("\t")[0] for row in rows))
            double_out=Path(tmp)/"double.tsv"
            double_clean,double_total=generate(source,header,double_out,True)
            double_rows=double_out.read_text(encoding="utf8").splitlines()
            self.assertEqual(clean,double_clean)
            self.assertGreater(double_total,1000)
            self.assertEqual(double_total,len(double_rows))
            self.assertTrue(any("確認してください" in row and "sh" in row for row in double_rows))

if __name__=="__main__":
    if len(sys.argv) in (4,5):
        if len(sys.argv)==5 and sys.argv[4]!="--double":raise SystemExit("unknown argument")
        clean,total=generate(*(Path(a) for a in sys.argv[1:4]),double=len(sys.argv)==5)
        print(f"{clean} complete phrases, {total} independent table-parser missing-vowel cases")
    else:
        unittest.main()
