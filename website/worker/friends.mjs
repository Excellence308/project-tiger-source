// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Friends list for the launcher, and the home-screen info (players online, this week's rotation).
//   GET  /api/friends -> {"friends":[{"name","online"}],"incoming":["name"],"outgoing":["name"]}
//   POST /api/friends/request|accept|decline|remove  body {"name"} -> 200 the same shape, or 4xx {"error":"text"}
//   Auth as /api/tester/account (Bearer tester key, rate limit, pause, Scout role). The tester needs an account (404 no_account).
//   Names match ignoring case. A request to someone who already asked you is an accept.
//   /friends in Discord does the same (friendsInteraction). Who is asked there by Discord member is in "outgoing" as ASKED+number until
//   they accept: the launcher shows only what looks like a Guardian's name, and none begins with a hyphen. {"name"} takes it back.
//   GET  /api/internal/friends (Bearer TESTER_KEYS_TOKEN) -> {"pairs":[["NameA","NameB"],..]} accepted pairs, for the VPS's friends.tsv.
//   PUT  /api/internal/presence (same token) {"accounts":["a…"]} -> the accounts with a live set right now (replaces the last list).
//   GET  /api/players-online -> {"online":N,"in_activity":null}; GET /api/rotation -> {"week_start","items":[]} (public, cached).
import {authorizeTester} from './tester-relay.mjs';
import {accountOfMember} from './tester-account.mjs';

const MAX_LINKS=100,FRESH_MS=150000,PER_KEY_HOUR=240,PER_IP_HOUR=600,EPHEMERAL=64,ASKED='-Discord-';
const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});
const pair=(x,y)=>x<y?[x,y]:[y,x];
const guardian=(env,name)=>env.DB.prepare('SELECT account,name FROM tester_accounts WHERE name_lc=?').bind(name.trim().toLowerCase()).first();

async function names(env,accounts){
 if(!accounts.length)return new Map();
 const {results=[]}=await env.DB.prepare(`SELECT account,name FROM tester_accounts WHERE account IN (${accounts.map(()=>'?').join(',')})`).bind(...accounts).all();
 return new Map(results.map(r=>[r.account,r.name]));
}

// The Discord member(s) whose tester key account ?1 plays with.
const MEMBER='SELECT k.discord_user FROM tester_keys k JOIN tester_accounts a ON a.tester=k.tester WHERE a.account=?1 AND k.revoked_at IS NULL';
const asks=async(env,me)=>(await env.DB.prepare('SELECT id,member FROM friend_asks WHERE asker=? ORDER BY id').bind(me).all()).results||[];

export async function friendState(env,me,now=Date.now()){
 const {results=[]}=await env.DB.prepare('SELECT a,b,status,requester FROM friend_links WHERE a=? OR b=?').bind(me,me).all();
 const other=r=>r.a===me?r.b:r.a,nm=await names(env,results.map(other));
 const live=new Set(((await env.DB.prepare('SELECT account FROM presence WHERE seen_at>?').bind(new Date(now-FRESH_MS).toISOString()).all()).results||[]).map(r=>r.account));
 const by=(f)=>results.filter(f).map(r=>[nm.get(other(r)),other(r)]).filter(x=>x[0]).sort((p,q)=>p[0].toLowerCase()<q[0].toLowerCase()?-1:1);
 const friends=by(r=>r.status==='accepted').map(([name,a])=>({name,online:live.has(a)}));
 const asked=((await env.DB.prepare(`SELECT x.name FROM friend_asks q JOIN tester_accounts x ON x.account=q.asker WHERE q.declined=0 AND q.member IN (${MEMBER}) ORDER BY x.name_lc`).bind(me).all()).results||[]).map(r=>r.name);
 return {friends,incoming:[...new Set([...by(r=>r.status==='pending'&&r.requester!==me).map(x=>x[0]),...asked])].filter(n=>!friends.some(f=>f.name===n)),
  outgoing:[...by(r=>r.status==='pending'&&r.requester===me).map(x=>x[0]),...(await asks(env,me)).map(r=>ASKED+r.id)]};
}

const FULL='Your friends list is full.';
const full=async(env,me)=>(await env.DB.prepare('SELECT (SELECT COUNT(*) FROM friend_links WHERE a=?1 OR b=?1)+(SELECT COUNT(*) FROM friend_asks WHERE asker=?1) c').bind(me).first()).c>=MAX_LINKS;

