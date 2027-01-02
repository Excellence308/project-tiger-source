// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Sign in with Discord in the launcher: brings a player's Guardian to another PC, and ties the one on this PC to the account (issueKey).
// Contract (pinned with the launcher, tools/launcher/README.md):
//   POST /api/tester/link             [Bearer <the launcher's own key>] -> 200 {code,link,poll,interval,expires_in} | 429 rate_limited | 503 paused
//   GET  /api/tester/link/open?c=     -> 302 to Discord's sign-in (scope identify)
//   GET  /api/tester/link/callback    <- Discord; checks the account, then asks "Sign in the launcher showing CODE?"
//                                        (a browser signing in to the website comes back here too: web-session.mjs)
//   POST /api/tester/link/confirm     <- that page's form (same origin only)
//   GET  /api/tester/link/poll        Bearer <poll> -> 202 pending | 200 {key} once | 403 role_missing/declined | 410 expired
//                                      | 429 limited (3 sign-ins a day) or rate_limited (Retry-After) | 503 paused
// The page shows the launcher's code and asks before a key is made, so a link someone else sends can't put your key in
// their launcher unnoticed. Only SHA-256 hashes of the link, poll and confirm tokens are stored; the key is made at the
// poll and never stored. Rows live 10 minutes (pruned by the daily cron). Secrets: DISCORD_CLIENT_ID, DISCORD_CLIENT_SECRET.
import {sha256,issueKey,quietTester} from './tester-keys.mjs';
import {overLimit,playerStanding} from './tester-relay.mjs';

