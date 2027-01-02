// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Project Tiger accounts: a name and a password that keep a Guardian, to play it on another PC and for the players' pages. Nobody needs one
// to play. The launcher uses /api/account, the website its page /account (web-session.mjs); both end in the functions here.
// Contract (pinned with the launcher, tools/launcher/README.md); [Bearer] is the PC's own tester key (tester-keys.mjs):
//   GET  /api/account           Bearer   -> 200 {"name"}, null when this PC's Guardian has no account
//   POST /api/account/create    Bearer   {"name","password"} -> 200 {"name","recovery"}: the account of this PC's Guardian. The code is shown once
//   POST /api/account/sign-in   [Bearer] {"name","password"} -> 200 {"name","key","kept"}: kept says that the key sent still has a Guardian of its own
//   POST /api/account/sign-out  Bearer   -> 200 {"name":null}: this PC's key is switched off
//   Anything else: {"error","message"}: 400, 401 wrong or key_invalid, 403 refused, 409 taken or signed_in, 429 with Retry-After, 503 paused.
// Passwords: PBKDF2-SHA-256 with a salt each, then an HMAC with the Worker secret ACCOUNT_PEPPER. Without the secret accounts are off; with
// another one no password or recovery code fits any more, so it is never changed. Nothing here logs a name, password, code, key or address.
import {sha256,newKey,seenFrom,QUIET} from './tester-keys.mjs';
import {overLimit,authorizeTester} from './tester-relay.mjs';
import {readLimited} from './validation.mjs';

const ROUNDS=100000;// the most Cloudflare Workers allow
const SHORTEST=10,LONGEST=128,PER_IP_HOUR=30,PER_KEY_HOUR=60,TRIES=30,STRANGERS=200,SLOT=600000,PCS_A_DAY=10,DAY=86400000;
const NAME_RE=/^[A-Za-z0-9][A-Za-z0-9_-]{2,15}$/;
// Nobody passes for the team: these words nowhere in a name, the short ones not as the whole name. Digits that stand for letters count as them.
const NOWHERE=/penici[il]+in|projecttiger|admin|moderator|d1reimagined/,RESERVED=new Set(['tiger','mod','mods','staff','team','owner','dev','developer','support','help','system','server','official','bungie','vanguard','speaker','thespeaker','guide','tracker','scribe','spark','root']);
const COMMON=new Set(('1234567890 0123456789 0987654321 9876543210 1234567891 12345678910 123456789a 1q2w3e4r5t 1qaz2wsx3edc q1w2e3r4t5 qwertyuiop qwerty1234 qwerty12345 qwerty123456 '+
 'password12 password123 password1234 password12345 passw0rd123 password123! mypassword iloveyou12 iloveyou123 letmein123 welcome123 football123 baseball123 superman123 princess123 sunshine123 dragon1234 '+
 'abcd123456 abc1234567 abcdefghij abcdefghijk 1234qwerasdf asdfghjkl1 asdfghjkl; zxcvbnm123 administrator changeme123 destiny123 destiny1234 destiny2014 projecttiger guardian123').split(' '));
export const WRONG='That name and password don’t belong together.',WRONG_CODE='That name and recovery code don’t belong together.';
const BARRED='This account was signed out by staff. Ask in our Discord.',OFF='Project Tiger accounts are not switched on yet. You can play without one: press Play.';

const bytes=s=>new TextEncoder().encode(s),hex=b=>[...new Uint8Array(b)].map(x=>x.toString(16).padStart(2,'0')).join('');
const random=n=>hex(crypto.getRandomValues(new Uint8Array(n)).buffer);
export const accountsOn=env=>env.TESTER_HOSTED_ENABLED==='1'&&String(env.ACCOUNT_PEPPER||'').length>=32;
const peppered=async(env,text)=>hex(await crypto.subtle.sign('HMAC',await crypto.subtle.importKey('raw',bytes(env.ACCOUNT_PEPPER),{name:'HMAC',hash:'SHA-256'},false,['sign']),bytes(text)));
async function passwordHash(env,password,salt){
 const key=await crypto.subtle.importKey('raw',bytes(password.normalize('NFKC')),'PBKDF2',false,['deriveBits']);
 return peppered(env,'password|'+hex(await crypto.subtle.deriveBits({name:'PBKDF2',hash:'SHA-256',salt:bytes(salt),iterations:ROUNDS},key,256)));
}
const NOBODY={salt:'0'.repeat(32),password_hash:'0'.repeat(64),recovery_hash:'0'.repeat(64)};
function same(a,b){let d=a.length^b.length;for(let i=0;i<a.length;i++)d|=a.charCodeAt(i)^b.charCodeAt(i);return d===0;}// both are hashes of one length