/** Do it for account `me`. Returns what went wrong, {status,note,error} with a text for the player, or nothing. */
export async function friendAction(env,me,action,target,now=Date.now()){
 const no=(status,note,error)=>({status,note,error});
 if(!target)return no(404,'unknown','No Guardian by that name');
 if(target.account===me)return no(400,'rejected','That is you.');
 const [a,b]=pair(me,target.account);
 const theirs=`FROM friend_asks WHERE asker=?2 AND declined=0 AND member IN (${MEMBER})`;
 // decline and remove: also cancels my own request
 if(action==='decline'||action==='remove'){await env.DB.batch([env.DB.prepare('DELETE FROM friend_links WHERE a=? AND b=?').bind(a,b),
  env.DB.prepare(`UPDATE friend_asks SET declined=1 WHERE id IN (SELECT id ${theirs})`).bind(me,target.account)]);return;}
 const link=await env.DB.prepare('SELECT status,requester FROM friend_links WHERE a=? AND b=?').bind(a,b).first();
 if(link?.status==='pending'&&link.requester!==me||await env.DB.prepare('SELECT 1 '+theirs).bind(me,target.account).first()){
  await env.DB.batch([env.DB.prepare("INSERT INTO friend_links(a,b,status,requester,created_at) VALUES(?,?,'accepted',?,?) ON CONFLICT(a,b) DO UPDATE SET status='accepted'").bind(a,b,target.account,new Date(now).toISOString()),
   env.DB.prepare('DELETE '+theirs).bind(me,target.account)]);
  return;
 }
 if(action==='accept')return no(404,'rejected','No request from that Guardian');
 if(link)return;
 if(await full(env,me))return no(400,'full',FULL);
 await env.DB.prepare('INSERT INTO friend_links(a,b,status,requester,created_at) VALUES(?,?,?,?,?) ON CONFLICT(a,b) DO NOTHING').bind(a,b,'pending',me,new Date(now).toISOString()).run();
}