export const ORIGIN='https://d1reimagined.com';
const LIFE=600,INTERVAL=3;
const CODE_ABC='0123456789ABCDEFGHJKMNPQRSTVWXYZ';
export const b64url=n=>btoa(String.fromCharCode(...crypto.getRandomValues(new Uint8Array(n)))).replace(/\+/g,'-').replace(/\//g,'_').replace(/=+$/,'');
const newCode=()=>{const b=crypto.getRandomValues(new Uint8Array(8));const s=[...b].map(x=>CODE_ABC[x&31]).join('');return s.slice(0,4)+'-'+s.slice(4);};
const TOKEN=/^[A-Za-z0-9_-]{22,43}$/;
export const callback=()=>ORIGIN+'/api/tester/link/callback';

const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});
export const page=(status,title,body)=>new Response(`<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="robots" content="noindex"><title>${title} | Project Tiger</title><link rel="stylesheet" href="/assets/site.css"></head><body><main class="page"><section class="section"><h1>${title}</h1>${body}</section></main></body></html>`,{status,headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store','X-Robots-Tag':'noindex'}});
const note=outcome=>console.log(JSON.stringify({event:'tester_link',outcome}));// never a token, key, IP or Discord id
export const enabled=env=>env.TESTER_HOSTED_ENABLED==='1'&&!!env.DISCORD_CLIENT_ID&&!!env.DISCORD_CLIENT_SECRET;
const fresh=(row,now)=>row&&now-Date.parse(row.created_at)<=LIFE*1000;

async function start(request,env,now){
 const wait=await overLimit(env,request.headers.get('cf-connecting-ip')||'unknown','',now,{bucket:'tln',perIp:30}).catch(()=>0);
 if(wait){note('rate_limited');return answer(429,{error:'rate_limited',message:'Too many sign-ins from here. Try again later.'},{'Retry-After':String(wait)});}
 if(!enabled(env)){note('paused');return answer(503,{error:'paused',message:'Sign-in is switched off for now. You can play without it: press Play.'});}
 const auth=request.headers.get('authorization')||'',quiet=auth.startsWith('Bearer ')?await quietTester(env,auth.slice(7).trim()):null;
 const poll=b64url(32),web=b64url(16),code=newCode();
 await env.DB.prepare('INSERT INTO tester_links(poll_sha256,web_sha256,code,created_at,tester) VALUES(?,?,?,?,?)').bind(await sha256(poll),await sha256(web),code,new Date(now).toISOString(),quiet).run();
 note('started');
 return answer(200,{code,link:`${ORIGIN}/api/tester/link/open?c=${web}`,poll,interval:INTERVAL,expires_in:LIFE});
}

async function byWeb(env,web,now){
 if(!TOKEN.test(web||''))return null;
 const row=await env.DB.prepare('SELECT * FROM tester_links WHERE web_sha256=?').bind(await sha256(web)).first();
 return fresh(row,now)?row:null;
}
const expiredPage=()=>page(410,'This sign-in has expired','<p>Go back to the launcher and press <strong>Sign in with Discord</strong> again.</p>');

async function open(url,env,now){
 const web=url.searchParams.get('c');
 if(!enabled(env))return page(503,'Sign-in is switched off','<p>You can play without it: go back to the launcher and press Play.</p>');
 if(!await byWeb(env,web,now))return expiredPage();
 const q=new URLSearchParams({client_id:env.DISCORD_CLIENT_ID,response_type:'code',scope:'identify',redirect_uri:callback(),state:web,prompt:'none'});
 return new Response(null,{status:302,headers:{Location:'https://discord.com/oauth2/authorize?'+q,'Cache-Control':'no-store'}});
}

export async function discordUser(env,code,load){
 try{
  const t=await load('https://discord.com/api/v10/oauth2/token',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
   body:new URLSearchParams({grant_type:'authorization_code',code,redirect_uri:callback(),client_id:env.DISCORD_CLIENT_ID,client_secret:env.DISCORD_CLIENT_SECRET}),signal:AbortSignal.timeout(5000)});
  if(!t.ok)return '';
  const token=(await t.json())?.access_token;if(typeof token!=='string'||!token)return '';
  const me=await load('https://discord.com/api/v10/users/@me',{headers:{Authorization:'Bearer '+token},signal:AbortSignal.timeout(5000)});
  if(!me.ok)return '';
  const id=(await me.json())?.id;return /^\d{17,20}$/.test(id||'')?id:'';
 }catch{return '';}
}

async function signedIn(url,env,now,load){
 const web=url.searchParams.get('state'),code=url.searchParams.get('code')||'';
 const row=await byWeb(env,web,now);
 if(!row)return expiredPage();
 if(!code||!/^[A-Za-z0-9]{10,64}$/.test(code)){note('cancelled');return page(400,'Sign-in cancelled','<p>Nothing was changed. Go back to the launcher.</p>');}
 const user=await discordUser(env,code,load);
 if(!user){note('discord_failed');return page(502,'Discord didn’t answer','<p>Try again in a minute: go back to the launcher and press <strong>Sign in with Discord</strong>.</p>');}
 const role=await playerStanding(env,user,load);
 if(role==='missing'){
  await env.DB.prepare('UPDATE tester_links SET outcome=? WHERE poll_sha256=?').bind('role_missing',row.poll_sha256).run();
  note('role_missing');
  return page(403,'You’re not in the Discord server','<p>Join the Project Tiger Discord, then sign in again.</p>');
 }
 if(role!=='ok'){note('role_unchecked');return page(503,'We couldn’t check your account','<p>Try again in a few minutes.</p>');}
 const confirm=b64url(16);
 await env.DB.prepare('UPDATE tester_links SET discord_user=?,confirm_sha256=? WHERE poll_sha256=?').bind(user,await sha256(confirm),row.poll_sha256).run();
 const hidden=`<input type="hidden" name="state" value="${web}"><input type="hidden" name="confirm" value="${confirm}">`;
 return page(200,'Sign in the launcher?',`<p>The launcher shows this code:</p><p class="lead"><strong>${row.code}</strong></p><p>Only go on if it is the same code and it is your own launcher. If you have a Guardian on our servers already, this PC plays with it.</p>`+
  `<form method="post" action="/api/tester/link/confirm">${hidden}<button class="button" name="choice" value="give">Sign in</button> <button class="button" name="choice" value="no">Not me</button></form>`);
}

async function confirmed(request,env,now){
 if(request.method!=='POST')return page(405,'Not here','<p>Go back to the launcher.</p>');
 if(request.headers.get('origin')!==ORIGIN){note('cross_site');return page(403,'Not allowed','<p>Go back to the launcher and try again.</p>');}
 const f=await request.formData().catch(()=>null);
 const row=await byWeb(env,f?.get('state'),now),confirm=String(f?.get('confirm')||'');
 if(!row||!row.confirm_sha256||row.outcome||!TOKEN.test(confirm)||await sha256(confirm)!==row.confirm_sha256)return expiredPage();
 const give=f.get('choice')==='give';
 await env.DB.prepare('UPDATE tester_links SET outcome=? WHERE poll_sha256=?').bind(give?'approved':'declined',row.poll_sha256).run();
 note(give?'approved':'declined');
 return give?page(200,'Done','<p>You are signed in. Go back to the launcher and press Play; you can close this page.</p>')
  :page(200,'Not signed in','<p>Nothing was changed. You can close this page.</p>');
}

async function poll(request,env,now){
 const auth=request.headers.get('authorization')||'';
 const token=auth.startsWith('Bearer ')?auth.slice(7).trim():'';
 const wait=await overLimit(env,request.headers.get('cf-connecting-ip')||'unknown','',now,{bucket:'tlp',perIp:1200}).catch(()=>0);
 if(wait)return answer(429,{error:'rate_limited'},{'Retry-After':String(wait)});
 if(!enabled(env))return answer(503,{error:'paused',message:'Sign-in is switched off for now. You can play without it: press Play.'});
 const gone=()=>answer(410,{error:'expired',message:'This sign-in has expired. Press Sign in with Discord again.'});
 if(!/^[A-Za-z0-9_-]{43}$/.test(token))return gone();
 const h=await sha256(token),row=await env.DB.prepare('SELECT * FROM tester_links WHERE poll_sha256=?').bind(h).first();
 const drop=()=>env.DB.prepare('DELETE FROM tester_links WHERE poll_sha256=?').bind(h).run();
 if(!row)return gone();
 if(!fresh(row,now)){await drop();return gone();}
 if(row.outcome==='role_missing'){await drop();return answer(403,{error:'role_missing',message:'Your Discord account isn’t in the Project Tiger Discord. Join it, then sign in again.'});}
 if(row.outcome==='declined'){await drop();return answer(403,{error:'declined',message:'The sign-in was turned down on the website. Nothing was changed.'});}
 if(row.outcome!=='approved'||!row.discord_user)return answer(202,{status:'pending'});
 await drop();
 const issued=await issueKey(env,row.discord_user,now,row.tester);
 if(issued.limited){note('limited');return answer(429,{error:'limited',message:'You have signed in 3 times in the last 24 hours. Try again tomorrow.'});}
 note('key_given');
 return answer(200,{key:issued.key});
}

export async function testerLink(request,env,{now=Date.now(),load=fetch}={}){
 const url=new URL(request.url),p=url.pathname;
 if(p==='/api/tester/link')return request.method==='POST'?start(request,env,now):answer(405,{error:'method'});
 if(p==='/api/tester/link/poll')return request.method==='GET'?poll(request,env,now):answer(405,{error:'method'});
 if(p==='/api/tester/link/open')return open(url,env,now);
 if(p==='/api/tester/link/callback')return signedIn(url,env,now,load);
 if(p==='/api/tester/link/confirm')return confirmed(request,env,now);
 return answer(404,{error:'not_found'});
}

export const pruneTesterLinks=(env,now=Date.now())=>env.DB.prepare('DELETE FROM tester_links WHERE created_at < ?').bind(new Date(now-3600000).toISOString()).run();
