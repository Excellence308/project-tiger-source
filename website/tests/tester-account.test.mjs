// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {testerAccount,pruneTesterAccounts,newAccountId,nameProblem} from '../worker/tester-account.mjs';
import {issueKey,revokeKeys,keysFeed,pruneTesterKeys,SCOUT_ROLE_FALLBACK} from '../worker/tester-keys.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./tester-account-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
await DB.prepare('CREATE TABLE IF NOT EXISTS rate_limits (bucket TEXT PRIMARY KEY, count INTEGER NOT NULL)').run();
for(const m of ['0018_tester_keys.sql','0019_tester_key_role_check.sql','0020_tester_key_uses.sql','0022_tester_accounts.sql','0030_tester_links.sql','0037_quiet_identity.sql','0039_player_logins.sql'])
 for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).split(';').filter(v=>v.replace(/--.*$/gm,'').trim()))await DB.prepare(sql).run();

const T0=Date.parse('2026-12-10T12:00:00Z');
const env={DB,RELAY_URL:'wss://relay.example.invalid/relay/v1',TESTER_HOSTED_ENABLED:'1',DISCORD_BOT_TOKEN:'bot',DISCORD_GUILD_ID:'100000000000000001',DISCORD_SCOUT_ROLE_ID:SCOUT_ROLE_FALLBACK};
let n=0;const user=()=>'2222222222222'+String(++n).padStart(5,'0');
const scout=async()=>({status:200,ok:true,json:async()=>({roles:[SCOUT_ROLE_FALLBACK]})});
const call=(key,{method='GET',body,now=T0,e=env,host='d1reimagined.com',ip='203.0.113.9'}={})=>testerAccount(
 new Request(`https://${host}/api/tester/account`,{method,headers:{'CF-Connecting-IP':ip,...(key?{Authorization:'Bearer '+key}:{}),...(body!==undefined?{'Content-Type':'application/json'}:{})},body:body===undefined?undefined:typeof body==='string'?body:JSON.stringify(body)}),
 e,{now,load:scout});
const res=async r=>({status:r.status,cc:r.headers.get('cache-control'),...(await r.json())});
const logs=[];const realLog=console.log;console.log=(...a)=>{logs.push(a.join(' '));};
after(async()=>{console.log=realLog;await mf.dispose();});

test('no account yet: GET is 404 no_account (the launcher opens Guardian creation)',async()=>{
 const {key}=await issueKey(env,user(),T0);
 assert.deepEqual(await res(await call(key)),{status:404,cc:'no-store',error:'no_account'});
});

test('create, read back, rename: the id is minted once and kept; start stays',async()=>{
 const {key,tester}=await issueKey(env,user(),T0);
 const c=await res(await call(key,{method:'PUT',body:{name:'Ana_1',start:'geared'}}));
 assert.equal(c.status,200);assert.equal(c.name,'Ana_1');assert.equal(c.start,'geared');assert.match(c.account,/^a[0-9a-f]{12}$/);
 const g=await res(await call(key));
 assert.deepEqual([g.status,g.name,g.account,g.start],[200,'Ana_1',c.account,'geared']);
 const r=await res(await call(key,{method:'PUT',body:{name:'Ana-Two'}}));
 assert.deepEqual([r.status,r.name,r.account,r.start],[200,'Ana-Two',c.account,'geared'],'a rename keeps the id and the start');
 const same=await res(await call(key,{method:'PUT',body:{name:'ana-two'}}));
 assert.equal(same.status,200,'a tester may change the case of their own name');
 // a new key for the same person (same tester id) sees the same account
 const row=await DB.prepare('SELECT discord_user FROM tester_keys WHERE tester=?').bind(tester).first();
 const again=await issueKey(env,row.discord_user,T0+1000);
 assert.equal(again.tester,tester);
 assert.equal((await res(await call(again.key))).account,c.account);
 assert.ok(!logs.some(l=>/Ana/i.test(l)),'the name is never logged');
});

