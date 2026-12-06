"""Synthetic cross-platform JSON/SQLite/Unicode-path regression."""
import hashlib
import json
import sqlite3
from contextlib import closing
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from offline_index import build_index, helper_path

def main(helper):
    with tempfile.TemporaryDirectory(prefix='vt-index-test-') as tmp:
        root = Path(tmp) / '中文 測試'
        root.mkdir()
        dest = root / '索引輸出'
        source = root / '翻譯包.json'
        source.write_text(json.dumps({'　ＡＢＣ！ ': '測試', '台詞': '翻譯'}, ensure_ascii=False), encoding='utf-8')
        before = hashlib.sha256(source.read_bytes()).digest()
        r = build_index(source, 'PCSG01157', dest, helper)
        assert r.rows == 2 and hashlib.sha256(source.read_bytes()).digest() == before
        with closing(sqlite3.connect(r.pack / 'index.sqlite')) as c:
            assert c.execute('SELECT dst FROM vto_normalized WHERE src=?', ('ABC!',)).fetchone() == ('測試',)
        source2 = root / '預翻譯.sqlite'
        with closing(sqlite3.connect(source2)) as c:
            c.execute('CREATE TABLE artificialtrans(id INTEGER PRIMARY KEY,source TEXT,machineTrans TEXT)')
            c.execute('INSERT INTO artificialtrans(source,machineTrans) VALUES(?,?)', ('原文', '{"rengong":"譯文"}'))
            c.commit()
        before2 = hashlib.sha256(source2.read_bytes()).digest()
        r2 = build_index(source2, 'PCSG00992', dest, helper)
        assert r2.rows == 1 and hashlib.sha256(source2.read_bytes()).digest() == before2
        with closing(sqlite3.connect(r2.pack / 'index.sqlite')) as c:
            assert c.execute('SELECT dst FROM vto_lines WHERE src=?', ('原文',)).fetchone() == ('譯文',)
        bad = root / 'bad.json'; bad.write_text('{', encoding='utf-8')
        prior = set(dest.iterdir())
        try: build_index(bad, 'PCSG01157', dest, helper)
        except ValueError: pass
        else: raise AssertionError('Invalid JSON accepted')
        assert set(dest.iterdir()) == prior
    print('Host index: Unicode paths, JSON, Luna SQLite, normalization, source unchanged, atomic failure PASS')

if __name__ == '__main__':
    main(Path(sys.argv[1]) if len(sys.argv) > 1 else helper_path(ROOT))
