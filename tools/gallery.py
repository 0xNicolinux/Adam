"""Build a standalone, paginated index of the Adam asset library."""

import argparse
import json
from pathlib import Path

from library import EXT, ROOT, files


def collect(root):
    catalog = root / "catalog.json"
    packs = json.loads(catalog.read_text(encoding="utf-8")) if catalog.exists() else []
    manifests = {p["id"]: p for p in packs}
    known = {f["path"] for p in packs for f in p["files"]}
    rows = []
    for file in files(root / "packs"):
        rel = file.relative_to(root)
        slug = rel.parts[1]
        info = manifests.get(slug, {}) if str(rel) in known else {}
        ext = rel.suffix.lower().lstrip(".")
        rows.append(
            [
                rel.as_posix(),
                slug,
                EXT.get(ext, "dados"),
                file.stat().st_size,
                info.get("license", "revisar"),
                info.get("description", ""),
            ]
        )
    rows.sort(key=lambda row: (not row[0].lower().endswith("/preview.png"), row[0]))
    local = root / "local.jsonl"
    if local.exists():
        with local.open(encoding="utf-8") as f:
            for line in f:
                entry = json.loads(line)
                path = Path(entry["path"])
                if path.parts[:1] != ("local",) or ".." in path.parts:
                    raise ValueError(path)
                rows.append(
                    [
                        path.as_posix(),
                        entry["project"],
                        entry["kind"],
                        entry["bytes"],
                        entry.get("rights", "revisar"),
                        "",
                    ]
                )
    return rows


