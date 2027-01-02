// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Clans on our servers: the name under a Guardian's own in the game, the tag, and the roster's Clan page.
//   GET  /api/clans -> {"clan":null|{"name","tag","open","founder":bool,"members":[{"name","founder","online"}]},"invites":["clan"],"clans":[{"name","tag","open","members":N}]}
//   POST /api/clans/create {"name","tag"} | join {"name"} | leave {} | invite {"name"} | kick {"name"} | open {} | close {}
//        -> 200 the same shape, or 4xx {"error":"text"}. Auth as /api/friends.
//   /clan in Discord does the same (clanInteraction), and so does the website's page /clans (companion.mjs).
//   GET  /api/internal/clans (Bearer TESTER_KEYS_TOKEN) -> {"clans":[{"id","name","tag","members":["name"]}]}, for the VPS's clans.tsv.
// An answer stays under the 16 KB the launcher reads, with 200 members too.
// The game has room for a name of 26 characters, a tag of 4 and 200 members. A founder who leaves hands over to whoever
// joined first; a clan nobody is left in goes, except the project's own (id 1).
import {authorizeTester} from './tester-relay.mjs';
import {accountOfMember} from './tester-account.mjs';

const FRESH_MS=150000,PER_KEY_HOUR=240,PER_IP_HOUR=600,MOST=200,OURS=1,EPHEMERAL=64;
const NAME=/^[A-Za-z0-9](?:[A-Za-z0-9 '&!.-]{1,24}[A-Za-z0-9!.])$/,TAG=/^[A-Za-z0-9]{1,4}$/;
const ACTIONS=new Set(['create','join','leave','invite','kick','open','close']);
const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});

const mine=(env,me)=>env.DB.prepare('SELECT c.*,m.role FROM clan_members m JOIN clans c ON c.id=m.clan WHERE m.account=?').bind(me).first();
const byName=(env,name)=>env.DB.prepare('SELECT * FROM clans WHERE name_lc=?').bind(name.toLowerCase()).first();
const guardian=(env,name)=>env.DB.prepare('SELECT account,name FROM tester_accounts WHERE name_lc=?').bind(name.toLowerCase()).first();

export async function clanState(env,me,now=Date.now()){
 const own=await mine(env,me);
 const members=own?(await env.DB.prepare(`SELECT a.name,m.role,p.account live FROM clan_members m JOIN tester_accounts a ON a.account=m.account
  LEFT JOIN presence p ON p.account=m.account AND p.seen_at>? WHERE m.clan=? ORDER BY m.role='founder' DESC,m.joined_at,a.name`).bind(new Date(now-FRESH_MS).toISOString(),own.id).all()).results||[]:[];
 const invites=(await env.DB.prepare('SELECT c.name FROM clan_invites i JOIN clans c ON c.id=i.clan WHERE i.account=? ORDER BY i.created_at LIMIT 20').bind(me).all()).results||[];
 const all=(await env.DB.prepare('SELECT c.name,c.tag,c.open,COUNT(a.account) n FROM clans c LEFT JOIN clan_members m ON m.clan=c.id LEFT JOIN tester_accounts a ON a.account=m.account GROUP BY c.id ORDER BY n DESC,c.id LIMIT 30').all()).results||[];
 return {clan:own?{name:own.name,tag:own.tag,open:!!own.open,founder:own.role==='founder',members:members.map(m=>({name:m.name,founder:m.role==='founder',online:!!m.live}))}:null,
  invites:invites.map(i=>i.name),clans:all.map(c=>({name:c.name,tag:c.tag,open:!!c.open,members:c.n}))};
}

// Who leaves last takes the clan along; a clan never stays without a founder but the project's.
const tidy=(env,clan)=>clan===OURS?[]:[
 env.DB.prepare("UPDATE clan_members SET role='founder' WHERE account=(SELECT account FROM clan_members WHERE clan=?1 ORDER BY joined_at,account LIMIT 1) AND NOT EXISTS(SELECT 1 FROM clan_members WHERE clan=?1 AND role='founder')").bind(clan),
 env.DB.prepare('DELETE FROM clan_invites WHERE clan=?1 AND NOT EXISTS(SELECT 1 FROM clan_members WHERE clan=?1)').bind(clan),
 env.DB.prepare('DELETE FROM clans WHERE id=?1 AND NOT EXISTS(SELECT 1 FROM clan_members WHERE clan=?1)').bind(clan)];

