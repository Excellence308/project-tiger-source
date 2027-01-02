// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// What real play on our servers says about each mission. ps4/hosting/d1-status-push sends totals of the last 7 days with the fleet status
// (never a player, a run or its time; a group under 3 players arrives as null). From them: the words on the mission boards, which bug posts a
// finish answers (bugHygiene closes those), and a private alarm when an update makes a mission much harder to finish.
import {discordApi,guildNames,makeState,snowflakeTime,tagId,dryRun,hygieneEnv} from './discord-automation.mjs';
import {githubFetch} from './github.mjs';
import {SOURCE_REPO} from './live-data.mjs';

export const PLAYED_KEY='missions:played',POSTS_KEY='missions:posts',FRESH_MS=2*86400000;
const HOUR=3600000,DATE=/^\d{4}-\d{2}-\d{2}$/;
const num=x=>x===null||Number.isInteger(x)&&x>=0&&x<1e6,pct=x=>Number.isInteger(x)&&x>=0&&x<=100;
const parse=raw=>{try{return raw?JSON.parse(raw):null;}catch{return null;}};

// Only the known fields are kept; one bad row refuses the whole list.
const cleanStep=s=>s&&Number.isInteger(s.n)&&s.n>=0&&s.n<100&&/^\w{1,80}$/.test(s.name)&&num(s.stopped)?{n:s.n,name:s.name,stopped:s.stopped}:null;
const cleanTotals=t=>t&&num(t.started)&&num(t.finished)&&num(t.stopped)?{started:t.started,finished:t.finished,stopped:t.stopped,step:cleanStep(t.step)}:null;
export function cleanPlayed(list){
 if(!Array.isArray(list)||list.length>400)return null;
 const out=[];
 for(const m of list){
  const t=cleanTotals(m);
  if(!t||typeof m.name!=='string'||!/^[\w .,:;'’&()!?-]{1,80}$/.test(m.name)||!Array.isArray(m.worlds)||!m.worlds.every(w=>/^\w{1,64}$/.test(w)))return null;
  const d=m.drop;
  out.push({name:m.name,worlds:m.worlds.slice(0,10),...t,...(cleanTotals(m.live)?{live:cleanTotals(m.live)}:{}),proven:DATE.test(m.proven||'')?m.proven:null,
   drop:d&&/^[0-9a-f]{7}$/.test(d.sha)&&pct(d.before)&&pct(d.after)?{sha:d.sha,before:d.before,after:d.after,step:cleanStep(d.step)}:null});
 }
 return out;
}
// Older than two days is no news: the boards go back to the register's own words.
export async function readPlayed(state,now=Date.now()){
 const j=parse(await state.get(PLAYED_KEY));
 return j&&now-j.at<FRESH_MS?j.missions:[];
}

// ---- Words
const ORDINAL=['first','second','third','fourth','fifth','sixth','seventh','eighth','ninth','tenth'];
// Where a step is, as far as its number and its script name say it.
export const place=s=>/boss/.test(s.name)?'at the boss':/finale|outro|ending/.test(s.name)?'near the end':s.n===0?'in the first part':ORDINAL[s.n]?`in the ${ORDINAL[s.n]} part`:'late in it';
// {good, text}, or null when too few played it to say anything.
export function playedWords(m){
 const fin=m.finished??0,stop=m.stopped??0,where=m.step?` Many stop ${place(m.step)}.`:'';
 if(m.drop)return {good:false,text:'Since an update fewer players finish this.'+where};
 if(fin&&fin>=stop)return {good:true,text:'Players finish this.'};
 if(fin)return {good:false,text:'Some players finish this, more stop on the way.'+where};
 if(stop)return {good:false,text:(m.finished===0?'Nobody has finished this in the last 7 days.':'Very few players finish this.')+where};
 return null;
}
// The register's groups (activityStates) with every played mission taken out of its hand-written state and told by what players did.
export function withPlayed(groups,missions){
 const words=new Map(missions.map(m=>[m.name,playedWords(m)]).filter(([,w])=>w));
 return (groups||[]).map(g=>{
  const names=g.states.flatMap(s=>s.names),played=new Map();
  for(const n of names){const w=words.get(n);if(w)played.set(w.text,{...w,names:[...(played.get(w.text)?.names||[]),n].sort((a,b)=>a.localeCompare(b))});}
  return {...g,played:[...played.values()].sort((a,b)=>b.good-a.good||b.names.length-a.names.length),
   states:g.states.map(s=>({...s,names:s.names.filter(n=>!words.has(n))})).filter(s=>s.names.length)};
 });
}

// ---- Bug posts. A finish proves one thing: the mission can be played to its end. So only a post whose title says that one mission could not
// be is answered by it, and only when its issue was closed first and 3 players finished on builds made after that day.
const BLOCKED=/\bstuck (?:at|on|in)\b.*\b(?:objective|encounter|kill|eliminate|step|phase|part|boss)\b|\bobjective\b.*\b(?:stuck|never|won'?t|does ?n[o']t)\b|\b(?:never|does ?n[o']t|won'?t|can(?:'t|not)|cannot) (?:end|finish|complete|be (?:finished|completed))\b|\bmission never ends\b|\bnot playable\b|\bsoftlock|\bstalls?\b/i;
const NOT_PROVEN=/\b(?:crash\w*|freez\w*|froze|clos(?:es|ed) (?:itself|with)|black|dark|screen|graphic\w*|textur\w*|light\w*|colou?r\w*|look\w*|sound\w*|silent|quiet|music|voice|line|subtitle\w*|doors?|gates?|portals?|lasers?|elevator|lift|sometimes|once|lag\w*|fps|launcher|checkpoint|respawn\w*|by itself|themselves)\b/i;
const norm=s=>String(s||'').toLowerCase().replace(/[’`]/g,"'").replace(/[“”]/g,'"');
// The missions a title names; a name inside a longer one ("The Dark" in "The Dark Within") does not count.
export function missionsIn(title,names){
 let t=` ${norm(title)} `;const hit=[];
 for(const n of [...names].sort((a,b)=>b.length-a.length)){
  const plain=norm(n).replace(/^the /,''),at=t.search(new RegExp(`(?<![a-z0-9])${plain.replace(/[.*+?^${}()|[\]\\]/g,'\\$&')}(?![a-z0-9])`));
  if(at>=0){hit.push(n);t=t.slice(0,at)+'#'+t.slice(at+plain.length);}
 }
 return {hit,rest:t};
}
export const issueOf=messages=>{const n=new Set(messages.filter(m=>m.author?.bot).flatMap(m=>[...String(m.content||'').matchAll(/project-tiger-source\/issues\/(\d+)/g)].map(x=>x[1])));return n.size===1?[...n][0]:null;};
// null: not about a mission players finish. {close}: the evidence line. {person}: why somebody should look at it instead.
export function judge(title,messages,issue,missions){
 const {hit,rest}=missionsIn(title,missions.map(m=>m.name));
 if(!hit.length)return null;
 const m=missions.find(x=>x.name===hit[0]);
 if(!playedWords(m)?.good)return null;
 if(hit.length>1)return {person:'names more than one mission'};
 if(NOT_PROVEN.test(rest)||!BLOCKED.test(rest))return {person:'a finish does not prove this one'};
 const first=messages.reduce((a,b)=>!a||BigInt(b.id)<BigInt(a.id)?b:a,null);
 if(!first||NOT_PROVEN.test(norm(first.content).replace(norm(m.name),'')))return {person:'its text names something a finish does not prove'};
 if(!issue)return {person:'no issue says when it was fixed'};
 if(issue.state!=='closed'||issue.state_reason&&issue.state_reason!=='completed'||!issue.closed_at)return {person:'its issue is still open'};
 const fixed=issue.closed_at.slice(0,10);
 if(messages.some(x=>!x.author?.bot&&snowflakeTime(x.id)>Date.parse(issue.closed_at)))return {person:'somebody wrote after the fix'};
 if(!(m.proven>fixed))return {person:'not finished by 3 players since the fix'};
 return {close:`Fixed: players on our servers have finished ${m.name} since the fix of ${fixed}. If you still get it, write here and it opens again.`};
}

const LOOK_AGAIN=6*HOUR,LOOKS=2;
// One pass over the open posts, called by bugHygiene. Returns the posts it has dealt with (bugHygiene leaves those alone in this run).
// State: {<thread>: {at, person?, tagged?, back?}}; tagged = the id of our evidence message, back = somebody wrote after it.
export async function answerPosts(env,{forum,threads,load,state,now,left,getIssue=n=>githubFetch(env,`/repos/${SOURCE_REPO}/issues/${n}`,{load})}){
 const missions=await readPlayed(state,now),fixed=tagId(forum,'fixed'),needs=tagId(forum,'needs info'),live=!dryRun(env);
 const before=parse(await state.get(POSTS_KEY))||{},done=new Map();let looks=0;
 const posts=Object.fromEntries(Object.entries(before).filter(([,p])=>p.tagged||p.back));// kept while the post is closed: somebody may write in it later
 const save=()=>state.set(POSTS_KEY,JSON.stringify({...before,...posts}));
 const patch=(t,tags,reason)=>discordApi(env,'PATCH',`/channels/${t.id}`,{body:{applied_tags:tags},reason},load);
 for(const t of threads){
  const p=before[t.id],tags=t.applied_tags||[];
  if(p)posts[t.id]=p;
  if(p?.tagged&&t.last_message_id&&t.last_message_id!==p.tagged){// the reporter still has it: open again, and never answered by this job again
   if(left()<1)continue;
   const r=await patch(t,tags.filter(x=>x!==fixed),'Somebody wrote after it was marked fixed');
   if(r.ok)posts[t.id]={at:now,back:true,person:'somebody wrote after it was marked fixed'};
   done.set(t.id,'reopen');continue;
  }
  if(!fixed||!missions.length||p?.back||p?.tagged||tags.includes(fixed)||t.thread_metadata?.locked||p&&now-p.at<LOOK_AGAIN||looks>=LOOKS)continue;
  if(!judge(t.name,[],null,missions)){delete posts[t.id];continue;}
  if(left()<5)break;
  looks++;
  const got=await discordApi(env,'GET',`/channels/${t.id}/messages`,{query:{limit:'100'}},load);
  if(!got.ok||!Array.isArray(got.data)||got.data.length>=100)continue;// a longer post is not read whole, so it is not judged
  const n=issueOf(got.data),v=judge(t.name,got.data,n?await getIssue(n):null,missions);
  posts[t.id]={at:now,person:v?.person||undefined};
  if(!v?.close)continue;
  const sent=await discordApi(env,'POST',`/channels/${t.id}/messages`,{body:{content:v.close,flags:4096,allowed_mentions:{parse:[]}},reason:'Players finish this mission again'},load);
  if(!sent.ok)continue;
  if(live){posts[t.id]={at:now,tagged:sent.data?.id||'0'};await save();}// before the tag: never a second message
  await patch(t,[...tags.filter(x=>x!==needs).slice(0,4),fixed],'Players finish this mission again');
  done.set(t.id,'fixed');
 }
 const text=JSON.stringify(posts);
 if(live&&text!==JSON.stringify(before))await state.set(POSTS_KEY,text);
 return done;
}

// ---- Private, to #moderation-log: an alarm per mission that got worse (at most once in three days), and once a day, when it changed, the open
// posts and issues about missions players finish that a finish does not answer, for somebody to look at.
export async function playedReport(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 env=hygieneEnv(env);
 const missions=await readPlayed(state,now),live=!dryRun(env),out={alarms:0};
 if(!missions.length)return out;
 const post=async content=>{
  const channel=(await guildNames(env,load,now)).channels['moderation-log'];
  return !!channel&&(await discordApi(env,'POST',`/channels/${channel.id}/messages`,{body:{content,allowed_mentions:{parse:[]}},reason:'Missions, from real play'},load)).ok;
 };
 for(const {name,drop:d} of missions.filter(m=>m.drop)){
  const key='drop:'+name;
  if(live&&!await state.claimIfOlder(key,now,3*24*HOUR))continue;
  if(await post(`**${name}: far fewer runs are finished since ${d.sha}**: ${d.after} %, before it ${d.before} %. ${d.step?`Most end in step ${d.step.n} \`${d.step.name}\`.`:'They end in different steps.'}`))out.alarms++;
  else if(live)await state.release(key);
 }
 if(!live||new Date(now).getUTCHours()<9||!await state.claimIfOlder('missions:listed',now,20*HOUR))return out;
 const posts=parse(await state.get(POSTS_KEY))||{},good=missions.filter(m=>playedWords(m)?.good).map(m=>m.name);
 const issues=await githubFetch(env,`/repos/${SOURCE_REPO}/issues?labels=missions&state=open&per_page=100`,{load});
 const lines=[...Object.entries(posts).filter(([,p])=>p.person).map(([id,p])=>`- <#${id}>: ${p.person}`),
  ...(Array.isArray(issues)?issues:[]).filter(i=>!i.pull_request&&missionsIn(i.title,good).hit.length).map(i=>`- #${i.number} ${String(i.title).replace(/[@<>`*_|\n]/g,' ').slice(0,90)}`)];
 let text='**Players finish these missions. Is the post or issue still true?**';
 for(const l of lines)if(text.length+l.length<1950)text+='\n'+l;
 if(lines.length&&text!==await state.get('missions:list')&&await post(text)){await state.set('missions:list',text);out.listed=lines.length;}
 return out;
}
