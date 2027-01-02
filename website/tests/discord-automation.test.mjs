// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,beforeEach} from 'node:test';
import assert from 'node:assert/strict';
import {commandReply,commands} from '../worker/discord-bot.mjs';
import {cachedChannelIds,refreshNames,newBudget,meter,classify,eligible,needsInfo,staleFixed,discordApi,channelHelper,bugHygiene,dailySummary,summaryText,runAutomation,clearNamesCache,snowflakeTime,dryRun,pointer} from '../worker/discord-automation.mjs';

const channels={'bug-reports':'111111111111111111',rules:'222222222222222222',ideas:'333333333333333333','tester-chat':'444444444444444444','known-issues':'555555555555555555'};
const reply=(name,options=[])=>commandReply(name,options,[],{channels}).data;

test('new commands answer ephemerally with real channel mentions, and fall back to plain names',()=>{
 for(const n of ['where','report','setup','known','rules'])assert.ok(commands.find(c=>c.name===n).options.some(o=>o.name==='share'));
 assert.equal(reply('report').flags,64);
 assert.equal(commandReply('known',[{name:'share',value:true}],[],{channels}).data.flags,0);
 assert.ok(reply('report').content.includes('<#111111111111111111>')&&reply('report').content.includes('never attach game files')||reply('report').content.includes('Never attach game files'));
 assert.ok(reply('known').content.includes('<#555555555555555555>'));
 assert.ok(reply('rules').content.includes('bring your own game'));
 const setup=reply('setup');
 assert.ok(setup.content.includes('update 01.33 (build 56578)')&&setup.content.includes('mission-status')&&setup.content.includes('with no key')&&!setup.content.includes('/tester-key')&&setup.content.includes('Set up everything'));
 assert.equal(setup.components[0].components[0].url,'https://github.com/p3n1cillin/project-tiger-source/releases/latest');
 assert.ok(commandReply('known',[],[]).data.content.includes('#known-issues'));
 assert.deepEqual(reply('known').allowed_mentions,{parse:[]});
});