/** Do it for account `me`. Returns what went wrong, for the player to read, or nothing. */
export async function clanAction(env,me,action,{name='',tag=''}={},now=Date.now()){
 name=name.trim();tag=tag.trim();
 const at=new Date(now).toISOString(),own=await mine(env,me);
 const founder=()=>own?.role==='founder'?'':own?'Only the clan’s founder can do that.':'You are in no clan.';
 if(action==='create'){
  if(own)return `You are in ${own.name}. Leave it first.`;
  if(!NAME.test(name)||/ {2}/.test(name))return 'A clan’s name has 3 to 26 letters, numbers or spaces.';
  if(!TAG.test(tag))return 'A clan’s tag has 1 to 4 letters or numbers.';
  // The name is unique, and so is the member: two at once can't both win. A clan whose founder did not get in goes again.
  const made=await env.DB.prepare('INSERT INTO clans(name,name_lc,tag,open,created_at) VALUES(?,?,?,1,?) ON CONFLICT(name_lc) DO NOTHING RETURNING id').bind(name,name.toLowerCase(),tag,at).first();
  if(!made)return 'There is a clan with that name already.';
  await env.DB.batch([env.DB.prepare("INSERT INTO clan_members(account,clan,role,joined_at) VALUES(?,?,'founder',?) ON CONFLICT(account) DO NOTHING").bind(me,made.id,at),...tidy(env,made.id)]);
  return;
 }
 if(action==='join'){
  const clan=await byName(env,name);
  if(!clan)return 'There is no clan with that name.';
  if(own)return own.id===clan.id?'You are in that clan already.':`You are in ${own.name}. Leave it first.`;
  if(!clan.open&&!await env.DB.prepare('SELECT 1 FROM clan_invites WHERE clan=? AND account=?').bind(clan.id,me).first())return `${clan.name} is by invitation. Ask its founder.`;
  const r=await env.DB.prepare("INSERT INTO clan_members(account,clan,role,joined_at) SELECT ?1,?2,'member',?3 WHERE EXISTS(SELECT 1 FROM clans WHERE id=?2) AND (SELECT COUNT(*) FROM clan_members WHERE clan=?2)<?4 ON CONFLICT(account) DO NOTHING").bind(me,clan.id,at,MOST).run();
  if(!r.meta.changes)return `${clan.name} is full.`;
  await env.DB.prepare('DELETE FROM clan_invites WHERE account=?').bind(me).run();
  return;
 }
 if(action==='leave'){
  if(!own)return 'You are in no clan.';
  await env.DB.batch([env.DB.prepare('DELETE FROM clan_members WHERE account=?').bind(me),...tidy(env,own.id)]);
  return;
 }
 const no=founder();if(no)return no;
 if(action==='open'||action==='close'){await env.DB.prepare('UPDATE clans SET open=? WHERE id=?').bind(action==='open'?1:0,own.id).run();return;}
 const who=await guardian(env,name);
 if(!who)return 'No Guardian by that name.';
 const theirs=await mine(env,who.account);
 if(action==='invite'){
  if(theirs?.id===own.id)return `${who.name} is in your clan already.`;
  const n=await env.DB.prepare('SELECT COUNT(*) c FROM clan_invites WHERE clan=?').bind(own.id).first();
  if(n.c>=MOST)return 'Too many invitations are open.';
  await env.DB.prepare('INSERT INTO clan_invites(clan,account,created_at) VALUES(?,?,?) ON CONFLICT DO NOTHING').bind(own.id,who.account,at).run();
  return;
 }
 if(who.account===me)return 'To go yourself, leave the clan.';
 // An invitation that was not taken yet goes too.
 const out=await env.DB.batch([env.DB.prepare('DELETE FROM clan_members WHERE account=? AND clan=?').bind(who.account,own.id),env.DB.prepare('DELETE FROM clan_invites WHERE account=? AND clan=?').bind(who.account,own.id)]);
 if(!out.some(r=>r.meta.changes))return `${who.name} is not in your clan.`;
}

