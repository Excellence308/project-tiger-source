// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Which machine is Our servers (docs/ARCHITECTURE.md, "When something fails"), so that two never both are.
//   /api/internal/world (Bearer TESTER_KEYS_TOKEN), for the machines themselves (ps4/hosting/d1-world):
//   GET -> {"record":null|{"machine","epoch","left"},"addresses":{machine:"wss://…"}}   left: seconds, below 0 when it ran out
//   PUT {"do":"renew","machine","epoch"}        the machine in charge, still in time or not, as long as nobody took over
//       {"do":"claim","machine","epoch"}        another machine, once the record with that epoch ran out (epoch 0: there is no record yet)
//       {"do":"give","machine","epoch","to"}    a planned move
//   -> the same answer, or 409 with it when the record says otherwise. Only this clock counts: the machines get seconds, never a time.
// Off unless the var WORLD_RECORD is "1": the launcher then gets RELAY_URL as before. The addresses are the Worker secret
// RELAY_URLS, {"<machine>":"wss://…"}: never in git, the database, logs or a public answer.
//   GET /api/internal/countries (same token) -> {"days":[{"day","country","starts"}]}: presses of Play on Our servers, 30 days.
import {readLimited} from './validation.mjs';

export const WORLD='main',GOOD_MS=180000,DAYS=30;
const MACHINE=/^[a-z][a-z0-9-]{0,31}$/,DAY=86400000,day=ms=>new Date(ms).toISOString().slice(0,10);
export const worldOn=env=>env.WORLD_RECORD==='1';
const read=env=>env.DB.prepare('SELECT machine,epoch,good_until FROM worlds WHERE world=?').bind(WORLD).first();

function addresses(env){
 let all;try{all=Object.entries(JSON.parse(env.RELAY_URLS));}catch{return {};}
 return Object.fromEntries(all.filter(([m,u])=>MACHINE.test(m)&&typeof u==='string'&&u.startsWith('wss://')));
}
// The address the launcher gets; null when the machine in charge has none (never another machine's).
export async function relayAddress(env){
 const row=worldOn(env)?await read(env):null;
 return row?addresses(env)[row.machine]??null:env.RELAY_URL;
}

// {status, body} for the endpoint.
export async function worldRecord(request,env,now=Date.now()){
 if(!worldOn(env))return {status:503,body:{error:'off'}};
 const known=addresses(env);let status=200;
 if(request.method==='PUT'){
  let b;try{b=JSON.parse(new TextDecoder().decode(await readLimited(request,1000)));}catch{b=null;}
  const {do:what,machine,epoch,to}=b||{},until=now+GOOD_MS;
  if(!Object.hasOwn(known,machine)||!Number.isInteger(epoch)||epoch<0||what==='give'&&(!Object.hasOwn(known,to)||to===machine))return {status:400,body:{error:'bad_request'}};
  // One statement each, with the epoch the machine knows: of two at the same time only one changes the row.
  const sql={
   renew:()=>env.DB.prepare('UPDATE worlds SET good_until=? WHERE world=? AND machine=? AND epoch=?').bind(until,WORLD,machine,epoch),
   give:()=>env.DB.prepare('UPDATE worlds SET machine=?,epoch=epoch+1,good_until=? WHERE world=? AND machine=? AND epoch=?').bind(to,until,WORLD,machine,epoch),
   claim:()=>env.DB.prepare('INSERT INTO worlds(world,machine,epoch,good_until) VALUES(?1,?2,?3+1,?4) ON CONFLICT(world) DO UPDATE SET machine=?2,epoch=epoch+1,good_until=?4 WHERE epoch=?3 AND good_until<?5 AND machine<>?2').bind(WORLD,machine,epoch,until,now),
  };
  if(!Object.hasOwn(sql,what))return {status:400,body:{error:'bad_request'}};
  if(!(await sql[what]().run()).meta.changes)status=409;
 }
 const row=await read(env);
 return {status,body:{record:row&&{machine:row.machine,epoch:row.epoch,left:Math.round((row.good_until-now)/1000)},addresses:known}};
}

// Cloudflare's own two letters for where the request came from, added to that day's total. Nothing of the request is kept.
export const countStart=(env,request,now=Date.now())=>{
 const c=request.headers.get('cf-ipcountry')||'';
 return env.DB.prepare('INSERT INTO starts_by_country(day,country,starts) VALUES(?,?,1) ON CONFLICT(day,country) DO UPDATE SET starts=starts+1').bind(day(now),/^[A-Z][A-Z0-9]$/.test(c)?c:'XX').run();
};
export const startsByCountry=async env=>({days:(await env.DB.prepare('SELECT day,country,starts FROM starts_by_country ORDER BY day DESC,starts DESC,country').all()).results});
export const pruneStarts=(env,now=Date.now())=>env.DB.prepare('DELETE FROM starts_by_country WHERE day<?').bind(day(now-DAYS*DAY)).run();
