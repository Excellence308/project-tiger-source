// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Project Tiger accounts as the launcher uses them: /api/account.
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile,readdir} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import worker from '../worker/index.mjs';
import {testerAccount,pruneTesterAccounts} from '../worker/tester-account.mjs';
import {testerNew,testerKeyInteraction,issueKey,revokeKeys,keysFeed,pruneTesterKeys,sha256} from '../worker/tester-keys.mjs';
import {accountApi,loginNameProblem,passwordProblem,resetPassword,signOutEverywhere,deleteLogin} from '../worker/player-accounts.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./player-accounts-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
for(const m of (await readdir(new URL('../migrations/',import.meta.url))).sort())
 for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).split(';').filter(v=>v.replace(/--.*$/gm,'').trim()))await DB.prepare(sql).run();
const GUILD='100000000000000001',T0=Date.parse('2027-01-10T12:00:00Z'),DAY=86400000,PASSWORD='a long pass phrase',ORIGIN='https://d1reimagined.com';
const env={DB,TESTER_HOSTED_ENABLED:'1',TESTER_NEW_PER_DAY:'5000',TESTER_KEYS_TOKEN:'feed',ACCOUNT_PEPPER:'p'.repeat(64),DISCORD_GUILD_ID:GUILD,DISCORD_BOT_TOKEN:'bot'};
const logged=[],realLog=console.log;console.log=line=>logged.push(String(line));
after(async()=>{console.log=realLog;await mf.dispose();});
const member=async()=>Response.json({roles:[]});

let n=0;const ip=()=>`203.0.113.${++n%250}`;
const api=async(op,{key,body,from=ip(),now=T0,e=env,headers={},method=op?'POST':'GET',host='d1reimagined.com'}={})=>{
 const r=await accountApi(new Request(`https://${host}/api/account${op&&'/'+op}`,{method,headers:{'CF-Connecting-IP':from,...(key?{Authorization:'Bearer '+key}:{}),...headers},body:body&&JSON.stringify(body)}),e,{now,load:member});
 return {status:r.status,retry:r.headers.get('retry-after'),...await r.json()};
};
const pc=async({name,from=ip(),now=T0}={})=>{
 const r=await (await testerNew(new Request(ORIGIN+'/api/tester/new',{method:'POST',headers:{'CF-Connecting-IP':from}}),env,{now})).json();assert.ok(r.key);
 if(name)await guardian(r.key,name);
 return {...r,from};
};
const guardian=async(key,name)=>assert.equal((await testerAccount(new Request(ORIGIN+'/api/tester/account',{method:'PUT',headers:{Authorization:'Bearer '+key,'CF-Connecting-IP':ip()},body:JSON.stringify({name,start:'fresh'})}),env,{now:T0,load:member})).status,200);
const of=async key=>DB.prepare('SELECT tester,discord_user,revoked_at,signed_out_at FROM tester_keys WHERE key_sha256=?').bind(await sha256(key)).first();
const create=(p,name,password=PASSWORD)=>api('create',{key:p.key,body:{name,password}});
const signIn=(name,{key,password=PASSWORD,...more}={})=>api('sign-in',{key,body:{name,password},...more});
const login=name=>DB.prepare('SELECT * FROM player_logins WHERE name_lc=?').bind(name.toLowerCase()).first();

test('made on one PC, signed in on another: the same tester id, a key of its own',async()=>{
 const one=await pc({name:'Ada'});
 assert.equal((await api('',{key:one.key})).name,null);
 const made=await create(one,'Ada_Acc');
 assert.deepEqual([made.status,made.name],[200,'Ada_Acc']);assert.match(made.recovery,/^[0-9A-HJKMNP-TV-Z]{5}(-[0-9A-HJKMNP-TV-Z]{5}){4}-[0-9A-HJKMNP-TV-Z]$/);
 assert.equal((await api('',{key:one.key})).name,'Ada_Acc');
 assert.equal((await create(one,'Ada_Two')).error,'signed_in');
 const two=await signIn('ada_ACC');assert.equal(two.status,200);assert.notEqual(two.key,one.key);assert.equal(two.kept,false);
 assert.equal((await of(two.key)).tester,one.tester);assert.equal((await of(one.key)).revoked_at,null);
 assert.equal((await signIn('Ada_Acc',{key:two.key})).key,two.key,'signing in again makes no second key');
 assert.ok((await keysFeed(env)).keys.filter(k=>k.tester===one.tester).length===2);
});