export async function testerClans(request,env,{now=Date.now(),load=fetch}={}){
 const url=new URL(request.url);
 if(url.hostname!=='d1reimagined.com')return answer(404,{error:'not_found'});// preview hosts never answer
 const action=url.pathname.slice('/api/clans'.length).replace(/^\//,''),post=ACTIONS.has(action);
 if(action&&!post)return answer(404,{error:'not_found'});
 if(request.method!==(post?'POST':'GET'))return answer(405,{error:'method_not_allowed'},{Allow:post?'POST':'GET'});
 const {row,note,response}=await authorizeTester(request,env,{now,load,bucket:'tcl',event:'tester_clans',perKey:PER_KEY_HOUR,perIp:PER_IP_HOUR,
  paused:()=>env.TESTER_HOSTED_ENABLED!=='1',tooMany:'Too many tries. Wait a few minutes and try again.'});
 if(response)return response;
 const me=(await env.DB.prepare('SELECT account FROM tester_accounts WHERE tester=?').bind(row.tester).first())?.account;
 if(!me){note('no_account');return answer(404,{error:'no_account'});}
 if(post){
  const text=await request.text().catch(()=>'');
  let body;try{body=text.length<=1024?JSON.parse(text||'{}'):null;}catch{body=null;}
  if(!body||typeof body!=='object'||Array.isArray(body)||Object.entries(body).some(([k,v])=>!['name','tag'].includes(k)||typeof v!=='string')){note('rejected');return answer(400,{error:'That request was not understood.'});}
  const wrong=await clanAction(env,me,action,body,now);
  if(wrong){note('rejected');return answer(400,{error:wrong});}
 }
 note(action||'ok');return answer(200,await clanState(env,me,now));
}

// /clan in Discord. The player is the Guardian of the tester key this Discord member holds.
const text=(name,description,max_length)=>({type:3,name,description,required:true,max_length});
export const clanCommand={name:'clan',description:'Your clan on our servers: make one, join one, see who is in it',options:[
 {type:1,name:'show',description:'Your clan and who is in it, your invitations, and every clan'},
 {type:1,name:'create',description:'Make a clan',options:[text('name','Its name, 3 to 26 characters',26),text('tag','1 to 4 letters or numbers',4)]},
 {type:1,name:'join',description:'Join a clan that is open or has invited you',options:[text('name','The clan’s name',26)]},
 {type:1,name:'leave',description:'Leave your clan'},
 {type:1,name:'invite',description:'Invite a Guardian to your clan (founder)',options:[text('name','Their Guardian name',16)]},
 {type:1,name:'kick',description:'Put a Guardian out of your clan, or take an invitation back (founder)',options:[text('name','Their Guardian name',16)]},
 {type:1,name:'open',description:'Let anyone join your clan (founder)'},
 {type:1,name:'close',description:'Only let in who you invited (founder)'}]};

const DONE={create:'Your clan is there.',join:'You’re in.',leave:'You left your clan.',invite:'Invited. They join with `/clan join`.',kick:'Done.',open:'Anyone can join your clan now.',close:'Your clan is by invitation now.'};
export async function clanInteraction(interaction,env,{now=Date.now()}={}){
 const say=content=>({type:4,data:{content:content.slice(0,1990),flags:EPHEMERAL,allowed_mentions:{parse:[]}}});
 const user=String(interaction.member?.user?.id||interaction.user?.id||''),sub=interaction.data?.options?.[0];
 const me=(await accountOfMember(env,user))?.account;
 if(!me)return say('You need a Guardian on our servers first: play there once, then press Sign in with Discord in the launcher.');
 const opt=k=>String(sub?.options?.find(o=>o.name===k)?.value||'');
 let first='';
 if(ACTIONS.has(sub?.name)){
  const wrong=await clanAction(env,me,sub.name,{name:opt('name'),tag:opt('tag')},now);
  if(wrong)return say(wrong);
  first=DONE[sub.name]+(['create','join','leave'].includes(sub.name)?' The game shows it the next time you sign in.':'')+'\n\n';
 }
 const {clan,invites,clans}=await clanState(env,me,now);
 const lines=[clan?`**${clan.name}** [${clan.tag}], ${clan.open?'open to all':'by invitation'}, ${clan.members.length} member${clan.members.length===1?'':'s'}\n`+
   clan.members.slice(0,40).map(m=>m.name+(m.founder?' (founder)':'')+(m.online?' • online':'')).join(', ')+(clan.members.length>40?' and more':''):'You are in no clan.'];
 if(invites.length)lines.push('Invited to: '+invites.slice(0,10).join(', '));
 if(sub?.name==='show'||!clan)lines.push('**Clans:** '+clans.slice(0,20).map(c=>`${c.name} [${c.tag}] ${c.members}${c.open?'':' (by invitation)'}`).join(' · '));
 return say(first+lines.join('\n\n'));
}

/** The VPS's clans.tsv. */
export async function clansFeed(env){
 const {results=[]}=await env.DB.prepare("SELECT c.id,c.name,c.tag,a.name who FROM clans c JOIN clan_members m ON m.clan=c.id JOIN tester_accounts a ON a.account=m.account ORDER BY c.id,m.role='founder' DESC,m.joined_at,a.name").all();
 const clans=new Map();
 for(const r of results)(clans.get(r.id)||clans.set(r.id,{id:r.id,name:r.name,tag:r.tag,members:[]}).get(r.id)).members.push(r.who);
 return {clans:[...clans.values()]};
}

// Members and invitations of accounts that no longer exist go with them (daily cron), and clans nobody is left in.
export async function pruneClans(env){
 const gone=(await env.DB.prepare('SELECT DISTINCT clan FROM clan_members WHERE account NOT IN (SELECT account FROM tester_accounts)').all()).results||[];
 await env.DB.batch([env.DB.prepare('DELETE FROM clan_members WHERE account NOT IN (SELECT account FROM tester_accounts)'),
  env.DB.prepare('DELETE FROM clan_invites WHERE account NOT IN (SELECT account FROM tester_accounts)'),...gone.flatMap(g=>tidy(env,g.clan))]);
}
