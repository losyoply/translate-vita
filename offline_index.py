"""Local export using the same C importer as the PS Vita manager.

The original is never modified. Only a completed, checked pack directory
is published; no selection/config files are generated or overwritten.
"""
from dataclasses import dataclass
from pathlib import Path
import os
import re
import shutil
import sqlite3
import subprocess
import tempfile
import uuid


@dataclass(frozen=True)
class IndexExport:
    folder: Path
    pack: Path
    title: str
    rows: int
    size: int

    @property
    def vita_parent(self):
        return 'ux0:data/VitaTranslateOffline/index/'+self.title+'/'


def helper_path(resources):
    return Path(resources)/'desktop-assets'/('vt-offline-index.exe' if os.name=='nt' else 'vt-offline-index')


def build_index(source,title,destination,helper):
    title=title.strip().upper()
    if not re.fullmatch(r'[A-Z0-9]{9}',title):raise ValueError('請輸入正確的 9 碼遊戲 Title ID，例如 PCSG01157。')
    source=Path(source).expanduser().resolve(strict=True)
    if not source.is_file() or source.suffix.lower() not in ('.json','.sqlite','.sqlite3','.db'):
        raise ValueError('請選擇 JSON 或 SQLite 翻譯包。')
    if len(source.name.encode('utf-8'))>=256 or any(c in source.name for c in '\\:'):
        raise ValueError('翻譯包檔名過長或含不支援的字元，請先重新命名。')
    def check_sidecars():
        if source.suffix.lower()!='.json' and any(Path(str(source)+s).exists() for s in ('-wal','-shm','-journal')):
            raise ValueError('翻譯包仍有 SQLite 暫存檔，請先關閉原翻譯工具並匯出完整資料庫。')
    check_sidecars()
    helper=Path(helper).resolve(strict=True)
    if not helper.is_file():raise ValueError('此版本沒有本機索引工具。')
    dest=Path(destination).expanduser().resolve()
    dest.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.vt-index-',dir=dest) as tmp:
        stage=Path(tmp);work=stage/'work';incoming=work/'import';incoming.mkdir(parents=True)
        before=source.stat();shutil.copyfile(source,incoming/source.name);after=source.stat();check_sidecars()
        if (before.st_size,before.st_mtime_ns,before.st_ino)!=(after.st_size,after.st_mtime_ns,after.st_ino):
            raise ValueError('原始翻譯包在讀取過程中發生變更，請關閉翻譯工具後重試。')
        try:
            proc=subprocess.run([str(helper),str(work),title,source.name],capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=900,**({'creationflags':subprocess.CREATE_NO_WINDOW} if os.name=='nt' else {}))
        except subprocess.TimeoutExpired as e:raise ValueError('建立索引逾時，未輸出不完整資料。') from e
        if proc.returncode:
            detail=re.search(r'Import failed: (-?\d+) detail (-?\d+)',proc.stderr)
            code=detail.group(1) if detail else str(proc.returncode)
            raise ValueError('無法建立索引（錯誤 '+code+'）。請確認為支援的 JSON 或 LunaTranslator SQLite 翻譯包。')
        packs=list((work/'index'/title).iterdir())
        if len(packs)!=1 or not re.fullmatch(r'p[0-9a-f]{16}',packs[0].name) or not packs[0].is_dir():raise ValueError('索引輸出結構驗證失敗。')
        pack=packs[0];db=pack/'index.sqlite'
        if not db.is_file() or list(pack.iterdir())!=[db]:raise ValueError('索引資料庫不完整。')
        con=sqlite3.connect(db.as_uri()+'?mode=ro&immutable=1',uri=True)
        try:
            if con.execute('PRAGMA integrity_check').fetchall()!=[('ok',)] or con.execute('PRAGMA page_size').fetchone()!=(4096,):raise ValueError('索引完整性檢查失敗。')
            if con.execute('SELECT title FROM vto_meta').fetchall()!=[(title,)]:raise ValueError('索引遊戲 ID 不符。')
            meta=con.execute('SELECT source_name,imported_rows FROM vto_pack').fetchall()
            if len(meta)!=1 or meta[0][0]!=source.name or not isinstance(meta[0][1],int) or meta[0][1]<=0:raise ValueError('索引來源資訊不符。')
            rows=meta[0][1]
            con.execute('SELECT src,dst,ambiguous FROM vto_normalized LIMIT 1').fetchall()
        finally:con.close()
        size=db.stat().st_size
        # Only the verified index is copied to the transfer-ready tree.
        export=stage/'export';parent=export/'VitaTranslateOffline'/'index'/title;parent.mkdir(parents=True)
        pack.rename(parent/pack.name)
        final=dest/(title+'-'+uuid.uuid4().hex[:12]);export.rename(final)
        return IndexExport(final,final/'VitaTranslateOffline'/'index'/title/pack.name,title,rows,size)
