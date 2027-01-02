// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Mission status and known issues, kept in one place and shown three ways (13 Dec, penicillin: "get mission status and
// known issues up to date in the discord and have them hosted on the site as an embed, and keep them up to date").
//
// Mission status = the testers' mission notes (mission_notes, see mission-notes.mjs). Known issues = one markdown document
// kept here (known_issues), written by the triage seat or the team through PUT /api/internal/known-issues.
//
//   GET /api/known-issues          -> {updated, markdown}                      public, 60 s
//   GET /api/mission-board         -> {updated, groups:[{destination, missions:[...]}]}  public, 60 s
//   GET /embed/mission-status      -> a self-contained page, made to sit in an <iframe> (anywhere; unlisted)
//   GET /embed/known-issues        -> the same for the known issues
//   PUT /api/internal/known-issues {markdown}  (RELEASES_TOKEN) -> stores it and rewrites #known-issues in Discord
//
// The embeds carry no cookies, no third-party requests and only escaped text; links are https only.
import {notesRows,boardRows,syncBoard,notesEnv} from './mission-notes.mjs';
import {makeState} from './discord-automation.mjs';
import {readPlayed,playedWords} from './played.mjs';

export const KNOWN_CHANNEL='known-issues',KNOWN_STATE='known:board',SITE='https://d1reimagined.com';
export const LIMITS={bytes:24<<10};
const clean=s=>String(s??'').replace(/\r\n?/g,'\n');
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));

