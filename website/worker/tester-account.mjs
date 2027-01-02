// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// GET and PUT /api/tester/account — the tester's account on our servers: the Guardian name and the start choice.
// Contract (pinned with the launcher, tools/launcher/include/d1l/account.h):
//   Authorization: Bearer <tester key>, checked as for /api/tester/relay (rate limit, pause, key, Scout role).
//   GET  200 {"name","account","start"}   name ^[A-Za-z0-9_-]{3,16}$, account "a" + 12 lowercase hex, start "fresh"|"geared"|null
//        404 {"error":"no_account"}       the key's tester has no account yet (the launcher opens Guardian creation)
//   PUT  body {"name":"..","start":"fresh"|"geared"}; "start" left out on a rename
//        200 the same shape as GET; 400 {"message"} a bad name or start; 409 {"message":"That name is taken."}
//   Both 401/403 for a bad or revoked key, 429 with Retry-After, 503 when hosted play is paused.
// The account is keyed by the tester id (stable across a tester's keys), minted once; a rename keeps its id. Names are
// unique ignoring case. The name is personal: it is never logged (log lines carry the outcome only).
import {authorizeTester} from './tester-relay.mjs';

// The first character is a letter or digit (13 Dec): a name such as --- reaches the servers' command lines as the player name.
export const NAME_RE=/^[A-Za-z0-9][A-Za-z0-9_-]{2,15}$/,ACCOUNT_RE=/^a[0-9a-f]{12}$/,STARTS=new Set(['fresh','geared']);
const RESERVED=new Set(['admin','administrator','staff','moderator','mod','support','system','server','bungie','d1reimagined','guardian','speaker','ghost']);
const BODY_MAX=1024,PER_KEY_HOUR=60,PER_IP_HOUR=240;

const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});
const shape=r=>({name:r.name,account:r.account,start:STARTS.has(r.start)?r.start:null});
export const newAccountId=(bytes=crypto.getRandomValues(new Uint8Array(6)))=>'a'+[...bytes].map(b=>b.toString(16).padStart(2,'0')).join('');

export function nameProblem(name){
 if(typeof name!=='string'||!NAME_RE.test(name))return 'Names are 3 to 16 letters, digits, _ or -, starting with a letter or digit.';
 if(RESERVED.has(name.toLowerCase()))return 'That name is reserved. Try another.';
 return null;
}

export async function testerAccount(request,env,{now=Date.now(),load=fetch}={}){
 const url=new URL(request.url);
 if(url.hostname!=='d1reimagined.com')return answer(404,{error:'not_found'});// preview hosts never answer
 if(request.method!=='GET'&&request.method!=='PUT')return answer(405,{error:'method_not_allowed'},{Allow:'GET, PUT'});
 const {row,note,response}=await authorizeTester(request,env,{now,load,bucket:'tac',event:'tester_account',perKey:PER_KEY_HOUR,perIp:PER_IP_HOUR,
  paused:()=>env.TESTER_HOSTED_ENABLED!=='1',tooMany:'Too many tries. Wait a few minutes and try again.'});
 if(response)return response;
 const mine=await env.DB.prepare('SELECT account,name,start FROM tester_accounts WHERE tester=?').bind(row.tester).first();
 if(request.method==='GET'){
  if(!mine){note('no_account');return answer(404,{error:'no_account'});}
  note('ok');return answer(200,shape(mine));
 }
 // PUT: create (name + start) or rename (name only).
 const text=await request.text().catch(()=>'');
 if(text.length>BODY_MAX)return answer(400,{message:'That request was too large.'});
 let body;try{body=JSON.parse(text);}catch{body=null;}
 if(!body||typeof body!=='object'||Array.isArray(body))return answer(400,{message:'That request was not understood.'});
 for(const k of Object.keys(body))if(k!=='name'&&k!=='start')return answer(400,{message:'That request was not understood.'});
 const problem=nameProblem(body.name);
 if(problem){note('rejected');return answer(400,{message:problem});}
 const hasStart='start' in body;
 if(hasStart&&!STARTS.has(body.start)){note('rejected');return answer(400,{message:'Choose how to start: fresh or geared.'});}
 if(!mine&&!hasStart){note('rejected');return answer(400,{message:'Choose how to start: fresh or geared.'});}
 if(mine&&hasStart&&body.start!==mine.start){note('rejected');return answer(400,{message:'Your start choice is already set.'});}
 const lc=body.name.toLowerCase(),at=new Date(now).toISOString();
 const taken=await env.DB.prepare('SELECT tester FROM tester_accounts WHERE name_lc=? AND tester<>?').bind(lc,row.tester).first();
 if(taken){note('taken');return answer(409,{message:'That name is taken.'});}
 try{
  if(mine){
   await env.DB.prepare('UPDATE tester_accounts SET name=?,name_lc=?,updated_at=? WHERE tester=?').bind(body.name,lc,at,row.tester).run();
   note('renamed');return answer(200,shape({...mine,name:body.name}));
  }
  for(let i=0;i<5;i++){
   const account=newAccountId();
   const r=await env.DB.prepare('INSERT INTO tester_accounts(tester,account,name,name_lc,start,created_at,updated_at) VALUES(?,?,?,?,?,?,?) ON CONFLICT(account) DO NOTHING').bind(row.tester,account,body.name,lc,body.start,at,at).run();
   if(r?.meta?.changes!==0){note('created');return answer(200,shape({account,name:body.name,start:body.start}));}
  }
  return answer(503,{error:'paused',message:'Something went wrong. Try again in a minute.'});
 }catch(error){
  // Two testers taking one name at the same moment: the unique index decides.
  const m=String(error?.message||error);
  if(/UNIQUE/i.test(m)&&/name_lc/i.test(m)){note('taken');return answer(409,{message:'That name is taken.'});}
  if(/UNIQUE/i.test(m)&&/\.tester\b/i.test(m)){// a second create for the same tester at the same moment: answer with the first
   const r=await env.DB.prepare('SELECT account,name,start FROM tester_accounts WHERE tester=?').bind(row.tester).first();
   if(r){note('ok');return answer(200,shape(r));}
  }
  throw error;
 }
}

/** The Guardian of the tester key a Discord member holds, {account,name}, or null. */
export const accountOfMember=(env,user)=>env.DB.prepare('SELECT a.account,a.name FROM tester_keys k JOIN tester_accounts a ON a.tester=k.tester WHERE k.discord_user=? AND k.revoked_at IS NULL ORDER BY k.issued_at DESC LIMIT 1').bind(user).first();

// Accounts of testers who have no key left (all revoked and pruned) go with them, unless a Project Tiger account keeps them.
export const pruneTesterAccounts=env=>env.DB.prepare('DELETE FROM tester_accounts WHERE tester NOT IN (SELECT tester FROM tester_keys) AND tester NOT IN (SELECT tester FROM player_logins)').run();
