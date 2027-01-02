// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Announcements, dev updates and polls, run from the five-minute automation cron (discord-automation.mjs runAutomation).
// Every Discord write goes through discordApi, so DISCORD_AUTOMATION_DRY_RUN="1" logs the post instead of sending it.
// Cursors and queues live in automation_state (migration 0016). They advance in dry run too, so the log shows one
// digest per window, exactly what live mode would send, and going live never replays a backlog.
// Nothing here pings anyone except a release announcement for a version tag (v1.2.3), which mentions the role the server
// already uses for update pings (DISCORD_UPDATE_ROLE_ID) and the testers' role (DISCORD_SCOUT_ROLE_ID). Never @everyone.
import {discordApi,dryRun,guildNames,makeState} from './discord-automation.mjs';
import {githubFetch} from './github.mjs';
import {SCOUT_ROLE_FALLBACK} from './tester-keys.mjs';
import {refreshSourceDocs,readDoc,roadmapEmbed,statusEmbed} from './source-docs.mjs';
import {refreshKnown} from './known-github.mjs';
import {refreshMissionStatus} from './mission-status.mjs';

const SOURCE='p3n1cillin/project-tiger-source';
const SOURCE_URL='https://github.com/'+SOURCE;
const HOUR=3600000,MINUTE=60000,DAY=86400000;
export const DIGEST_EVERY_MS=4*HOUR,GITHUB_EVERY_MS=15*MINUTE;
export const MOD_ROLE_FALLBACK='1559641952729960468';// Vanguard
// The update jobs have their own switch: live only when DISCORD_UPDATES_DRY_RUN is "0", whatever the older jobs' flag says.
export const updatesEnv=env=>({...env,DISCORD_AUTOMATION_DRY_RUN:String(env.DISCORD_UPDATES_DRY_RUN??'1')});
const parse=raw=>{try{return raw?JSON.parse(raw):null;}catch{return null;}};
const clip=(s,n)=>{s=String(s??'').trim();return s.length>n?s.slice(0,n-1).trimEnd()+'…':s;};
// Markdown that would ping or render oddly in a list line.
const plain=s=>String(s??'').replace(/@/g,'@\u200b').replace(/[\r\n]+/g,' ');
// Quiet hours for the digests: nothing between 22:00 and 08:00 UTC.
export const quietHour=now=>{const h=new Date(now).getUTCHours();return h>=22||h<8;};
export const modRoleId=env=>/^\d{17,20}$/.test(env.DISCORD_MOD_ROLE_ID||'')?env.DISCORD_MOD_ROLE_ID:MOD_ROLE_FALLBACK;
// Tags announced elsewhere already: weekly-* is the Sunday digest, milestone-* goes out with its Dev Blog.
export const releaseSkip=env=>{try{return new RegExp(env.DISCORD_RELEASE_SKIP_TAGS??'^(weekly|milestone)-');}catch{return /^(weekly|milestone)-/;}};
// Only tester builds are announced: tags like v0.1.18 (13 Dec: a deps-* "build input" pre-release went to #announcements and
// #dev-updates). Anything else is remembered as seen and stays silent.
export const TESTER_TAG=/^v\d+(\.\d+){1,3}(-[0-9a-z.]+)?$/i;

// GitHub reads through worker/github.mjs. A rate limit or a network error returns null and the job
// tries again on a later run.
export function github(env,path,load=fetch,{raw=false}={}){
 return githubFetch(env,raw?`https://raw.githubusercontent.com/${SOURCE}/main/${path}`:`/repos/${SOURCE}${path}`,{load,text:raw,timeout:8000});
}
// Posts, and logs every live post so the Worker log shows what went out (dry run logs inside discordApi).
async function post(env,channelId,body,reason,load){
 const sent=await discordApi(updatesEnv(env),'POST',`/channels/${channelId}/messages`,{body,reason},load);
 if(sent.ok&&!sent.dry)console.log(JSON.stringify({event:'discord_automation_posted',channel:channelId,reason,id:sent.data?.id??null}));
 return sent;
}
const channelByName=async(env,load,now,name)=>{const c=(await guildNames(env,load,now)).channels[name];return c&&(c.type===0||c.type===5)?c:null;};

