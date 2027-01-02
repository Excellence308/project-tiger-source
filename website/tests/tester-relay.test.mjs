// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {testerRelay,pruneRelayLimits} from '../worker/tester-relay.mjs';
import {issueKey,keysFeed,sha256,SCOUT_ROLE_FALLBACK} from '../worker/tester-keys.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./tester-relay-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
const migrations=['0018_tester_keys.sql','0019_tester_key_role_check.sql','0020_tester_key_uses.sql','0022_tester_accounts.sql','0030_tester_links.sql','0037_quiet_identity.sql','0039_player_logins.sql'];
await DB.prepare('CREATE TABLE IF NOT EXISTS rate_limits (bucket TEXT PRIMARY KEY, count INTEGER NOT NULL)').run();
for(const m of migrations)for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).split(';').filter(v=>v.replace(/--.*$/gm,'').trim()))await DB.prepare(sql).run();

const RELAY='wss://relay.example.invalid:8443/relay/v1',GUILD='100000000000000001',T0=Date.parse('2026-12-07T12:00:00Z'),MIN=60000;
const env={DB,RELAY_URL:RELAY,TESTER_HOSTED_ENABLED:'1',DISCORD_BOT_TOKEN:'bot',DISCORD_GUILD_ID:GUILD,DISCORD_SCOUT_ROLE_ID:SCOUT_ROLE_FALLBACK};
let n=0;const user=()=>'1111111111111'+String(++n).padStart(5,'0');
// Discord: members[user] = roles array, 'gone' (404), 'down' (throws) or 'error' (500).
function discord(members){
 const calls=[];
 const load=async(url,init={})=>{
  calls.push(String(url));assert.equal(init.headers?.Authorization,'Bot bot');
  const id=String(url).split('/members/')[1],m=members[id];
  if(m==='down')throw new Error('unreachable');
  if(m==='error')return new Response('{}',{status:500});
  if(m==='no-guild')return new Response('{"message":"Unknown Guild","code":10004}',{status:404});
  if(m==='bad404')return new Response('<html>not found</html>',{status:404});
  if(m==='no-user')return new Response('{"message":"Unknown User","code":10013}',{status:404});
  if(m==='gone'||m===undefined)return new Response('{"code":10007}',{status:404});
  return Response.json({user:{id},roles:m});
 };
 return {load,calls};
}
const ask=(key,{d=discord({}),now=T0,ip='203.0.113.7',host='d1reimagined.com',method='GET',e=env,auth}={})=>testerRelay(
 new Request(`https://${host}/api/tester/relay`,{method,headers:{'User-Agent':'D1Reimagined/0.1.6','CF-Connecting-IP':ip,...(auth!==undefined?{Authorization:auth}:key?{Authorization:'Bearer '+key}:{})}}),e,{now,load:d.load});
const body=async r=>({status:r.status,cc:r.headers.get('cache-control'),ct:r.headers.get('content-type'),...(await r.json())});
const logs=[];const realLog=console.log;console.log=(...a)=>{logs.push(a.join(' '));};
after(async()=>{console.log=realLog;await mf.dispose();});

test('an active Scout key gets the relay address; the role is cached for 5 minutes',async()=>{
 const u=user(),{key}=await issueKey(env,u,T0),d=discord({[u]:[SCOUT_ROLE_FALLBACK]});
 const r=await body(await ask(key,{d}));
 assert.deepEqual([r.status,r.relay_url,r.cc,r.ct],[200,RELAY,'no-store','application/json; charset=utf-8']);
 assert.equal(d.calls.length,0,'a key issued just now has a fresh role check');
 const tester=(await DB.prepare('SELECT tester FROM tester_keys WHERE key_sha256=?').bind(await sha256(key)).first()).tester;
 assert.equal(r.tester,tester,'the address answer carries the tester id');assert.ok(!JSON.stringify(r).includes(u),'never the Discord user');
 assert.ok((await DB.prepare('SELECT count(*) n FROM tester_key_uses WHERE tester=?').bind(tester).first()).n>=1,'each accepted Play is logged by tester id and time');
 assert.equal((await ask(key,{d,now:T0+4*MIN})).status,200);assert.equal(d.calls.length,0);
 assert.equal((await ask(key,{d,now:T0+6*MIN})).status,200);assert.equal(d.calls.length,1,'checked live after 5 minutes');
 assert.equal((await ask(key,{d,now:T0+8*MIN})).status,200);assert.equal(d.calls.length,1,'and cached again');
});

test('missing, malformed, unknown and revoked keys are 401 key_invalid',async()=>{
 const u=user(),d=discord({[u]:[SCOUT_ROLE_FALLBACK]});
 const first=(await issueKey(env,u,T0)).key,second=(await issueKey(env,u,T0+MIN)).key;
 for(const [k,auth] of [[null,undefined],[null,'Basic abc'],['d1t_short'],['d1t_'+'0'.repeat(32)]]){
  const r=await body(await ask(k,{d,auth,ip:'198.51.100.'+(++n%200)}));
  assert.equal(r.status,401);assert.equal(r.error,'key_invalid');assert.ok(r.message.length<=200);assert.ok(!r.relay_url&&!JSON.stringify(r).includes('relay.example'));
 }
 for(const k of [first,second])assert.equal((await ask(k,{d})).status,200,'two PCs, both signed in');
 await DB.prepare('UPDATE tester_keys SET revoked_at=? WHERE discord_user=?').bind(new Date(T0).toISOString(),u).run();
 assert.equal((await body(await ask(second,{d}))).error,'key_invalid','revoked by staff');
});

