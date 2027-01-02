// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {testerKeyInteraction,testerNew,issueKey,keysFeed,pruneTesterKeys,sha256,SCOUT_ROLE_FALLBACK} from '../worker/tester-keys.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./tester-keys-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
await DB.prepare('CREATE TABLE IF NOT EXISTS rate_limits (bucket TEXT PRIMARY KEY, count INTEGER NOT NULL)').run();
for(const m of ['0018_tester_keys.sql','0019_tester_key_role_check.sql','0020_tester_key_uses.sql','0022_tester_accounts.sql','0030_tester_links.sql','0037_quiet_identity.sql','0039_player_logins.sql'])for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).split(';').filter(v=>v.replace(/--.*$/gm,'').trim()))await DB.prepare(sql).run();
const HOME='100000000000000001',env={DB,DISCORD_GUILD_ID:HOME,TESTER_HOSTED_ENABLED:'1',TESTER_NEW_PER_DAY:'500',TESTER_KEYS_TOKEN:'feed'};
const ALICE='111111111111111111',BOB='222222222222222222',T0=Date.parse('2026-12-07T12:00:00Z');
const ask=(user,{roles=[SCOUT_ROLE_FALLBACK],name='tester-key',permissions='0',options}={},now=T0)=>testerKeyInteraction({guild_id:HOME,member:{user:{id:user},roles,permissions},data:{name,options}},env,{now});
const add=async(user,now=T0)=>(await issueKey(env,user,now)).key;
let day=0;const nextDay=()=>T0+(++day)*86400000;
const fresh=(ip,now,e=env,method='POST',host='d1reimagined.com')=>testerNew(new Request(`https://${host}/api/tester/new`,{method,headers:{'CF-Connecting-IP':ip}}),e,{now});
const logs=[];const realLog=console.log;console.log=(...a)=>{logs.push(a.join(' '));};
after(()=>{console.log=realLog;});

test('the launcher gets an identity of its own: full tester, no Discord account, only hashes stored',async()=>{
 const r=await fresh('203.0.113.9',nextDay());assert.equal(r.status,200);assert.equal(r.headers.get('cache-control'),'no-store');
 const {key,tester}=await r.json();assert.match(key,/^d1t_[0-9A-HJKMNP-TV-Z]{32}$/);assert.match(tester,/^t[0-9a-hjkmnp-tv-z]{8}$/);
 assert.deepEqual((await keysFeed(env)).keys,[{key_sha256:await sha256(key),tester}],'no tier: the relay reads that as all three kinds of server');
 const all=JSON.stringify((await DB.prepare('SELECT * FROM tester_keys').all()).results)+JSON.stringify((await DB.prepare('SELECT * FROM rate_limits').all()).results);
 assert.ok(!all.includes(key)&&!all.includes('203.0.113.9'),'neither the key nor the address is stored');
 assert.ok(!logs.some(l=>l.includes(key)||l.includes(tester)||l.includes('203.0.113')),'nor logged');
 assert.equal((await fresh('203.0.113.9',T0,env,'GET')).status,405);assert.equal((await fresh('203.0.113.9',T0,env,'POST','preview.example.workers.dev')).status,404);
 await DB.prepare('DELETE FROM tester_keys').run();
});

test('new identities: five an hour from one address, a cap a day, and one setting that switches them off',async()=>{
 const now=nextDay();
 for(let i=0;i<5;i++)assert.equal((await fresh('203.0.113.10',now)).status,200);
 const r=await fresh('203.0.113.10',now);assert.equal(r.status,429);assert.ok(Number(r.headers.get('retry-after'))>0);assert.ok((await r.json()).message);
 assert.equal((await fresh('203.0.113.10',now+3600000)).status,200,'the next hour');
 const later=nextDay(),three={...env,TESTER_NEW_PER_DAY:'3'};
 for(let i=0;i<3;i++)assert.equal((await fresh('203.0.113.2'+i,later,three)).status,200);
 assert.equal((await fresh('203.0.113.24',later+5*3600000,three)).status,429,'the cap holds all day');
 for(const e of [{...env,TESTER_NEW_PER_DAY:'0'},{...env,TESTER_NEW_PER_DAY:undefined},{...env,TESTER_HOSTED_ENABLED:'0'}])
  assert.equal((await (await fresh('203.0.113.30',later,e)).json()).error,'paused');
 await DB.prepare('DELETE FROM tester_keys').run();
});

test('a player switched off by staff cannot simply start again from the same address for 30 days',async()=>{
 const now=nextDay(),{tester}=await (await fresh('203.0.113.40',now)).json();
 const off=await ask(ALICE,{name:'revoke-tester-key',permissions:'32',options:[{name:'tester',value:tester}]},now);
 assert.match(off.data.content,/^Signed `t\w{8}` out on 1 PC\./);assert.equal((await keysFeed(env)).keys.length,0);
 assert.equal((await (await fresh('203.0.113.40',now+1000)).json()).error,'refused');
 assert.equal((await fresh('203.0.113.41',now+1000)).status,200,'others are not touched');
 await pruneTesterKeys(env,now+31*86400000);assert.equal((await fresh('203.0.113.40',now+31*86400000)).status,200);
 assert.equal((await DB.prepare('SELECT seen_from FROM tester_keys WHERE issued_at<?').bind(new Date(now+86400000).toISOString()).first()).seen_from,null,'the address hash of who did not play for 30 days is gone');
 await DB.prepare('DELETE FROM tester_keys').run();day+=31;
});