test('/where covers every topic',()=>{
 const topics=commands.find(c=>c.name==='where').options[0].choices.map(c=>c.value);
 assert.deepEqual(topics,['setup','bug','crash','idea','code','research','screenshots','chat','help']);
 for(const t of topics)assert.match(reply('where',[{name:'topic',value:t}]).content,/^(<#\d+>|#[a-z-]+): .+/);
 assert.ok(reply('where',[{name:'topic',value:'setup'}]).content.startsWith('<#444444444444444444>'));
 assert.ok(reply('where',[{name:'topic',value:'crash'}]).content.startsWith('<#111111111111111111>'));
});

test('classifier: true positives need a trigger and project context',()=>{
 assert.equal(classify('the launcher crashed when I clicked start','general').topic,'bug');
 assert.equal(classify('the tester release crashes on launch, zip attached','tester-chat').topic,'bug');
 assert.equal(classify("shadPS4 error on boot, it doesn't work for me","off-topic").topic,'bug');
 assert.equal(classify('the launcher is not working after the update','tester-chat').topic,'bug');
 assert.equal(classify('the tester build freezes at Orbit','general').topic,'bug');
 assert.equal(classify('anyone have the destiny iso','general').topic,'files');
 assert.equal(classify('where can I download the game pkg?','general').topic,'files');
 assert.equal(classify('anyone have a dump link for the game','general').topic,'files');
 assert.equal(classify('can someone send the eboot please','off-topic').topic,'files');
 assert.equal(classify('how do I set up the tester release?','general').topic,'setup');
 assert.equal(classify('feature request: a bigger hangar for everyone','general').topic,'idea');
 assert.equal(classify('it would be great if the launcher showed the build number','general').topic,'idea');
});

test('classifier: chatter and look-alikes stay quiet',()=>{
 for(const line of ['what build are you running for the raid, crash site is my fav spot','my hunter build crashed into the Wall mission, funny bug','the crash site mission set up looks amazing','Orbit music is a bug of beauty honestly','error in my build order lol, how do I fix it','the old server crashed during the mission, so sad','emulator froze my laptop in the airport, ha','how do I set up my pc for the crash site mission','how do i dump all the glimmer from my vault',
  'lol the crash site mission is so good','how do i start the strike with my friends','how can I run past the Wall without dying',
  'I got an error in my math homework lol','I think that boss is a bug honestly, so broken','my pc crashed yesterday playing something else',
  'I suggest we play tonight at 8','error 404 funny','it would be cool if we could get a call from the hunter',
  'Where can I find the best Destiny files to watch online','great work, no bugs found in my run of the launcher!','fixed the crash in the build today',
  'bug','the dump truck outside is loud lol','look at this: ```launcher error: something```','what is the best subclass in the Tower?'])
  assert.equal(classify(line,'general'),null,line);
 assert.equal(classify('how do I set up the tester release?','tester-chat'),null,'setup questions are only redirected out of #general');
 assert.equal(classify('how do I set up my new monitor','general'),null,'setup needs a tester or launcher word');
 assert.equal(classify('x'.repeat(2000)+' launcher crash','general'),null);
});

test('never replies to bots, staff or other channels',()=>{
 const m={type:0,author:{id:'1'}},staff=['9'];
 assert.equal(eligible(m,[],'general',staff),true);
 assert.equal(eligible({...m,author:{id:'1',bot:true}},[],'general',staff),false);
 assert.equal(eligible({...m,webhook_id:'5'},[],'general',staff),false);
 assert.equal(eligible(m,['9'],'general',staff),false);
 assert.equal(eligible(m,[],'mod-chat',staff),false);
 assert.equal(eligible(m,[],'bug-reports',staff),false);
});

// ---- Fixture Discord: a tiny router over discordApi.
const id=(ms,n=0)=>String((BigInt(ms-1420070400000)<<22n)+BigInt(n));
const NOW=Date.UTC(2026,11,4,12,0,0);
const state=()=>{const m=new Map();return {m,get:async k=>m.get(k)??null,set:async(k,v)=>void m.set(k,String(v)),
 claim:async(k,v)=>m.has(k)?false:(m.set(k,String(v)),true),
 claimIfOlder:async(k,now,ms)=>(!m.has(k)||Number(m.get(k))<now-ms)?(m.set(k,String(now)),true):false,
 release:async k=>void m.delete(k)};};
const json=(data,status=200)=>new Response(status===204?null:JSON.stringify(data),{status});
function fixture({messages={},members={},threads=[],threadMessages={},audit=null,failPost=false}={}){
 const calls=[];
 const forum={id:'111111111111111111',name:'bug-reports',type:15,available_tags:[{id:'t1',name:'Needs info'},{id:'t2',name:'Fixed'},{id:'t3',name:'Crash'}]};
 const chans=[{id:'10',name:'general',type:0},{id:'11',name:'off-topic',type:0},{id:'12',name:'tester-chat',type:0},{id:'13',name:'moderation-log',type:0},{id:'222222222222222222',name:'rules',type:0},forum];
 const load=async(url,init={})=>{
  const u=new URL(url),path=u.pathname.replace('/api/v10',''),method=init.method||'GET';
  calls.push({method,path,query:Object.fromEntries(u.searchParams),body:init.body&&JSON.parse(init.body),headers:init.headers});
  if(path==='/guilds/1558817182551646220/channels')return json(chans);
  if(path.endsWith('/roles'))return json([{id:'900',name:'Vanguard'},{id:'901',name:'The Speaker'},{id:'902',name:'Scout'}]);
  let r;
  if(r=path.match(/^\/channels\/(\d+)\/messages$/)){
   if(method==='POST')return failPost?json({},500):json({id:'1'});
   return json(messages[r[1]]||threadMessages[r[1]]||[]);
  }
  if(r=path.match(/^\/guilds\/\d+\/members\/(\d+)$/))return members[r[1]]?json(members[r[1]]):json({},404);
  if(path==='/guilds/1558817182551646220')return json({approximate_member_count:150});
  if(path.endsWith('/threads/active'))return json({threads});
  if(path.endsWith('/audit-log'))return audit?json(audit):json({},403);
  if(method==='PATCH')return json({});
  return json({},404);
 };
 return {calls,load,forum};
}
const live={DISCORD_GUILD_ID:'1558817182551646220',DISCORD_BOT_TOKEN:'tok',DISCORD_AUTOMATION_DRY_RUN:'0'};
const hygieneLive={...live,DISCORD_HYGIENE_DRY_RUN:'0'};// bug hygiene has its own switch (8 Dec)
beforeEach(()=>clearNamesCache());

test('REST helper: dry run is the default and writes nothing; 429 waits and retries; reason is sent',async()=>{
 assert.equal(dryRun({}),true);assert.equal(dryRun({DISCORD_AUTOMATION_DRY_RUN:'1'}),true);assert.equal(dryRun({DISCORD_AUTOMATION_DRY_RUN:'0'}),false);
 let hits=0;const never=async()=>{hits++;return json({});};
 const dry=await discordApi({DISCORD_GUILD_ID:'1558817182551646220',DISCORD_BOT_TOKEN:'t'},'POST','/channels/1/messages',{body:{content:'x'}},never);
 assert.equal(dry.dry,true);assert.equal(hits,0);
 await discordApi({DISCORD_GUILD_ID:'1558817182551646220',DISCORD_BOT_TOKEN:'t'},'GET','/guilds/1/channels',{},never);assert.equal(hits,1,'reads still go out in dry run');
 const seen=[],waits=[];
 const flaky=async(url,init)=>{seen.push(init.headers);return seen.length===1?json({retry_after:0.5},429):json({id:'9'});};
 const ok=await discordApi({...live},'POST','/channels/1/messages',{body:{content:'x'},reason:'Why é'},flaky,ms=>waits.push(ms));
 assert.equal(ok.ok,true);assert.deepEqual(waits,[500]);
 assert.equal(seen[1]['X-Audit-Log-Reason'],encodeURIComponent('Why é'));assert.equal(seen[1].Authorization,'Bot tok');
 const stuck=await discordApi({...live},'GET','/x',{},async()=>json({retry_after:1},429),()=>{});
 assert.equal(stuck.ok,false);
});

test('channel helper: first run only records the start, then one pointer per author per hour',async()=>{
 const st=state(),sent=Date.UTC(2026,11,4,11,50);
 const msg=(n,author,content,extra={})=>({id:id(sent,n),content,author:{id:author},type:0,...extra});
 const f=fixture({members:{'7':{roles:['902']},'8':{roles:['900']}},messages:{'10':[msg(1,'7','the launcher crashed again for me')]}});
 let r=await channelHelper(live,{load:f.load,state:st,now:NOW});
 assert.deepEqual(r.decisions,[]);assert.ok(st.m.get('last:10'));assert.equal(f.calls.filter(c=>c.method==='POST').length,0);
 f.calls.length=0;
 const batch=[msg(2,'7','the launcher crashed again for me'),msg(3,'7','the launcher also freezes on the Wall now'),msg(4,'8','the launcher crashes too (a moderator)'),msg(5,'6','where can I download the game pkg?',{author:{id:'6',bot:true}}),msg(6,'7','I love this project and the dev blogs')];
 const f2=fixture({members:{'7':{roles:['902']},'8':{roles:['900']}},messages:{'10':batch}});
 r=await channelHelper(live,{load:f2.load,state:st,now:NOW});
 assert.equal(r.decisions.length,1);assert.equal(r.decisions[0].topic,'bug');
 const posts=f2.calls.filter(c=>c.method==='POST');
 assert.equal(posts.length,1);assert.equal(posts[0].path,'/channels/10/messages');
 assert.deepEqual(posts[0].body.allowed_mentions,{parse:[],replied_user:false});
 assert.equal(posts[0].body.message_reference.message_id,batch[0].id);
 assert.ok(posts[0].body.content.includes('<#111111111111111111>'));
 assert.equal(f2.calls.find(c=>c.path.endsWith('/members/6')),undefined,'bots are never even looked up');
});

test('channel helper: a failed send releases its claims, and a lost claim sends nothing',async()=>{
 const st=state();st.m.set('last:10','1');
 const m={id:id(Date.UTC(2026,11,4,11,55)),content:'the launcher crashes constantly',author:{id:'7'},type:0};
 const f=fixture({members:{'7':{roles:[]}},messages:{'10':[m]},failPost:true});
 const r=await channelHelper(live,{load:f.load,state:st,now:NOW});
 assert.equal(r.decisions[0].sent,false);assert.equal(st.m.has('reply:7'),false);assert.equal(st.m.has('claim:'+m.id),false);
 st.m.set('last:10','1');st.m.set('claim:'+m.id,'1');
 const g=fixture({members:{'7':{roles:[]}},messages:{'10':[m]}});
 await channelHelper(live,{load:g.load,state:st,now:NOW});
 assert.equal(g.calls.filter(c=>c.method==='POST').length,0,'another run already holds the claim');
});

test('channel helper in dry run logs, does not post, and does not use up the cooldown',async()=>{
 const st=state();st.m.set('last:10','1');
 const f=fixture({members:{'7':{roles:[]}},messages:{'10':[{id:id(Date.UTC(2026,11,4,11,55)),content:'where do I get the game files?',author:{id:'7'},type:0}]}});
 const lines=[],orig=console.log;console.log=l=>lines.push(l);
 try{await channelHelper({...live,DISCORD_AUTOMATION_DRY_RUN:'1'},{load:f.load,state:st,now:NOW});}finally{console.log=orig;}
 assert.equal(f.calls.filter(c=>c.method==='POST').length,0);
 assert.ok(lines.some(l=>l.includes('discord_automation_dry_run')));
 assert.deepEqual([...st.m.keys()].filter(k=>k.startsWith('reply:')||k.startsWith('claim:')),[],'dry run writes no claims or cooldowns');
});

test('channel helper skips unknown members and old messages',async()=>{
 const st=state();st.m.set('last:10','1');
 const f=fixture({members:{},messages:{'10':[{id:id(Date.UTC(2026,11,4,11,55)),content:'the launcher crashes constantly',author:{id:'7'},type:0},{id:id(Date.UTC(2026,11,4,8,0)),content:'the launcher crashes constantly',author:{id:'5'},type:0}]}});
 const r=await channelHelper(live,{load:f.load,state:st,now:NOW});
 assert.deepEqual(r.decisions,[]);assert.equal(f.calls.filter(c=>c.method==='POST').length,0);
});

const thread=(ageH,extra={})=>({id:id(NOW-ageH*3600000),parent_id:'111111111111111111',applied_tags:[],thread_metadata:{archived:false,locked:false},...extra});
test('needs-info decision',()=>{
 const forum=fixture().forum,plain=[{content:'it broke',attachments:[]}];
 assert.equal(needsInfo(thread(3),plain,forum,NOW),true);
 assert.equal(needsInfo(thread(1),plain,forum,NOW),false,'too new');
 assert.equal(needsInfo(thread(24*10),plain,forum,NOW),false,'old posts are left alone');
 assert.equal(needsInfo(thread(3),[{content:'x',attachments:[{id:'1'}]}],forum,NOW),false);
 assert.equal(needsInfo(thread(3),[{content:'zip attached below',attachments:[]}],forum,NOW),false);
 assert.equal(needsInfo(thread(3),[{content:'my report: R-7K2M9QXA',attachments:[]}],forum,NOW),false);
 assert.equal(needsInfo(thread(3,{applied_tags:['t1']}),plain,forum,NOW),false,'already tagged');
 assert.equal(needsInfo(thread(3,{applied_tags:['t2']}),plain,forum,NOW),false,'fixed');
});
test('stale Fixed decision',()=>{
 const forum=fixture().forum,old=extra=>thread(24*20,{applied_tags:['t2'],...extra});
 assert.equal(staleFixed(old(),forum,NOW),true);
 assert.equal(staleFixed(old({last_message_id:id(NOW-2*86400000)}),forum,NOW),false,'recent activity');
 assert.equal(staleFixed(old({last_message_id:id(NOW-8*86400000)}),forum,NOW),true);
 assert.equal(staleFixed(old({applied_tags:['t3']}),forum,NOW),false);
 assert.equal(staleFixed(old({thread_metadata:{locked:true}}),forum,NOW),false);
});

const store=(st,id)=>JSON.parse(st.m.get('needinfo:'+id));
test('bug hygiene tags and asks, reminds once 24 h later, then stays silent; stale Fixed is archived',async()=>{
 const st=state(),a=thread(3),b=thread(24*20,{applied_tags:['t2']}),c=thread(5,{applied_tags:['t3']});
 const mk=()=>fixture({threads:[a,b,c,{...thread(3),id:id(NOW-3*3600000,5),parent_id:'999999999999999999'}],threadMessages:{[a.id]:[{content:'broke',attachments:[]}],[c.id]:[{content:'crash',attachments:[{id:'z'}]}]}});
 let f=mk();
 let r=await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW});
 assert.deepEqual(r.decisions.map(d=>[d.thread,d.action]),[[a.id,'needs-info'],[b.id,'archive']]);
 const writes=f.calls.filter(c=>c.method!=='GET');
 assert.deepEqual(writes[0].body,{applied_tags:['t1']});
 assert.ok(writes[1].body.content.includes('Send report'));
 assert.deepEqual(writes[2].body,{archived:true},"never locked: a new message opens it again");
 assert.ok(writes.every(w=>w.headers['X-Audit-Log-Reason']));
 assert.deepEqual(store(st,a.id),{asked_at:NOW,reminded:false,tagged:true});
 f=mk();await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW+3*3600000});
 assert.equal(f.calls.filter(c=>c.method==='POST').length,0,'nothing before 24 h');
 f=mk();r=await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW+25*3600000});
 assert.deepEqual(r.decisions.filter(d=>d.thread===a.id).map(d=>d.action),['reminder']);
 assert.ok(f.calls.find(c=>c.method==='POST').body.content.startsWith('A gentle reminder'));
 assert.equal(f.calls.filter(c=>c.method==='PATCH'&&c.body.applied_tags).length,0,'the tag is not re-applied');
 assert.equal(store(st,a.id).reminded,true);
 f=mk();await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW+60*3600000});
 assert.equal(f.calls.filter(c=>c.method==='POST').length,0,'nothing after the reminder');
});