test('a PC with a Guardian of its own: the account’s wins, the other stays stored and playable',async()=>{
 const one=await pc({name:'Bea'}),two=await pc({name:'Bea_Two'});await create(one,'Bea_Acc');
 const r=await signIn('Bea_Acc',{key:two.key});assert.equal(r.kept,true);assert.equal((await of(r.key)).tester,one.tester);
 assert.deepEqual(await of(two.key),{tester:two.tester,discord_user:'quiet:'+two.tester,revoked_at:null,signed_out_at:null});
 assert.ok(await DB.prepare('SELECT 1 FROM tester_accounts WHERE tester=?').bind(two.tester).first());
});

test('an account without a Guardian takes the PC’s, unless somebody else’s account or Discord account holds it',async()=>{
 const empty=await pc(),has=await pc({name:'Cyd'});await create(empty,'Cy_Acc');
 const r=await signIn('Cy_Acc',{key:has.key});assert.equal(r.kept,false);
 for(const key of [r.key,has.key,empty.key])assert.equal((await of(key)).tester,has.tester);
 assert.equal((await login('Cy_Acc')).tester,has.tester);
 const empty2=await pc();await create(empty2,'Dee_Acc');
 assert.equal((await signIn('Dee_Acc',{key:has.key})).kept,true);assert.equal((await of(has.key)).tester,has.tester);
 const linked=await issueKey(env,'300000000000000001',T0);await guardian(linked.key,'Eve');
 assert.equal((await signIn('Dee_Acc',{key:linked.key})).kept,true);assert.equal((await of(linked.key)).tester,linked.tester);
});

test('known to Discord already: the account is for the same tester id, and /tester-key goes on giving it',async()=>{
 const user='300000000000000002',old=await issueKey(env,user,T0);await guardian(old.key,'Fay');
 assert.equal((await create({key:old.key},'Fay_Acc')).status,200);
 const two=await signIn('Fay_Acc');assert.equal((await of(two.key)).discord_user,user);
 const row=await login('Fay_Acc');await signOutEverywhere(env,row,T0);
 await pruneTesterKeys(env,T0+40*DAY);await pruneTesterAccounts(env);
 const said=(await testerKeyInteraction({guild_id:GUILD,member:{user:{id:user}},data:{name:'tester-key'}},env,{now:T0+40*DAY})).data.content;
 assert.equal((await of(said.match(/d1t_[0-9A-Z]{32}/)[0])).tester,old.tester,'after a month signed out, too');
});

test('signing out: this PC only, or all; the Guardian stays and no address is barred',async()=>{
 const one=await pc({name:'Gus'});assert.equal((await api('sign-out',{key:one.key})).error,'no_account','else nobody could get back to it');
 await create(one,'Gus_Acc');const two=await signIn('Gus_Acc');
 assert.equal((await api('sign-out',{key:two.key})).status,200);
 assert.ok((await of(two.key)).signed_out_at);assert.equal((await of(one.key)).revoked_at,null);assert.equal((await api('',{key:two.key})).status,401);
 await signOutEverywhere(env,await login('Gus_Acc'),T0);assert.ok((await of(one.key)).revoked_at);
 assert.ok((await pc({from:one.from})).key,'somebody new can play from there');
 await pruneTesterKeys(env,T0+40*DAY);await pruneTesterAccounts(env);
 assert.equal(await of(one.key),null);assert.ok(await DB.prepare("SELECT 1 FROM tester_accounts WHERE name='Gus'").first(),'the account keeps it');
 assert.equal((await of((await signIn('Gus_Acc',{now:T0+40*DAY})).key)).tester,one.tester);
});

