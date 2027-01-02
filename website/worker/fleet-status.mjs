// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Live server status for the bot's /status answer, pushed by the VPS (never read from it).
//   PUT /api/internal/fleet (Bearer TESTER_KEYS_TOKEN) {"at","live":{"sha","subject","since"},"sets":[{"kind":"shared"|"solo","players":N,"release":"abc1234","old":bool}],"changes":[{"sha","subject","at"}]}
//   and every ten minutes "missions": totals per mission (played.mjs), kept apart and shown by /api/mission-board
//   GET /api/fleet-status -> the same stored copy (public, 30 s). Counts, release ids and public PR titles only: no tester ids, no hosts, no paths.
import {makeState} from './discord-automation.mjs';
import {cleanPlayed,PLAYED_KEY} from './played.mjs';

export const FLEET_KEY='fleet:status',STALE_MS=600000;
const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});
const sha=x=>typeof x==='string'&&/^[0-9a-f]{7,40}$/.test(x)?x.slice(0,7):null;
// a PR-style title only ("... (#1265)"): the repo's own public text, never a free-form note
const title=x=>typeof x==='string'&&/^[^\n]{3,140} \(#\d{1,6}\)$/.test(x)?x:null;

export function cleanFleet(body){
 if(!body||typeof body!=='object')return null;
 const sets=Array.isArray(body.sets)?body.sets.slice(0,12):[];
 const out=[];
 for(const s of sets){
  if(!s||(s.kind!=='shared'&&s.kind!=='solo')||!Number.isInteger(s.players)||s.players<0||s.players>999||!sha(s.release))return null;
  out.push({kind:s.kind,players:s.players,release:sha(s.release),old:s.old===true});
 }
 const live=body.live&&sha(body.live.sha)?{sha:sha(body.live.sha),subject:title(body.live.subject),since:Number.isFinite(Date.parse(body.live.since))?new Date(body.live.since).toISOString():null}:null;
 const changes=(Array.isArray(body.changes)?body.changes:[]).slice(0,6).map(c=>c&&sha(c.sha)&&title(c.subject)?{sha:sha(c.sha),subject:title(c.subject),at:Number.isFinite(Date.parse(c.at))?new Date(c.at).toISOString():null}:null).filter(Boolean);
 return {sets:out,live,changes};
}

export async function writeFleet(request,env,now=Date.now()){
 let body;try{body=JSON.parse(new TextDecoder().decode(await request.arrayBuffer()).slice(0,100000));}catch{body=null;}
 const c=cleanFleet(body),missions=body?.missions==null?null:cleanPlayed(body.missions);
 if(!c||body.missions!=null&&!missions)return {error:'bad_status'};
 if(missions)await makeState(env.DB).set(PLAYED_KEY,JSON.stringify({at:now,missions}));
 await makeState(env.DB).set(FLEET_KEY,JSON.stringify({...c,at:new Date(now).toISOString()}));
 return {ok:true,sets:c.sets.length};
}

export async function readFleet(env,now=Date.now()){
 const raw=await makeState(env.DB).get(FLEET_KEY);
 let j=null;try{j=raw?JSON.parse(raw):null;}catch{}
 if(!j||!(now-Date.parse(j.at)<STALE_MS))return null;
 return j;
}

export const fleetStatus=async(env,now=Date.now())=>answer(200,(await readFleet(env,now))||{unavailable:true},{'Cache-Control':'public, max-age=30'});

// The lines /status adds. Empty when the VPS has not pushed in 10 minutes (an old number is worse than none).
export function fleetLines(f,now=Date.now()){
 if(!f)return [];
 const sh=f.sets.filter(s=>s.kind==='shared'),so=f.sets.filter(s=>s.kind==='solo');
 const people=a=>a.reduce((n,s)=>n+s.players,0);
 const parts=[];
 if(sh.length)parts.push(`shared server: ${people(sh)} playing`);
 if(so.length)parts.push(`${so.length} solo session${so.length===1?'':'s'}`);
 const lag=f.sets.some(s=>s.old);
 const out=[`**Our servers:** ${parts.join(' · ')||'idle'}${f.live?` · running ${f.live.sha}${lag?' (some sets still on the previous version until they empty)':''}`:''}`];
 if(f.live?.subject)out.push(`**Live now:** ${f.live.subject}`);
 if(f.changes.length)out.push('**Recent server changes:** '+f.changes.slice(0,3).map(c=>c.subject).join(' · '));
 return out;
}