// 26 letters of 5 bits: 130 random bits.
const ABC='0123456789ABCDEFGHJKMNPQRSTVWXYZ';
const newRecovery=()=>[...crypto.getRandomValues(new Uint8Array(26))].map(b=>ABC[b&31]).join('').replace(/.{5}(?=.)/g,'$&-');
const recoveryHash=(env,code)=>peppered(env,'recovery|'+String(code).toUpperCase().replace(/[^0-9A-Z]/g,'').replace(/O/g,'0').replace(/[IL]/g,'1'));

const lower=name=>String(name??'').trim().toLowerCase();
export function loginNameProblem(name){
 if(typeof name!=='string'||!NAME_RE.test(name))return 'Account names are 3 to 16 letters, digits, _ or -, starting with a letter or digit.';
 const plain=name.toLowerCase().replace(/[_-]/g,''),read=plain.replace(/[013457]/g,d=>({0:'o',1:'i',3:'e',4:'a',5:'s',7:'t'}[d]));
 if([plain,read].some(n=>NOWHERE.test(n)||RESERVED.has(n)))return 'That name is reserved. Try another.';
 return '';
}
export function passwordProblem(password,name){
 const p=typeof password==='string'?password.normalize('NFKC'):'',n=[...p].length,low=p.toLowerCase();
 if(n<SHORTEST)return `A password has at least ${SHORTEST} characters.`;
 if(n>LONGEST)return `A password has at most ${LONGEST} characters.`;
 if(COMMON.has(low)||new Set(low).size<4||low===lower(name)||low===lower(name)+lower(name))return 'That password is too easy to guess. Choose another.';
 return '';
}
const no=(status,error,message,wait)=>({status,error,message,wait});

// Counted before anything is looked at, and alike for names that don't exist. One address never uses up an account's tries, and a home that
// played as the account has a count of its own, so strangers can't keep its player out; who signs in from elsewhere waits ten minutes at most.
async function tooMany(env,request,name,now){
 const wait=await overLimit(env,request.headers.get('cf-connecting-ip')||'unknown','',now,{bucket:'pai',perIp:PER_IP_HOUR});
 if(wait)return no(429,'rate_limited','Too many tries from here. Try again later.',wait);
 const from=await seenFrom(env,request),known=await env.DB.prepare('SELECT 1 FROM player_logins l JOIN tester_keys k ON k.tester=l.tester WHERE l.name_lc=? AND k.seen_from=? AND (k.revoked_at IS NULL OR k.signed_out_at IS NOT NULL) LIMIT 1').bind(lower(name),from).first();
 const bucket=`pan:${Math.floor(now/3600000)}:${Math.floor(now/SLOT)%6}:${(await peppered(env,'name|'+lower(name))).slice(0,24)}:${known?from:'others'}`;
 const {count}=await env.DB.prepare('INSERT INTO rate_limits(bucket,count) VALUES(?,1) ON CONFLICT(bucket) DO UPDATE SET count=count+1 RETURNING count').bind(bucket).first();
 if(count>(known?TRIES:STRANGERS))return no(429,'rate_limited','Too many tries for this account. Wait ten minutes and try again.',Math.ceil((SLOT-now%SLOT)/1000));
}
const find=(env,name)=>env.DB.prepare('SELECT * FROM player_logins WHERE name_lc=?').bind(lower(name)).first();
// Staff switched the player's keys off and none was given since. Ends when those rows are deleted, after 30 days.
export const barred=(env,tester)=>env.DB.prepare('SELECT 1 FROM tester_keys WHERE tester=?1 AND revoked_at IS NOT NULL AND signed_out_at IS NULL AND NOT EXISTS(SELECT 1 FROM tester_keys WHERE tester=?1 AND revoked_at IS NULL) LIMIT 1').bind(tester).first();