export async function testerFriends(request,env,{now=Date.now(),load=fetch}={}){
 const url=new URL(request.url);
 if(url.hostname!=='d1reimagined.com')return answer(404,{error:'not_found'});// preview hosts never answer
 const action=url.pathname.slice('/api/friends'.length).replace(/^\//,'');
 const post=['request','accept','decline','remove'].includes(action);
 if(action&&!post)return answer(404,{error:'not_found'});
 if(request.method!==(post?'POST':'GET'))return answer(405,{error:'method_not_allowed'},{Allow:post?'POST':'GET'});
 const {row,note,response}=await authorizeTester(request,env,{now,load,bucket:'tfr',event:'tester_friends',perKey:PER_KEY_HOUR,perIp:PER_IP_HOUR,
  paused:()=>env.TESTER_HOSTED_ENABLED!=='1',tooMany:'Too many tries. Wait a few minutes and try again.'});
 if(response)return response;
 const mine=await env.DB.prepare('SELECT account FROM tester_accounts WHERE tester=?').bind(row.tester).first();
 if(!mine){note('no_account');return answer(404,{error:'no_account'});}
 const me=mine.account;
 if(!post){note('ok');return answer(200,await friendState(env,me,now));}
 const text=await request.text().catch(()=>'');
 let body;try{body=text.length<=1024?JSON.parse(text):null;}catch{body=null;}
 if(!body||typeof body!=='object'||Array.isArray(body)||typeof body.name!=='string'||Object.keys(body).some(k=>k!=='name')){note('rejected');return answer(400,{error:'That request was not understood.'});}
 if(action==='remove'&&body.name.startsWith(ASKED)){
  await env.DB.prepare('DELETE FROM friend_asks WHERE asker=? AND id=?').bind(me,Number(body.name.slice(ASKED.length))||0).run();
  note(action);return answer(200,await friendState(env,me,now));
 }
 const wrong=await friendAction(env,me,action,await guardian(env,body.name),now);
 if(wrong){note(wrong.note);return answer(wrong.status,{error:wrong.error});}
 note(action);return answer(200,await friendState(env,me,now));
}

// /friends in Discord. The player is the Guardian of the tester key this Discord member holds. Nothing that is
// answered about a named member may depend on whether they have a Guardian, or on which is theirs.
const name={type:3,name:'name',description:'Their Guardian name',max_length:16},who=[{type:6,name:'member',description:'The Discord member'},name];
export const friendsCommand={name:'friends',description:'Your friends on our servers, the same list as in the launcher',options:[
 {type:1,name:'list',description:'Your friends, who is online, and open requests'},
 {type:1,name:'add',description:'Ask a Guardian to be your friend',options:who},
 {type:1,name:'accept',description:'Accept a request',options:[{...name,required:true}]},
 {type:1,name:'decline',description:'Decline a request',options:[{...name,required:true}]},
 {type:1,name:'remove',description:'Remove a friend, or take your own request back',options:who}]};

const DONE={accept:'You are friends now.',decline:'Declined.',remove:'Removed.'};
export async function friendsInteraction(interaction,env,{now=Date.now()}={}){
 const say=content=>({type:4,data:{content:content.slice(0,1990),flags:EPHEMERAL,allowed_mentions:{parse:[]}}});
 const user=String(interaction.member?.user?.id||interaction.user?.id||''),sub=interaction.data?.options?.[0];
 const me=(await accountOfMember(env,user))?.account;
 if(!me)return say('You need a Guardian on our servers first: play there once, then press Sign in with Discord in the launcher.');
 const action=sub?.name==='add'?'request':sub?.name,opt=k=>String(sub?.options?.find(o=>o.name===k)?.value||'');
 let target;
 if(action==='request'||DONE[action]){
  const member=opt('member'),name=opt('name');
  if(!member===!name)return say('Choose a member or type a Guardian name, one of the two.');
  if(member){
   if(member===user)return say('That is you.');
   if(action==='remove')await env.DB.prepare('DELETE FROM friend_asks WHERE asker=? AND member=?').bind(me,member).run();
   else if(!(await asks(env,me)).some(r=>r.member===member)){
    if(await full(env,me))return say(FULL);
    await env.DB.prepare('INSERT INTO friend_asks(asker,member,created_at) VALUES(?,?,?) ON CONFLICT DO NOTHING').bind(me,member,new Date(now).toISOString()).run();
   }
  }else{
   target=await guardian(env,name);
   const wrong=await friendAction(env,me,action,target,now);
   if(wrong)return say(wrong.error.replace(/\.?$/,'.'));
  }
 }
 const {friends,incoming,outgoing}=await friendState(env,me,now),list=(title,all)=>all.length?[`**${title}:** ${all.slice(0,30).join(', ')}${all.length>30?' and more':''}`]:[];
 const first=action==='request'?[friends.some(f=>f.name===target?.name)?DONE.accept:'Asked. If they play on our servers, they can accept in the launcher or with `/friends accept`.']:DONE[action]?[DONE[action]]:[];
 return say([...first,...list('Asked you',incoming),...list('You asked',[...outgoing.filter(n=>!n.startsWith(ASKED)),...(await asks(env,me)).map(r=>`<@${r.member}>`)]),...friends.length?list('Friends',friends.map(f=>f.name+(f.online?' • online':''))):['You have no friends here yet. Ask one with `/friends add`.']].join('\n\n'));
}

// The VPS's friends.tsv: accepted pairs by Guardian name.
export async function friendsFeed(env){
 const {results=[]}=await env.DB.prepare("SELECT x.name na,y.name nb FROM friend_links l JOIN tester_accounts x ON x.account=l.a JOIN tester_accounts y ON y.account=l.b WHERE l.status='accepted' ORDER BY l.a,l.b").all();
 return {pairs:results.map(r=>[r.na,r.nb])};
}

export async function writePresence(request,env,now=Date.now()){
 let body;try{body=JSON.parse(new TextDecoder().decode(await request.arrayBuffer()).slice(0,60000));}catch{body=null;}
 const list=body&&Array.isArray(body.accounts)?body.accounts:null;
 if(!list||list.length>500||!list.every(x=>typeof x==='string'&&/^a[0-9a-f]{12}$/.test(x)))return {error:'bad_list'};
 const at=new Date(now).toISOString();
 await env.DB.batch([env.DB.prepare('DELETE FROM presence'),...[...new Set(list)].map(x=>env.DB.prepare('INSERT INTO presence(account,seen_at) VALUES(?,?)').bind(x,at))]);
 return {ok:true,online:new Set(list).size};
}

export async function playersOnline(env,now=Date.now()){
 const r=await env.DB.prepare('SELECT COUNT(*) c FROM presence WHERE seen_at>?').bind(new Date(now-FRESH_MS).toISOString()).first();
 // in_activity: the servers do not report it yet, so null (never a guess).
 return answer(200,{online:r?.c||0,in_activity:null},{'Cache-Control':'public, max-age=30'});
}

// The weekly reset is Tuesday 09:00 UTC. Items stay empty until our servers report what they serve this week.
export function rotation(now=Date.now()){
 const d=new Date(now),back=((d.getUTCDay()+5)%7),start=Date.UTC(d.getUTCFullYear(),d.getUTCMonth(),d.getUTCDate()-back,9);
 return answer(200,{week_start:new Date(start>now?start-7*86400000:start).toISOString(),items:[]},{'Cache-Control':'public, max-age=300'});
}

// Links and presence of accounts that no longer exist go with them (daily cron).
export const pruneFriends=env=>env.DB.batch([
 env.DB.prepare('DELETE FROM friend_links WHERE a NOT IN (SELECT account FROM tester_accounts) OR b NOT IN (SELECT account FROM tester_accounts)'),
 env.DB.prepare('DELETE FROM friend_asks WHERE asker NOT IN (SELECT account FROM tester_accounts)'),
 env.DB.prepare('DELETE FROM presence WHERE account NOT IN (SELECT account FROM tester_accounts)')]);
