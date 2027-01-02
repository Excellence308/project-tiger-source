// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// GET /api/tester/relay — the launcher asks where the hosted servers' relay is, with its identity (tester-keys.mjs).
// Contract (pinned with the launcher):
//   Authorization: Bearer <tester key>; no body, no query string. X-Again: 1 from the relay client of a running game.
//   200 {"relay_url"}            the key is active and its Discord account, if it has one, is not banned
//   401 {"error":"key_invalid"}  missing, malformed, unknown or revoked
//   403 {"error":"role_missing"} its Discord account was banned; the key is revoked too
//   429 {"error":"rate_limited"} with Retry-After (seconds)
//   503 {"error":"paused"}       hosted play switched off, or the account can't be checked right now
//   Any answer may carry "message" (plain text, at most 200 characters) for the launcher to show as it is.
// The relay address is the Worker secret RELAY_URL, or with WORLD_RECORD that of the machine in charge (world.mjs): never in git, the site, logs or error text. The key itself is
// never logged or stored; only its SHA-256 is compared. The account is checked live with Discord, cached 5 minutes; if
// Discord can't be reached, one confirmed in the last 24 hours is accepted.
import {seenFrom,sha256} from './tester-keys.mjs';
import {guildId} from './discord-automation.mjs';
import {relayAddress,countStart} from './world.mjs';

const MIN=60000,ROLE_FRESH=5*MIN,ROLE_GRACE=24*60*MIN,PER_KEY_HOUR=30,PER_IP_HOUR=120;
const KEY_RE=/^d1t_[0-9A-HJKMNP-TV-Z]{32}$/;
const UNKNOWN='Our servers don’t know the Guardian on this PC. Sign in to your Project Tiger account to get yours back, or start a new one.';
const SNOWFLAKE=/^\d{17,20}$/;

const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});

// One bucket per hour and per key hash / IP hash, in the shared rate_limits table (pruned by the daily cron).
export async function overLimit(env,ip,keyHash,now,{bucket='trl',perKey=PER_KEY_HOUR,perIp=PER_IP_HOUR}={}){
 const hour=Math.floor(now/3600000);
 const buckets=[[`${bucket}:${hour}:ip:${(await sha256('d1-relay|'+ip)).slice(0,24)}`,perIp]];
 if(keyHash)buckets.push([`${bucket}:${hour}:k:${keyHash.slice(0,24)}`,perKey]);
 const rows=await env.DB.batch(buckets.map(([b])=>env.DB.prepare('INSERT INTO rate_limits(bucket,count) VALUES(?,1) ON CONFLICT(bucket) DO UPDATE SET count=count+1 RETURNING count').bind(b)));
 return rows.some((r,i)=>(r.results?.[0]?.count||0)>buckets[i][1])?3600-Math.floor(now/1000)%3600:0;
}
export const pruneRelayLimits=(env,now=Date.now())=>env.DB.batch(['trl','tnw','tac','pai','pak','pan','tfr','tcl','wfo','wft'].map(b=>env.DB.prepare(`DELETE FROM rate_limits WHERE bucket LIKE '${b}:%' AND bucket < ?`).bind(`${b}:${Math.floor(now/3600000)-48}`)));

// 'ok' | 'missing' | 'unknown' (Discord unreachable or refused for a reason that says nothing about the member).
export async function scoutRole(env,user,load){
 const guild=guildId(env);
 if(!guild||!env.DISCORD_BOT_TOKEN)return 'unknown';
 let r;
 try{r=await load(`https://discord.com/api/v10/guilds/${guild}/members/${user}`,{headers:{Authorization:`Bot ${env.DISCORD_BOT_TOKEN}`},signal:AbortSignal.timeout(5000)});}
 catch{return 'unknown';}
 // Only Unknown Member (10007) and Unknown User (10013) mean the person is gone. Any other 404, such as Unknown
 // Guild (10004: wrong guild id, or the bot removed from the server), or one whose body doesn't parse, says nothing
 // about the member and must never revoke.
 if(r.status===404){let code;try{code=(await r.json())?.code;}catch{return 'unknown';}return code===10007||code===10013?'missing':'unknown';}
 if(!r.ok)return 'unknown';
 let m;try{m=await r.json();}catch{return 'unknown';}
 return 'ok';// open testing (22 Dec): being a member of the server is enough; 'role_missing' now means they left
}

// Somebody who left the server plays on; somebody banned does not. Only Unknown Ban (10026) says "not banned": with any other answer
// (the bot may lack the Ban Members permission) who is not a member counts as banned, as before.
export async function playerStanding(env,user,load){
 const role=await scoutRole(env,user,load);
 if(role!=='missing')return role;
 try{
  const r=await load(`https://discord.com/api/v10/guilds/${guildId(env)}/bans/${user}`,{headers:{Authorization:`Bot ${env.DISCORD_BOT_TOKEN}`},signal:AbortSignal.timeout(5000)});
  return r.status===404&&(await r.json())?.code===10026?'ok':'missing';
 }catch{return 'missing';}
}

