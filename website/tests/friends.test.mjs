// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {testerFriends,friendsInteraction,friendsFeed,writePresence,playersOnline,rotation,pruneFriends} from '../worker/friends.mjs';
import {testerAccount} from '../worker/tester-account.mjs';
import {issueKey,SCOUT_ROLE_FALLBACK} from '../worker/tester-keys.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./friends-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
await DB.prepare('CREATE TABLE IF NOT EXISTS rate_limits (bucket TEXT PRIMARY KEY, count INTEGER NOT NULL)').run();
for(const m of ['0018_tester_keys.sql','0019_tester_key_role_check.sql','0020_tester_key_uses.sql','0022_tester_accounts.sql','0030_tester_links.sql','0037_quiet_identity.sql','0039_player_logins.sql','0031_friends.sql','0036_friend_asks.sql'])
 for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).replace(/^--.*$/gm,'').split(';').filter(v=>v.trim()))await DB.prepare(sql).run();

const T0=Date.parse('2026-12-20T12:00:00Z');
const env={DB,RELAY_URL:'wss://relay.example.invalid/relay/v1',TESTER_HOSTED_ENABLED:'1',DISCORD_BOT_TOKEN:'bot',DISCORD_GUILD_ID:'100000000000000001',DISCORD_SCOUT_ROLE_ID:SCOUT_ROLE_FALLBACK};
let n=0;const user=()=>'3333333333333'+String(++n).padStart(5,'0');
const scout=async()=>({status:200,ok:true,json:async()=>({roles:[SCOUT_ROLE_FALLBACK]})});
const logs=[];const realLog=console.log;console.log=(...a)=>{logs.push(a.join(' '));};
after(async()=>{console.log=realLog;await mf.dispose();});

const guardian=async(name)=>{
 const id=user(),{key}=await issueKey(env,id,T0);
 const r=await testerAccount(new Request('https://d1reimagined.com/api/tester/account',{method:'PUT',headers:{Authorization:'Bearer '+key,'Content-Type':'application/json'},body:JSON.stringify({name,start:'fresh'})}),env,{now:T0,load:scout});
 const body=await r.json();assert.equal(r.status,200);return {key,user:id,account:body.account};
};
const call=(g,path,{method='GET',body,now=T0,host='d1reimagined.com'}={})=>testerFriends(
 new Request(`https://${host}/api/friends${path}`,{method,headers:{Authorization:'Bearer '+g.key,...(body!==undefined?{'Content-Type':'application/json'}:{})},body:body===undefined?undefined:JSON.stringify(body)}),env,{now,load:scout}).then(async r=>({status:r.status,...(await r.json())}));
const ask=(g,action,name,o)=>call(g,'/'+action,{method:'POST',body:{name},...o});

const ana=await guardian('Ana_F'),bob=await guardian('Bob_F'),cy=await guardian('Cy_F');

test('no account yet: 404 no_account; preview host and wrong method are refused',async()=>{
 const {key}=await issueKey(env,user(),T0);
 assert.deepEqual(await call({key},''),{status:404,error:'no_account'});
 assert.equal((await call(ana,'',{host:'x.workers.dev'})).status,404);
 assert.equal((await call(ana,'/request')).status,405);
});

test('request, then accept: names match ignoring case; the other side sees it as incoming',async()=>{
 assert.deepEqual(await call(ana,''),{status:200,friends:[],incoming:[],outgoing:[]});
 assert.deepEqual(await ask(ana,'request','bOb_f'),{status:200,friends:[],incoming:[],outgoing:['Bob_F']});
 assert.deepEqual(await call(bob,''),{status:200,friends:[],incoming:['Ana_F'],outgoing:[]});
 assert.equal((await ask(ana,'accept','Bob_F')).status,404,'you cannot accept your own request');
 assert.deepEqual(await ask(bob,'accept','Ana_F'),{status:200,friends:[{name:'Ana_F',online:false}],incoming:[],outgoing:[]});
 assert.deepEqual((await call(ana,'')).friends,[{name:'Bob_F',online:false}]);
});

