// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {testerLink,pruneTesterLinks} from '../worker/tester-link.mjs';
import {sha256,testerNew,SCOUT_ROLE_FALLBACK} from '../worker/tester-keys.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./tester-link-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
await DB.prepare('CREATE TABLE IF NOT EXISTS rate_limits (bucket TEXT PRIMARY KEY, count INTEGER NOT NULL)').run();
for(const m of ['0018_tester_keys.sql','0019_tester_key_role_check.sql','0020_tester_key_uses.sql','0022_tester_accounts.sql','0030_tester_links.sql','0037_quiet_identity.sql'])
 for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).split(';').filter(v=>v.replace(/--.*$/gm,'').trim()))await DB.prepare(sql).run();

const ORIGIN='https://d1reimagined.com',T0=Date.parse('2026-12-18T12:00:00Z');
const env={DB,TESTER_HOSTED_ENABLED:'1',DISCORD_BOT_TOKEN:'bot',DISCORD_GUILD_ID:'100000000000000001',DISCORD_SCOUT_ROLE_ID:SCOUT_ROLE_FALLBACK,DISCORD_CLIENT_ID:'555',DISCORD_CLIENT_SECRET:'shh'};
let n=0;const ip=()=>'198.51.100.'+(++n%250);
// Discord: the OAuth code "good<user>" signs in as that user; members[user] = roles, or 'gone'.
const discord=(members={})=>async(url,init={})=>{
 url=String(url);
 if(url.endsWith('/oauth2/token')){const c=init.body.get('code');assert.equal(init.body.get('client_secret'),'shh');return c.startsWith('good')?Response.json({access_token:'at'+c.slice(4)}):new Response('{}',{status:400});}
 if(url.endsWith('/users/@me'))return Response.json({id:init.headers.Authorization.slice(9)});
 const id=url.split('/members/')[1],m=members[id];
 return m==='gone'||!m?new Response('{"code":10007}',{status:404}):Response.json({roles:m});
};
const call=(path,{method='GET',now=T0,load=discord(),headers={},body,e=env}={})=>testerLink(new Request(ORIGIN+path,{method,headers:{'CF-Connecting-IP':ip(),...headers},body,redirect:'manual'}),e,{now,load});
const js=async r=>{const b=await r.json();return {...b,state:b.status,status:r.status};};
const startLink=async(now=T0)=>js(await call('/api/tester/link',{method:'POST',now}));
const pollOnce=(p,now=T0)=>call('/api/tester/link/poll',{headers:{Authorization:'Bearer '+p},now}).then(js);
const webOf=link=>new URL(link).searchParams.get('c');
const form=(web,confirm,choice)=>{const f=new FormData();f.set('state',web);f.set('confirm',confirm);f.set('choice',choice);return f;};
const confirmOf=html=>html.match(/name="confirm" value="([^"]+)"/)?.[1];
after(()=>mf.dispose());

async function signIn(user,roles=[SCOUT_ROLE_FALLBACK],now=T0){
 const s=await startLink(now),web=webOf(s.link);
 const html=await (await call(`/api/tester/link/callback?code=good${user}&state=${web}`,{now,load:discord({[user]:roles})})).text();
 return {s,web,html,confirm:confirmOf(html)};
}

test('start gives a code, a link on our site and a poll token; the poll is pending until the tester agrees',async()=>{
 const s=await startLink();
 assert.equal(s.status,200);assert.match(s.code,/^[0-9A-HJKMNP-TV-Z]{4}-[0-9A-HJKMNP-TV-Z]{4}$/);
 assert.ok(s.link.startsWith(ORIGIN+'/api/tester/link/open?c=')&&s.link.length<=300);
 assert.match(s.poll,/^[A-Za-z0-9_-]{43}$/);assert.deepEqual([s.interval,s.expires_in],[3,600]);
 const p=await pollOnce(s.poll);assert.deepEqual([p.status,p.state],[202,"pending"]);
 const row=await DB.prepare('SELECT * FROM tester_links WHERE poll_sha256=?').bind(await sha256(s.poll)).first();
 assert.ok(row&&!JSON.stringify(row).includes(s.poll)&&!JSON.stringify(row).includes(webOf(s.link)),'only hashes are stored');
});

test('open sends the browser to Discord with our callback and the link as state',async()=>{
 const s=await startLink(),r=await call('/api/tester/link/open?c='+webOf(s.link));
 assert.equal(r.status,302);const to=new URL(r.headers.get('location'));
 assert.equal(to.origin+to.pathname,'https://discord.com/oauth2/authorize');
 assert.deepEqual([to.searchParams.get('scope'),to.searchParams.get('state'),to.searchParams.get('redirect_uri')],['identify',webOf(s.link),ORIGIN+'/api/tester/link/callback']);
 assert.equal((await call('/api/tester/link/open?c=nonsense')).status,410);
});

test('a Scout who agrees gets a key at the next poll, once; the page shows the launcher code',async()=>{
 const u='111111111111111101',{s,web,html,confirm}=await signIn(u);
 assert.ok(html.includes(s.code)&&confirm,'the page shows the code and asks');
 assert.equal((await pollOnce(s.poll)).status,202,'not before the tester agrees');
 const ok=await call('/api/tester/link/confirm',{method:'POST',headers:{Origin:ORIGIN},body:form(web,confirm,'give')});
 assert.equal(ok.status,200);
 const k=await pollOnce(s.poll);assert.equal(k.status,200);assert.match(k.key,/^d1t_[0-9A-HJKMNP-TV-Z]{32}$/);
 assert.ok(await DB.prepare('SELECT 1 FROM tester_keys WHERE key_sha256=? AND discord_user=? AND revoked_at IS NULL').bind(await sha256(k.key),u).first());
 assert.equal((await pollOnce(s.poll)).status,410,'given once');
});