PAGE = r"""<!doctype html>
<html lang="pt-BR">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src file:; media-src file:; style-src 'unsafe-inline'; script-src 'unsafe-inline'; base-uri 'none'">
<title>Adam · Biblioteca de assets</title>
<style>
:root{color-scheme:dark;--green:#69efca;--muted:#a8b4c8;--edge:#2a394a}
*{box-sizing:border-box}
body{margin:auto;max-width:1680px;padding:28px 4vw 50px;background:#0b101a;color:#f1f4ff;font:15px system-ui,sans-serif}
header,nav,section,footer{display:flex;align-items:center;gap:12px;flex-wrap:wrap}
header{border-bottom:1px solid var(--edge);padding-bottom:20px}
strong{color:var(--green);font:800 17px monospace;letter-spacing:.18em}
h1{font-size:25px;margin:0 auto 0 0}
small,output{color:var(--muted)}
section{margin:22px auto}
label{display:grid;gap:5px;color:var(--muted);font-size:13px}
label:first-child{flex:1 1 225px}
button,input,select{min-width:0;font:15px system-ui;border:1px solid #3b4a5f;border-radius:7px;background:#151f30;color:inherit;padding:10px 12px}
select,input{color:#fafbff;width:100%}
button{cursor:pointer;color:var(--green)}
button:hover:not(:disabled),button:focus-visible{border-color:var(--green)}
button:disabled{opacity:.38;cursor:default}
nav{margin-bottom:18px}
output{margin-right:auto}
nav button,footer button,article button{padding:6px 11px;font-size:13px}
main{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,255px),1fr));gap:15px}
article{min-width:0;background:#141c2b;border:1px solid var(--edge);border-radius:11px;overflow:hidden;display:flex;flex-direction:column}
.preview{height:164px;display:grid;place-items:center;overflow:hidden;text-decoration:none;background:repeating-conic-gradient(#253048 0 25%,#212a3e 0 50%) 0/24px 24px;color:#95acd0;font:700 24px monospace}
img{width:100%;height:164px;object-fit:contain}
audio{width:94%;min-width:0}
.info{padding:14px;flex:1;display:flex;flex-direction:column;gap:10px}
.tag{color:var(--green);font:13px monospace}
h2{font-size:16px;margin:0;overflow-wrap:anywhere}
code{font-size:12px;overflow-wrap:anywhere;color:var(--muted);user-select:all}
.row{display:flex;align-items:center;gap:8px;flex-wrap:wrap;margin-top:auto}
.row small{margin-right:auto;color:#f2cb91}
footer{justify-content:center;padding-top:25px}
button#clear{align-self:end}
</style>
<header><strong>ADAM</strong><h1>Biblioteca de assets</h1><small>Índice local · Consulte a licença antes de publicar.</small></header>
<section>
<label>Pesquisar<input type="search" id="query" placeholder="Nome, extensão ou caminho"></label>
<label>Origem<select id="origin"><option value="">Todas</option><option value="packs">Pacotes</option><option value="local">Acervo local</option></select></label>
<label>Tipo<select id="type"><option value="">Todos</option></select></label>
<label>Projeto ou pacote<select id="project"><option value="">Todos</option></select></label>
<label>Licença<select id="rights"><option value="">Todas</option><option value="cc0">CC0 indicada</option><option value="other">Revisar</option></select></label>
<button id="clear">Limpar</button>
</section>
<nav><output aria-live="polite"></output></nav><main></main><footer></footer>
<script id="index" type="application/json">__INDEX__</script>
<script>
'use strict';
const $=id=>document.getElementById(id);
const [root,rows]=JSON.parse($('index').textContent);
const el=(tag,txt)=>{const n=document.createElement(tag);if(txt!==undefined)n.textContent=txt;return n};
const fmt=n=>n.toLocaleString('pt-BR');
const norm=s=>s.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase();
const pageSize=36, grid=document.querySelector('main');
const names={modelo:'Modelos',imagem:'Imagens',audio:'Áudio',fonte:'Fontes',material:'Materiais',dados:'Dados',pacote:'Arquivos compactados',documento:'Documentos'};
const filters=['query','origin','type','project','rights'].map($);
const lookup=rows.map(r=>norm([r[0],r[1],r[5]].join(' ')));
for(const [id,i] of [['type',2],['project',1]]){
 for(const item of [...new Set(rows.map(r=>r[i]))].sort()){
  $(id).add(new Option(i===2?names[item]||item:item,item))}
}
let matches=[],page=0;
function card([path,project,kind,bytes,rights,description]){
 const parts=path.split('/'), name=parts.at(-1), ext=name.split('.').at(-1).toLowerCase();
 const url='./'+parts.map(encodeURIComponent).join('/');
 const tile=el('article'), preview=el(kind==='audio'?'div':'a');
 preview.className='preview';
 if(kind!=='audio'){preview.href=url;preview.target='_blank';preview.rel='noopener';
 if(kind!=='imagem'||ext==='svg')preview.download=name}
 if(kind==='imagem' && /^(png|jpe?g|bmp|webp|gif|avif|ico|svg)$/.test(ext) && bytes<=16777216){
  const img=el('img');img.loading='lazy';img.alt=name;img.onerror=()=>preview.textContent=ext.toUpperCase();img.src=url;preview.append(img);
 }else if(kind==='audio'){
  const audio=el('audio');audio.preload='none';audio.controls=true;audio.src=url;
  audio.addEventListener('play',()=>document.querySelectorAll('audio').forEach(a=>{if(a!==audio)a.pause()}));
  preview.append(audio);
 }else{preview.textContent=ext.toUpperCase()}
 const info=el('div');info.className='info';
 const meta=el('div',project+' · '+(bytes>=1048576?(bytes/1048576).toFixed(1)+' MiB':Math.ceil(bytes/1024)+' KiB'));meta.className='tag';meta.title=description;
 const actions=el('div');actions.className='row';
 const copy=el('button','Copiar caminho');
 const full=root+'/'+path;
 const code=el('code',path);code.title=full;
 copy.onclick=async()=>{
  try{await navigator.clipboard.writeText(full);copy.textContent='Copiado';setTimeout(()=>copy.textContent='Copiar caminho',1300)}
  catch{window.prompt('Copie o caminho completo',full)}
 };
 actions.append(el('small',rights),copy);
 info.append(meta,el('h2',name),code,actions);
 tile.append(preview,info);return tile
}
function render(){
 const count=matches.length, total=Math.max(1,Math.ceil(count/pageSize));
 const start=page*pageSize;
 grid.replaceChildren(...matches.slice(start,start+pageSize).map(card));
 if(!count)grid.append(el('p','Nenhum arquivo encontrado. Tente outro filtro.'));
 const out=document.querySelector('output');
 out.textContent=fmt(count)+' de '+fmt(rows.length)+' arquivos';
 for(const bar of document.querySelectorAll('nav,footer')){
  const prev=el('button','← Anterior'),next=el('button','Próxima →');
  prev.disabled=!page;next.disabled=page>=total-1;
  prev.onclick=()=>{page--;render();scrollTo(0,0)};
  next.onclick=()=>{page++;render();scrollTo(0,0)};
  bar.replaceChildren(...(bar.tagName==='NAV'?[out]:[]),prev,el('small',(page+1)+' / '+total),next)
 }
}
function filter(){
 const [q,origin,type,project,rights]=filters.map(n=>n.value);
 const terms=norm(q).trim().split(/\s+/);
 matches=rows.filter((r,i)=>(!origin||r[0].startsWith(origin+'/'))&&(!type||type===r[2])&&(!project||project===r[1])&&(!rights||(rights==='cc0')===/^CC0/i.test(r[4]))&&terms.every(t=>lookup[i].includes(t)));
 page=0;render()
}
for(const node of filters)node.oninput=filter;
$('clear').onclick=()=>{filters.forEach(n=>n.value='');filter()};
filter();
</script></html>"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=ROOT)
    args = parser.parse_args()
    root = args.root.resolve(strict=True)
    rows = collect(root)
    data = json.dumps(
        [root.as_posix(), rows], ensure_ascii=False, separators=(",", ":")
    ).replace("<", "\\u003c")
    target = root / "index.html"
    if target.is_symlink():
        raise ValueError(target)
    target.write_text(PAGE.replace("__INDEX__", data), encoding="utf-8")
    print(f"{target} · {len(rows)} arquivos")


if __name__ == "__main__":
    main()