test('banned, or gone and the bot may not read the bans: 403 role_missing, and every key of that person is revoked for the VPS',async()=>{
 for(const state of ['gone','no-user']){
  const u=user(),{key}=await issueKey(env,u,T0);
  const d=discord({[u]:state}),r=await body(await ask(key,{d,now:T0+10*MIN}));
  assert.equal(r.status,403);assert.equal(r.error,'role_missing');assert.ok(r.message.length<=200);
  assert.ok(!(await keysFeed(env)).keys.some(k=>k.tester===undefined));
  const h=await sha256(key);assert.ok(!(await keysFeed(env)).keys.some(k=>k.key_sha256===h),'gone from the feed the VPS pulls');
  assert.equal((await body(await ask(key,{d,now:T0+11*MIN}))).error,'key_invalid','afterwards the key is simply invalid');
 }
});

test('left the server but not banned: plays on',async()=>{
 const u=user(),{key}=await issueKey(env,u,T0),d=discord({[u]:'gone'});
 const load=async(url,init)=>String(url).includes('/bans/')?new Response('{"message":"Unknown Ban","code":10026}',{status:404}):d.load(url,init);
 assert.equal((await ask(key,{d:{load},now:T0+10*MIN})).status,200);
 const gone=async(url,init)=>String(url).includes('/bans/')?Response.json({user:{id:u}}):d.load(url,init);
 assert.equal((await ask(key,{d:{load:gone},now:T0+20*MIN})).status,403,'banned');
});

test('Discord down: a role confirmed in the last 24 hours is accepted, an older one gets 503 paused with a message',async()=>{
 for(const state of ['down','error','no-guild','bad404']){
  const u=user(),{key}=await issueKey(env,u,T0),d=discord({[u]:state});
  assert.equal((await ask(key,{d,now:T0+23*60*MIN})).status,200,state+': within 24 h');
  const r=await body(await ask(key,{d,now:T0+25*60*MIN}));
  assert.equal(r.status,503);assert.equal(r.error,'paused');assert.match(r.message,/try again/i);
  const h=await sha256(key);assert.ok((await keysFeed(env)).keys.some(k=>k.key_sha256===h),'an unknown role never revokes');
 }
});

test('lab keys (no Discord member) skip the role check',async()=>{
 const key='d1t_'+'7'.repeat(32);
 await DB.prepare('INSERT INTO tester_keys(key_sha256,tester,discord_user,issued_at) VALUES(?,?,?,?)').bind(await sha256(key),'tlab00001','lab-hosted-test',new Date(T0).toISOString()).run();
 const d=discord({});assert.equal((await ask(key,{d,now:T0+48*60*MIN})).status,200);assert.equal(d.calls.length,0);
});

test('paused: TESTER_HOSTED_ENABLED not "1", or no RELAY_URL secret',async()=>{
 const u=user(),{key}=await issueKey(env,u,T0);
 for(const e of [{...env,TESTER_HOSTED_ENABLED:'0'},{...env,RELAY_URL:undefined}]){
  const r=await body(await ask(key,{e}));assert.equal(r.status,503);assert.equal(r.error,'paused');assert.ok(r.message);assert.ok(!r.relay_url);
 }
});

test('30 an hour per key, 120 an hour per IP, then 429 with Retry-After; the next hour works again',async()=>{
 const u=user(),{key}=await issueKey(env,u,T0),d=discord({[u]:[SCOUT_ROLE_FALLBACK]});
 for(let i=0;i<30;i++)assert.equal((await ask(key,{d,ip:'192.0.2.'+i})).status,200);
 const r=await ask(key,{d,ip:'192.0.2.99'});assert.equal(r.status,429);assert.equal((await r.json()).error,'rate_limited');
 const wait=Number(r.headers.get('retry-after'));assert.ok(wait>0&&wait<=3600);
 assert.equal((await ask(key,{d,now:T0+3600000})).status,200,'next hour');
 for(let i=0;i<120;i++)await ask('d1t_'+String(i).padStart(32,'0'),{ip:'192.0.2.250',now:T0+3600000});
 assert.equal((await ask(key,{d,ip:'192.0.2.250',now:T0+3600000+1})).status,429,'guessing from one address stops at 120');
 const before=(await DB.prepare("SELECT COUNT(*) AS n FROM rate_limits WHERE bucket LIKE 'trl:%'").first()).n;assert.ok(before>0);
 assert.ok(!(await DB.prepare('SELECT bucket FROM rate_limits').all()).results.some(r=>r.bucket.includes('192.0.2')),'IP addresses are hashed');
 await pruneRelayLimits(env,T0+100*3600000);assert.equal((await DB.prepare("SELECT COUNT(*) AS n FROM rate_limits WHERE bucket LIKE 'trl:%'").first()).n,0);
});

test('preview hosts and other methods get nothing',async()=>{
 const u=user(),{key}=await issueKey(env,u,T0);
 assert.equal((await ask(key,{host:'tester-relay-d1reimagined.example-0000.workers.dev'})).status,404);
 assert.equal((await ask(key,{method:'POST'})).status,405);
});

test('no key, key hash, relay address, IP or Discord id is ever logged',async()=>{
 const u=user(),{key}=await issueKey(env,u,T0);
 logs.length=0;
 await ask(key,{d:discord({[u]:[SCOUT_ROLE_FALLBACK]}),now:T0+10*MIN,ip:'203.0.113.200'});
 await ask(key,{d:discord({[u]:'gone'}),now:T0+20*MIN,ip:'203.0.113.200'});
 const text=logs.join('\n'),h=await sha256(key);
 assert.ok(logs.length>=2);
 for(const secret of [key,h,h.slice(0,24),RELAY,'relay.example','203.0.113.200',u])assert.ok(!text.includes(secret),'logged: '+secret.slice(0,12));
});