/** {login} when the name and the password fit, else what to answer. */
export async function checkPassword(env,request,name,password,now=Date.now()){
 const limited=await tooMany(env,request,name,now);if(limited)return limited;
 const row=await find(env,name),fits=same(await passwordHash(env,String(password??'').slice(0,4*LONGEST),(row||NOBODY).salt),(row||NOBODY).password_hash);
 if(!row||!fits)return no(401,'wrong',WRONG);
 return await barred(env,row.tester)?no(403,'refused',BARRED):{login:row};
}

/** The account of the Guardian `tester`: {name,recovery}, or what to answer. */
export async function createLogin(env,tester,name,password,now=Date.now()){
 const problem=loginNameProblem(name)||passwordProblem(password,name);
 if(problem)return no(400,'rejected',problem);
 if(await env.DB.prepare('SELECT 1 FROM player_logins WHERE tester=?').bind(tester).first())return no(409,'signed_in','This PC’s Guardian has an account already.');
 const taken=no(409,'taken','That name is taken.');
 if(await find(env,name))return taken;
 const salt=random(16),recovery=newRecovery();
 const made=await env.DB.prepare('INSERT INTO player_logins(name_lc,name,tester,salt,password_hash,recovery_hash,created_at) VALUES(?,?,?,?,?,?,?) ON CONFLICT DO NOTHING')
  .bind(lower(name),name,tester,salt,await passwordHash(env,password,salt),await recoveryHash(env,recovery),new Date(now).toISOString()).run();
 return made.meta.changes?{name,recovery}:taken;
}

/** A key of its own for the PC that signed in. Its own Guardian becomes the account's when the account has none yet; else it stays stored. */
export async function keyForPc(env,request,login,pcKey,now=Date.now()){
 const at=new Date(now).toISOString(),guardian=async tester=>!!await env.DB.prepare('SELECT 1 FROM tester_accounts WHERE tester=?').bind(tester).first();
 const pc=pcKey?await env.DB.prepare('SELECT tester,discord_user FROM tester_keys WHERE key_sha256=? AND revoked_at IS NULL').bind(await sha256(pcKey)).first():null;
 if(pc?.tester===login.tester)return {name:login.name,key:pcKey,kept:false};
 const recent=await env.DB.prepare('SELECT COUNT(*) n FROM tester_keys WHERE tester=? AND issued_at>?').bind(login.tester,new Date(now-DAY).toISOString()).first();
 if(recent.n>=PCS_A_DAY)return no(429,'limited','This account was signed in too many times today. Try again tomorrow.',DAY/1000);
 const member=(await env.DB.prepare('SELECT discord_user FROM tester_keys WHERE tester=? AND discord_user NOT LIKE ? LIMIT 1').bind(login.tester,QUIET+'%').first())?.discord_user;
 const takes=pc&&pc.discord_user===QUIET+pc.tester&&!await guardian(login.tester)&&await guardian(pc.tester)&&!await env.DB.prepare('SELECT 1 FROM player_logins WHERE tester=?').bind(pc.tester).first();
 const tester=takes?pc.tester:login.tester,who=member||QUIET+tester,key=newKey();
 await env.DB.batch([
  ...(takes?[env.DB.prepare('UPDATE player_logins SET tester=? WHERE name_lc=?').bind(tester,login.name_lc),
   env.DB.prepare('UPDATE tester_keys SET tester=?,discord_user=? WHERE tester IN (?,?)').bind(tester,who,login.tester,pc.tester)]:[]),
  env.DB.prepare('INSERT INTO tester_keys(key_sha256,tester,discord_user,issued_at,seen_from) VALUES(?,?,?,?,?)').bind(await sha256(key),tester,who,at,await seenFrom(env,request)),
 ]);
 return {name:login.name,key,kept:!!pc&&!takes};
}

const endSessions=(env,login,but='')=>env.DB.prepare('DELETE FROM player_sessions WHERE login=? AND token_sha256<>?').bind(login.name_lc,but);
export const signOutEverywhere=(env,login,now=Date.now())=>env.DB.batch([endSessions(env,login),
 env.DB.prepare('UPDATE tester_keys SET revoked_at=?1,signed_out_at=?1 WHERE tester=?2 AND revoked_at IS NULL').bind(new Date(now).toISOString(),login.tester)]);