test('unknown name, yourself, bad body',async()=>{
 assert.deepEqual(await ask(ana,'request','Nobody_F'),{status:404,error:'No Guardian by that name'});
 assert.equal((await ask(ana,'request','ana_f')).status,400);
 assert.equal((await call(ana,'/request',{method:'POST',body:{name:'x',extra:1}})).status,400);
 assert.equal((await call(ana,'/request',{method:'POST',body:[1]})).status,400);
});

test('a request to someone who already asked you is an accept; decline and remove delete',async()=>{
 await ask(cy,'request','Ana_F');
 assert.deepEqual((await call(ana,'')).incoming,['Cy_F']);
 const r=await ask(ana,'request','Cy_F');
 assert.deepEqual(r.friends.map(f=>f.name),['Bob_F','Cy_F']);
 assert.deepEqual(await ask(ana,'remove','Cy_F').then(x=>x.friends.map(f=>f.name)),['Bob_F']);
 await ask(cy,'request','Ana_F');
 assert.deepEqual((await ask(ana,'decline','Cy_F')).incoming,[]);
 await ask(cy,'request','Ana_F');
 assert.deepEqual((await ask(cy,'remove','Ana_F')).outgoing,[],'remove also cancels my own request');
});

test('online comes from presence, and only while fresh',async()=>{
 assert.deepEqual(await writePresence(new Request('https://d1reimagined.com/x',{method:'PUT',body:JSON.stringify({accounts:[bob.account]})}),env,T0),{ok:true,online:1});
 assert.deepEqual((await call(ana,'',{now:T0+60000})).friends,[{name:'Bob_F',online:true}]);
 assert.deepEqual((await call(ana,'',{now:T0+200000})).friends,[{name:'Bob_F',online:false}]);
 assert.deepEqual(await (await playersOnline(env,T0+60000)).json(),{online:1,in_activity:null});
 assert.deepEqual(await writePresence(new Request('https://d1reimagined.com/x',{method:'PUT',body:'{"accounts":["nope"]}'}),env,T0),{error:'bad_list'});
});

test('the VPS feed lists accepted pairs by name; accounts that vanish take their links',async()=>{
 assert.deepEqual(await friendsFeed(env),{pairs:[['Ana_F','Bob_F']].map(p=>[ana.account<bob.account?p[0]:p[1],ana.account<bob.account?p[1]:p[0]])});
 await DB.prepare('DELETE FROM tester_accounts WHERE account=?').bind(bob.account).run();
 await pruneFriends(env);
 assert.deepEqual(await friendsFeed(env),{pairs:[]});
});

const slash=async(g,name,o={})=>(await friendsInteraction({member:{user:{id:g.user}},data:{options:[{name,options:Object.entries(o).map(([name,value])=>({name,value}))}]}},env,{now:T0})).data;

test('/friends does the same on the same list, and only who typed it sees it',async()=>{
 const [dee,eve]=[await guardian('Dee_F'),await guardian('Eve_F')];
 const asked=await slash(dee,'add',{name:'eve_f'});
 assert.match(asked.content,/^Asked\.[^]*\*\*You asked:\*\* Eve_F/);
 assert.deepEqual([asked.flags,asked.allowed_mentions],[64,{parse:[]}]);
 assert.deepEqual((await call(eve,'')).incoming,['Dee_F'],'the launcher shows it');
 assert.match((await slash(eve,'list')).content,/\*\*Asked you:\*\* Dee_F/);
 assert.match((await slash(dee,'accept',{name:'Eve_F'})).content,/No request from that Guardian\./,'not my own request');
 assert.match((await slash(eve,'accept',{name:'dee_f'})).content,/friends now[^]*\*\*Friends:\*\* Dee_F/);
 assert.match((await slash(dee,'remove',{name:'Eve_F'})).content,/^Removed\.[^]*no friends/);
 assert.deepEqual((await call(eve,'')).friends,[]);
 await ask(eve,'request','Dee_F');
 assert.match((await slash(dee,'add',{name:'Eve_F'})).content,/^You are friends now/);
 for(const o of [{},{member:eve.user,name:'Eve_F'}])assert.match((await slash(dee,'add',o)).content,/one of the two/);
 assert.match((await slash(dee,'add',{member:dee.user})).content,/That is you/);
 assert.match((await slash({user:user()},'list')).content,/doesn’t know which Guardian is yours/);
});

