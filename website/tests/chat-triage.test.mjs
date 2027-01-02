// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {createHmac} from 'node:crypto';
import {clearNamesCache,staleFixed,hygieneEnv,dryRun} from '../worker/discord-automation.mjs';
import {facts,matchSignatures} from '../worker/bug-triage.mjs';
import {chatTriage,asks,summaryFiles,replyText,HEAD} from '../worker/chat-triage.mjs';

const HANG='summary:\n  mode: our servers\n  last outcome: the start failed before a game window appeared; the start script ended with code=2 hex=0x00000002\n  game window seen: no\n\nlauncher: Tester release 0.1.6\n';
const ev=(emu)=>({name:'destiny-launcher-events.log',dir:'launcher',text:'x Play pressed\nprocess started: pwsh.exe\n'+(emu?'process started: shadPS4.exe pid=1\n':'')});

test('start-hang: a 0.1.6 start that failed before the emulator started; not a crash, not busy ports, not a later emulator start',()=>{
 const hit=f=>matchSignatures(f).map(h=>h.id);
 const f=facts([{name:'report.txt',dir:'',text:HANG},ev(false)]);
 assert.equal(f.outcome.startsWith('the start failed'),true);
 assert.equal(f.emuStarted,false);
 assert.deepEqual(hit(f),['start-hang']);
 assert.match(matchSignatures(f)[0].text(f),/known problem in the 0\.1\.6 launcher.*0\.1\.7 \(out now\) records where the start stops/);assert.doesNotMatch(matchSignatures(f)[0].text(f),/fixe[sd]/);
 assert.deepEqual(hit(facts([{name:'report.txt',dir:'',text:HANG},ev(true)])),[],'emulator started: something else');
 assert.ok(!hit(facts([{name:'report.txt',dir:'',text:HANG},ev(false),{name:'boot-refused.txt',dir:'run',text:'Refusing: server ports already in use: 127.0.0.1:8080'}])).includes('start-hang'),'ports busy');
 assert.deepEqual(hit(facts([{name:'report.txt',dir:'',text:HANG.replace('start failed before a game window appeared','game closed unexpectedly')},ev(false)])),[]);
 const f7=facts([{name:'report.txt',dir:'',text:HANG.replace('0.1.6','0.1.7')},ev(false)]);
 assert.match(matchSignatures(f7)[0].text(f7),/records the last start step/);
});

test('summaryFiles feed facts() the same way as a zip',()=>{
 const f=facts(summaryFiles({release:'0.1.6',summary:{outcome:'the start failed before a game window appeared; the start script ended with code=1 hex=0x00000001',emu_started:false,relay_ready:true}}));
 assert.deepEqual(matchSignatures(f).map(h=>h.id),['start-hang']);
 assert.equal(f.release,'0.1.6');
 assert.deepEqual(matchSignatures(facts(summaryFiles({release:'0.1.6',summary:{outcome:'the game closed unexpectedly; code=1',emu_started:true}}))).map(h=>h.id),[]);
 assert.equal(facts(summaryFiles({release:'not a version',summary:{}})).release,null);
});

test('asks: report ids (max 2, deduplicated) and one CDN zip',()=>{
 const a=asks({content:'my id R-AAAA2222 and R-AAAA2222, also R-ABCDEFGH and R-0000000Z',attachments:[{url:'https://evil.test/a.zip',filename:'a.zip',size:1},{url:'https://cdn.discordapp.com/a/b/r.zip',filename:'r.zip',size:5}]});
 assert.deepEqual(a.ids,['R-AAAA2222','R-ABCDEFGH']);
 assert.equal(a.zips.length,1);
 assert.deepEqual(asks({content:'R-ILOU1234 is not an id'}).ids,[]);
});

test('hygiene has its own switch, dry by default; Fixed posts close after 3 quiet days',()=>{
 assert.equal(dryRun(hygieneEnv({DISCORD_AUTOMATION_DRY_RUN:'0'})),true);
 assert.equal(dryRun(hygieneEnv({DISCORD_HYGIENE_DRY_RUN:'0'})),false);
 const now=Date.UTC(2026,11,8),sf=ms=>String(BigInt(ms-1420070400000)<<22n),forum={available_tags:[{id:'fx',name:'Fixed'}]};
 assert.equal(staleFixed({id:sf(now-9e8),last_message_id:sf(now-3*86400000-1000),applied_tags:['fx'],thread_metadata:{}},forum,now),true);
 assert.equal(staleFixed({id:sf(now-9e8),last_message_id:sf(now-2*86400000),applied_tags:['fx'],thread_metadata:{}},forum,now),false);
});