// ---- 1. Dev updates: merged pull requests, batched into one digest per four hours.
export function digestText(prs){
 const shown=prs.slice(0,15);
 const lines=shown.map(p=>`• [#${p.n}](<${SOURCE_URL}/pull/${p.n}>) ${clip(plain(p.t),110)}`);
 if(prs.length>shown.length)lines.push(`…and ${prs.length-shown.length} more: <${SOURCE_URL}/pulls?q=is%3Apr+is%3Amerged>`);
 return clip(`**Merged into the source** (${prs.length} pull request${prs.length===1?'':'s'})\n`+lines.join('\n'),1990);
}
export async function devDigest(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 let pending=parse(await state.get('dev:pending'))||[];
 const cursor=await state.get('dev:cursor');
 if(!cursor||now-Number(await state.get('dev:checked')||0)>=GITHUB_EVERY_MS){
  const pulls=await github(env,'/pulls?state=closed&sort=updated&direction=desc&per_page=50',load);
  if(Array.isArray(pulls)){
   await state.set('dev:checked',now);
   if(!cursor){await state.set('dev:cursor',new Date(now).toISOString());return {seeded:true};}// first run: start from now, no backlog
   const fresh=pulls.filter(p=>p.merged_at&&p.merged_at>cursor&&!pending.some(q=>q.n===p.number))
    .sort((a,b)=>a.merged_at.localeCompare(b.merged_at)).map(p=>({n:p.number,t:clip(p.title,200),at:p.merged_at}));
   if(fresh.length){pending=pending.concat(fresh).slice(-200);await state.set('dev:pending',JSON.stringify(pending));await state.set('dev:cursor',fresh[fresh.length-1].at);}
  }
 }
 if(!pending.length)return {pending:0};
 if(quietHour(now))return {pending:pending.length,skipped:'quiet hours'};
 if(now-Number(await state.get('dev:posted')||0)<DIGEST_EVERY_MS)return {pending:pending.length,skipped:'posted recently'};
 const channel=await channelByName(env,load,now,'dev-updates');
 if(!channel)return {skipped:'no dev-updates channel'};
 if(!await state.claimIfOlder('dev:posted',now,DIGEST_EVERY_MS))return {skipped:'claimed elsewhere'};
 const sent=await post(env,channel.id,{content:digestText(pending),allowed_mentions:{parse:[]},flags:4},'Dev updates digest',load);// 4 = no link previews
 if(!sent.ok){await state.release('dev:posted');return {posted:false};}
 await state.set('dev:pending','[]');
 return {posted:true,count:pending.length};
}

// ---- 2. Progress: the newest row of ps4/status/progress-history.tsv, posted once when it is new or changed.
const FIELDS=['works','partial','offline','stub','missing'],LABELS={works:'works in game',partial:'partial',offline:'offline only',stub:'stub',missing:'missing'};
export function lastProgressRow(tsv){
 const lines=String(tsv||'').split('\n').map(l=>l.trim()).filter(l=>l&&!l.startsWith('#'));
 if(lines.length<2)return null;
 const head=lines[0].split('\t'),row=lines[lines.length-1].split('\t');
 const get=k=>{const i=head.indexOf(k);return i<0?null:row[i];};
 const out={date:get('date'),source:get('source'),a:{},s:{}};
 for(const f of FIELDS){for(const g of ['a','s']){const v=Number(get(`${g}_${f}`));if(!Number.isInteger(v))return null;out[g][f]=v;}}
 return /^\d{4}-\d{2}-\d{2}$/.test(out.date||'')?out:null;
}
export function progressText(row,before){
 const line=g=>FIELDS.map(f=>{const d=before?row[g][f]-before[g][f]:0;return `${LABELS[f]} **${row[g][f]}**${d?` (${d>0?'+':'−'}${Math.abs(d)})`:''}`;}).join(' · ');
 const src=/^#\d+$/.test(row.source||'')?` after [${row.source}](<${SOURCE_URL}/pull/${row.source.slice(1)}>)`:'';
 return `**Progress update, ${row.date}**${src}\n**Activities:** ${line('a')}\n**Systems:** ${line('s')}\nWhat each state means: <${SOURCE_URL}/blob/main/docs/PROGRESS.md>`;
}
export async function progressPost(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const h=new Date(now).getUTCHours();
 if(h<9||h>=21)return {skipped:'outside window'};
 const day=new Date(now).toISOString().slice(0,10);
 if(await state.get('progress:day')===day)return {skipped:'checked today'};
 const tsv=await github(env,'ps4/status/progress-history.tsv',load,{raw:true});
 const row=lastProgressRow(tsv);
 if(!row)return {skipped:'history unavailable'};// retried on the next run
 await state.set('progress:day',day);
 const before=parse(await state.get('progress:last'));
 const same=before&&JSON.stringify({d:before.date,a:before.a,s:before.s})===JSON.stringify({d:row.date,a:row.a,s:row.s});
 if(same)return {skipped:'unchanged'};
 if(!before){await state.set('progress:last',JSON.stringify(row));return {seeded:true};}
 const channel=await channelByName(env,load,now,'dev-updates');
 if(!channel)return {skipped:'no dev-updates channel'};
 const sent=await post(env,channel.id,{content:progressText(row,before),allowed_mentions:{parse:[]},flags:4},'Progress update',load);
 if(!sent.ok){await state.set('progress:day','');return {posted:false};}
 await state.set('progress:last',JSON.stringify(row));
 return {posted:true};
}