test('who is asked by Discord member stays unnamed until they accept, and the answer never tells whether they play',async()=>{
 const [fay,gil,hal,ivy]=[await guardian('Fay_F'),await guardian('Gil_F'),await guardian('Hal_F'),await guardian('Ivy_F')];
 await ask(fay,'request','Hal_F');await ask(hal,'accept','Fay_F');// a friend already
 await ask(ivy,'request','Fay_F');// has asked already
 const before=(await slash(fay,'list')).content,nobody=user(),added=[];
 for(const member of [gil.user,hal.user,ivy.user,nobody,gil.user]){
  const now=(await slash(fay,'add',{member})).content;
  added.push(now.split('\n')[0]);
  assert.ok(now.includes(`<@${member}>`)&&!now.includes('Gil_F'));
 }
 assert.equal(new Set(added).size,1,'one answer for everybody');
 const mine=await call(fay,'');
 assert.deepEqual([mine.friends.map(f=>f.name),mine.incoming],[['Hal_F'],['Ivy_F']],'nothing else has moved');
 assert.ok(mine.outgoing.length===4&&mine.outgoing.every(n=>/^-Discord-\d+$/.test(n)&&/^[A-Za-z0-9_-]{3,16}$/.test(n)),'what every launcher shows');
 assert.deepEqual([(await call(gil,'')).incoming,(await call(hal,'')).incoming],[['Fay_F'],[]]);

 // Declined: gone for who was asked, as before for who asked.
 await ask(gil,'decline','Fay_F');
 assert.deepEqual((await call(gil,'')).incoming,[]);
 assert.deepEqual((await call(fay,'')).outgoing,mine.outgoing);
 // Taken back in the launcher, only by who asked, and asked again.
 await ask(gil,'remove',mine.outgoing[0]);
 assert.equal((await call(fay,'')).outgoing.length,4);
 assert.deepEqual((await ask(fay,'remove',mine.outgoing[0])).outgoing,mine.outgoing.slice(1));
 await slash(fay,'add',{member:gil.user});
 assert.match((await slash(gil,'accept',{name:'Fay_F'})).content,/^You are friends now/);
 assert.deepEqual((await call(fay,'')).friends.map(f=>f.name),['Gil_F','Hal_F'],'now with the name');
 // Taken back in Discord: the friend behind a member is neither named nor touched.
 for(const member of [hal.user,ivy.user,nobody,gil.user])assert.match((await slash(fay,'remove',{member})).content,/^Removed\./);
 const end=await call(fay,'');
 assert.deepEqual([end.friends.map(f=>f.name),end.incoming,end.outgoing],[['Gil_F','Hal_F'],['Ivy_F'],[]]);
 assert.ok(!before.includes('Gil_F'));
});

test('rotation: this week\'s Tuesday 09:00 UTC reset, no invented items',async()=>{
 assert.deepEqual(await rotation(Date.parse('2026-12-20T12:00:00Z')).json(),{week_start:'2026-12-15T09:00:00.000Z',items:[]});
 assert.equal((await rotation(Date.parse('2026-12-15T08:00:00Z')).json()).week_start,'2026-12-08T09:00:00.000Z');
 assert.equal((await rotation(Date.parse('2026-12-15T09:00:00Z')).json()).week_start,'2026-12-15T09:00:00.000Z');
});

test('no key, name or hash is ever logged',()=>{
 assert.ok(logs.some(l=>l.includes('tester_friends')));
 assert.ok(!logs.some(l=>/d1t_|Ana_F|Bob_F|Cy_F/.test(l)));
});