test('a sign-in on a second PC leaves the first one signed in; three a day is the limit',async()=>{
 const a=await issueKey(env,ALICE,T0),b=await issueKey(env,ALICE,T0+60000);
 assert.equal(a.tester,b.tester);assert.equal((await keysFeed(env)).keys.length,2);
 await add(ALICE,T0+120000);assert.ok((await issueKey(env,ALICE,T0+180000)).limited);
 assert.ok(await add(ALICE,T0+86400000+1000),'a day later it works again');
});

test('staff sign a player out on every PC; outside our server nothing happens',async()=>{
 await add(BOB);
 const elsewhere={guild_id:'100000000000000002',member:{user:{id:BOB},roles:[SCOUT_ROLE_FALLBACK],permissions:'32'}};
 for(const name of ['tester-key','tester-info','revoke-tester-key'])
  assert.match((await testerKeyInteraction({...elsewhere,data:{name,options:[{name:'user',value:ALICE}]}},env)).data.content,/^Use this in the Project Tiger server/,name+' in another server');
 const before=(await keysFeed(env)).keys.length;
 const denied=await ask(ALICE,{name:'revoke-tester-key',options:[{name:'user',value:BOB}]});
 assert.ok(denied.data.content.includes('Only staff'));
 const done=await ask(ALICE,{name:'revoke-tester-key',permissions:String(32|8),options:[{name:'user',value:BOB}]});
 assert.ok(done.data.content.includes('out on 1 PC'));assert.deepEqual(done.data.allowed_mentions,{parse:[]});
 assert.equal((await keysFeed(env)).keys.length,before-1,'they leave the feed at once');
 assert.ok((await ask(ALICE,{name:'revoke-tester-key',permissions:'32',options:[{name:'user',value:BOB}]})).data.content.includes('not signed in anywhere'));
 assert.ok((await ask(ALICE,{name:'revoke-tester-key',permissions:'32'})).data.content.includes('give a tester id'));
});

test('staff /tester-info: tester id <-> member, server-side permission check, only the caller sees it',async()=>{
 const CAROL='333333333333333333';
 await add(CAROL);
 const t=(await DB.prepare('SELECT tester FROM tester_keys WHERE discord_user=?').bind(CAROL).first()).tester;
 const denied=await ask(BOB,{name:'tester-info',options:[{name:'tester',value:t}]});
 assert.equal(denied.data.content,'Only staff can look up testers.');
 const byId=await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'tester',value:t.toUpperCase()}]});
 assert.match(byId.data.content,new RegExp(`Tester id \`${t}\` belongs to <@${CAROL}>`));assert.match(byId.data.content,/\*\*active\*\*/);
 assert.equal(byId.data.flags,64);assert.deepEqual(byId.data.allowed_mentions,{parse:[]});
 const byUser=await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'user',value:CAROL}]});
 assert.match(byUser.data.content,new RegExp(t));
 assert.match((await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'tester',value:'x; drop'}]})).data.content,/not a tester id/);
 assert.match((await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'tester',value:'tzzzzzzzz'}]})).data.content,/Nobody has tester id/);
 assert.match((await ask(BOB,{name:'tester-info',permissions:'32'})).data.content,/Give a tester id/);
 await DB.prepare('INSERT INTO tester_key_uses(tester,at) VALUES(?,?)').bind(t,'2026-12-07T19:59:49.223Z').run();
 const at=await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'at',value:'2026-12-07 20:00'}]});
 assert.match(at.data.content,new RegExp(`19:59:49: \`${t}\` <@${CAROL}>`));assert.equal(at.data.flags,64);
 assert.match((await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'at',value:'2026-12-07 21:00'}]})).data.content,/Nobody pressed Play/);
 assert.match((await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'at',value:'yesterday'}]})).data.content,/Give the time/);
 assert.match((await ask(BOB,{name:'tester-info',permissions:'32',options:[{name:'tester',value:t}]})).data.content,/Last Play presses \(UTC\): 2026-12-07 19:59/);
 assert.equal((await ask(ALICE,{name:'tester-info',options:[{name:'at',value:'2026-12-07 20:00'}]})).data.content,'Only staff can look up testers.');
 await DB.prepare('DELETE FROM tester_key_uses').run();
 await DB.prepare('DELETE FROM tester_keys WHERE discord_user=?').bind(CAROL).run();
});

test('/tester-key gives a launcher that still asks for a key one of its own, only to who asked, three a day',async()=>{
 const at=nextDay(),carol='300000000000000003',get=()=>ask(carol,{},at),before=(await keysFeed(env)).keys.length;
 const r=await get(),key=r.data.content.match(/d1t_[0-9A-HJKMNP-TV-Z]{32}/)?.[0];
 assert.ok(key&&r.data.content.includes('you need no key'));assert.equal(r.data.flags,64);
 const keys=(await keysFeed(env)).keys;assert.equal(keys.length,before+1);
 const hash=await sha256(key);assert.ok(keys.some(k=>k.key_sha256===hash));
 await get();await get();assert.ok((await get()).data.content.includes('3 keys in the last 24 hours'));
});

test('revoked keys are deleted 30 days after revocation',async()=>{
 await pruneTesterKeys(env,T0);const count=async()=>(await DB.prepare('SELECT COUNT(*) AS n FROM tester_keys WHERE revoked_at IS NOT NULL').first()).n;
 const n=await count();assert.ok(n>0);
 await pruneTesterKeys(env,T0+10*86400000);assert.equal(await count(),n,'not yet');
 await pruneTesterKeys(env,T0+40*86400000);assert.equal(await count(),0);
 assert.ok((await keysFeed(env)).keys.length>0,'active keys stay');
 await mf.dispose();
});