test('signed out by staff: no way back in for 30 days, signed out before or not',async()=>{
 for(const before of [false,true]){
  const p=await pc({name:'Hal'+before}),name='Hal_'+before;await create(p,name);
  if(before)await signOutEverywhere(env,await login(name),T0);
  assert.equal(await revokeKeys(env,p.tester,T0),1);
  assert.equal((await signIn(name)).error,'refused');assert.equal((await signIn(name,{password:'not the password'})).error,'wrong','only who knows the password hears it');
  await pruneTesterKeys(env,T0+31*DAY);assert.equal((await signIn(name,{now:T0+31*DAY})).status,200);
 }
});

test('deleted: the name is free, the Guardian and its PC play on',async()=>{
 const one=await pc({name:'Ivy'});await create(one,'Ivy_Acc');await deleteLogin(env,await login('Ivy_Acc'));
 assert.equal((await signIn('Ivy_Acc')).error,'wrong');assert.equal((await api('',{key:one.key})).name,null);
 assert.ok(await DB.prepare('SELECT 1 FROM tester_accounts WHERE tester=?').bind(one.tester).first());
 assert.equal((await create(await pc(),'ivy_acc')).status,200);
});

test('names and passwords: what is refused',async()=>{
 for(const bad of ['ab','x'.repeat(17),'-abc','a b c','Zoë',5,'penicillin','P3n1c1llin','peniciIIin','x_penicillin','Admin','adm1n_x','the-moderator','Project_Tiger','TIGER','t1ger','staff','Mod','Vanguard','d1reimagined'])assert.ok(loginNameProblem(bad),String(bad));
 for(const good of ['Ada','tigerlily','modern','Guardian_1'])assert.equal(loginNameProblem(good),'');
 for(const bad of ['short','123456789','1234567890','Password123','qwertyuiop','aaaaaaaaaaaa','x'.repeat(129),'LongName_1234',undefined])assert.ok(passwordProblem(bad,'LongName_1234'),String(bad));
 for(const good of [PASSWORD,'ünïcödé wörd','x1'+'yz'.repeat(60)])assert.equal(passwordProblem(good,'Ada'),'');
 const a=await pc(),b=await pc();assert.equal((await create(a,'Jon_Acc')).status,200);
 const taken=await create(b,'JON_acc');assert.deepEqual([taken.status,taken.error],[409,'taken']);
 for(const body of [{},{name:'Kim'},{name:1,password:PASSWORD},[]])assert.equal((await api('create',{key:b.key,body})).status,400);
 assert.equal((await api('create',{body:{name:'Kim_Acc',password:PASSWORD}})).status,401);
 // Two PCs ask for one name at the same moment.
 const c=await pc(),both=await Promise.all([create(b,'Kim_Acc'),create(c,'kim_acc')]);assert.deepEqual(both.map(r=>r.status).sort(),[200,409]);
});

test('unknown name and wrong password: the same answer and the same work',async()=>{
 await create(await pc(),'Lee_Acc');
 const subtle=crypto.subtle,real=subtle.deriveBits,count=[];subtle.deriveBits=function(a,...rest){count.push(a.iterations);return real.call(this,a,...rest);};
 try{
  const wrong=await signIn('Lee_Acc',{password:'not the password'}),none=await signIn('Lee_None',{password:'not the password'});
  assert.deepEqual(wrong,none);assert.equal(wrong.status,401);assert.deepEqual(count,[100000,100000]);
 }finally{delete subtle.deriveBits;}
});

