// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Scheduled Discord helpers, run from a Cron Trigger every five minutes (the Worker is HTTP-only: it polls over REST and never
// holds a gateway connection). Every decision is a pure function so tests can feed it fixtures; every write goes through
// discordApi, which logs instead of writing while DISCORD_AUTOMATION_DRY_RUN is anything but "0".
import {updateJobs,watchLoad,noteRun} from './discord-updates.mjs';
import {bugTriage} from './bug-triage.mjs';
import {chatTriage} from './chat-triage.mjs';
import {missionNotes} from './mission-notes.mjs';
import {answerPosts,playedReport} from './played.mjs';
const API='https://discord.com/api/v10';
const HOUR=3600000,DAY=86400000;
const CHANNEL_NAMES=['general','off-topic','tester-chat'];
const STAFF_ROLES=['vanguard','the speaker'];
const userAgent='ProjectTigerSite (https://d1reimagined.com, 1.0)';

export const dryRun=env=>String(env.DISCORD_AUTOMATION_DRY_RUN??'1').trim()!=='0';
// No fallback: without a valid DISCORD_GUILD_ID (wrangler.jsonc) the automation logs an error and does nothing.
export const guildId=env=>/^\d{17,20}$/.test(env.DISCORD_GUILD_ID||'')?env.DISCORD_GUILD_ID:'';
export const snowflakeTime=id=>Number(BigInt(id)>>22n)+1420070400000;
// "bug-reports" may carry an emoji prefix; compare on the plain name.
export const plainName=name=>String(name||'').toLowerCase().replace(/^[^a-z0-9]+/,'').trim();
const sleep=ms=>new Promise(r=>setTimeout(r,ms));

// The one REST helper. Reads always go out; writes are logged only in dry-run. A 429 waits retry_after (at most 10 s) and retries once.
export async function discordApi(env,method,path,{body,reason,query}={},load=fetch,wait=sleep){
 const write=method!=='GET';
 if(write&&dryRun(env)){console.log(JSON.stringify({event:'discord_automation_dry_run',method,path,body,reason}));return {ok:true,status:0,dry:true,data:null};}
 for(let attempt=0;attempt<2;attempt++){
  const headers={Authorization:'Bot '+String(env.DISCORD_BOT_TOKEN||'').trim(),'User-Agent':userAgent};
  if(body!==undefined)headers['Content-Type']='application/json';
  if(reason)headers['X-Audit-Log-Reason']=encodeURIComponent(String(reason).slice(0,400));
  let response;
  try{response=await load(API+path+(query?'?'+new URLSearchParams(query):''),{method,headers,body:body===undefined?undefined:JSON.stringify(body),signal:AbortSignal.timeout(8000)});}
  catch{return {ok:false,status:0,data:null};}
  if(response.status===429&&attempt===0){
   const info=await response.json().catch(()=>({}));
   await wait(Math.min(Math.max(Number(info.retry_after)||1,0),10)*1000);continue;
  }
  const data=response.status===204?null:await response.json().catch(()=>null);
  return {ok:response.ok,status:response.status,data};
 }
 return {ok:false,status:429,data:null};
}

// Channels and roles by name, cached for ten minutes per isolate. Returns {} when Discord cannot be reached.
const cache=new Map();
export async function guildNames(env,load=fetch,now=Date.now(),force=false){
 const hit=cache.get(guildId(env));
 if(!force&&hit&&now-hit.at<600000)return hit.value;
 const id=guildId(env);
 const [channels,roles]=await Promise.all([discordApi(env,'GET',`/guilds/${id}/channels`,{},load),discordApi(env,'GET',`/guilds/${id}/roles`,{},load)]);
 const value={channels:{},channelList:[],roles:{}};
 if(Array.isArray(channels.data)){value.channelList=channels.data;for(const c of channels.data)value.channels[plainName(c.name)]??=c;}
 if(Array.isArray(roles.data))for(const r of roles.data)value.roles[plainName(r.name)]=r.id;
 if(channels.ok)cache.set(id,{at:now,value});
 return value;
}
export const clearNamesCache=()=>cache.clear();
// Slash commands must answer in 3 s, so they never wait on Discord: ids come from the cache (usable for an hour), else plain
// #names, and a cache older than ten minutes is refreshed in the background by the caller (ctx.waitUntil).
export function cachedChannelIds(env,now=Date.now()){
 const hit=cache.get(guildId(env));
 if(!hit||now-hit.at>=HOUR)return {ids:{},stale:true};
 return {ids:Object.fromEntries(Object.entries(hit.value.channels).map(([n,c])=>[n,c.id])),stale:now-hit.at>=600000};
}
export const refreshNames=(env,load=fetch,now=Date.now())=>env.DISCORD_BOT_TOKEN?guildNames(env,load,now,true):Promise.resolve(null);