const T0=Date.UTC(2026,11,8,12),sf=ms=>String(BigInt(ms-1420070400000)<<22n);
const state=()=>{const m=new Map();return {m,get:async k=>m.get(k)??null,set:async(k,v)=>void m.set(k,String(v))};};
const json=(d,s=200)=>new Response(JSON.stringify(d),{status:s});
const SECRET='s'.repeat(64);
function server(messages,summaries){
 const calls=[];
 const load=async(url,init={})=>{
  const u=new URL(url),method=init.method||'GET',path=u.pathname.replace('/api/v10','');
  calls.push({host:u.host,method,path,body:init.body&&JSON.parse(init.body),headers:init.headers});
  if(u.host==='ingest.example'){
   const h=init.headers,want=createHmac('sha256',SECRET).update(`${h['X-D1-Timestamp']}.${h['X-D1-Report-Id']}.summary`).digest('hex');
   assert.equal(u.pathname,'/ingest/v1/summary');assert.equal(h['X-D1-Signature'],want);
   const s=summaries[h['X-D1-Report-Id']];return s?json(s):json({error:'not_found'},404);
  }
  if(path.endsWith('/channels'))return json([{id:'50',name:'tester-chat',type:0},{id:'51',name:'general',type:0},{id:'40',name:'moderation-log',type:0}]);
  if(path.endsWith('/roles'))return json([]);
  if(method==='GET'&&path==='/channels/50/messages')return json(messages());
  if(method==='GET'&&path==='/channels/51/messages')return json([]);
  if(method==='POST')return json({id:'bot-'+calls.length});
  return json({});
 };
 return {calls,load};
}
const env={DISCORD_GUILD_ID:'1558817182551646220',DISCORD_BOT_TOKEN:'tok',DISCORD_AUTOMATION_DRY_RUN:'1',DISCORD_CHAT_TRIAGE_DRY_RUN:'0',
 REPORTS_INGEST_URL:'https://ingest.example/ingest/v1/reports',REPORTS_HMAC_SECRET:SECRET};
const HANG_SUMMARY={id:'R-AAAA2222',release:'0.1.6',summary:{outcome:'the start failed before a game window appeared; the start script ended with code=2 hex=0x00000002',relay_ready:true,emu_started:false}};

test('chat triage: seeds, replies once to a known issue (pinging only the poster), stays quiet otherwise, never twice',async()=>{
 clearNamesCache();
 const msgs=[{id:sf(T0-60000),author:{id:'u1'},content:'here is my report id R-AAAA2222',attachments:[]},
             {id:sf(T0-50000),author:{id:'u2'},content:'mine is R-BBBB3333',attachments:[]},
             {id:sf(T0-40000),author:{id:'u3'},content:'just chatting',attachments:[]},
             {id:sf(T0-30000),author:{id:'b',bot:true},content:'R-AAAA2222',attachments:[]}];
 const srv=server(()=>msgs,{'R-AAAA2222':HANG_SUMMARY,'R-BBBB3333':{id:'R-BBBB3333',release:'0.1.6',summary:{outcome:'the game closed unexpectedly; the emulator ended with code=3221225477',emu_started:true}}}),s=state();
 assert.deepEqual(await chatTriage(env,{load:srv.load,state:s,now:T0-3600000}),{seeded:true});
 await chatTriage(env,{load:srv.load,state:s,now:T0});
 const posts=srv.calls.filter(c=>c.method==='POST');
 const replies=posts.filter(c=>c.path==='/channels/50/messages');
 assert.equal(replies.length,1,'one reply: only the known issue');
 assert.equal(replies[0].body.message_reference.message_id,msgs[0].id);
 assert.deepEqual(replies[0].body.allowed_mentions,{parse:[],users:['u1'],replied_user:true});
 assert.ok(replies[0].body.content.startsWith(HEAD));
 assert.match(replies[0].body.content,/0\.1\.7/);
 assert.doesNotMatch(replies[0].body.content,/R-AAAA2222|code=2/,'never quotes the report');
 const mod=posts.filter(c=>c.path==='/channels/40/messages').map(c=>c.body.content);
 assert.equal(mod.length,2);
 assert.match(mod[0],/start-hang.*replied/);assert.match(mod[1],/no known issue \(no reply\)/);
 srv.calls.length=0;await chatTriage(env,{load:srv.load,state:s,now:T0+300000});
 assert.equal(srv.calls.filter(c=>c.method==='POST').length,0,'never twice');
});