// ---- the known-issues document
export function checkKnown(markdown){
 const md=clean(markdown).trim();
 if(!md)return 'empty';
 if(md.length>LIMITS.bytes)return 'too long';
 if(!/^# Known issues/.test(md))return 'the first line must start with "# Known issues"';
 if(/@everyone|@here|<@[!&]?\d+>/.test(md))return 'no mentions';
 return null;
}
export async function readKnown(db){
 try{const r=await db.prepare('SELECT markdown,updated_at FROM known_issues WHERE id=1').first();return r?{markdown:r.markdown,updated:Number(r.updated_at)}:null;}catch{return null;}
}
// The document as Discord messages: split before a "## " heading where it can, else at a line, each under 1,990.
export function knownMessages(markdown,updated){
 const md=clean(markdown).replace(/@/g,'@​').replace(/\n{3,}/g,'\n\n').trim();
 const foot=`-# Updated ${new Date(updated).toISOString().slice(0,16).replace('T',' ')} UTC`;
 const out=[];let cur='';
 const push=()=>{if(cur.trim())out.push(cur.trim());cur='';};
 for(const block of (md+'\n\n'+foot).split(/\n(?=## )/)){
  if(cur&&cur.length+1+block.length>1990)push();
  if(block.length<=1990){cur+=(cur?'\n':'')+block;continue;}
  for(const line of block.split('\n')){if(cur.length+1+line.length>1990)push();cur+=(cur?'\n':'')+line.slice(0,1990);}
 }
 push();
 return out.slice(0,15);
}
export async function writeKnown(request,env,{load=fetch,state=makeState(env.DB),now=Date.now(),cache=globalThis.caches?.default}={}){
 let body;try{body=await request.json();}catch{return {ok:false,error:'json'};}
 const markdown=clean(body?.markdown).trim(),problem=checkKnown(markdown);
 if(problem)return {ok:false,error:problem};
 const old=await readKnown(env.DB);
 if(old&&old.markdown===markdown&&!body?.force)return {ok:true,unchanged:true};
 await env.DB.prepare('INSERT INTO known_issues(id,markdown,updated_at) VALUES(1,?,?) ON CONFLICT(id) DO UPDATE SET markdown=excluded.markdown,updated_at=excluded.updated_at').bind(markdown,now).run();
 if(cache)for(const p of ['/api/known-issues','/embed/known-issues'])try{await cache.delete(new Request(SITE+p));}catch{}
 const dry=String(notesEnv(env).DISCORD_AUTOMATION_DRY_RUN).trim()!=='0';
 const discord=dry?{dry:true}:await syncBoard(env,{load,state,channel:KNOWN_CHANNEL,stateKey:KNOWN_STATE,want:knownMessages(markdown,now),reason:'Known issues'});
 return {ok:true,discord};
}

// ---- mission board data (the same newest-entry-per-mission rows the Discord board shows)
// Public: the site shows what works and what doesn't, never who wrote it. No poster, no Discord message link, and no
// "other notes" (where reporter names and credits end up); the playability line is kept on its own.
export const publicMission=m=>({name:m.name,world:m.world,release:m.release??null,at:m.at,playability:m.playability||'',works:m.works,broken:m.broken});
export async function boardData(db){
 const {groups,updated}=boardRows(await notesRows(db));
 const played=await readPlayed(makeState(db)).catch(()=>[]),words=new Map(played.flatMap(m=>{const w=playedWords(m);return w?m.worlds.map(x=>[x,w.text]):[];}));
 return {updated:updated?new Date(updated).toISOString():null,groups:groups.map(g=>({destination:g.destination,missions:g.missions.map(m=>publicMission({...m,playability:words.get(m.world)||m.playability}))})),
  played:played.map(({drop:_,...m})=>m)};
}

// ---- tiny markdown for the embed: headings, bullets, bold, inline code, https links, -# small print
function inline(s){
 let t=esc(s);
 t=t.replace(/`([^`]+)`/g,'<code>$1</code>').replace(/\*\*([^*]+)\*\*/g,'<strong>$1</strong>');
 t=t.replace(/\[([^\]]+)\]\((https:\/\/[^)\s]+)\)/g,(_,a,h)=>`<a href="${h}" target="_blank" rel="noopener noreferrer">${a}</a>`);
 t=t.replace(/&lt;(https:\/\/[^&\s]+)&gt;/g,(_,h)=>`<a href="${h}" target="_blank" rel="noopener noreferrer">${h}</a>`);
 return t;
}
export function markdownHtml(md){
 const out=[];let list=false;
 const close=()=>{if(list){out.push('</ul>');list=false;}};
 for(const raw of clean(md).split('\n')){
  const line=raw.trimEnd();
  let m;
  if(!line.trim()){close();continue;}
  if((m=/^(#{1,3}) (.*)$/.exec(line))){close();const n=Math.min(m[1].length+1,4);out.push(`<h${n}>${inline(m[2])}</h${n}>`);continue;}
  if((m=/^-# (.*)$/.exec(line))){close();out.push(`<p class="small">${inline(m[1])}</p>`);continue;}
  if((m=/^\s*[-*•] (.*)$/.exec(line))){if(!list){out.push('<ul>');list=true;}out.push(`<li>${inline(m[1])}</li>`);continue;}
  close();out.push(`<p>${inline(line)}</p>`);
 }
 close();
 return out.join('');
}

// ---- the embed pages
const STYLE=`:root{color-scheme:dark light;--bg:#05060b;--fg:#e8eaf2;--mute:#9aa0b4;--line:#22263a;--card:#0d0f1a;--ok:#5fd38d;--bad:#ff7a7a;--acc:#f2b84b}
@media (prefers-color-scheme:light){:root{--bg:#f5f6fa;--fg:#14151c;--mute:#5a6072;--line:#d9dce6;--card:#fff;--ok:#1f8a4c;--bad:#c23b3b;--acc:#9a6400}}
*{box-sizing:border-box}html,body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
main{padding:16px;max-width:980px;margin:auto}h1{font-size:1.35rem;margin:0 0 4px}h2{font-size:1.1rem;margin:22px 0 8px;color:var(--acc)}h3,h4{font-size:1rem;margin:16px 0 6px}
p{margin:6px 0}.small,.meta{color:var(--mute);font-size:.85rem}ul{margin:6px 0 10px;padding-left:22px}li{margin:3px 0}code{font-size:.9em;background:var(--line);padding:1px 5px;border-radius:4px}
a{color:var(--acc)}details{background:var(--card);border:1px solid var(--line);border-radius:10px;margin:8px 0;padding:0 12px}summary{cursor:pointer;padding:10px 0;list-style:none}
summary::-webkit-details-marker{display:none}summary .name{font-weight:600}summary .play{display:block;color:var(--mute);font-size:.9rem}
.counts{float:right;font-size:.85rem;color:var(--mute)}.works li::marker{content:"✓  ";color:var(--ok)}.broken li::marker{content:"✗  ";color:var(--bad)}
.other li::marker{color:var(--mute)}details[open] summary{border-bottom:1px solid var(--line);margin-bottom:6px}.empty{color:var(--mute)}`;
export const RESIZE=`addEventListener('load',()=>{const s=()=>parent.postMessage({type:'d1-embed-height',embed:document.body.dataset.embed,height:document.documentElement.scrollHeight},'*');s();new ResizeObserver(s).observe(document.body);document.addEventListener('toggle',s,true);});`;
let hashes;
async function sha(s){return btoa(String.fromCharCode(...new Uint8Array(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(s)))));}
export async function embedHeaders(){
 hashes??={style:await sha(STYLE),script:await sha(RESIZE)};
 return {'Content-Type':'text/html; charset=utf-8','Cache-Control':'public, max-age=60',
  'Content-Security-Policy':`default-src 'none'; style-src 'sha256-${hashes.style}'; script-src 'sha256-${hashes.script}'; img-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors *`,
  'X-Content-Type-Options':'nosniff','Referrer-Policy':'strict-origin-when-cross-origin','X-Robots-Tag':'noindex'};
}
const when=ms=>ms?new Date(ms).toISOString().slice(0,16).replace('T',' ')+' UTC':'not yet';
function page(embed,title,body){
 return `<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>${esc(title)} — Project Tiger</title><style>${STYLE}</style><script>${RESIZE}</script></head><body data-embed="${embed}"><main>${body}</main></body></html>`;
}
export function missionHtml(data){
 const list=(cls,xs)=>xs.length?`<ul class="${cls}">${xs.map(x=>`<li>${inline(x)}</li>`).join('')}</ul>`:'';
 const groups=data.groups.map(g=>`<h2>${esc(g.destination)}</h2>`+g.missions.map(m=>`<details><summary><span class="counts">✓ ${m.works.length} · ✗ ${m.broken.length}</span><span class="name">${esc(m.name)}</span>${m.world?` <code>${esc(m.world)}</code>`:''}<span class="play">${m.playability?esc(m.playability)+' · ':''}${m.release?esc(m.release)+' · ':''}${esc(new Date(m.at).toISOString().slice(0,10))}</span></summary>${list('works',m.works)}${list('broken',m.broken)}</details>`).join('')).join('');
 return page('mission-status','Mission status',`<h1>Mission status</h1><p class="meta">From testers' mission notes · updated ${esc(when(data.updated&&Date.parse(data.updated)))} · open a mission for its notes</p>${groups||'<p class="empty">No mission notes yet.</p>'}`);
}
export function knownHtml(doc){
 return page('known-issues','Known issues',doc?`${markdownHtml(doc.markdown)}<p class="small">Updated ${esc(when(doc.updated))}</p>`:'<h1>Known issues</h1><p class="empty">Not published yet.</p>');
}

// ---- routes
export async function serveStatusEmbeds(request,env,ctx,path,{cache=globalThis.caches?.default}={}){
 const key=new Request(SITE+path);
 if(cache){const hit=await cache.match(key);if(hit)return hit;}
 let res;
 if(path==='/api/known-issues'){const d=await readKnown(env.DB);res=new Response(JSON.stringify({updated:d?new Date(d.updated).toISOString():null,markdown:d?.markdown??null}),{headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'public, max-age=60','Access-Control-Allow-Origin':'*'}});}
 else if(path==='/api/mission-board')res=new Response(JSON.stringify(await boardData(env.DB)),{headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'public, max-age=60','Access-Control-Allow-Origin':'*'}});
 else if(path==='/embed/known-issues')res=new Response(knownHtml(await readKnown(env.DB)),{headers:await embedHeaders()});
 else if(path==='/embed/mission-status')res=new Response(missionHtml(await boardData(env.DB)),{headers:await embedHeaders()});
 else return null;
 if(cache&&ctx?.waitUntil)ctx.waitUntil(cache.put(key,res.clone()));
 return res;
}
export const STATUS_PATHS=new Set(['/api/known-issues','/api/mission-board','/embed/known-issues','/embed/mission-status']);
