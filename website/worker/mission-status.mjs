// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Launcher mission status (12 Dec, penicillin: the triage seat keeps the launcher's per-mission status, not testers).
// GET /api/mission-status            -> {version:1, updated, missions:{"<index>":{status,note,updated}}}, public, 60 s edge cache.
// PUT /api/internal/mission-status   {tsv: "index<TAB>status<TAB>note" lines} -> replaces the whole set (RELEASES_TOKEN).
// The launcher shows the status after the mission's name and falls back to its built-in label when this is unreachable.
export const STATUSES=['works','issues','broken','crash','untested'];
export const LIMITS={rows:200,note:100};
const clean=s=>String(s).replace(/[\u0000-\u001f\u007f]/g,' ').replace(/\s+/g,' ').trim();
export function parseStatus(tsv){
 const rows=[],errors=[];
 for(const [i,raw] of String(tsv||'').replace(/\r\n?/g,'\n').split('\n').entries()){
  const line=raw.trim();if(!line||line.startsWith('#'))continue;
  const [idx,status,...rest]=raw.split('\t');
  const n=Number(String(idx).trim()),st=String(status||'').trim().toLowerCase(),note=clean(rest.join(' '));
  if(!Number.isInteger(n)||n<0||n>100000){errors.push(`line ${i+1}: index`);continue;}
  if(!STATUSES.includes(st)){errors.push(`line ${i+1}: status ${st||'(none)'}`);continue;}
  if(note.length>LIMITS.note||/<@|@everyone|@here|https?:|www\./i.test(note)){errors.push(`line ${i+1}: note`);continue;}
  if(rows.some(r=>r.idx===n)){errors.push(`line ${i+1}: duplicate ${n}`);continue;}
  rows.push({idx:n,status:st,note});
  if(rows.length>LIMITS.rows){errors.push('too many rows');break;}
 }
 return {rows,errors};
}
export async function readStatus(env){
 let rows=[];try{rows=(await env.DB.prepare('SELECT idx,status,note,updated_at FROM mission_status ORDER BY idx').all()).results||[];}catch{rows=[];}
 const missions={};let updated=0;
 for(const r of rows){missions[String(r.idx)]={status:r.status,note:r.note,updated:new Date(Number(r.updated_at)).toISOString()};updated=Math.max(updated,Number(r.updated_at));}
 return {version:1,updated:updated?new Date(updated).toISOString():null,missions};
}
export async function serveStatus(request,env,ctx,{cache=globalThis.caches?.default}={}){
 const key=new Request(new URL('/api/mission-status',request.url).toString());
 if(cache){const hit=await cache.match(key);if(hit)return hit;}
 const res=new Response(JSON.stringify(await readStatus(env)),{headers:{'content-type':'application/json; charset=utf-8','cache-control':'public, max-age=60'}});
 if(cache&&ctx?.waitUntil)ctx.waitUntil(cache.put(key,res.clone()));
 return res;
}
export async function writeStatus(request,env,{now=Date.now(),cache=globalThis.caches?.default}={}){
 let body;try{body=await request.json();}catch{return {ok:false,error:'json'};}
 const {rows,errors}=parseStatus(body?.tsv);
 if(errors.length)return {ok:false,error:'invalid',errors:errors.slice(0,20)};
 if(!rows.length)return {ok:false,error:'empty'};
 await env.DB.batch([env.DB.prepare('DELETE FROM mission_status'),...rows.map(r=>env.DB.prepare('INSERT INTO mission_status(idx,status,note,updated_at) VALUES(?,?,?,?)').bind(r.idx,r.status,r.note,now))]);
 if(cache)try{await cache.delete(new Request(new URL('/api/mission-status',request.url).toString()));}catch{}
 return {ok:true,rows:rows.length};
}