test('bug hygiene: no reminder once a zip arrives; a failed post is retried alone; reads are cached for 2 h',async()=>{
 const st=state(),a=thread(3);
 const msgs=[{content:'broke',attachments:[]}];
 let f=fixture({threads:[a],threadMessages:{[a.id]:msgs},failPost:true});
 await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW});
 assert.deepEqual(store(st,a.id),{asked_at:null,reminded:false,tagged:true});
 f=fixture({threads:[a],threadMessages:{[a.id]:msgs}});
 await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW+60000});
 assert.equal(f.calls.filter(c=>c.method==='PATCH').length,0,'retry posts only');
 assert.equal(f.calls.filter(c=>c.method==='POST').length,1);assert.equal(f.calls.filter(c=>c.path.endsWith('/messages')&&c.method==='GET').length,0);
 // zip arrives before the reminder
 f=fixture({threads:[a],threadMessages:{[a.id]:[...msgs,{content:'here',attachments:[{id:'1'}]}]}});
 await bugHygiene(hygieneLive,{load:f.load,state:st,now:NOW+25*3600000});
 assert.equal(f.calls.filter(c=>c.method==='POST').length,0);
 // an unanswered fresh post is read at most every 2 h
 const st2=state(),b=thread(3,{id:id(NOW-3*3600000,9)});
 f=fixture({threads:[b],threadMessages:{[b.id]:msgs}});
 await bugHygiene({...live,DISCORD_AUTOMATION_DRY_RUN:'1'},{load:f.load,state:st2,now:NOW});
 const reads=()=>f.calls.filter(c=>c.method==='GET'&&/\/channels\/\d+\/messages/.test(c.path)).length;
 assert.equal(reads(),1);
 await bugHygiene({...live,DISCORD_AUTOMATION_DRY_RUN:'1'},{load:f.load,state:st2,now:NOW+3600000});assert.equal(reads(),1);
 await bugHygiene({...live,DISCORD_AUTOMATION_DRY_RUN:'1'},{load:f.load,state:st2,now:NOW+2.1*3600000});assert.equal(reads(),2);
});