// The key check both tester endpoints share (/api/tester/relay and /api/tester/account): rate limit, pause, key,
// Discord account. Returns {row} for an active key, or {response} to send as it is. `bucket` names the rate-limit counters,
// `event` the log line, `paused` says whether the endpoint is switched off.
export async function authorizeTester(request,env,{now=Date.now(),load=fetch,bucket='trl',event='tester_relay',perKey=PER_KEY_HOUR,perIp=PER_IP_HOUR,paused=()=>env.TESTER_HOSTED_ENABLED!=='1'||!env.RELAY_URL,tooMany='Too many tries. Wait a few minutes and press Play again.'}={}){
 const note=(outcome)=>console.log(JSON.stringify({event,outcome}));// never the key, its hash, an IP or a Discord id
 const auth=request.headers.get('authorization')||'';
 const key=auth.startsWith('Bearer ')?auth.slice(7).trim():'';
 const keyHash=KEY_RE.test(key)?await sha256(key):'';
 const wait=await overLimit(env,request.headers.get('cf-connecting-ip')||'unknown',keyHash,now,{bucket,perKey,perIp}).catch(()=>0);
 if(wait){note('rate_limited');return {response:answer(429,{error:'rate_limited',message:tooMany},{'Retry-After':String(wait)})};}
 if(paused()){note('paused');return {response:answer(503,{error:'paused',message:'Hosted play is paused for now. Check the Project Tiger Discord for news.'})};}
 if(!keyHash){note('key_invalid');return {response:answer(401,{error:'key_invalid',message:UNKNOWN})};}
 const row=await env.DB.prepare('SELECT key_sha256,tester,discord_user,role_ok_at FROM tester_keys WHERE key_sha256=? AND revoked_at IS NULL').bind(keyHash).first();
 if(!row){note('key_invalid');return {response:answer(401,{error:'key_invalid',message:UNKNOWN})};}
 // Most players' Discord account is not known: nothing to check.
 if(SNOWFLAKE.test(row.discord_user)){
  const last=Date.parse(row.role_ok_at||'')||0;
  if(now-last>ROLE_FRESH){
   const role=await playerStanding(env,row.discord_user,load);
   if(role==='ok')await env.DB.prepare('UPDATE tester_keys SET role_ok_at=? WHERE discord_user=? AND revoked_at IS NULL').bind(new Date(now).toISOString(),row.discord_user).run();
   else if(role==='missing'){
    await env.DB.prepare('UPDATE tester_keys SET revoked_at=? WHERE discord_user=? AND revoked_at IS NULL').bind(new Date(now).toISOString(),row.discord_user).run();
    note('role_missing');
    return {response:answer(403,{error:'role_missing',message:'Your Discord account isn’t in the Project Tiger Discord. Join it and try again, or ask there.'})};
   }
   else if(now-last>ROLE_GRACE){note('role_unchecked');return {response:answer(503,{error:'paused',message:'We couldn’t check your Discord account just now. Try again in a few minutes.'})};}
  }
 }
 return {row,note};
}

export async function testerRelay(request,env,{now=Date.now(),load=fetch}={}){
 const url=new URL(request.url);
 if(url.hostname!=='d1reimagined.com')return answer(404,{error:'not_found'});// preview hosts never answer
 if(request.method!=='GET')return answer(405,{error:'method_not_allowed'},{Allow:'GET'});
 const {row,note,response}=await authorizeTester(request,env,{now,load});
 if(response)return response;
 const relay=await relayAddress(env);
 if(!relay){note('no_address');return answer(503,{error:'paused',message:'Hosted play is paused for now. Check the Project Tiger Discord for news.'});}
 note('ok');
 // X-Again: the relay client of a running game, whose address went dead. Nobody pressed Play.
 if(!request.headers.get('X-Again')){
  await countStart(env,request,now).catch(()=>{});
  // Staff can match a report or a failed start to the tester by this time (/tester-info at:).
  await env.DB.prepare('INSERT INTO tester_key_uses(tester,at) VALUES(?,?)').bind(row.tester,new Date(now).toISOString()).run().catch(()=>{});
 }
 const from=await seenFrom(env,request);
 await env.DB.prepare('UPDATE tester_keys SET seen_from=? WHERE key_sha256=? AND seen_from IS NOT ?').bind(from,row.key_sha256,from).run().catch(()=>{});
 // tester: the id only (never the Discord user); the launcher puts it in its bug reports.
 return answer(200,{relay_url:relay,tester:row.tester});
}