// State in D1 (migration 0016).
export function makeState(db){
 const changed=r=>(r?.meta?.changes??0)>0;
 return {
  async get(key){const row=await db.prepare('SELECT value FROM automation_state WHERE key=?').bind(key).first();return row?row.value:null;},
  async set(key,value){await db.prepare('INSERT INTO automation_state(key,value,updated_at) VALUES(?,?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value,updated_at=excluded.updated_at').bind(key,String(value),new Date().toISOString()).run();},
  // true only for the run that wrote the row, so overlapping runs cannot both act
  async claim(key,value){return changed(await db.prepare('INSERT INTO automation_state(key,value,updated_at) VALUES(?,?,?) ON CONFLICT(key) DO NOTHING').bind(key,String(value),new Date().toISOString()).run());},
  // claim a cooldown: succeeds when the key is absent or its stored time is older than ms
  async claimIfOlder(key,now,ms){return changed(await db.prepare('INSERT INTO automation_state(key,value,updated_at) VALUES(?,?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value,updated_at=excluded.updated_at WHERE CAST(automation_state.value AS INTEGER)<?').bind(key,String(now),new Date().toISOString(),now-ms).run());},
  // housekeeping: drop claim: and check: rows not touched since the cutoff (an ISO time)
  async prune(cutoff){await db.prepare("DELETE FROM automation_state WHERE (key LIKE 'claim:%' OR key LIKE 'check:%') AND updated_at<?").bind(cutoff).run();},
  async release(key){await db.prepare('DELETE FROM automation_state WHERE key=?').bind(key).run();}
 };
}
const parse=raw=>{try{return raw?JSON.parse(raw):null;}catch{return null;}};
// One budget per Worker run (the platform caps subrequests). The metered loader refuses once it is spent.
export const newBudget=(left=30)=>({left});
export const meter=(load,budget)=>async(...args)=>{if(budget.left<=0)return new Response('{}',{status:599});budget.left--;return load(...args);};