test('chat triage in dry run posts nothing but still advances, and an unknown id gets no reply',async()=>{
 clearNamesCache();
 const msgs=[{id:sf(T0-60000),author:{id:'u1'},content:'R-ZZZZZZZZ',attachments:[]},{id:sf(T0-50000),author:{id:'u2'},content:'R-AAAA2222',attachments:[]}];
 const srv=server(()=>msgs,{'R-AAAA2222':HANG_SUMMARY}),s=state(),dry={...env,DISCORD_CHAT_TRIAGE_DRY_RUN:'1'};
 await chatTriage(dry,{load:srv.load,state:s,now:T0-3600000});
 await chatTriage(dry,{load:srv.load,state:s,now:T0});
 assert.equal(srv.calls.filter(c=>c.method==='POST').length,0);
 assert.match(s.m.get('chat:'+msgs[1].id),/start-hang/);
 assert.match(s.m.get('chat:'+msgs[0].id),/"unread"|hits":null/);
});

test('replyText is fixed text only',()=>{
 const f=facts(summaryFiles(HANG_SUMMARY));
 assert.equal(replyText(f,matchSignatures(f)).split('\n').length,3);
});

test('blank-path (colour-wrapped launcher log) and contained-confirm hide start-hang/emulator-exit; from 0.1.7 they go to staff',()=>{
 const ids=f=>matchSignatures(f).map(h=>h.id);
 const blank={name:'destiny-launcher.log',dir:'launcher',text:"\x1b[36;1m 415 | \x1b[0m throw \"The path '$Path' has a blank and d1-agr-run.ps1 cannot\x1b[0m .\n\x1b[31;1mThe path 'E:\\Games build\\ps4\\fixtures\\56578' has a blank and d1-agr-run.ps1\x1b[0m\n"};
 const f=facts([{name:'report.txt',dir:'',text:HANG},ev(false),blank]);
 assert.deepEqual(ids(f),['blank-path']);
 assert.match(matchSignatures(f)[0].text,/path without spaces/);
 const f7=facts([{name:'report.txt',dir:'',text:HANG.replace('0.1.6','0.1.7')},ev(false),blank]);
 assert.deepEqual(ids(f7),['blank-path-017']);assert.equal(matchSignatures(f7)[0].staff,true);
 const cont=[{name:'report.txt',dir:'',text:HANG.replace('the start failed before a game window appeared','the game closed unexpectedly')},ev(true),
  {name:'boot-refused.txt',dir:'run',text:'Refusing: the emulator did not confirm the contained network (none in 30 s); it was stopped by its process id 52664.'},
  {name:'emulator-exit.log',dir:'run',text:'started x pid=1\nexited x pid=1 after=30s code=-1 hex=0xFFFFFFFF window=yes meaning=stopped by the session\n'}];
 assert.deepEqual(ids(facts(cont)),['contained-confirm']);
 assert.match(matchSignatures(facts(cont))[0].text,/Pressing Play again usually works/);
 assert.deepEqual(matchSignatures(facts(summaryFiles({release:'0.1.6',summary:{outcome:'x',refused:'Refusing: the emulator did not confirm the contained network (none in 30 s); stopped'}}))).map(h=>h.id),['contained-confirm'],'chat path too');
});

test('contained-confirm also from a 30 s session stop without boot-refused (hosted, pre-0.1.7); emulator_config alone is no setup failure',()=>{
 const ids=f=>matchSignatures(f).map(h=>h.id);
 const rep=HANG.replace('the start failed before a game window appeared','the game closed unexpectedly')+'setup checks (7 of 8 passed):\n  FAIL emulator_config: config.json differs\n';
 const stop=s=>({name:'emulator-exit.log',dir:'run',text:`started x pid=1\nexited x pid=1 after=${s}s code=-1 hex=0xFFFFFFFF window=yes meaning=stopped by the session\n`});
 assert.deepEqual(ids(facts([{name:'report.txt',dir:'',text:rep},ev(true),stop(30)])),['contained-confirm']);
 assert.ok(!ids(facts([{name:'report.txt',dir:'',text:rep},ev(true),stop(95)])).includes('contained-confirm'),'a later stop is something else');
 assert.ok(!ids(facts([{name:'report.txt',dir:'',text:rep.replace('mode: our servers','mode: this PC')},ev(true),stop(30)])).includes('contained-confirm'),'hosted only');
 assert.ok(!ids(facts([{name:'report.txt',dir:'',text:rep},ev(true)])).includes('setup-failed'));
 const receipt={name:'receipt.json',dir:'run',text:'{\r\n  "refused": [\r\n    "emulator log line: D1 contained network not seen"\r\n  ],\r\n  "containedNetworkConfirmed": false\r\n}'};
 assert.deepEqual(ids(facts([{name:'report.txt',dir:'',text:rep},ev(true),stop(95),receipt])),['contained-confirm'],'the receipt alone is enough');
 assert.ok(!ids(facts([{name:'report.txt',dir:'',text:rep},ev(true),{...receipt,text:receipt.text.replace('false','true')}])).includes('contained-confirm'));
 const both=facts([{name:'report.txt',dir:'',text:rep.replace('  FAIL emulator_config','  FAIL game: missing\n  FAIL emulator_config')},ev(true)]);
 const sf=matchSignatures(both).find(h=>h.id==='setup-failed');
 assert.ok(sf);assert.doesNotMatch(sf.text(both),/emulator_config/);assert.match(sf.text(both),/`game`/);
});

test('tester guide: 0.1.8 switches to the self-updating launcher and key-only-for-our-servers wording',async()=>{
 const {guideText}=await import('../worker/discord-updates.mjs');
 const ch=n=>'#'+n;
 const g7=guideText({tag_name:'v0.1.7'},ch),g8=guideText({tag_name:'v0.1.8'},ch),g10=guideText({tag_name:'v0.1.10'},ch);
 assert.match(g7,/Unzip the new build to a new folder/);assert.doesNotMatch(g7,/updates itself/);assert.doesNotMatch(g7,/only needed/);
 for(const g of [g8,g10]){assert.match(g,/updates itself to each new build/);assert.match(g,/press \*\*Play\*\*/i);assert.doesNotMatch(g,/tester-key/);}
 assert.doesNotMatch(g8,/players at a time/);
});