test('bug hygiene skips old posts without fetching and stops at the subrequest budget',async()=>{
 const old=thread(24*5),many=[1,2,3,4,5,6].map(n=>thread(3,{id:id(NOW-3*3600000,n)}));
 const msgs=[{content:'broke',attachments:[]}];
 const f=fixture({threads:[old,...many],threadMessages:Object.fromEntries(many.map(t=>[t.id,msgs]))});
 const budget=newBudget(9);
 const r=await bugHygiene({...live,DISCORD_AUTOMATION_DRY_RUN:'1'},{load:meter(f.load,budget),state:state(),now:NOW,budget});
 assert.equal(f.calls.some(c=>c.path===`/channels/${old.id}/messages`),false);
 assert.ok(r.decisions.length>0&&r.decisions.length<6,'the rest carries to the next run');
});

test('daily summary: approximate members with a stored delta, moderation-log, 403s skipped, once a day',async()=>{
 const st=state(),a=thread(3,{applied_tags:['t1']}),b=thread(9),c=thread(30,{applied_tags:['t2']});
 st.m.set('members:2026-12-03','140');
 const f=fixture({threads:[a,b,c],audit:{audit_log_entries:[{id:id(NOW-3600000)},{id:id(NOW-3*86400000)}]}});
 const r=await dailySummary(live,{load:f.load,state:st,now:NOW});
 assert.deepEqual([r.members,r.delta,r.blocks,r.open,r.needInfo],[150,10,1,2,1]);
 const post=f.calls.find(c=>c.method==='POST');assert.equal(post.path,'/channels/13/messages');
 assert.ok(post.body.content.includes('Members (approximate): 150 (+10 since yesterday)'));
 assert.equal(st.m.get('members:2026-12-04'),'150');
 assert.equal((await dailySummary(live,{load:f.load,state:st,now:NOW})).skipped,'already posted');
 clearNamesCache();
 const g=fixture({threads:[]});
 const r2=await dailySummary(live,{load:g.load,state:state(),now:NOW});
 assert.equal(r2.blocks,null);assert.equal(r2.delta,null);
 assert.ok(summaryText({members:null,blocks:null,open:0,needInfo:0},'d').includes('AutoMod blocks (24 h): not available'));
 assert.ok(summaryText({members:null,blocks:null,open:0,needInfo:0},'d').includes('Members (approximate): not available'));
});

