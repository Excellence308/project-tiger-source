// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {cleanPlayed,playedWords,withPlayed,missionsIn,judge,answerPosts,playedReport,readPlayed,PLAYED_KEY,POSTS_KEY} from '../worker/played.mjs';
import {staleFixed,clearNamesCache} from '../worker/discord-automation.mjs';
import {registerMessages} from '../worker/mission-notes.mjs';
import {activityList} from '../worker/live-data.mjs';
import {writeFleet} from '../worker/fleet-status.mjs';

const NOW=Date.UTC(2027,0,2,12),id=(ms,n=0)=>String((BigInt(ms-1420070400000)<<22n)+BigInt(n));
const m=(name,x={})=>({name,worlds:['act_x'],started:20,finished:15,stopped:4,step:{n:1,name:'phase_two',stopped:4},proven:'2026-12-31',drop:null,...x});
const BEYOND=m('The Dark Beyond'),closed={state:'closed',state_reason:'completed',closed_at:'2026-12-23T10:00:00Z'};
const bot=(content,at=Date.UTC(2026,11,14))=>({id:id(at),content,author:{id:'1',bot:true}}),person=(content,at)=>({id:id(at),content,author:{id:'9'}});
const REPORT='The first objective never moves on and no waypoint shows. GitHub: https://github.com/p3n1cillin/project-tiger-source/issues/921';

test('only known fields are kept; a bad row refuses the list',()=>{
 const c=cleanPlayed([m('A',{player:'Ann',account:'0xd1',start:1798896291,step:{n:1,name:'x',stopped:3,who:'Ann'},drop:{sha:'abc1234',before:90,after:20,step:null,who:'Ann'}})]);
 assert.ok(!/Ann|0xd1|1798896291/.test(JSON.stringify(c)));assert.equal(c[0].drop.after,20);
 for(const bad of [{name:'<@1>'},{started:-1},{worlds:['a/b']}])assert.equal(cleanPlayed([m('A',bad)]),null);
});
test('plain words; a small group (null) is never told as nobody',()=>{
 assert.deepEqual(playedWords(m('A')),{good:true,text:'Players finish this.'});
 assert.equal(playedWords(m('A',{finished:4,stopped:10})).text,'Some players finish this, more stop on the way. Many stop in the second part.');
 assert.equal(playedWords(m('A',{finished:0,step:{n:5,name:'raid_boss',stopped:4}})).text,'Nobody has finished this in the last 7 days. Many stop at the boss.');
 assert.equal(playedWords(m('A',{finished:null,step:null})).text,'Very few players finish this.');
 assert.equal(playedWords(m('A',{finished:null,stopped:null})),null);
 assert.equal(playedWords(m('A',{drop:{}})).good,false);
});
test('the boards: played missions leave their hand-written state, the others keep it',()=>{
 const g=withPlayed([{label:'Story',states:[{state:'partial',names:['A','B']},{state:'stub',names:['C']}]}],[m('A'),m('C',{finished:null,stopped:null})]);
 assert.deepEqual(g[0].states,[{state:'partial',names:['B']},{state:'stub',names:['C']}]);
 const text=registerMessages(g).join('\n');
 assert.match(text,/✅ \*\*Players finish this\.\*\* A\n/);assert.match(text,/🟡 B/);assert.match(text,/⬜ C/);
 assert.match(activityList({activities:g}),/<strong>Players finish this\.<\/strong> A<\/li>/);
});
test('a title names a mission only as a whole, the longer name first',()=>{
 const n=['The Dark','The Dark Within','Paradox'];
 assert.deepEqual(missionsIn('the dark within: stuck',n).hit,['The Dark Within']);assert.deepEqual(missionsIn('Paradoxical',n).hit,[]);
});
test('closed by a finish: stuck at an objective, its issue closed, 3 players since',()=>{
 assert.match(judge('The Dark Beyond: stuck at the first objective',[bot(REPORT)],closed,[BEYOND]).close,/^Fixed: .*The Dark Beyond since the fix of 2026-12-23/);
});
test('not closed: what a finish does not prove, or not yet',()=>{
 const stuck='The Dark Beyond: stuck at the first objective',no=(title,messages=[bot(REPORT)],issue=closed,ms=[BEYOND])=>{const v=judge(title,messages,issue,ms);assert.ok(v===null||v.person,title);return v;};
 for(const t of ['a door stays shut','the game sometimes closes with a graphics error','crashes at the first objective','missing line and stuck enemies','black screen','the lasers stay on','the last door never opens, stuck at the objective','small differences from the original','wrong waypoint'])assert.ok(no('The Dark Beyond: '+t).person,t);
 assert.equal(no('Hunters Lounge Jukebox does not work'),null);
 assert.match(no(stuck,[bot('My game crashed at the first objective')]).person,/text/);
 assert.match(no(stuck,[bot(REPORT)],null).person,/no issue/);
 assert.match(no(stuck,[bot(REPORT)],{state:'open'}).person,/open/);
 assert.match(no(stuck,[bot(REPORT)],{...closed,state_reason:'not_planned'}).person,/open/);
 assert.match(no(stuck,[bot(REPORT),person('still stuck',Date.UTC(2026,11,28))]).person,/after the fix/);
 assert.match(no(stuck,[bot(REPORT)],closed,[m('The Dark Beyond',{proven:'2026-12-23'})]).person,/3 players/);
 assert.match(no(stuck,[bot(REPORT)],closed,[m('The Dark Beyond',{proven:null})]).person,/3 players/);
 assert.equal(no(stuck,[bot(REPORT)],closed,[m('The Dark Beyond',{finished:2,stopped:9})]),null);
 assert.match(no('The Dark Beyond and Paradox: stuck at the first objective',[bot(REPORT)],closed,[BEYOND,m('Paradox')]).person,/more than one/);
});

