// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,after} from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {testerClans,clanInteraction,clansFeed,pruneClans} from '../worker/clans.mjs';
import {testerAccount} from '../worker/tester-account.mjs';
import {issueKey,SCOUT_ROLE_FALLBACK} from '../worker/tester-keys.mjs';

const stub={type:'ESModule',path:fileURLToPath(new URL('./clans-stub.mjs',import.meta.url)),contents:'export default {fetch(){return new Response("")}}'};
const mf=new Miniflare(convertV4MiniflareOptions({modules:[stub],scriptPath:stub.path,d1Databases:['DB'],compatibilityDate:'2026-10-05'}));
const DB=await mf.getD1Database('DB');
await DB.prepare('CREATE TABLE IF NOT EXISTS rate_limits (bucket TEXT PRIMARY KEY, count INTEGER NOT NULL)').run();
for(const m of ['0018_tester_keys.sql','0019_tester_key_role_check.sql','0020_tester_key_uses.sql','0022_tester_accounts.sql','0030_tester_links.sql','0037_quiet_identity.sql','0039_player_logins.sql','0031_friends.sql','0032_clans.sql'])
 for(const sql of (await readFile(new URL('../migrations/'+m,import.meta.url),'utf8')).replace(/^--.*$/gm,'').split(';').filter(v=>v.trim()))await DB.prepare(sql).run();

const T0=Date.parse('2027-01-01T12:00:00Z');
const env={DB,RELAY_URL:'wss://relay.example.invalid/relay/v1',TESTER_HOSTED_ENABLED:'1',DISCORD_BOT_TOKEN:'bot',DISCORD_GUILD_ID:'100000000000000001',DISCORD_SCOUT_ROLE_ID:SCOUT_ROLE_FALLBACK};
const scout=async()=>({status:200,ok:true,json:async()=>({roles:[SCOUT_ROLE_FALLBACK]})});
const realLog=console.log;console.log=()=>{};
after(async()=>{console.log=realLog;await mf.dispose();});
let n=0,tick=0;
const guardian=async name=>{
 const user='4444444444444'+String(++n).padStart(5,'0'),{key}=await issueKey(env,user,T0);
 const r=await testerAccount(new Request('https://d1reimagined.com/api/tester/account',{method:'PUT',headers:{Authorization:'Bearer '+key,'Content-Type':'application/json'},body:JSON.stringify({name,start:'fresh'})}),env,{now:T0,load:scout});
 assert.equal(r.status,200);return {key,user,account:(await r.json()).account};
};
const call=async(g,action='',body,host='d1reimagined.com')=>{
 const r=await testerClans(new Request(`https://${host}/api/clans${action&&'/'+action}`,{method:action?'POST':'GET',headers:{Authorization:'Bearer '+g.key},...(action?{body:JSON.stringify(body||{})}:{})}),env,{now:T0+ ++tick*1000,load:scout});
 return {status:r.status,...await r.json()};
};
const names=async()=>Object.fromEntries((await clansFeed(env)).clans.map(c=>[c.name,c.members]));
const [ana,bob,cy]=[await guardian('Ana_C'),await guardian('Bob_C'),await guardian('Cy_C')];

test('a new Guardian is in no clan and sees the project’s own, open to all',async()=>{
 const s=await call(ana);
 assert.deepEqual([s.status,s.clan,s.invites],[200,null,[]]);
 assert.deepEqual(s.clans,[{name:'Project Tiger',tag:'TGR',open:true,members:0}]);
 assert.equal((await call(ana,'',undefined,'x.workers.dev')).status,404);
});

test('a clan has a founder, a name of its own and a tag the game has room for',async()=>{
 for(const [name,tag] of [['ab','X'],['x'.repeat(27),'X'],['Tab\there','X'],['Two  spaces','X'],['Night Owls','ABCDE'],['Night Owls',''],['Night Owls','a,b']])
  assert.equal((await call(ana,'create',{name,tag})).status,400,name+'/'+tag);
 const s=await call(ana,'create',{name:'Night Owls',tag:'OWL'});
 assert.deepEqual(s.clan,{name:'Night Owls',tag:'OWL',open:true,founder:true,members:[{name:'Ana_C',founder:true,online:false}]});
 assert.match((await call(bob,'create',{name:'night owls',tag:'X'})).error,/already/);
 assert.match((await call(ana,'create',{name:'Second',tag:'X'})).error,/Leave it first/);
 assert.deepEqual(await names(),{'Night Owls':['Ana_C']});
});

test('anyone joins an open clan; a closed one asks for an invitation, which only its founder gives',async()=>{
 assert.equal((await call(bob,'join',{name:'NIGHT owls'})).clan.members.length,2);
 assert.match((await call(bob,'close')).error,/founder/);
 assert.equal((await call(ana,'close')).clan.open,false);
 assert.match((await call(cy,'join',{name:'Night Owls'})).error,/invitation/);
 assert.equal((await call(ana,'invite',{name:'cy_c'})).status,200);
 assert.deepEqual((await call(cy)).invites,['Night Owls']);
 const s=await call(cy,'join',{name:'Night Owls'});
 assert.deepEqual([s.clan.members.map(m=>m.name),s.invites],[['Ana_C','Bob_C','Cy_C'],[]]);
});

test('put out, and back only with a new invitation; a founder who leaves hands over; the last one takes the clan along',async()=>{
 assert.equal((await call(ana,'kick',{name:'Cy_C'})).status,200);
 assert.match((await call(cy,'join',{name:'Night Owls'})).error,/invitation/);
 assert.match((await call(ana,'kick',{name:'Cy_C'})).error,/not in your clan/);
 assert.match((await call(ana,'kick',{name:'Ana_C'})).error,/leave/);
 assert.equal((await call(ana,'leave')).clan,null);
 assert.equal((await call(bob)).clan.founder,true);
 assert.equal((await call(bob,'leave')).clans.some(c=>c.name==='Night Owls'),false);
 assert.deepEqual(await names(),{});
});

test('the project’s clan has no founder and stays when it is empty',async()=>{
 assert.equal((await call(ana,'join',{name:'Project Tiger'})).clan.founder,false);
 assert.match((await call(ana,'kick',{name:'Bob_C'})).error,/founder/);
 await call(ana,'leave');
 assert.equal((await call(ana)).clans[0].name,'Project Tiger');
});

test('/clan does the same for the Guardian of the member’s key, and only they see it',async()=>{
 const slash=(g,name,options=[])=>clanInteraction({member:{user:{id:g.user}},data:{options:[{name,options}]}},env,{now:T0});
 const made=await slash(cy,'create',[{name:'name',value:'Cy’s'},{name:'tag',value:'CY'}]);
 assert.match(made.data.content,/3 to 26/);
 const r=(await slash(cy,'create',[{name:'name',value:"Cy's Crew"},{name:'tag',value:'CY'}])).data;
 assert.match(r.content,/\*\*Cy's Crew\*\* \[CY\], open to all, 1 member\nCy_C \(founder\)/);
 assert.deepEqual([r.flags,r.allowed_mentions],[64,{parse:[]}]);
 assert.match((await slash({user:'555555555555555555'},'show')).data.content,/doesn’t know which Guardian is yours/);
});

test('an account that is gone leaves its clan',async()=>{
 await DB.prepare('DELETE FROM tester_accounts WHERE account=?').bind(cy.account).run();
 await pruneClans(env);
 assert.equal((await DB.prepare("SELECT COUNT(*) c FROM clans WHERE id<>1").first()).c,0);
});
