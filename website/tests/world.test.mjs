// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The record of which machine is Our servers, through the whole worker and its database.
import {test,before,after} from 'node:test';
import assert from 'node:assert/strict';
import {Miniflare,convertV4MiniflareOptions} from 'miniflare';
import {workerModules,migrations} from './worker.mjs';
import {worldRecord,relayAddress,countStart,startsByCountry,pruneStarts} from '../worker/world.mjs';
import {testerRelay} from '../worker/tester-relay.mjs';
import {issueKey} from '../worker/tester-keys.mjs';

const TOKEN='t'.repeat(40),T0=Date.parse('2027-01-07T12:00:00Z'),MIN=60000;
const A='wss://one.example.invalid/relay/v1',B='wss://two.example.invalid/relay/v1',OLD='wss://before.example.invalid/relay/v1';
let mf,env;
before(async()=>{
 const modules=await workerModules();
 mf=new Miniflare(convertV4MiniflareOptions({modules,scriptPath:modules[0].path,d1Databases:['DB'],compatibilityDate:'2026-10-05',bindings:{TESTER_KEYS_TOKEN:TOKEN,WORLD_RECORD:'1',RELAY_URLS:JSON.stringify({first:A,second:B})}}));
 const DB=await mf.getD1Database('DB');
 for(const sql of await migrations())await DB.prepare(sql).run();
 env={DB,WORLD_RECORD:'1',RELAY_URL:OLD,RELAY_URLS:JSON.stringify({first:A,second:B})};
});
after(()=>mf.dispose());
const put=async(body,now)=>{const r=await worldRecord(new Request('https://x/',{method:'PUT',body:JSON.stringify(body)}),env,now);return [r.status,r.body.record&&`${r.body.record.machine} ${r.body.record.epoch} ${r.body.record.left}`];};

test('off, or with no record yet, the launcher gets the address it always got',async()=>{
 assert.equal(await relayAddress({...env,WORLD_RECORD:'0'}),OLD);assert.equal(await relayAddress(env),OLD);
 assert.equal((await worldRecord(new Request('https://x/'),{...env,WORLD_RECORD:'0'})).status,503);
});

test('the record changes hands only when it may',async()=>{
 const row=[
  // what,                                                      at,      answer
  [{do:'renew',machine:'first',epoch:1},                        0,       [409,null]],              // nothing to renew
  [{do:'claim',machine:'first',epoch:0},                        0,       [200,'first 1 180']],
  [{do:'claim',machine:'second',epoch:0},                       0,       [409,'first 1 180']],     // the other one was first
  [{do:'renew',machine:'first',epoch:1},                        MIN,     [200,'first 1 180']],
  [{do:'claim',machine:'second',epoch:1},                       3*MIN,   [409,'first 1 60']],      // still good
  [{do:'renew',machine:'first',epoch:1},                        9*MIN,   [200,'first 1 180']],     // late, but nobody took it
  [{do:'claim',machine:'second',epoch:1},                       13*MIN,  [200,'second 2 180']],    // ran out
  [{do:'renew',machine:'first',epoch:1},                        13*MIN,  [409,'second 2 180']],    // comes back and finds a higher number
  [{do:'give',machine:'first',epoch:1,to:'second'},             13*MIN,  [409,'second 2 180']],
  [{do:'give',machine:'second',epoch:2,to:'first'},             14*MIN,  [200,'first 3 180']],     // a planned move
  [{do:'renew',machine:'second',epoch:2},                       14*MIN,  [409,'first 3 180']],
 ];
 for(const [body,at,want] of row)assert.deepEqual(await put(body,T0+at),want,JSON.stringify(body));
 const both=await Promise.all(['second','second'].map(machine=>put({do:'claim',machine,epoch:3},T0+60*MIN)));
 assert.deepEqual(both.map(r=>r[0]).sort(),[200,409],'two at the same moment: one of them');
 for(const body of [null,{},{do:'claim',machine:'third',epoch:4},{do:'give',machine:'second',epoch:4,to:'third'},{do:'give',machine:'second',epoch:4,to:'second'},{do:'drop',machine:'second',epoch:4},{do:'renew',machine:'second',epoch:'4'},{do:'toString',machine:'second',epoch:4}])
  assert.equal((await put(body,T0+60*MIN))[0],400,JSON.stringify(body));
});

test('the launcher gets the address of the machine in the record, and never another one',async()=>{
 const e={...env,TESTER_HOSTED_ENABLED:'1'},{key}=await issueKey(e,'111111111111100001',Date.now());
 const ask=(x,country)=>testerRelay(new Request('https://d1reimagined.com/api/tester/relay',{headers:{Authorization:'Bearer '+key,...(country?{'CF-IPCountry':country}:{})}}),x);
 assert.equal((await (await ask(e,'DE')).json()).relay_url,B);
 // The relay client of a running game asks too, when its address went dead: nobody pressed Play.
 const counted=async()=>[(await env.DB.prepare('SELECT SUM(starts) n FROM starts_by_country').first()).n,(await env.DB.prepare('SELECT COUNT(*) n FROM tester_key_uses').first()).n];
 const before=await counted(),again=await testerRelay(new Request('https://d1reimagined.com/api/tester/relay',{headers:{Authorization:'Bearer '+key,'X-Again':'1'}}),e);
 assert.equal((await again.json()).relay_url,B);assert.deepEqual(await counted(),before);assert.deepEqual(before,[1,1]);
 const none=await ask({...e,RELAY_URLS:JSON.stringify({first:A})});
 assert.equal(none.status,503);assert.ok(!(await none.text()).includes('wss:'));
 assert.equal((await (await ask({...e,WORLD_RECORD:'0'})).json()).relay_url,OLD);
});

test('starts per country: totals only, 30 days',async()=>{
 await env.DB.prepare('DELETE FROM starts_by_country').run();
 const from=(c,at)=>countStart(env,new Request('https://x/',{headers:c?{'CF-IPCountry':c,'CF-Connecting-IP':'203.0.113.9'}:{}}),at);
 await from('US',T0);await from('US',T0);await from('DE',T0);await from(null,T0);await from('<b>',T0);await from('GB',T0-40*86400000);
 await pruneStarts(env,T0);
 assert.deepEqual((await startsByCountry(env)).days,[['US',2],['XX',2],['DE',1]].map(([country,starts])=>({day:'2027-01-07',country,starts})));
});

test('both endpoints are for the machines only',async()=>{
 const call=(path,method='GET',headers={Authorization:'Bearer '+TOKEN})=>mf.dispatchFetch('https://d1reimagined.com/api/internal/'+path,{method,headers});
 for(const path of ['world','countries']){
  assert.equal((await call(path,'GET',{})).status,401);assert.equal((await call(path,'GET',{Authorization:'Bearer '+'x'.repeat(40)})).status,401);
  assert.equal((await call(path,'GET',{Authorization:'Bearer '+TOKEN,Origin:'https://d1reimagined.com'})).status,403);
  assert.equal((await call(path,'DELETE')).status,405);assert.equal((await call(path)).status,200);
 }
 assert.deepEqual((await (await call('world')).json()).addresses,{first:A,second:B});
});
