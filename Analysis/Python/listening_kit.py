"""Blind listening kit: a page that plays every version of a repair in step, without names, and keeps the marks.

    python Analysis/Python/listening_kit.py [scenes per module]     -> validation/generated/listening/index.html

Protocol: docs/validation/listening_tests.md. Hidden among the versions are the clean recording and the damaged one. Everything
stays on this computer: the voices come from datasets that are not redistributed."""
import base64
import json
import os
import sys

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from scipy.signal import lfilter

from zr import trials as T
from zr.render import ROOT, Job, networks, render

OUT = ROOT / "validation" / "generated" / "listening"
FS = 48000
MODULES = [  # key, title, recordings, versions with every setting that makes them what their name says, module whose network they need
    ("noise", "Rumore", 2, [("DSP", {"noiseMode": 1, "noiseReduction": 24}), ("Rete", {"noiseMode": 4}), ("Insieme", {"noiseMode": 5})], "De-Noise"),
    ("reverb", "Riverbero", 2, [("DSP", {"reverbEngine": 0}), ("Rete", {"reverbEngine": 1}), ("Insieme", {"reverbEngine": 2})], "De-Reverb"),
    ("wind", "Vento", 1, [("DSP", {"windEngine": 0}), ("Rete", {"windEngine": 1}), ("Insieme", {"windEngine": 2})], "De-Wind"),
    ("plosive", "Esplosive (P, B, T)", 1, [("Spettro", {"plosiveEngine": 0}), ("Filtro", {"plosiveEngine": 1}), ("Rete", {"plosiveEngine": 2})], "De-Plosive"),
    ("bleed", "Altra sorgente nel microfono", 1, [("Con riferimento", {"bleedModel": 0}), ("Con riferimento e rete", {"bleedModel": 4}), ("Rete, senza riferimento", {"bleedModel": 3})], "De-Bleed"),
    ("clip", "Distorsione da livello", 1, [("Autoregressivo", {"clipMethod": 1}), ("Ibrido", {"clipMethod": 3}), ("Rete", {"clipMethod": 4})], "De-Clip"),
    ("click", "Click", 1, [("De-Click", {})], None), ("crackle", "Crepitio", 1, [("De-Crackle", {})], None), ("hum", "Ronzio", 1, [("De-Hum", {})], None),
    ("mouth", "Rumori di bocca", 1, [("Rilevatore e DSP", {"mouthEngine": 0}), ("Rete", {"mouthEngine": 2})], "Mouth De-Click"), ("breath", "Respiri", 1, [("De-Breath", {})], None), ("ess", "Sibilanti", 1, [("De-Ess", {})], None),
]


def loudness(x):
    """Level after the K weighting of ITU-R BS.1770, gated once at 10 dB below the mean (dB)."""
    y = lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585], x)
    y = lfilter([1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621], y)
    n = len(y) // 4800 * 4800
    p = (y[:n].reshape(-1, 4800) ** 2).mean(1) + 1e-12
    p = p[p > 1e-7]
    return 10 * np.log10(p[p > 0.1 * p.mean()].mean()) if len(p) else -120.0


def packed(x, goal):
    y = np.clip(x * 10 ** ((goal - loudness(x)) / 20), -1, 1)
    return base64.b64encode((y * 32767).round().astype("<i2").tobytes()).decode()


def main():
    times = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    nets = networks()
    rng = np.random.default_rng()
    OUT.mkdir(parents=True, exist_ok=True)
    for f in OUT.glob("*.js"):
        f.unlink()
    trials = []
    for key, name, count, variants, needs in MODULES:
        variants = [v for v in variants if needs is None or needs in nets or "Rete" not in v[0] and v[0] != "Insieme"]
        for s in T.make(key, 12)[: count * times]:
            mix, clean = s[0], s[1]
            out = render([Job(mix, sets={key + "On": 1, **v}, nets=nets, side=s[2], repeat=2) for _, v in variants], 3)
            versions = [("Pulita", clean), ("Rovinata", mix)] + [(v[0], y) for v, y in zip(variants, out)]
            trials.append((name, versions))
    order = rng.permutation(len(trials))
    index = []
    for n, i in enumerate(order):
        name, versions = trials[i]
        mixed = [versions[j] for j in rng.permutation(len(versions))]
        goal = min(-20.0, *(loudness(x) - 20 * np.log10(np.abs(x).max() + 1e-9) - 0.5 for _, x in mixed))
        (OUT / f"trial{n:02d}.js").write_text("load(" + json.dumps({"n": n, "sounds": [packed(x, goal) for _, x in mixed]}) + ")", encoding="utf-8")
        index.append({"defect": name, "key": base64.b64encode(json.dumps([v for v, _ in mixed]).encode()).decode(), "count": len(mixed)})
    (OUT / "index.html").write_text(PAGE.replace("@@TRIALS@@", json.dumps(index)), encoding="utf-8")
    print(f"{len(index)} trials: {OUT / 'index.html'}")