// ---- Channel helper: which message belongs elsewhere? Conservative on purpose; a miss costs nothing, a wrong pointer is noise.
// Two signals are required: a trigger word AND project context, so ordinary game or life chatter never matches.
const reContext=/\b(?:launcher|destiny\.exe|shadps4|tester (?:build|release)|reimagined|d1r|bug report zip)\b/i;
const reBug=/\b(?:crash(?:es|ed|ing)?|freez(?:e|es|ing)|froze|errors?|bugs?|not working|doesn'?t work)\b/i;
const reNoBug=/\b(?:no|any|without|zero|fixed|fixes|fixing)\s+(?:more\s+|the\s+|a\s+|that\s+|this\s+)?(?:bugs?|crash(?:es)?|errors?)\b/i;
const reAsk=/\b(?:where|how|anyone|link|send|share|download)\b/i;
const reFileWord=/\b(?:pkg|game files|eboot|fpkg)\b|\b(?:dump|iso)\b[^.?!\n]{0,20}\b(?:game|pkg|destiny|cusa\w*)\b|\b(?:game|pkg|destiny|cusa\w*)\b[^.?!\n]{0,20}\b(?:dump|iso)\b/i;
const reSetup=/\bhow (?:do|can|should) (?:i|we) (?:set ?up|install|run|launch|start)\b|\b(?:setup|install(?:ation)?) (?:help|question|problem)s?\b|\bstuck (?:on|at|during) (?:the )?(?:set ?up|install)/i;
const reTester=/\b(?:tester|launcher|shadps4|tester release|v0\.1\.0)\b/i;
const reIdea=/\bfeature request\b|\bsuggestion:|\bit would be (?:great|cool|nice) if the (?:launcher|project|bot)\b/i;

// Returns {topic} or null. channel is the plain name the message was posted in. Missing a real one beats pinging a chatter.
export function classify(content,channel){
 const text=String(content||'').replace(/```[\s\S]*?```/g,' ').trim();
 if(text.length<15||text.length>1500)return null;
 if(reAsk.test(text)&&reFileWord.test(text))return {topic:'files'};
 if(reBug.test(text)&&reContext.test(text)&&!reNoBug.test(text))return {topic:'bug'};
 if(channel==='general'&&reSetup.test(text)&&reTester.test(text))return {topic:'setup'};
 if(reIdea.test(text))return {topic:'idea'};
 return null;
}

export function pointer(topic,ch){
 const m=name=>ch[name]?`<#${ch[name]}>`:'#'+name;
 if(topic==='bug')return `That sounds like a bug. Please post it in ${m('bug-reports')}, one post per bug, with the report id from **Send report** in the launcher. Never attach game files.`;
 if(topic==='files')return `Game files, dumps and downloads can't be shared here. Please read ${m('rules')}: you bring your own game, and this project never distributes it.`;
 if(topic==='setup')return `Setup questions are best asked in ${m('tester-chat')}, where the testers are.`;
 return `Nice thought. Please post it in ${m('ideas')} so it doesn't get lost.`;
}

// Whether a message is eligible at all: a human, not staff, not a staff channel.
export function eligible(message,roleIds,channel,staffRoleIds){
 if(!message||message.author?.bot||message.webhook_id||message.type!==0&&message.type!==19)return false;
 if(!CHANNEL_NAMES.includes(channel))return false;
 return !(roleIds||[]).some(r=>staffRoleIds.includes(r));
}

export async function channelHelper(env,{load=fetch,state=makeState(env.DB),now=Date.now(),budget=null}={}){
 const names=await guildNames(env,load,now);
 const id=guildId(env),dry=dryRun(env);
 const ch=Object.fromEntries(Object.entries(names.channels).map(([n,c])=>[n,c.id]));
 const staff=STAFF_ROLES.map(r=>names.roles[r]).filter(Boolean);
 const decisions=[],answered=new Set(),left=()=>budget?budget.left:Infinity;
 if(!staff.length)return {skipped:'staff roles not found',decisions};// without them staff can't be told from members
 for(const name of CHANNEL_NAMES){
  const channel=names.channels[name];if(!channel||channel.type!==0)continue;
  if(left()<3)break;
  const key='last:'+channel.id,last=await state.get(key);
  const fetched=await discordApi(env,'GET',`/channels/${channel.id}/messages`,{query:last?{after:last,limit:'50'}:{limit:'1'}},load);
  if(!fetched.ok||!Array.isArray(fetched.data)||!fetched.data.length)continue;
  const messages=[...fetched.data].sort((a,b)=>(BigInt(a.id)<BigInt(b.id)?-1:1));
  if(!last){await state.set(key,messages[messages.length-1].id);continue;}// first run only records where to start
  let done=last;
  for(const message of messages){
   const hit=classify(message.content,name);
   if(hit&&left()<3)break;// the rest carries to the next run
   done=message.id;
   if(!hit||message.author?.bot||message.webhook_id||now-snowflakeTime(message.id)>HOUR||answered.has(message.author.id))continue;
   const cooldown='reply:'+message.author.id;
   if(dry){if(now-Number(await state.get(cooldown)||0)<HOUR)continue;}// dry run writes no claims at all
   else if(!await state.claim('claim:'+message.id,now)||!await state.claimIfOlder(cooldown,now,HOUR))continue;// the run that wins the claim answers
   const member=await discordApi(env,'GET',`/guilds/${id}/members/${message.author.id}`,{},load);
   if(!member.ok||!eligible(message,member.data?.roles,name,staff)){if(!dry)await state.release(cooldown);continue;}// unknown member: do nothing
   answered.add(message.author.id);
   const sent=await discordApi(env,'POST',`/channels/${channel.id}/messages`,{body:{content:pointer(hit.topic,ch),message_reference:{message_id:message.id,fail_if_not_exists:false},allowed_mentions:{parse:[],replied_user:false}},reason:'Channel helper: '+hit.topic},load);
   if(!sent.ok&&!dry){await state.release(cooldown);await state.release('claim:'+message.id);}
   decisions.push({channel:name,message:message.id,topic:hit.topic,sent:sent.ok});
  }
  await state.set(key,done);
 }
 return {decisions};
}

// ---- Bug-report hygiene.
export const tagId=(forum,name)=>(forum?.available_tags||[]).find(t=>plainName(t.name)===name)?.id;
const hasAttachmentOrZip=messages=>messages.some(m=>(m.attachments||[]).length||/\bzip\b|\.zip\b|\bR-[0-9A-Z]{8}\b/i.test(m.content||''));

// Needs info: 2 h to 3 days old, no attachment or zip mention in any message, not already tagged Needs info or Fixed.
export function needsInfo(thread,messages,forum,now){
 const age=now-snowflakeTime(thread.id),applied=thread.applied_tags||[];
 const needs=tagId(forum,'needs info'),fixed=tagId(forum,'fixed');
 if(age<2*HOUR||age>3*DAY||thread.thread_metadata?.locked)return false;
 if(fixed&&applied.includes(fixed)||needs&&applied.includes(needs))return false;
 return !hasAttachmentOrZip(messages);
}
// Fixed with no activity for 3 days (penicillin, 8 Dec): archive, never lock, so a new message opens it again. Activity = the newest message, or the post itself.
export function staleFixed(thread,forum,now){
 const fixed=tagId(forum,'fixed');
 if(!fixed||!(thread.applied_tags||[]).includes(fixed)||thread.thread_metadata?.locked)return false;
 return now-snowflakeTime(thread.last_message_id||thread.id)>=3*DAY;
}

export async function activeBugPosts(env,load=fetch){
 const names=await guildNames(env,load);
 const forum=names.channels['bug-reports'];
 if(!forum||forum.type!==15)return {forum:null,threads:[]};
 const listed=await discordApi(env,'GET',`/guilds/${guildId(env)}/threads/active`,{},load);
 // A post the bot itself opened is the team's own record of a known problem (14 Dec: 82 of 88 such posts got "attach the zip").
 // It is marked so the first look, the ask and the reminder leave it alone; closing a fixed, quiet post still applies.
 const me=await discordApi(env,'GET','/users/@me',{},load),own=me.ok?String(me.data?.id||''):'';
 return {forum,threads:(listed.data?.threads||[]).filter(t=>t.parent_id===forum.id).map(t=>own&&String(t.owner_id)===own?{...t,team:true}:t)};
}

const ASK='Thanks for the report. Could you press **Send report** in the launcher and post the report id here? It has the logs needed to look into this. Please never attach game files.';
const REMIND='A gentle reminder: a report id from **Send report** in the launcher would help a lot in looking into this. Please never attach game files.';
// State: needinfo:<id> = {asked_at, reminded, tagged}; asked_at null means tagged but the post failed (retry the post only).
// check:<id> = {at, zip}: when the post was last read, so a post is re-read at most every 2 hours (never again once it has a zip).
// Own switch (8 Dec): live only when DISCORD_HYGIENE_DRY_RUN is "0", apart from the older jobs' DISCORD_AUTOMATION_DRY_RUN.
export const hygieneEnv=env=>({...env,DISCORD_AUTOMATION_DRY_RUN:String(env.DISCORD_HYGIENE_DRY_RUN??'1')});
export async function bugHygiene(env,{load=fetch,state=makeState(env.DB),now=Date.now(),budget=null}={}){
 env=hygieneEnv(env);
 const left=()=>budget?budget.left:Infinity,live=!dryRun(env);
 const {forum,threads}=await activeBugPosts(env,load);
 const decisions=[],needs=tagId(forum,'needs info');
 const answered=await answerPosts(env,{forum,threads,load,state,now,left});
 for(const thread of threads){
  const age=now-snowflakeTime(thread.id);
  if(answered.has(thread.id)){decisions.push({thread:thread.id,action:answered.get(thread.id),ok:true});continue;}
  if(staleFixed(thread,forum,now)){
   if(left()<1)break;
   const r=await discordApi(env,'PATCH',`/channels/${thread.id}`,{body:{archived:true},reason:'Bug post fixed and quiet for 3 days'},load);
   decisions.push({thread:thread.id,action:'archive',ok:r.ok});continue;
  }
  if(thread.team)continue;
  const key='needinfo:'+thread.id,info=parse(await state.get(key)),pending=info&&!info.asked_at;
  if(info?.reminded)continue;
  if(!info&&age>3*DAY)continue;// too old: never fetched
  if(info&&!pending&&now-info.asked_at<DAY)continue;
  const seen=parse(await state.get('check:'+thread.id));
  if(!pending&&seen&&(seen.zip||now-seen.at<2*HOUR))continue;
  if(left()<4)break;// carries to the next run
  if(!pending){
   const fetched=await discordApi(env,'GET',`/channels/${thread.id}/messages`,{query:{limit:'50'}},load);
   if(!fetched.ok||!Array.isArray(fetched.data))continue;
   const zip=hasAttachmentOrZip(fetched.data);
   await state.set('check:'+thread.id,JSON.stringify({at:now,zip}));
   if(zip||!info&&!needsInfo(thread,fetched.data,forum,now))continue;
  }
  const first=!info||pending,applied=thread.applied_tags||[];
  let tagged=!first||!!info?.tagged;
  if(first&&!tagged){
   if(!needs||applied.includes(needs)||applied.length>=5)tagged=true;
   else tagged=(await discordApi(env,'PATCH',`/channels/${thread.id}`,{body:{applied_tags:[...applied,needs]},reason:'Bug post has no zip or attachment after 2 hours'},load)).ok;
  }
  const sent=await discordApi(env,'POST',`/channels/${thread.id}/messages`,{body:{content:first?ASK:REMIND,allowed_mentions:{parse:[]}},reason:first?'Bug post asks for the report zip':'One reminder for the report zip'},load);
  if(live){
   if(sent.ok)await state.set(key,JSON.stringify({asked_at:first?now:info.asked_at,reminded:!first,tagged:true}));
   else if(first&&tagged)await state.set(key,JSON.stringify({asked_at:null,reminded:false,tagged:true}));
  }
  decisions.push({thread:thread.id,action:first?'needs-info':'reminder',ok:sent.ok});
 }
 return {decisions};
}

// ---- Daily mod summary.
export function summaryText({members,delta,blocks,open,needInfo},day){
 const line=(label,v)=>`${label}: ${v===null||v===undefined?'not available':v}`;
 const m=members===null||members===undefined?'not available':`${members}`+(delta===null||delta===undefined?' (change not available yet)':` (${delta>=0?'+':''}${delta} since yesterday)`);
 return [`**Daily summary for ${day}**`,`Members (approximate): ${m}`,line('AutoMod blocks (24 h)',blocks),line('Open bug posts',open),line('Bug posts needing info',needInfo)].join('\n');
}
export async function dailySummary(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const id=guildId(env),day=new Date(now).toISOString().slice(0,10),key='summary:'+day;
 // once a day: forget claim and check rows older than 14 days
 if(state.prune&&await state.claim('prune:'+day,now))await state.prune(new Date(now-14*DAY).toISOString());
 if(await state.get(key))return {skipped:'already posted'};
 const names=await guildNames(env,load,now),log=names.channels['moderation-log'];
 if(!log)return {skipped:'no moderation-log channel'};
 const since=now-DAY;
 // The member count is the guild's approximate count; the change is against the count stored the day before (no exact 24 h join count exists over REST).
 const guild=await discordApi(env,'GET',`/guilds/${id}`,{query:{with_counts:'true'}},load);
 const members=guild.ok&&Number.isSafeInteger(guild.data?.approximate_member_count)?guild.data.approximate_member_count:null;
 const yesterday=new Date(now-DAY).toISOString().slice(0,10),before=Number(await state.get('members:'+yesterday));
 const delta=members!==null&&before>0?members-before:null;
 if(members!==null)await state.set('members:'+day,members);
 const audit=await discordApi(env,'GET',`/guilds/${id}/audit-log`,{query:{action_type:'143',limit:'100'}},load);
 const blocks=audit.ok&&Array.isArray(audit.data?.audit_log_entries)?audit.data.audit_log_entries.filter(e=>snowflakeTime(e.id)>=since).length:null;
 const {forum,threads}=await activeBugPosts(env,load);
 const fixed=tagId(forum,'fixed'),needs=tagId(forum,'needs info');
 const open=forum?threads.filter(t=>!(fixed&&(t.applied_tags||[]).includes(fixed))).length:null;
 const needInfo=forum?threads.filter(t=>needs&&(t.applied_tags||[]).includes(needs)).length:null;
 const sent=await discordApi(env,'POST',`/channels/${log.id}/messages`,{body:{content:summaryText({members,delta,blocks,open,needInfo},day),allowed_mentions:{parse:[]}},reason:'Daily mod summary'},load);
 if(sent.ok&&!dryRun(env))await state.set(key,now);
 return {posted:sent.ok,members,delta,blocks,open,needInfo};
}

// ---- Quiet nudge: when #general has been silent for 3 days, post one conversation starter at the project's daily time.
// At most one a week, never pings, and only when the last message there was not already a nudge (an unanswered nudge is not repeated).
// Reads nothing extra: the channel helper already stores the newest #general message id as last:<channel id>.
export const nudgePrompts=['What was the first exotic you ever got in Destiny 1?','Which Destiny 1 strike could you still run with your eyes closed?','Hunter, Warlock or Titan in Year One, and which subclass?','What is your best Vault of Glass story?','Which Destiny 1 social space did you prefer: the Tower or the Reef?','Which Crucible map from Destiny 1 do you miss most?','What was the hardest Destiny 1 activity you ever finished?','Which piece of Destiny 1 armour was your favourite look?','Which Destiny 1 music track still gets stuck in your head?','What would you want to see working first when Project Tiger can run more of the game?'];
export const QUIET_MS=3*DAY,NUDGE_EVERY_MS=7*DAY;
export function nudgeDue({lastId,lastWasNudge,lastNudgeAt,now}){
 const hour=new Date(now).getUTCHours();
 if(hour<17||hour>=20)return false;// only 17:00–20:00 UTC
 if(!lastId||lastWasNudge)return false;
 if(now-snowflakeTime(lastId)<QUIET_MS)return false;
 return !(lastNudgeAt&&now-lastNudgeAt<NUDGE_EVERY_MS);
}
// A different question from the Sunday digest's (that one rotates weekly over its own list); this one rotates by nudge count.
export const nudgeText=count=>`${nudgePrompts[count%nudgePrompts.length]}\n-# Quiet in here lately, so here's a question. Anyone can answer.`;
export async function quietNudge(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const lastNudgeAt=Number(await state.get('nudge:at')||0)||null;// one cheap D1 read; Discord is only asked inside the window
 const hour=new Date(now).getUTCHours();
 if(hour<17||hour>=20)return {skipped:'outside window'};
 if(lastNudgeAt&&now-lastNudgeAt<NUDGE_EVERY_MS)return {skipped:'nudged this week'};
 const names=await guildNames(env,load,now),general=names.channels['general'];
 if(!general||general.type!==0)return {skipped:'no general channel'};
 const lastId=await state.get('last:'+general.id);
 const lastWasNudge=!!lastId&&lastId===await state.get('nudge:message');
 if(!nudgeDue({lastId,lastWasNudge,lastNudgeAt,now}))return {skipped:'not quiet'};
 const count=Number(await state.get('nudge:count')||0);
 const dry=dryRun(env);
 if(!dry&&!await state.claimIfOlder('nudge:at',now,NUDGE_EVERY_MS))return {skipped:'claimed elsewhere'};
 const sent=await discordApi(env,'POST',`/channels/${general.id}/messages`,{body:{content:nudgeText(count),allowed_mentions:{parse:[]}},reason:'Quiet nudge'},load);
 if(dry)return {posted:sent.ok,dry:true};
 if(!sent.ok){await state.release('nudge:at');return {posted:false};}
 await state.set('nudge:count',count+1);
 if(sent.data?.id){await state.set('nudge:message',sent.data.id);await state.set('last:'+general.id,sent.data.id);}
 return {posted:true};
}

export const automationCron='*/5 * * * *',summaryCron='0 8 * * *';
// Entry point from scheduled(). A missing token or a failing job never throws into the other jobs.
export async function runAutomation(env,event,deps={}){
 if(!env.DISCORD_BOT_TOKEN)return {skipped:'no DISCORD_BOT_TOKEN'};
 if(!guildId(env)){console.log(JSON.stringify({event:'discord_automation_failed',job:'all',detail:'DISCORD_GUILD_ID is missing or invalid; nothing ran'}));return {skipped:'no DISCORD_GUILD_ID'};}
 const jobs=event.cron===summaryCron?{dailySummary}:{channelHelper,bugHygiene,playedReport,quietNudge,...updateJobs,bugTriage,chatTriage,missionNotes}// triage last: it reads attachments, and a run cut off there must not cost the other jobs;
 const out={},budget=deps.budget||newBudget(),tracker={current:null},load=watchLoad(meter(deps.load||fetch,budget),tracker);
 for(const [name,job] of Object.entries(jobs)){
  const t=updateJobs[name]?{calls:0}:null;// update jobs only: they are live, the older ones are still in dry run
  tracker.current=t;
  try{out[name]=await job(env,{...deps,load,budget});}catch(error){if(t)t.threw=true;console.log(JSON.stringify({event:'discord_automation_failed',job:name,detail:String(error?.message||error).slice(0,200)}));}
  tracker.current=null;
  if(t)try{await noteRun(env,name,t,{load,state:deps.state,now:deps.now});}catch{/* the alert must never break a run */}
 }
 return out;
}