test('the confirm form refuses another site, a wrong confirm token and a second answer',async()=>{
 const {s,web,confirm}=await signIn('111111111111111102');
 assert.equal((await call('/api/tester/link/confirm',{method:'POST',headers:{Origin:'https://evil.example'},body:form(web,confirm,'give')})).status,403);
 assert.equal((await call('/api/tester/link/confirm',{method:'POST',headers:{Origin:ORIGIN},body:form(web,'x'.repeat(22),'give')})).status,410);
 assert.equal((await pollOnce(s.poll)).status,202);
 assert.equal((await call('/api/tester/link/confirm',{method:'POST',headers:{Origin:ORIGIN},body:form(web,confirm,'no')})).status,200);
 assert.equal((await call('/api/tester/link/confirm',{method:'POST',headers:{Origin:ORIGIN},body:form(web,confirm,'give')})).status,410,'one answer');
 const r=await pollOnce(s.poll);assert.deepEqual([r.status,r.error],[403,'declined']);
});

test('a member with no role is offered a key',async()=>{
 const {confirm}=await signIn('111111111111111103',['999']);
 assert.ok(confirm);
});

test('expired after 10 minutes; a cancelled Discord sign-in changes nothing; paused when switched off',async()=>{
 const s=await startLink();
 assert.equal((await pollOnce(s.poll,T0+601000)).status,410);
 const t=await startLink();
 assert.equal((await call(`/api/tester/link/callback?error=access_denied&state=${webOf(t.link)}`)).status,400);
 assert.equal((await pollOnce(t.poll)).status,202);
 assert.equal((await pollOnce('A'.repeat(43))).status,410);
 const off={...env,DISCORD_CLIENT_SECRET:''};
 assert.equal((await js(await call('/api/tester/link',{method:'POST',e:off}))).error,'paused');
});

test('the quiet identity becomes the account’s own; an account with a Guardian keeps that one and the quiet one stays stored',async()=>{
 const now=T0+2*86400000,E={...env,TESTER_NEW_PER_DAY:'500',TESTER_KEYS_TOKEN:'x'};
 const fresh=async()=>(await testerNew(new Request(ORIGIN+'/api/tester/new',{method:'POST',headers:{'CF-Connecting-IP':ip()}}),E,{now})).json();
 const guardian=(tester,name)=>DB.prepare('INSERT INTO tester_accounts(tester,account,name,name_lc,start,created_at,updated_at) VALUES(?,?,?,?,?,?,?)').bind(tester,'a'+name.padStart(12,'0'),name,name,'fresh','x','x').run();
 const link=async(key,u)=>{
  const s=await js(await call('/api/tester/link',{method:'POST',now,headers:{Authorization:'Bearer '+key}})),web=webOf(s.link);
  const confirm=confirmOf(await (await call(`/api/tester/link/callback?code=good${u}&state=${web}`,{now,load:discord({[u]:[]})})).text());
  await call('/api/tester/link/confirm',{method:'POST',headers:{Origin:ORIGIN},body:form(web,confirm,'give'),now});
  return (await pollOnce(s.poll,now)).key;
 };
 const of=async key=>DB.prepare('SELECT tester,discord_user,revoked_at FROM tester_keys WHERE key_sha256=?').bind(await sha256(key)).first();
 const u='111111111111111120',one=await fresh(),two=await fresh();await guardian(one.tester,'aaa');await guardian(two.tester,'bbb');
 const k1=await link(one.key,u);
 assert.deepEqual(await of(k1),{tester:one.tester,discord_user:u,revoked_at:null});assert.deepEqual(await of(one.key),{tester:one.tester,discord_user:u,revoked_at:null});
 const k2=await link(two.key,u);
 assert.equal((await of(k2)).tester,one.tester,'the account’s own Guardian on the second PC');
 assert.deepEqual(await of(two.key),{tester:two.tester,discord_user:'quiet:'+two.tester,revoked_at:null});
 assert.ok(await DB.prepare('SELECT 1 FROM tester_accounts WHERE tester=?').bind(two.tester).first());
 // An account that never made a Guardian takes the quiet one; somebody else’s signed-in key links nothing.
 const v='111111111111111121',old=await link('d1t_'+'0'.repeat(32),v),three=await fresh();await guardian(three.tester,'ccc');
 const k3=await link(three.key,v);assert.equal((await of(k3)).tester,three.tester);assert.equal((await of(old)).tester,three.tester);
 const w='111111111111111122',k4=await link(k1,w);assert.notEqual((await of(k4)).tester,one.tester);assert.equal((await of(k1)).discord_user,u);
});

test('the daily cron drops rows older than an hour',async()=>{
 const s=await startLink(T0-2*3600000);await pruneTesterLinks(env,T0);
 assert.equal(await DB.prepare('SELECT 1 FROM tester_links WHERE poll_sha256=?').bind(await sha256(s.poll)).first(),null);
});