// ---- 21 Dec: GitHub main is the source. The launcher labels come from the register ps4/status/coverage.tsv (state per activity),
// limited to the activities the launcher itself lists (tools/launcher/activities.tsv), read at main's sha by the five-minute job.
// Only the register's state word is published (never its evidence text); the PUT endpoint above stays for operator use.
export const STATE_TO_STATUS={'works in game':['works','Works in game'],'partial':['issues','Partial'],'offline only':['untested','Offline only'],'stub':['broken','Stub'],'missing':['broken','Missing']};
export function coverageToTsv(coverage,launcher){
 const want=new Set(String(launcher||'').replace(/\r\n?/g,'\n').split('\n').filter(l=>l&&!l.startsWith('#')).map(l=>Number(l.split('\t')[0])).filter(Number.isInteger));
 const out=[];
 for(const l of String(coverage||'').replace(/\r\n?/g,'\n').split('\n')){
  if(!l||l.startsWith('#'))continue;
  const f=l.split('\t');
  if(f[0]!=='activity')continue;
  const n=Number(f[1]),map=STATE_TO_STATUS[String(f[4]||'').trim().toLowerCase()];
  if(want.has(n)&&map)out.push(`${n}\t${map[0]}\t${map[1]}`);
 }
 return out.join('\n');
}
// The README badge (/badge/mission.json) reads these: activities in the register, and how many are "works in game".
export function registerCounts(coverage){
 // Each activity counts once: the register has a row per difficulty or level, so rows are grouped by (kind, name);
 // a group works when any row works in game, and partly works when none does but a row is partial.
 const groups=new Map();
 for(const l of String(coverage||'').replace(/\r\n?/g,'\n').split('\n')){
  const f=l.split('\t');if(l.startsWith('#')||f[0]!=='activity')continue;
  const key=f[3]+'\u0000'+f[2],st=String(f[4]||'').trim().toLowerCase(),g=groups.get(key)||{kind:f[3],works:false,partial:false};
  if(st==='works in game')g.works=true;else if(st==='partial')g.partial=true;
  groups.set(key,g);
 }
 let works=0;const kinds={};
 for(const g of groups.values()){
  const k=kinds[g.kind]||(kinds[g.kind]={works:0,partial:0,total:0});
  k.total++;if(g.works){works++;k.works++;}else if(g.partial)k.partial++;
 }
 return {works,total:groups.size,kinds};
}
// What the pages, llms.txt, the bot and the weekly digest quote: kept by refreshMissionStatus from main's register.
export async function readRegisterCounts(env){
 try{const r=await env.DB.prepare("SELECT value FROM automation_state WHERE key='ms:counts'").first();const c=r?JSON.parse(r.value):null;return c&&c.total>0?c:null;}catch{return null;}
}
// #mission-status: the register's groups with what players did over them (played.mjs), written again only when that text changes.
async function playedBoard(env,{load,state,now}){
 const {withPlayed,readPlayed}=await import('./played.mjs'),{missionBoard}=await import('./mission-notes.mjs');
 const groups=withPlayed(JSON.parse(await state.get('ms:groups')),await readPlayed(state,now)),text=JSON.stringify(groups);
 if(await state.get('ms:board')===text)return;
 const board=await missionBoard(env,{load,state,groups});
 if(board.messages)await state.set('ms:board',text);
}
export async function refreshMissionStatus(env,{load=fetch,state,now=Date.now()}={}){
 const {githubFetch}=await import('./github.mjs'),{SOURCE_REPO}=await import('./live-data.mjs');
 let head;try{head=await githubFetch(env,`/repos/${SOURCE_REPO}/commits?per_page=1`,{load,throws:true,cache:null});}catch{return {skipped:'forge unavailable'};}
 const sha=Array.isArray(head)?head[0]?.sha:null;
 if(!/^[0-9a-f]{40}$/.test(sha||''))return {skipped:'no sha'};
 if(await state.get('ms:sha')===sha&&await state.get('ms:groups')){await playedBoard(env,{load,state,now});return {unchanged:sha.slice(0,7)};}
 let coverage,launcher;
 try{
  const raw=p=>githubFetch(env,`https://raw.githubusercontent.com/${SOURCE_REPO}/${sha}/${p}`,{load,text:true,throws:true,cache:null,timeout:10000});
  [coverage,launcher]=await Promise.all([raw('ps4/status/coverage.tsv'),raw('tools/launcher/activities.tsv')]);
 }catch{return {skipped:'files unavailable'};}
 const {rows,errors}=parseStatus(coverageToTsv(coverage,launcher));
 if(errors.length||!rows.length){console.log(JSON.stringify({event:'mission_status_parse_failed',errors:errors.slice(0,5),rows:rows.length}));return {skipped:'invalid',errors:errors.length};}
 await env.DB.batch([env.DB.prepare('DELETE FROM mission_status'),...rows.map(r=>env.DB.prepare('INSERT INTO mission_status(idx,status,note,updated_at) VALUES(?,?,?,?)').bind(r.idx,r.status,r.note,now))]);
 const {activityStates}=await import('./live-data.mjs'),groups=activityStates(coverage);
 if(groups){await state.set('ms:groups',JSON.stringify(groups));await playedBoard(env,{load,state,now});}
 await state.set('ms:counts',JSON.stringify(registerCounts(coverage)));
 await state.set('ms:sha',sha);
 const cache=globalThis.caches?.default;if(cache)try{await cache.delete(new Request('https://d1reimagined.com/api/mission-status'));}catch{}
 return {ok:true,rows:rows.length,sha:sha.slice(0,7)};
}