/** The recovery code instead of the password: once, for a new password and a new code. Everything is signed out. */
export async function resetPassword(env,request,{name,code,password},now=Date.now()){
 const problem=passwordProblem(password,name);if(problem)return no(400,'rejected',problem);
 const limited=await tooMany(env,request,name,now);if(limited)return limited;
 const row=await find(env,name),given=await recoveryHash(env,code??''),fits=same(given,(row||NOBODY).recovery_hash);
 if(!row||!fits)return no(401,'wrong',WRONG_CODE);
 const salt=random(16),recovery=newRecovery();
 const r=await env.DB.prepare('UPDATE player_logins SET salt=?,password_hash=?,recovery_hash=? WHERE name_lc=? AND recovery_hash=?').bind(salt,await passwordHash(env,password,salt),await recoveryHash(env,recovery),row.name_lc,given).run();
 if(!r.meta.changes)return no(401,'wrong',WRONG_CODE);// used a moment ago
 await signOutEverywhere(env,row,now);
 return {name:row.name,recovery};
}
/** `login` was just checked. The PCs stay signed in, other browsers don't. */
export async function changePassword(env,login,password,session){
 const problem=passwordProblem(password,login.name);if(problem)return no(400,'rejected',problem);
 const salt=random(16);
 await env.DB.batch([env.DB.prepare('UPDATE player_logins SET salt=?,password_hash=? WHERE name_lc=?').bind(salt,await passwordHash(env,password,salt),login.name_lc),endSessions(env,login,session)]);
 return {};
}
// The tester id, its keys and its Guardian stay.
export const deleteLogin=(env,login)=>env.DB.batch([endSessions(env,login),env.DB.prepare('DELETE FROM player_logins WHERE name_lc=?').bind(login.name_lc)]);

const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});
export async function accountApi(request,env,{now=Date.now(),load=fetch}={}){
 const url=new URL(request.url),op=url.pathname.slice('/api/account'.length),note=outcome=>console.log(JSON.stringify({event:'player_account',outcome}));
 const send=r=>{note(r.error||'ok');return r.error?answer(r.status,{error:r.error,message:r.message},r.wait?{'Retry-After':String(r.wait)}:{}):answer(200,r);};
 if(url.hostname!=='d1reimagined.com'||!['','/create','/sign-in','/sign-out'].includes(op))return answer(404,{error:'not_found'});// preview hosts never answer
 if(request.method!==(op?'POST':'GET'))return answer(405,{error:'method_not_allowed'},{Allow:op?'POST':'GET'});
 if(request.headers.get('origin'))return answer(403,{error:'forbidden'});// for the launcher: the website has its own forms
 if(!accountsOn(env))return send(no(503,'paused',OFF));
 let body={};
 if(op==='/create'||op==='/sign-in'){
  try{body=JSON.parse(new TextDecoder().decode(await readLimited(request,4096)));}catch{body=null;}
  if(typeof body?.name!=='string'||typeof body.password!=='string')return send(no(400,'rejected','That request was not understood.'));
 }
 if(op==='/sign-in'){
  const r=await checkPassword(env,request,body.name,body.password,now);
  return send(r.login?await keyForPc(env,request,r.login,(request.headers.get('authorization')||'').replace(/^Bearer /,'').trim(),now):r);
 }
 const {row,response}=await authorizeTester(request,env,{now,load,bucket:'pak',event:'player_account',perKey:PER_KEY_HOUR,perIp:4*PER_KEY_HOUR,paused:()=>false,tooMany:'Too many tries. Wait a few minutes and try again.'});
 if(response)return response;
 if(op==='/create')return send(await createLogin(env,row.tester,body.name,body.password,now));
 const name=(await env.DB.prepare('SELECT name FROM player_logins WHERE tester=?').bind(row.tester).first())?.name||null;
 if(!op)return send({name});
 // Without an account nobody could ever get back to this Guardian.
 if(!name)return send(no(409,'no_account','This PC is not signed in to an account.'));
 await env.DB.prepare('UPDATE tester_keys SET revoked_at=?1,signed_out_at=?1 WHERE key_sha256=?2').bind(new Date(now).toISOString(),row.key_sha256).run();
 return send({name:null});
}