test('names: taken (case-insensitive) is 409; bad names, reserved names and bad starts are 400',async()=>{
 const a=await issueKey(env,user(),T0),b=await issueKey(env,user(),T0);
 assert.equal((await call(a.key,{method:'PUT',body:{name:'Saladin',start:'fresh'}})).status,200);
 assert.deepEqual(await res(await call(b.key,{method:'PUT',body:{name:'saladin',start:'fresh'}})),{status:409,cc:'no-store',message:'That name is taken.'});
 for(const name of ['ab','x'.repeat(17),'has space','émile','a"b',42,null])
  assert.equal((await call(b.key,{method:'PUT',body:{name,start:'fresh'}})).status,400,String(name));
 assert.equal((await res(await call(b.key,{method:'PUT',body:{name:'Admin',start:'fresh'}}))).message,'That name is reserved. Try another.');
 assert.equal((await call(b.key,{method:'PUT',body:{name:'Shaxx',start:'veteran'}})).status,400);
 assert.equal((await call(b.key,{method:'PUT',body:{name:'Shaxx'}})).status,400,'a new account needs a start');
 assert.equal((await call(b.key,{method:'PUT',body:{name:'Shaxx',start:'fresh',extra:1}})).status,400);
 assert.equal((await call(b.key,{method:'PUT',body:'not json'})).status,400);
 assert.equal((await call(b.key,{method:'PUT',body:'{"name":"'+'x'.repeat(2000)+'"}'})).status,400);
 assert.equal((await call(b.key,{method:'PUT',body:{name:'Shaxx',start:'fresh'}})).status,200);
 assert.equal((await res(await call(b.key,{method:'PUT',body:{name:'Shaxx',start:'geared'}}))).message,'Your start choice is already set.');
 assert.equal((await call(b.key,{method:'PUT',body:{name:'Shaxx',start:'fresh'}})).status,200,'repeating the same start is fine');
 assert.ok(nameProblem('Ok_Name-9')===null);
});

test('keys: missing or revoked is 401; paused is 503; other methods 405; preview hosts 404',async()=>{
 assert.equal((await call('')).status,401);
 assert.equal((await call('d1t_'+'0'.repeat(32))).status,401);
 const u=user(),{key}=await issueKey(env,u,T0);
 assert.equal((await call(key,{e:{...env,TESTER_HOSTED_ENABLED:'0'}})).status,503);
 assert.equal((await call(key,{e:{...env,RELAY_URL:''}})).status,404,'accounts do not need the relay address');
 assert.equal((await call(key,{method:'POST',body:{}})).status,405);
 assert.equal((await call(key,{host:'preview.d1reimagined.workers.dev'})).status,404);
 await revokeKeys(env,u,T0+1);
 assert.equal((await call(key)).status,401);
});

test('rate limit: 429 with Retry-After, counted apart from /api/tester/relay',async()=>{
 const {key}=await issueKey(env,user(),T0);
 let last;for(let i=0;i<61;i++)last=await call(key,{ip:'198.51.100.'+(i%200)});
 assert.equal(last.status,429);assert.ok(Number(last.headers.get('retry-after'))>0);
 const rows=(await DB.prepare("SELECT bucket FROM rate_limits WHERE bucket LIKE 'tac:%'").all()).results;
 assert.ok(rows.length>0&&rows.every(r=>!r.bucket.includes('198.51.100')),'IPs are hashed');
});

test('the relay key feed carries the account fields; accounts go when their tester has no key left',async()=>{
 const u=user(),{key,tester}=await issueKey(env,u,T0);
 const before=(await keysFeed(env)).keys.find(k=>k.tester===tester);
 assert.deepEqual(Object.keys(before).sort(),['key_sha256','tester']);
 const c=await res(await call(key,{method:'PUT',body:{name:'Eris_M',start:'fresh'}}));
 const e=(await keysFeed(env)).keys.find(k=>k.tester===tester);
 assert.deepEqual({account:e.account,name:e.name,start:e.start},{account:c.account,name:'Eris_M',start:'fresh'});
 await revokeKeys(env,u,T0);
 await pruneTesterKeys(env,T0+31*86400000);
 await pruneTesterAccounts(env);
 assert.equal(await DB.prepare('SELECT 1 FROM tester_accounts WHERE tester=?').bind(tester).first(),null);
});

test('account ids are a + 12 lowercase hex',()=>{
 assert.equal(newAccountId(new Uint8Array([0,1,2,0xab,0xcd,0xef])),'a000102abcdef');
 for(let i=0;i<20;i++)assert.match(newAccountId(),/^a[0-9a-f]{12}$/);
});

test('a name starts with a letter or digit',()=>{
 for(const bad of ['---','-ab','_ab'])assert.ok(nameProblem(bad),bad);
 for(const ok of ['Ana','a--','9_x','Ana-Two'])assert.equal(nameProblem(ok),null,ok);
});