test('guessing: one address is stopped early, many get no further, and the player’s own home gets in',async()=>{
 const now=T0+5*DAY,home=await pc({name:'Max',now});await create(home,'Max_Acc');
 const thief='198.51.100.7';let r;
 for(let i=0;i<31;i++)r=await signIn('Max_Acc',{password:'guess number '+i,from:thief,now});
 assert.equal(r.status,429);assert.ok(Number(r.retry)>0);
 assert.equal((await signIn('Max_Acc',{from:'198.51.100.8',now})).status,200,'one address does not lock the account');
 await DB.prepare("UPDATE rate_limits SET count=200 WHERE bucket LIKE 'pan:%:others'").run();
 r=await signIn('Max_Acc',{from:'198.51.100.9',now});assert.equal(r.status,429);assert.ok(Number(r.retry)<=600);
 assert.equal((await signIn('Max_Acc',{from:home.from,now})).status,200,'home');
 assert.equal((await signIn('Max_Acc',{from:'198.51.100.9',now:now+600000})).status,200,'ten minutes later');
});

test('the recovery code: once, and everything is signed out',async()=>{
 const p=await pc({name:'Ned'}),{recovery}=await create(p,'Ned_Acc'),req=()=>new Request(ORIGIN+'/account',{headers:{'CF-Connecting-IP':ip()}}),NEXT='another long phrase';
 const reset=(name,code)=>resetPassword(env,req(),{name,code,password:NEXT},T0);
 assert.deepEqual(await reset('Ned_Acc','0'.repeat(26)),await reset('Ned_None','0'.repeat(26)));
 const two=await Promise.all([reset('Ned_Acc',recovery),reset('Ned_Acc',recovery)]);
 assert.equal(two.filter(r=>r.recovery).length,1,'two at the same moment: one');
 assert.ok((await of(p.key)).signed_out_at);assert.equal((await signIn('Ned_Acc')).status,401);assert.equal((await signIn('Ned_Acc',{password:NEXT})).status,200);
});

test('ten PCs a day',async()=>{
 const p=await pc();await create(p,'Oz_Acc');
 for(let i=0;i<9;i++)assert.equal((await signIn('Oz_Acc')).status,200);
 assert.equal((await signIn('Oz_Acc')).error,'limited');assert.equal((await signIn('Oz_Acc',{now:T0+DAY+1000})).status,200);
});

test('not switched on, preview hosts, browsers, and the button of older launchers',async()=>{
 const p=await pc();
 for(const pepper of [undefined,'short']){const r=await api('create',{key:p.key,body:{name:'Pam_Acc',password:PASSWORD},e:{...env,ACCOUNT_PEPPER:pepper}});assert.deepEqual([r.status,r.error],[503,'paused']);assert.match(r.message,/press Play/);}
 assert.equal((await api('',{key:p.key,host:'x.workers.dev'})).status,404);
 assert.equal((await api('sign-in',{body:{name:'a',password:'b'},headers:{Origin:'https://evil.example'}})).status,403);
 assert.equal((await api('sign-in',{method:'GET'})).status,405);
 const old=await worker.fetch(new Request(ORIGIN+'/api/tester/link',{method:'POST'}),env,{waitUntil(){}});
 assert.equal(old.status,503);assert.match((await old.json()).message,/without it/);
});

test('no name, password, code, key, tester id or address in the log or the tables',async()=>{
 const p=await pc({from:'203.0.113.251'}),{recovery}=await create(p,'Quin_Acc'),two=await signIn('Quin_Acc',{from:'203.0.113.252'});
 const all=JSON.stringify([(await DB.prepare('SELECT * FROM player_logins').all()).results,(await DB.prepare('SELECT * FROM tester_keys').all()).results,(await DB.prepare('SELECT * FROM rate_limits').all()).results]);
 for(const s of [PASSWORD,recovery,p.key,two.key,'203.0.113.']){assert.ok(!all.includes(s));assert.ok(!logged.join().includes(s));}
 for(const s of ['Quin_Acc',p.tester])assert.ok(!logged.join().includes(s));
});
