// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Signing in to the website with a Project Tiger account, for the players' pages (worker/companion.mjs), and what the page /account does.
// A session lasts 24 hours; the table has only the SHA-256 of its token. A form is taken from our own origin only, and one of a signed-in
// page carries a token made from the session's. Nothing here logs a token, a name or an address.
import {sha256} from './tester-keys.mjs';
import {accountsOn,barred,changePassword,checkPassword,deleteLogin,resetPassword,signOutEverywhere} from './player-accounts.mjs';
import {readLimited} from './validation.mjs';

const ORIGIN='https://d1reimagined.com',LIFE=86400,SESSION='__Host-pt_session',TOKEN_RE=/^[A-Za-z0-9_-]{43}$/;
const note=outcome=>console.log(JSON.stringify({event:'web_session',outcome}));
const newToken=()=>btoa(String.fromCharCode(...crypto.getRandomValues(new Uint8Array(32)))).replace(/\+/g,'-').replace(/\//g,'_').replace(/=+$/,'');
const cookie=(value,age)=>`${SESSION}=${value}; Path=/; Max-Age=${age}; HttpOnly; Secure; SameSite=Lax`;
const go=(to,set)=>new Response(null,{status:303,headers:{Location:to,'Cache-Control':'no-store',...set?{'Set-Cookie':set}:{}}});
const PAGES=new Set(['clans','guardian','fireteams']);

/** Who is signed in: {token (hashed), csrf, name, name_lc, tester, me: their Guardian {account,name} or null}, or null. */
export async function webSession(request,env,now=Date.now()){
 const token=(request.headers.get('cookie')||'').split(/;\s*/).find(c=>c.startsWith(SESSION+'='))?.slice(SESSION.length+1)||'';
 if(!TOKEN_RE.test(token)||!accountsOn(env))return null;
 const hash=await sha256(token),row=await env.DB.prepare('SELECT l.name,l.name_lc,l.tester,a.account,a.name guardian FROM player_sessions s JOIN player_logins l ON l.name_lc=s.login LEFT JOIN tester_accounts a ON a.tester=l.tester WHERE s.token_sha256=? AND s.expires_at>?').bind(hash,new Date(now).toISOString()).first();
 if(!row||await barred(env,row.tester))return null;
 return {token:hash,csrf:await sha256('csrf|'+token),name:row.name,name_lc:row.name_lc,tester:row.tester,me:row.account?{account:row.account,name:row.guardian}:null};
}

/** The fields of a form that our own page sent (`session`: this session's own), or null for anything else. */
export async function webForm(request,session){
 if(request.headers.get('origin')!==ORIGIN)return null;
 const form=new URLSearchParams(new TextDecoder().decode(await readLimited(request,4096)));
 return !session||await sha256(form.get('csrf')||'')===await sha256(session.csrf)?form:null;
}

/** A form of /account: a Response, or {status,message} that went wrong, or {name,recovery} to show once. */
export async function accountForm(request,env,session,now=Date.now()){
 const to=new URL(request.url).searchParams.get('to'),form=await webForm(request,session),get=k=>form.get(k)||'';
 if(!form)return {status:403,message:'That did not come from this page. Try again.'};
 if(!accountsOn(env))return {status:503,message:'Project Tiger accounts are not switched on yet.'};
 const action=get('action'),done=r=>{note(r.error||action);return r;};
 if(action==='sign-in'){
  const r=await checkPassword(env,request,get('name'),get('password'),now);
  if(!r.login)return done(r);
  const token=newToken();
  await env.DB.prepare('INSERT INTO player_sessions(token_sha256,login,expires_at) VALUES(?,?,?)').bind(await sha256(token),r.login.name_lc,new Date(now+LIFE*1000).toISOString()).run();
  return done(go(PAGES.has(to)?'/'+to:'/account',cookie(token,LIFE)));
 }
 if(action==='reset')return done(await resetPassword(env,request,{name:get('name'),code:get('code'),password:get('new')},now));
 if(!session)return {status:401,message:'You are not signed in any more. Sign in again.'};
 if(action==='sign-out'){
  await env.DB.prepare('DELETE FROM player_sessions WHERE token_sha256=?').bind(session.token).run();
  return done(go('/account?done=sign-out',cookie('',0)));
 }
 if(action==='sign-out-all'){await signOutEverywhere(env,session,now);return done(go('/account?done=sign-out-all',cookie('',0)));}
 if(action!=='change'&&action!=='delete')return {status:400,message:'That request was not understood.'};
 const r=await checkPassword(env,request,session.name,get('password'),now);
 if(!r.login)return done(r.error==='wrong'?{...r,message:'That is not your password.'}:r);
 if(action==='delete'){await deleteLogin(env,r.login);return done(go('/account?done=delete',cookie('',0)));}
 const changed=await changePassword(env,r.login,get('new'),session.token);
 return done(changed.error?changed:go('/account?done=change'));
}

export const pruneWebSessions=(env,now=Date.now())=>env.DB.prepare('DELETE FROM player_sessions WHERE expires_at<=?').bind(new Date(now).toISOString()).run();