// ---- 3. Announcements: newly published releases (pre-releases marked), one post each.
export function firstParagraph(body){
 const text=String(body||'').replace(/<!--[\s\S]*?-->/g,'').replace(/\r/g,'');
 for(const block of text.split(/\n\s*\n/)){
  const lines=block.split('\n').filter(l=>l.trim()&&!/^\s*#/.test(l));
  if(lines.length)return clip(lines.join('\n'),600);
 }
 return '';
}
export const RELEASE_PING_GAP_MS=20*60*60*1000;// one Tower Broadcast ping a day at most; later releases still post, quietly
// roleIds: one id or a list; a version tag pings every valid one (update pings and testers).
export function releaseMessage(rel,roleIds,{allowPing=true}={}){
 const roles=[...new Set([].concat(roleIds||[]).filter(r=>/^\d{17,20}$/.test(r||'')))];
 const ping=allowPing&&/^v\d/.test(rel.tag_name)&&roles.length>0;
 const para=firstParagraph(rel.body);
 const content=clip(`${ping?roles.map(r=>`<@&${r}>`).join(' ')+' ':''}**New ${rel.prerelease?'pre-release':'release'}: ${plain(clip(rel.name||rel.tag_name,150))}**\nTag \`${String(rel.tag_name).replace(/`/g,'')}\` · <${rel.html_url}>`+(para?`\n\n${plain(para)}`:''),1990);
 return {content,allowed_mentions:ping?{parse:[],roles}:{parse:[]}};
}
export async function releaseAnnounce(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const seenRaw=await state.get('rel:seen');
 if(seenRaw&&now-Number(await state.get('rel:checked')||0)<GITHUB_EVERY_MS)return {skipped:'checked recently'};
 const releases=await github(env,'/releases?per_page=10',load);
 if(!Array.isArray(releases))return {skipped:'github unavailable'};
 await state.set('rel:checked',now);
 const published=releases.filter(r=>!r.draft&&r.published_at&&/^https:\/\/github\.com\//.test(r.html_url||''));
 let seen=parse(seenRaw);
 if(!Array.isArray(seen)){await state.set('rel:seen',JSON.stringify(published.map(r=>r.id)));return {seeded:published.length};}
 const fresh=published.filter(r=>!seen.includes(r.id)).sort((a,b)=>a.published_at.localeCompare(b.published_at));
 if(!fresh.length)return {posted:0};
 const skip=releaseSkip(env),channel=await channelByName(env,load,now,'announcements');
 if(!channel)return {skipped:'no announcements channel'};
 const out=[];
 let pinged=Number(await state.get('rel:pinged')||0);
 const announce=rel=>TESTER_TAG.test(rel.tag_name)&&!skip.test(rel.tag_name);
 for(const rel of fresh)if(!announce(rel))seen.push(rel.id);// remembered silently; they never use a slot
 for(const rel of fresh.filter(announce).slice(0,2)){// two a run at most; the rest go next run
  {
   if(!dryRun(updatesEnv(env))&&!await state.claim('claim:rel:'+rel.id,now)){seen.push(rel.id);continue;}
   const msg=releaseMessage(rel,[env.DISCORD_UPDATE_ROLE_ID,env.DISCORD_SCOUT_ROLE_ID||SCOUT_ROLE_FALLBACK],{allowPing:now-pinged>=RELEASE_PING_GAP_MS});
   const sent=await post(env,channel.id,msg,'Release announcement: '+rel.tag_name,load);
   if(!sent.ok){if(!dryRun(updatesEnv(env)))await state.release('claim:rel:'+rel.id);break;}
   if(msg.allowed_mentions.roles?.length&&!dryRun(updatesEnv(env))){pinged=now;await state.set('rel:pinged',now);}
   // One post, one channel (13 Dec, penicillin): no copy in #dev-updates or anywhere else.
   out.push(rel.tag_name);
  }
  seen.push(rel.id);
 }
 await state.set('rel:seen',JSON.stringify(seen.slice(-100)));
 return {posted:out};
}

// ---- 4. Polls: /poll for Vanguard, an optional weekly poll from a mod-edited queue, and a summary when each poll ends.
export const pollCommand={name:'poll',description:'Polls (Vanguard only)',default_member_permissions:'8192',dm_permission:false,options:[
 {type:1,name:'ask',description:'Post a poll in this channel',options:[
  {type:3,name:'question',description:'The question (300 characters at most)',required:true,max_length:300},
  {type:3,name:'answers',description:'2 to 10 answers separated by | (55 characters each at most)',required:true,max_length:600},
  {type:4,name:'hours',description:'How long it runs, in hours (default 24, at most 768)',min_value:1,max_value:768},
  {type:5,name:'multiple',description:'Allow more than one answer'}]},
 {type:1,name:'queue-add',description:'Add a question to the weekly poll queue (#polls, Wednesdays 18:00 UTC)',options:[
  {type:3,name:'question',description:'The question',required:true,max_length:300},
  {type:3,name:'answers',description:'2 to 10 answers separated by |',required:true,max_length:600}]},
 {type:1,name:'queue-list',description:'Show the weekly poll queue'},
 {type:1,name:'queue-remove',description:'Remove a question from the weekly poll queue',options:[
  {type:4,name:'number',description:'Its number in /poll queue-list',required:true,min_value:1,max_value:20}]}]};
export function parsePoll(question,answers,hours=24,multiple=false){
 const q=String(question||'').trim(),list=String(answers||'').split('|').map(a=>a.trim()).filter(Boolean);
 if(!q||q.length>300)return {error:'The question must be 1 to 300 characters.'};
 if(list.length<2||list.length>10)return {error:'Give 2 to 10 answers separated by |.'};
 if(list.some(a=>a.length>55))return {error:'Each answer can be 55 characters at most.'};
 if(new Set(list.map(a=>a.toLowerCase())).size!==list.length)return {error:'The answers must all be different.'};
 const h=Number.isInteger(hours)&&hours>=1&&hours<=768?hours:24;
 return {poll:{question:{text:q},answers:list.map(text=>({poll_media:{text}})),duration:h,allow_multiselect:!!multiple,layout_type:1}};
}
const QUEUE='poll:queue',OPEN='poll:open';
const ephemeral=content=>({type:4,data:{content,flags:64,allowed_mentions:{parse:[]}}});
const opt=(list,name)=>list?.find(o=>o.name===name)?.value;
export async function rememberPoll(state,entry){const open=(parse(await state.get(OPEN))||[]).filter(p=>p.message!==entry.message);open.push(entry);await state.set(OPEN,JSON.stringify(open.slice(-20)));}

// Returns the interaction response. ctx.waitUntil records a live poll's message id so its result can be summarised.
export async function pollInteraction(interaction,env,{state=makeState(env.DB),ctx=null,load=fetch,now=Date.now()}={}){
 if(!(interaction.member?.roles||[]).includes(modRoleId(env)))return ephemeral('Only Vanguard can use /poll.');
 const sub=interaction.data?.options?.[0],o=sub?.options||[];
 if(sub?.name==='ask'){
  const p=parsePoll(opt(o,'question'),opt(o,'answers'),opt(o,'hours'),opt(o,'multiple'));
  if(p.error)return ephemeral(p.error);
  if(dryRun(updatesEnv(env))){
   console.log(JSON.stringify({event:'discord_automation_dry_run',method:'POLL',path:`/channels/${interaction.channel_id}`,body:{poll:p.poll},reason:'/poll ask'}));
   return ephemeral(`Dry run: the bot is in test mode, so nothing was posted. This poll would run for ${p.poll.duration} h:\n**${p.poll.question.text}**\n${p.poll.answers.map(a=>'• '+a.poll_media.text).join('\n')}`);
  }
  ctx?.waitUntil?.((async()=>{
   for(let i=0;i<3;i++){
    await new Promise(r=>setTimeout(r,1500));
    const r=await load(`https://discord.com/api/v10/webhooks/${interaction.application_id}/${interaction.token}/messages/@original`).catch(()=>null);
    if(r?.ok){const m=await r.json();await rememberPoll(state,{channel:m.channel_id,message:m.id,question:clip(p.poll.question.text,200),ends:now+p.poll.duration*HOUR});
     console.log(JSON.stringify({event:'discord_automation_posted',channel:m.channel_id,reason:'/poll ask',id:m.id}));return;}
   }
  })().catch(()=>null));
  return {type:4,data:{poll:p.poll,allowed_mentions:{parse:[]}}};
 }
 const queue=parse(await state.get(QUEUE))||[];
 if(sub?.name==='queue-add'){
  const p=parsePoll(opt(o,'question'),opt(o,'answers'));
  if(p.error)return ephemeral(p.error);
  if(queue.length>=20)return ephemeral('The queue is full (20). Remove one first.');
  queue.push({q:p.poll.question.text,a:p.poll.answers.map(x=>x.poll_media.text)});
  await state.set(QUEUE,JSON.stringify(queue));
  return ephemeral(`Added as number ${queue.length}. The weekly poll posts the first question in the queue in #polls on Wednesdays at 18:00 UTC.`);
 }
 if(sub?.name==='queue-list')return ephemeral(queue.length?queue.map((x,i)=>`${i+1}. **${plain(x.q)}** (${x.a.map(plain).join(' / ')})`).join('\n').slice(0,1900):'The weekly poll queue is empty, so no weekly poll will be posted.');
 if(sub?.name==='queue-remove'){
  const n=opt(o,'number');
  if(!Number.isInteger(n)||n<1||n>queue.length)return ephemeral(`There is no number ${n} in the queue.`);
  const [gone]=queue.splice(n-1,1);await state.set(QUEUE,JSON.stringify(queue));
  return ephemeral(`Removed: ${plain(gone.q)}`);
 }
 return ephemeral('Sorry, I don’t know that /poll option.');
}

// Weekly poll: Wednesday 18:00–18:59 UTC, the first queued question in #polls, three days long. Empty queue: nothing.
export const isoWeek=now=>{const d=new Date(now);d.setUTCHours(0,0,0,0);d.setUTCDate(d.getUTCDate()+3-(d.getUTCDay()+6)%7);const y=new Date(Date.UTC(d.getUTCFullYear(),0,4));return d.getUTCFullYear()+'-W'+(1+Math.round(((d-y)/DAY-3+(y.getUTCDay()+6)%7)/7));};
export async function weeklyPoll(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const queue=parse(await state.get(QUEUE))||[];// one D1 read; Discord only in the slot
 const d=new Date(now);
 if(d.getUTCDay()!==3||d.getUTCHours()!==18)return {skipped:'not the weekly slot'};
 if(!queue.length)return {skipped:'queue empty'};
 const week='poll:week:'+isoWeek(now);
 if(!await state.claim(week,now))return {skipped:'already posted this week'};
 const channel=await channelByName(env,load,now,'polls');
 if(!channel){await state.release(week);return {skipped:'no polls channel'};}
 const item=queue[0],p=parsePoll(item.q,item.a.join('|'),72);
 if(p.error){queue.shift();await state.set(QUEUE,JSON.stringify(queue));await state.release(week);return {skipped:'bad queue entry dropped'};}
 const sent=await post(env,channel.id,{poll:p.poll,allowed_mentions:{parse:[]}},'Weekly poll',load);
 if(!sent.ok){await state.release(week);return {posted:false};}
 queue.shift();await state.set(QUEUE,JSON.stringify(queue));
 if(!sent.dry&&sent.data?.id)await rememberPoll(state,{channel:channel.id,message:sent.data.id,question:clip(item.q,200),ends:now+72*HOUR});
 return {posted:true};
}

// When a poll the bot posted has ended and Discord has finalised the count, one line in the same channel.
export function resultText(question,poll){
 const counts=new Map((poll?.results?.answer_counts||[]).map(c=>[c.id,c.count]));
 const rows=(poll?.answers||[]).map(a=>({text:a.poll_media?.text||'?',n:counts.get(a.answer_id)||0}));
 const total=rows.reduce((s,r)=>s+r.n,0);
 if(!total)return `**Poll closed:** ${plain(question)} No votes this time.`;
 const top=Math.max(...rows.map(r=>r.n)),win=rows.filter(r=>r.n===top);
 const pct=Math.round(top*100/total);
 return win.length>1?`**Poll closed:** ${plain(question)} A tie between ${win.map(r=>`**${plain(r.text)}**`).join(' and ')} with ${top} vote${top===1?'':'s'} each (${total} in total).`
  :`**Poll closed:** ${plain(question)} **${plain(win[0].text)}** won with ${top} of ${total} vote${total===1?'':'s'} (${pct}%).`;
}
export async function pollResults(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const open=parse(await state.get(OPEN))||[];
 const due=open.filter(p=>now>=p.ends+2*MINUTE).slice(0,2);
 if(!due.length)return {open:open.length};
 const done=[];
 for(const p of due){
  const m=await discordApi(updatesEnv(env),'GET',`/channels/${p.channel}/messages/${p.message}`,{},load);
  if(m.status===404||now-p.ends>3*DAY){done.push(p.message);continue;}// deleted, or never finalised: give up
  if(!m.ok||!m.data?.poll?.results?.is_finalized)continue;
  if(!dryRun(updatesEnv(env))&&!await state.claim('claim:pollres:'+p.message,now)){done.push(p.message);continue;}
  const sent=await post(env,p.channel,{content:resultText(p.question,m.data.poll),allowed_mentions:{parse:[]},message_reference:{message_id:p.message,fail_if_not_exists:false}},'Poll result',load);
  if(sent.ok)done.push(p.message);
 }
 await state.set(OPEN,JSON.stringify(open.filter(p=>!done.includes(p.message))));
 return {summarised:done.length};
}
// ---- 5. Failure alert: one line in #moderation-log when an update job has failed 3 runs in a row, at most once every 6 hours.
// runAutomation wraps load with watchLoad, so every request a job makes is seen here without touching the jobs themselves.
// A failure is a thrown job, a network error, a GitHub 4xx/5xx, or a Discord 401/403/429/5xx. Discord 404s (a deleted message)
// and the request budget's own 599 do not count. A run that makes no request (checked recently) leaves the streak alone.
export const FAIL_RUNS=3,ALERT_EVERY_MS=6*HOUR;
const counts=(url,status)=>status===0||(status>=500&&status!==599)||[401,403,429].includes(status)||(status>=400&&!String(url).startsWith('https://discord.com/'));
export const watchLoad=(load,tracker)=>async(url,init)=>{
 const t=tracker.current;if(t)t.calls++;
 try{const r=await load(url,init);if(t&&counts(url,r.status))t.status=r.status;return r;}
 catch(error){if(t)t.status=0;throw error;}
};
export async function noteRun(env,name,t,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 if(!t.calls&&!t.threw)return {skipped:'no requests'};
 const key='fail:'+name,before=parse(await state.get(key));
 if(!t.threw&&t.status===undefined){if(before)await state.release(key);return {ok:true};}
 const n=(before?.n||0)+1,status=t.status??'error';
 await state.set(key,JSON.stringify({n,status}));
 if(n<FAIL_RUNS)return {failed:n};
 if(!dryRun(updatesEnv(env))&&!await state.claimIfOlder('alert:fail',now,ALERT_EVERY_MS))return {failed:n,alerted:false};
 const channel=await channelByName(env,load,now,'moderation-log');
 if(!channel)return {failed:n,alerted:false};
 const sent=await post(env,channel.id,{content:`Automation problem: \`${name}\` has failed ${n} runs in a row (HTTP ${status}).`,allowed_mentions:{parse:[]}},'Automation failure alert',load);
 if(!sent.ok&&!dryRun(updatesEnv(env)))await state.release('alert:fail');
 return {failed:n,alerted:sent.ok};
}

// ---- 6. Tester guides kept current: the pinned guide in #tester-chat names the newest tester build, and the pinned list
// in #contributing mirrors docs/HELP-WANTED.md in the source repo (the dev team's own words, so the claims stay theirs).
// Checked every 15 minutes; a message is edited only when its text changes. A missing or oversized doc leaves the pinned
// list as it is and logs why. The guide and the list are the bot's own pinned messages, found by their first line, and
// posted and pinned if missing.
export const GUIDE_HEAD='**Welcome to tester chat**',HELP_HEAD='**Help wanted';
export const HELP_DOC='docs/HELP-WANTED.md',HELP_DOC_URL=`${SOURCE_URL}/blob/main/${HELP_DOC}`;
const LATEST_URL=`${SOURCE_URL}/releases/latest`,TESTING_URL=`${SOURCE_URL}/blob/main/docs/TESTING.md`;
// 0.1.8 brings the self-updating launcher (#609, #611-#614).
const atLeast=(v,min)=>{const a=v.split('.').map(Number),b=min.split('.').map(Number);for(let i=0;i<3;i++){if((a[i]||0)!==b[i])return (a[i]||0)>b[i];}return true;};
// The Windows tester zip as published: from the release's assets when present, else by name. Builds up to 0.1.14
// shipped as D1Reimagined-tester-*.zip; the Project Tiger rename (11 Dec 2026) ships ProjectTiger-tester-*.zip.
export function zipName(rel,ver){
 const names=(rel?.assets||[]).map(x=>String(x?.name||'')).filter(n=>/-tester-[\d.]+\.zip$/i.test(n)&&!/linux/i.test(n));
 // Releases after the rename publish the zip under both names (old launchers update from the legacy one); name the new one.
 const a=names.find(n=>/^ProjectTiger-/i.test(n))||names[0];
 if(a)return plain(a);
 const v=plain(ver)||'<version>';
 return (/^\d+\.\d+\.\d+$/.test(ver)&&!atLeast(ver,'0.1.15')?'D1Reimagined':'ProjectTiger')+'-tester-'+v+'.zip';
}
// The Linux zip as published, when the release has one (native Linux launcher since 0.1.14).
const linuxZip=rel=>plain((rel?.assets||[]).map(x=>String(x?.name||'')).find(n=>/linux[-.\w]*\.zip$/i.test(n))||'');
// Discord rejects messages over 2000 characters, so the guide is kept well under (GUIDE_MAX). From 0.1.8 to 0.1.14 the
// old text ran to 2071 and every edit failed, leaving the pin at 0.1.7.
export const GUIDE_MAX=1900;
export function guideText(rel,ch){
 const ver=String(rel?.tag_name||'').replace(/^v/,''),upd=/^\d+\.\d+\.\d+$/.test(ver)&&atLeast(ver,'0.1.8'),url=/^https:\/\/github\.com\//.test(rel?.html_url||'')?rel.html_url:LATEST_URL;
 const lin=linuxZip(rel);
 return [GUIDE_HEAD,
`Set up and play the tester build here. Newest build: **${plain(ver)||'see releases'}** <${url}>`,'',
'**Get started**',
`1. You need a 64-bit Windows 10/11${lin?' or Linux':''} PC, a graphics card that runs Vulkan, and your own dump of Destiny for PS4 at **update 01.33 (build 56578)**. Setup checks your copy. We never provide game files.`,
`2. Download \`${zipName(rel,ver)}\`${lin?` (Linux: \`${lin}\`)`:''}, unzip it to a new folder with a short path (for example \`C:\\ProjectTiger\`), run \`Destiny.exe\` and follow Setup (**Browse...** if it can't find your dump). For a Mac, take the macOS zip on the release page.`,
`3. Pick what to play and press **Play**. You play on our servers; if they're full, the launcher waits for a place. To host on your own PC: Settings, Servers, **This PC** (network setup once per folder).`,
upd?'Updating? The launcher updates itself to each new build when it starts; your Guardian and settings stay.':'Updating? Unzip the new build to a new folder; your Guardian stays.','',
'**What to expect**',
`An early test: most story missions and many strikes can be finished, others stop on the way. ${ch('mission-status')} shows which, and ${ch('known-issues')} what is known to go wrong.`,'',
'**Found a bug?**',
`Crashes and failed starts send a report by themselves while the tester terms are accepted. For anything else press **Send report** and post the report id in ${ch('bug-reports')}, one post per bug: what you did, what you expected, what happened. Never share game files, keys or the prepared game data.`,'',
`Full guide: <${TESTING_URL}>`,
'Quick help in any channel: `/setup`, `/known`, `/report` (only you see the reply).'].join('\n');
}
// The doc as Discord text: HTML comments go, at most one blank line in a row, mentions defused; null when too long.
export function helpText(md){
 if(typeof md!=='string')return null;
 const body=md.replace(/<!--[\s\S]*?-->/g,'').replace(/\r/g,'').replace(/@/g,'@\u200b').replace(/\n{3,}/g,'\n\n').trim();
 if(!body.startsWith(HELP_HEAD)&&!body.startsWith('# Help wanted'))return null;
 const text=body.replace(/^# (Help wanted[^\n]*)/,'**$1**')+`\n\nFrom <${HELP_DOC_URL}>, kept in step by the bot.`;
 return text.length<=1950?text:null;
}
async function syncPinned(env,load,channel,head,text,label,state,now){
 const key='guide:'+label;
 if(await state.get(key)===text)return 'unchanged';
 const pins=await discordApi(env,'GET',`/channels/${channel.id}/pins`,{},load);
 if(!pins.ok||!Array.isArray(pins.data))return 'pins unavailable';
 const app=/^\d{17,20}$/.test(env.DISCORD_APPLICATION_ID||'')?env.DISCORD_APPLICATION_ID:'1564403399628423330';// the bot's own user id
 const mine=pins.data.find(m=>m.author?.bot&&(!app||m.author.id===app)&&String(m.content||'').startsWith(head));
 const live=!dryRun(updatesEnv(env));
 if(mine&&mine.content===text){if(live)await state.set(key,text);return 'unchanged';}
 const body={content:text,allowed_mentions:{parse:[]},flags:4};
 let r;
 if(mine)r=await discordApi(updatesEnv(env),'PATCH',`/channels/${channel.id}/messages/${mine.id}`,{body,reason:'Keep the pinned '+label+' current'},load);
 else{
  r=await post(env,channel.id,body,'Pinned '+label,load);
  if(r.ok&&r.data?.id)await discordApi(updatesEnv(env),'PUT',`/channels/${channel.id}/pins/${r.data.id}`,{reason:'Pin the '+label},load);
 }
 if(r.ok&&live)await state.set(key,text);
 return r.ok?(mine?'edited':'posted'):'failed';
}
export async function testerGuides(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 if(now-Number(await state.get('guides:checked')||0)<GITHUB_EVERY_MS)return {skipped:'checked recently'};
 await state.set('guides:checked',now);
 const names=await guildNames(env,load,now);
 const ch=n=>names.channels[n]?`<#${names.channels[n].id}>`:'#'+n;
 const out={};
 const rel=await github(env,'/releases/latest',load);
 const chat=names.channels['tester-chat'];
 const guide=rel?.tag_name?guideText(rel,ch):'';
 if(guide.length>GUIDE_MAX){out.guide='guide too long';console.log(JSON.stringify({event:'tester_guide_too_long',length:guide.length}));}
 else if(rel?.tag_name&&chat)out.guide=await syncPinned(env,load,chat,GUIDE_HEAD,guide,'tester guide',state,now);
 else out.guide=rel?.tag_name?'no tester-chat channel':'github unavailable';
 const md=await github(env,HELP_DOC,load,{raw:true});
 const help=names.channels['contributing'],text=helpText(md);
 if(md==null)out.help='no source doc';
 else if(!text){out.help='doc not usable';console.log(JSON.stringify({event:'help_doc_rejected',reason:typeof md==='string'&&md.length>1900?'too long':'format'}));}
 else if(!help)out.help='no contributing channel';
 else out.help=await syncPinned(env,load,help,HELP_HEAD,text,'help wanted',state,now);
 return out;
}

// ---- Roadmap: one pinned message in #roadmap with the same milestones and next steps the site's /roadmap quotes, read
// from the copy of the source repo's ps4/status/ROADMAP.md that the live-data refresh keeps. Edited in place when it
// changes, so GitHub, the site and Discord always say the same thing. No channel, no post.
export const ROADMAP_HEAD='**Roadmap**';
// (21 Dec: the old pinned-text roadmapText/roadmapBoard are gone; sourceBoards below is the only writer into #roadmap, and it
// turns an old pinned "**Roadmap**" text message into the embed by matching ROADMAP_HEAD.)

// ---- Roadmap and status embeds, fed from the source repo's main branch (worker/source-docs.mjs). The bot edits the same two
// messages in #roadmap in place (never a new post, no pings) whenever the embed text changes, which follows main's sha.
async function syncEmbed(env,load,channel,message,embed,label,state){
 const key='src:posted:'+label,json=JSON.stringify(embed);
 if(await state.get(key)===json)return 'unchanged';
 const live=!dryRun(updatesEnv(env)),body={content:'',embeds:[embed],allowed_mentions:{parse:[]},flags:0};
 // No message yet (the status embed's first run): one post, then it is edited like the roadmap.
 const r=message?await discordApi(updatesEnv(env),'PATCH',`/channels/${channel.id}/messages/${message.id}`,{body,reason:'Keep the '+label+' in step with GitHub main'},load)
  :await post(env,channel.id,body,'The '+label+', fed from GitHub main',load);
 const id=message?.id||r.data?.id;
 if(r.ok&&live&&id){await state.set(key,json);await state.set('src:msg:'+label,id);}
 return r.ok?(message?'edited':'posted'):'failed';
}
export async function sourceBoards(env,{load=fetch,state=makeState(env.DB),now=Date.now()}={}){
 const out={refresh:await refreshSourceDocs(env,{load,now,state})};
 out.known=await refreshKnown(env,{load}).catch(e=>({error:String(e?.message||e).slice(0,80)}));
 out.missionStatus=await refreshMissionStatus(env,{load,state,now}).catch(e=>({error:String(e?.message||e).slice(0,80)}));
 const roadmapDoc=await readDoc(env,'roadmap',state),statusDoc=await readDoc(env,'status',state),md=await state.get('src:roadmap:md');
 const rm=roadmapDoc&&md?roadmapEmbed(md,roadmapDoc.source):null,st=statusEmbed(statusDoc);
 if(!rm&&!st)return {...out,skipped:'no documents'};
 const channel=await channelByName(env,load,now,'roadmap');
 if(!channel)return {...out,skipped:'no roadmap channel'};
 const app=/^\d{17,20}$/.test(env.DISCORD_APPLICATION_ID||'')?env.DISCORD_APPLICATION_ID:'1564403399628423330';
 const recent=await discordApi(env,'GET',`/channels/${channel.id}/messages?limit=20`,{},load);
 const mine=Array.isArray(recent.data)?recent.data.filter(m=>m.author?.id===app&&m.type===0):[];
 const titled=t=>m=>String(m.content||'').startsWith(ROADMAP_HEAD)&&t==='Roadmap'||m.embeds?.[0]?.title?.startsWith(t);
 const rmMsg=mine.find(titled('Roadmap'));
 const stId=await state.get('src:msg:status');
 const stMsg=mine.find(m=>m.id===stId)||mine.find(titled('Status'));
 if(rm)out.roadmap=await syncEmbed(env,load,channel,rmMsg,rm,'roadmap',state);
 if(st)out.status=await syncEmbed(env,load,channel,stMsg,st,'status',state);
 return out;
}

export const updateJobs={releaseAnnounce,devDigest,progressPost,weeklyPoll,pollResults,testerGuides,sourceBoards};
