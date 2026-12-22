"""Import local game artwork without changing originals; index by SHA-256."""
import argparse
import hashlib
import json
import os
import shutil
import sqlite3
from pathlib import Path

HOME=Path.home()
PROJECTS=HOME/"Projetos"
DOWNLOADS=HOME/"Downloads"
# $ADAM_ASSETS manda; senão o acervo existente; senão a pasta de dados do usuário.
ROOT=Path(os.environ.get("ADAM_ASSETS") or (PROJECTS/"BrainAssets" if (PROJECTS/"BrainAssets").is_dir() else HOME/".local/share/adam/assets"))
SOURCES={
 "Pirates":(PROJECTS/"Pirates!",["assets","world","packages","docs","icon.svg"]),
 "Pirates-extra":(PROJECTS/"Pirates-assets-extra",["."]),
 "Wild-Waters":(DOWNLOADS/"Wild-Waters",["public","work","exports","assets","src/assets","design"]),
 "Wild-Waters-check":(DOWNLOADS/"Wild-Waters-main-check",["src/assets","public"]),
 "Santos-Dumont":(HOME/"Área de trabalho/Santos-Dumont",["assets","res","tools","docs"]),
 "Santos-Terra":(HOME/".local/share/santos-dumont/dados-terra",["bluemarble","etopo2"]),
 "Downloads":(DOWNLOADS,["StylizedBlondePirateCook.obj","StylizedBlondePirateCook.fbx","Stylized Nature MegaKit[Standard].zip","makehuman_system_assets_cc0.zip",*sorted(p.name for p in DOWNLOADS.glob("Meshy*astronaut*.glb"))]),
}
TYPES={
 "modelo":"glb gltf fbx obj blend dae stl usd usdz usdc dts mesh ply 3ds vox",
 "imagem":"png jpg jpeg webp hdr exr tga dds bmp svg ktx ktx2 tiff tif avif psd kra gif ico",
 "audio":"wav flac ogg mp3 aif aiff opus m4a",
 "fonte":"ttf otf woff woff2",
 "material":"mtl material tres tscn res shader gdshader glsl vert frag mat",
 "dados":"bin npz raw json csv xyz grd asc dat atlas fnt",
 "pacote":"zip 7z rar gz tgz",
 "documento":"md txt pdf url license",
}
EXT={ext:group for group,exts in TYPES.items() for ext in exts.split()}

def files(path):
    if path.is_file() and not path.is_symlink():
        yield path
    elif path.is_dir() and not path.is_symlink():
        for folder,dirs,names in os.walk(path):
            dirs[:]=sorted(d for d in dirs if not d.startswith(".") and d not in {"node_modules","venv","__MACOSX"})
            for name in sorted(names):
                file=Path(folder)/name
                if not name.startswith(".") and not file.is_symlink() and file.is_file():
                    yield file

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()

def clone(source,dest):
    import fcntl
    dest.parent.mkdir(parents=True,exist_ok=True)
    with source.open("rb") as src,dest.open("xb") as out:
        try:
            fcntl.ioctl(out.fileno(),0x40049409,src.fileno())
        except OSError:
            shutil.copyfileobj(src,out,1024*1024)

def refresh(source,dest,key,known):
    """Atualiza a cópia só se ela continua igual ao que foi indexado antes."""
    current=digest(dest)
    if current==key:return key
    if current!=known:
        print(f"Cópia editada no acervo, mantida: {dest}",flush=True)
        return current
    dest.unlink()
    clone(source,dest)
    print(f"Atualizado: {dest}",flush=True)
    return key

def sync(db):
    index=ROOT/"local.jsonl"
    known={}
    if index.exists():
        with index.open() as stream:
            known={r["path"]:r["sha256"] for r in map(json.loads,stream)}
    db.execute("drop table if exists assets")
    db.execute("create table assets(path text primary key,project text,kind text,bytes integer,sha256 text,source text,rights text)")
    canonical={}
    for project,(root,paths) in SOURCES.items():
        for path in paths:
            for file in files(root/path):
                kind=EXT.get(file.suffix.lower()[1:])
                if not kind and file.name.lower().startswith(("licen","copying","credit")):kind="documento"
                if not kind:continue
                dest=ROOT/"local"/project/file.relative_to(root)
                key=digest(file)
                if not dest.exists():clone(canonical.get(key,file),dest)
                if dest.is_symlink():raise RuntimeError(f"Conflict: {dest}")
                key=refresh(file,dest,key,known.get(str(dest.relative_to(ROOT))))
                canonical.setdefault(key,dest)
                rights="revisar"
                if "oga_nature_kit/x_Nature_Kit_2.1/" in str(file):rights="CC0 Kenney"
                if "freestylized/" in str(file):rights="consultar freestylized/INDEX.md"
                db.execute("insert or replace into assets values (?,?,?,?,?,?,?)",(str(dest.relative_to(ROOT)),project,kind,dest.stat().st_size,key,str(file),rights))
        print(project, len(canonical),flush=True)
    db.execute("create index hashes on assets(sha256)")
    db.commit()
    with (ROOT/"local.jsonl").open("w") as stream:
        for row in db.execute("select * from assets order by path"):
            print(json.dumps(dict(row),ensure_ascii=False),file=stream)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("query",nargs="?",default="")
    parser.add_argument("--sync",action="store_true")
    parser.add_argument("--limit",type=int,default=30)
    parser.add_argument("--kind",choices=TYPES)
    args=parser.parse_args()
    ROOT.mkdir(exist_ok=True)
    with sqlite3.connect(ROOT/"local.sqlite") as db:
        db.row_factory=sqlite3.Row
        if args.sync:sync(db)
        if args.query or args.kind:
            for row in db.execute("select * from assets where path like ? and kind like ? order by path limit ?",("%"+args.query+"%",args.kind or "%",args.limit)):
                print(row["rights"],ROOT/row["path"],sep="\t")
        else:
            for row in db.execute("select project,count(*) files,count(distinct sha256) unique_files,sum(bytes) bytes from assets group by project"):
                print(dict(row))
            print(dict(db.execute("select count(*) files,count(distinct sha256) unique_files,sum(bytes) bytes from assets").fetchone()))
if __name__=="__main__":main()