const state=()=>{const s=new Map();return {s,get:async k=>s.get(k)??null,set:async(k,v)=>{s.set(k,String(v));},release:async k=>{s.delete(k);},claimIfOlder:async(k,now,ms)=>{if(s.has(k)&&!(Number(s.get(k))<now-ms))return false;s.set(k,String(now));return true;}};};
const forum={id:'5',available_tags:[{id:'fx',name:'Fixed'},{id:'ni',name:'Needs info'}]},env={DISCORD_GUILD_ID:'123456789012345678',DISCORD_BOT_TOKEN:'t',DISCORD_AUTOMATION_DRY_RUN:'0',DISCORD_HYGIENE_DRY_RUN:'0'};
test('a post is told once, tagged, closed by the 3-day rule, and opened again for good when somebody writes',async()=>{
 const st=state(),calls=[];await st.set(PLAYED_KEY,JSON.stringify({at:NOW,missions:[BEYOND]}));
 const t={id:id(Date.UTC(2026,11,14)),name:'The Dark Beyond: stuck at the first objective',applied_tags:['ni','ig'],thread_metadata:{},last_message_id:'1'};
 const evidence=id(NOW,7),load=async(url,init)=>{calls.push([init.method,init.body&&JSON.parse(init.body)]);return Response.json(init.method==='GET'?[bot(REPORT)]:init.method==='POST'?{id:evidence}:{});};
 const run=(threads,now)=>answerPosts(env,{forum,threads,load,state:st,now,left:()=>30,getIssue:async()=>closed});
 assert.equal((await run([t],NOW)).get(t.id),'fixed');
 assert.deepEqual(calls.slice(1).map(c=>c[0]),['POST','PATCH']);assert.deepEqual(calls[2][1],{applied_tags:['ig','fx']});
 const after={...t,applied_tags:['ig','fx'],last_message_id:evidence};calls.length=0;
 assert.equal((await run([after],NOW+3e5)).size,0);assert.equal(calls.length,0);
 assert.equal(staleFixed(after,forum,NOW+4*864e5),true);
 await run([],NOW+4*864e5);// closed, so no longer among the open posts
 const wrote={...after,last_message_id:id(NOW+5*864e5)};
 assert.equal((await run([wrote],NOW+5*864e5)).get(t.id),'reopen');assert.deepEqual(calls.at(-1),['PATCH',{applied_tags:['ig']}]);
 calls.length=0;await st.set(PLAYED_KEY,JSON.stringify({at:NOW+9*864e5,missions:[BEYOND]}));
 await run([{...wrote,applied_tags:['ig']}],NOW+9*864e5);assert.equal(calls.length,0);
});
test('the alarm names mission and step, privately, once in three days; the list for a person once a day',async()=>{
 clearNamesCache();
 const st=state(),posts=[];await st.set(PLAYED_KEY,JSON.stringify({at:NOW,missions:[m('Paradox',{drop:{sha:'abc1234',before:90,after:20,step:{n:5,name:'pit_boss_phase',stopped:6}}}),BEYOND]}));
 await st.set(POSTS_KEY,JSON.stringify({77:{at:NOW,person:'its issue is still open'}}));
 const load=async(url,init={})=>{if(init.method==='POST'){posts.push([url,JSON.parse(init.body).content]);return Response.json({id:'1'});}
  return Response.json(url.endsWith('/channels')?[{id:'42',name:'moderation-log',type:0}]:url.includes('/issues')?[{number:918,title:'The Dark Beyond: missing line'},{number:5,title:'Paradox: x'}]:[]);};
 assert.deepEqual(await playedReport(env,{load,state:st,now:NOW}),{alarms:1,listed:2});
 assert.ok(posts.every(p=>p[0].includes('/channels/42/')));
 assert.match(posts[0][1],/Paradox.*abc1234.*20 %, before it 90 %.*step 5 `pit_boss_phase`/);assert.match(posts[1][1],/<#77>.*\n- #918/);
 assert.deepEqual(await playedReport(env,{load,state:st,now:NOW+6e5}),{alarms:0});
});
test('the fleet push stores the missions apart; two days without one and nothing is claimed',async()=>{
 const s=new Map(),DB={prepare:sql=>({bind:(...a)=>({first:async()=>s.has(a[0])?{value:s.get(a[0])}:null,run:async()=>{s.set(a[0],a[1]);return {meta:{changes:1}};}})})};
 const put=b=>writeFleet(new Request('https://x',{method:'PUT',body:JSON.stringify(b)}),{DB},NOW),st={get:async k=>s.get(k)??null};
 assert.deepEqual(await put({sets:[],missions:[BEYOND]}),{ok:true,sets:0});
 assert.deepEqual(await put({sets:[]}),{ok:true,sets:0});assert.equal((await readPlayed(st,NOW+864e5)).length,1);
 assert.deepEqual(await readPlayed(st,NOW+3*864e5),[]);assert.deepEqual(await put({sets:[],missions:[{}]}),{error:'bad_status'});
});