PAGE = """<!doctype html><html lang="it"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>ZYGOTE REPAIR, ascolto alla cieca</title>
<style>
:root{color-scheme:dark}body{margin:0;background:#17191d;color:#d9dde3;font:15px/1.5 "Segoe UI",system-ui,sans-serif}main{max-width:820px;margin:auto;padding:28px 20px 60px}
h1{font-size:20px;letter-spacing:.06em;margin:0 0 4px}p{color:#9aa2ad;margin:6px 0}button{font:inherit;color:inherit;background:#23272d;border:1px solid #363c45;border-radius:7px;padding:9px 16px;cursor:pointer}
button:hover{border-color:#62c6e2}button.on{background:#3f8197;border-color:#62c6e2;color:#fff}.card{background:#1e2126;border:1px solid #2d323a;border-radius:10px;padding:18px 20px;margin:18px 0}
.row{display:grid;grid-template-columns:64px 1fr 48px;gap:14px;align-items:center;margin:12px 0}.row button{padding:12px 0;font-weight:600}input[type=range]{width:100%;accent-color:#62c6e2}output{text-align:right;font-variant-numeric:tabular-nums}
.bar{height:5px;background:#2d323a;border-radius:3px;overflow:hidden}.bar i{display:block;height:100%;width:0;background:#62c6e2}nav{display:flex;gap:10px;flex-wrap:wrap;align-items:center}textarea{width:100%;box-sizing:border-box;background:#17191d;color:inherit;border:1px solid #363c45;border-radius:7px;padding:8px;font:inherit}
table{border-collapse:collapse;width:100%}td,th{text-align:left;padding:6px 10px 6px 0;border-bottom:1px solid #2d323a;font-weight:400}th{color:#9aa2ad}</style>
<main><h1>ZYGOTE REPAIR</h1><p>Ascolto alla cieca. Una delle versioni è la registrazione pulita, una è quella rovinata. Vota da 0 (pessima) a 100 (perfetta).
Le versioni suonano insieme, allo stesso livello: passa da una all'altra quando vuoi (tasti 1-6, barra per fermare).</p><div id="app"></div></main>
<script>
const trials=@@TRIALS@@,app=document.getElementById('app'),kept=JSON.parse(localStorage.getItem('zyrepair-listening')||'{}');let at=0,ctx,gains=[],nodes=[],length=1,begun=0,playing=false,now=0,sounds={},wait;
const save=()=>localStorage.setItem('zyrepair-listening',JSON.stringify(kept)),mark=()=>kept[trials[at].key]??={defect:trials[at].defect,marks:Array(trials[at].count).fill(null),note:''};
function load(d){sounds[d.n]=d.sounds;wait&&wait()}
const fetchTrial=n=>new Promise(r=>{if(sounds[n])return r();wait=r;const s=document.createElement('script');s.src='trial'+String(n).padStart(2,'0')+'.js';document.head.append(s)});
function stop(){nodes.forEach(n=>n.stop());nodes=[];playing=false}
async function play(){ctx??=new AudioContext({sampleRate:48000});await ctx.resume();await fetchTrial(at);stop();gains=[];begun=ctx.currentTime+.05;
 sounds[at].forEach((b,i)=>{const raw=Uint8Array.from(atob(b),c=>c.charCodeAt(0)),pcm=new Int16Array(raw.buffer),buf=ctx.createBuffer(1,pcm.length,48000),d=buf.getChannelData(0);for(let k=0;k<pcm.length;k++)d[k]=pcm[k]/32768;
 const n=ctx.createBufferSource(),g=ctx.createGain();n.buffer=buf;n.loop=true;length=buf.duration;g.gain.value=i===now?1:0;n.connect(g).connect(ctx.destination);n.start(begun);nodes.push(n);gains.push(g)});playing=true;draw()}
function choose(i){now=i;gains.forEach((g,k)=>g.gain.setTargetAtTime(k===i?1:0,ctx.currentTime,.006));playing?draw():play()}
function draw(){const t=trials[at],m=mark();app.innerHTML=`<div class=card><nav><strong>Prova ${at+1} di ${trials.length}</strong><span style="color:#9aa2ad">Difetto: ${t.defect}</span></nav>
<div class=bar style="margin:14px 0"><i id=pos></i></div>${m.marks.map((v,i)=>`<div class=row><button data-i=${i} class="${i===now&&playing?'on':''}">${i+1}</button><input type=range min=0 max=100 value=${v??50} data-r=${i} style="opacity:${v===null?.45:1}"><output>${v??'–'}</output></div>`).join('')}
<textarea rows=2 placeholder="Che cosa si sente? Acqua, metallo, buchi, consonanti mangiate...">${m.note}</textarea></div><nav><button id=toggle>${playing?'Ferma':'Suona'}</button><button id=prev ${at?'':'disabled'}>Indietro</button><button id=next>${at<trials.length-1?'Avanti':'Risultati'}</button></nav>`;
 app.querySelectorAll('[data-i]').forEach(b=>b.onclick=()=>choose(+b.dataset.i));app.querySelectorAll('[data-r]').forEach(r=>{r.oninput=()=>{m.marks[+r.dataset.r]=+r.value;r.style.opacity=1;r.nextElementSibling.textContent=r.value;save()}});
 app.querySelector('textarea').oninput=e=>{m.note=e.target.value;save()};toggle.onclick=()=>{playing?(stop(),draw()):play()};prev.onclick=()=>{stop();at--;now=0;draw()};next.onclick=()=>{stop();now=0;if(at<trials.length-1){at++;draw()}else results()}}
function results(){const sum={};for(const t of trials){const m=kept[t.key];if(!m)continue;JSON.parse(new TextDecoder().decode(Uint8Array.from(atob(t.key),c=>c.charCodeAt(0)))).forEach((v,i)=>{if(m.marks[i]!==null)((sum[t.defect]??={})[v]??=[]).push(m.marks[i])})}
 app.innerHTML=`<div class=card><table><tr><th>Difetto<th>Versione<th>Voto medio<th>Prove</tr>${Object.entries(sum).map(([d,v])=>Object.entries(v).sort((a,b)=>mean(b[1])-mean(a[1])).map(([n,m],i)=>`<tr><td>${i?'':d}<td>${n}<td>${mean(m).toFixed(0)}<td>${m.length}</tr>`).join('')).join('')}</table></div><nav><button id=back>Torna alle prove</button><button id=file>Salva i risultati</button><button id=clear>Cancella i voti</button></nav>`;
 back.onclick=()=>{at=0;draw()};file.onclick=()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([JSON.stringify({date:new Date().toISOString(),results:sum,notes:Object.values(kept).filter(k=>k.note).map(k=>[k.defect,k.note])},null,1)]));a.download='zygote-repair-ascolto.json';a.click()};
 clear.onclick=()=>{if(confirm('Cancellare tutti i voti?')){for(const k in kept)delete kept[k];save();at=0;draw()}}}
const mean=v=>v.reduce((a,b)=>a+b,0)/v.length;
setInterval(()=>{const p=document.getElementById('pos');if(p&&playing)p.style.width=100*((ctx.currentTime-begun)%length)/length+'%'},60);
addEventListener('keydown',e=>{if(e.target.tagName==='TEXTAREA')return;const i=+e.key-1;if(i>=0&&i<trials[at].count)choose(i);if(e.key===' '){e.preventDefault();playing?(stop(),draw()):play()}});draw();
</script></html>"""

if __name__ == "__main__":
    main()