test('daily job prunes old claim and check rows once a day',async()=>{
 const st=state(),pruned=[];st.prune=async c=>void pruned.push(c);
 const f=fixture({threads:[]});
 await dailySummary(live,{load:f.load,state:st,now:NOW});
 clearNamesCache();
 await dailySummary({...live,DISCORD_AUTOMATION_DRY_RUN:'1'},{load:f.load,state:st,now:NOW});
 assert.deepEqual(pruned,[new Date(NOW-14*86400000).toISOString()],'once per day');
});

test('slash command channel ids come from the cache without waiting on Discord',async()=>{
 clearNamesCache();
 assert.deepEqual(cachedChannelIds(live),{ids:{},stale:true});
 const f=fixture();
 await refreshNames(live,f.load);
 const c=cachedChannelIds(live);
 assert.equal(c.ids['bug-reports'],'111111111111111111');assert.equal(c.stale,false);
 assert.equal(cachedChannelIds(live,Date.now()+11*60000).stale,true);
 assert.equal(cachedChannelIds(live,Date.now()+61*60000).stale,true);
 assert.deepEqual(cachedChannelIds(live,Date.now()+61*60000).ids,{});
 assert.equal(await refreshNames({},f.load),null);
});

test('runAutomation needs the token and isolates job failures',async()=>{
 assert.deepEqual(await runAutomation({},{cron:'*/5 * * * *'}),{skipped:'no DISCORD_BOT_TOKEN'});
 const boom={get:async()=>{throw new Error('db down');},set:async()=>{}};
 const f=fixture({threads:[thread(3)]});
 const r=await runAutomation(live,{cron:'*/5 * * * *'},{load:f.load,state:boom,now:NOW});
 assert.deepEqual(Object.keys(r),[],'both jobs failed, neither threw');
 assert.ok(pointer('files',{}).includes('#rules'));assert.ok(snowflakeTime(id(NOW))===NOW);
});

test('runAutomation without a valid DISCORD_GUILD_ID logs an error and does nothing',async()=>{
 let calls=0;const load=async()=>{calls++;return new Response('[]');};
 const logs=[],orig=console.log;console.log=m=>logs.push(m);
 try{assert.deepEqual(await runAutomation({DISCORD_BOT_TOKEN:'tok',DISCORD_GUILD_ID:'nope'},{cron:'*/5 * * * *'},{load}),{skipped:'no DISCORD_GUILD_ID'});}
 finally{console.log=orig;}
 assert.equal(calls,0);
 assert.ok(logs.some(l=>l.includes('discord_automation_failed')&&l.includes('DISCORD_GUILD_ID')));
});
