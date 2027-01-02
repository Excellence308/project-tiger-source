// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// The players' pages: /clans, /week, /guardian, /fireteams and /account. scripts/build.mjs makes each page with an empty <div data-companion>, filled here
// for whoever asks. Plain HTML and forms, so they work without a script: a form posts to its own page, which answers
// with a redirect (?done=) or with itself and what went wrong.
// Signed out, no page shows a player's name. Everything a player typed goes through escape().
import {clanState,clanAction} from './clans.mjs';
import {rotation} from './friends.mjs';
import {guardiansOf} from './guardians.mjs';
import {fireteams,fireteamAction,ACTIVITY_MAX,NOTE_MAX,MOST_WANTED} from './fireteams.mjs';
import {eventsFrom} from './patrol-events.mjs';
import {overLimit} from './tester-relay.mjs';
import {webSession,webForm,accountForm} from './web-session.mjs';

const PER_SESSION_HOUR=120,PER_IP_HOUR=600,EVENT_HOURS=2;
const escape=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const CLAN_ACTIONS=new Set(['create','join','leave','invite','kick','open','close']);

const form=(s,path,action,inner)=>`<form class="web-form" method="post" action="${path}"><input type="hidden" name="csrf" value="${s.csrf}"><input type="hidden" name="action" value="${action}">${inner}</form>`;
const button=(text,primary)=>`<button class="button${primary?' primary':' sm'}">${text}</button>`;
const hidden=(name,value)=>`<input type="hidden" name="${name}" value="${escape(value)}">`;
const field=(id,label,attributes,name=id,autocomplete='off')=>`<label for="${id}">${label}</label><input id="${id}" name="${name}" required autocomplete="${autocomplete}" ${attributes}>`;
const table=(heads,rows,label)=>`<div class="ledger" role="region" aria-label="${label}" tabindex="0"><table><thead><tr>${heads.map(h=>`<th scope="col">${h}</th>`).join('')}</tr></thead><tbody>${rows.map(([first,...rest])=>`<tr><th scope="row">${first}</th>${rest.map(c=>`<td>${c}</td>`).join('')}</tr>`).join('')}</tbody></table></div>`;

// The visitor's own time zone, as Cloudflare knows it for the connection. Not stored.
export function zoneOf(request){
 const zone=request.cf?.timezone||'UTC';
 try{new Intl.DateTimeFormat('en-GB',{timeZone:zone});return zone;}catch{return 'UTC';}
}
const time=(at,zone,options)=>`<time datetime="${new Date(at).toISOString()}">${new Intl.DateTimeFormat('en-GB',{timeZone:zone,...options}).format(at)}</time>`;
const CLOCK={hour:'2-digit',minute:'2-digit'},DAY={weekday:'long',day:'numeric',month:'long',...CLOCK};

const signInBar=(s,page)=>!s?`<div class="actions"><a class="button primary" href="/account?to=${page}" rel="nofollow">Sign in</a></div><p class="caption">With your Project Tiger account.</p>`
 :`<form class="web-form web-who" method="post" action="/account">${hidden('csrf',s.csrf)}${hidden('action','sign-out')}<span>Signed in as <strong>${escape(s.name)}</strong></span>${button('Sign out')}</form>${s.me?'':'<p class="notice">You have no Guardian on our servers yet. Open the launcher, choose Our servers and press Play once, then reload this page.</p>'}`;

const clans={
 done:{create:'Your clan is there.',join:'You’re in.',leave:'You left your clan.',invite:'Invited. They join from this page, the launcher or Discord.',kick:'Done.',open:'Anyone can join your clan now.',close:'Your clan is by invitation now.'},
 async act(env,s,fields,{now}){
  const action=fields.get('action');
  if(!CLAN_ACTIONS.has(action))return 'That request was not understood.';
  return clanAction(env,s.me.account,action,{name:fields.get('name')||'',tag:fields.get('tag')||''},now);
 },
 async view(env,s,{now}){
  const {clan,invites,clans:all}=await clanState(env,s?.me?.account||'',now),path='/clans',act=(action,inner)=>form(s,path,action,inner);
  let mine='';
  if(s?.me&&clan){
   const count=`${clan.members.length} member${clan.members.length===1?'':'s'}`;
   mine=`<h2>${escape(clan.name)} [${escape(clan.tag)}]</h2><p>${count}, ${clan.open?'open to everyone':'by invitation'}.</p>`+
    table(['Guardian','Role','Now',...clan.founder?['Change']:[]],clan.members.map(m=>[escape(m.name),m.founder?'Founder':'',m.online?'Online':'',
     ...clan.founder?[m.founder?'':act('kick',hidden('name',m.name)+`<button class="button sm" aria-label="Put ${escape(m.name)} out of the clan">Put out</button>`)]:[]]),'Members of your clan')+
    (clan.founder?`<h3>Invite a Guardian</h3>${act('invite',field('name','Their Guardian name','maxlength="16"')+button('Invite',true))}${act(clan.open?'close':'open',`<p>${clan.open?'Anyone can join now.':'Only Guardians you invited can join now.'}</p>`+button(clan.open?'Let in by invitation only':'Open it to everyone'))}`:'')+
    `<details><summary>Leave this clan</summary>${act('leave',`<p>${clan.members.length===1&&clan.founder?'You are the last one: the clan goes with you.':clan.founder?'Whoever joined first after you becomes its founder.':'You can join again if it is open or you are invited.'}</p>`+button('Leave the clan'))}</details>`;
  }else if(s?.me){
   mine=`<h2>You are in no clan</h2>${invites.length?`<h3>Your invitations</h3>${invites.map(i=>act('join',hidden('name',i)+`<p><strong>${escape(i)}</strong></p><button class="button sm" aria-label="Join ${escape(i)}">Join</button>`)).join('')}`:''}`+
    `<h3>Make a clan</h3>${act('create',field('name','Name, 3 to 26 letters, numbers or spaces','minlength="3" maxlength="26"')+field('tag','Tag, 1 to 4 letters or numbers','maxlength="4" pattern="[A-Za-z0-9]{1,4}"')+button('Make the clan',true))}`;
  }
  const canJoin=s?.me&&!clan;
  return mine+`<h2>All clans</h2>`+table(['Clan','Tag','Joining','Members',...canJoin?['Join']:[]],all.map(c=>[escape(c.name),escape(c.tag),c.open?'Open':'By invitation',c.members,
    ...canJoin?[c.open?act('join',hidden('name',c.name)+`<button class="button sm" aria-label="Join ${escape(c.name)}">Join</button>`):'']:[]]),'All clans')+
   '<p class="caption">At most the 30 biggest. The game shows a new clan the next time you sign in to it.</p>';
 }
};

const week={
 async view(env,s,{now,zone}){
  const {week_start,items}=await rotation(now).json(),start=Date.parse(week_start);
  const events=eventsFrom(Math.floor(now/1000),EVENT_HOURS*3600),on=events.filter(e=>e.at*1000<=now),next=events.filter(e=>e.at*1000>now);
  const rows=(list,when)=>list.map(e=>[escape(e.area),escape(e.planet),escape(e.kind),when(e)]);
  return `<p>Times are for ${escape(zone.replaceAll('_',' '))}, worked out at ${time(now,zone,CLOCK)}. Reload for newer ones.</p>`+
   `<h2>This week’s rotation</h2><p>From ${time(start,zone,DAY)} to ${time(start+7*86400000,zone,DAY)}.</p>`+
   (items.length?`<ul>${items.map(i=>`<li>${i.kind?escape(i.kind)+': ':''}<strong>${escape(i.name)}</strong></li>`).join('')}</ul>`:'<p class="notice">Our servers do not report what is in the rotation yet.</p>')+
   `<h2>On patrol now</h2>${on.length?table(['Area','Planet','Event','Until'],rows(on,e=>time(e.until*1000,zone,CLOCK)),'Patrol events now'):'<p>Nothing right now.</p>'}`+
   `<h2>Coming up</h2><p>The next ${EVENT_HOURS} hours on our servers. Be in the area when an event comes.</p>${table(['Area','Planet','Event','Comes at'],rows(next,e=>time(e.at*1000,zone,CLOCK)),'Patrol events coming up')}`;
 }
};

const guardian={
 noindex:true,
 done:{},
 act:()=>'That request was not understood.',
 async view(env,s,{zone}){
  if(!s?.me)return s?'':'<p>Sign in to see your own Guardians on our servers: class, level, Light, what they wear, faction ranks, quests, bounties and the raids and strikes they finished. Nobody else sees them here.</p>';
  const mine=await guardiansOf(env,s.me.account);
  if(!mine)return '<p class="notice">Nothing of your Guardian has arrived here yet. It comes some minutes after you played on our servers.</p>';
  const names=list=>list.length?`<ul>${list.map(x=>`<li>${escape(x)}</li>`).join('')}</ul>`:'<p>None.</p>';
  return mine.guardians.map((g,i)=>`<section aria-labelledby="guardian-${i}"><h2 id="guardian-${i}">${escape(g.class||'Guardian')}</h2><p>Level ${g.level}${g.light===null?'':`, Light ${g.light}`}</p>`+
   `<h3>Worn</h3>${g.gear.length?table(['Slot','Item'],g.gear.map(row=>row.map(escape)),'Worn gear'):'<p>Nothing.</p>'}`+
   `<h3>Faction ranks</h3>${g.factions.length?table(['Faction','Rank'],g.factions.map(row=>row.map(escape)),'Faction ranks'):'<p>None yet.</p>'}`+
   `<h3>Quests</h3>${names(g.quests)}<h3>Bounties</h3>${names(g.bounties)}`+
   `<h3>Raids and strikes finished</h3>${g.finished.length?table(['Activity','Kind','Times'],g.finished.map(([kind,what,n])=>[escape(what),escape(kind),n]),'Raids and strikes finished'):'<p>None yet.</p>'}</section>`).join('')+
   `<p class="caption">As saved on our servers and sent here on ${time(Date.parse(mine.updated_at),zone,DAY)}. Only you see this page.</p>`;
 }
};

const teams={
 noindex:true,
 done:{post:'Your post is up.',join:'You joined. Meet them in the game.',leave:'You left.',close:'Your post is down.'},
 act:(env,s,fields,ctx)=>fireteamAction(env,s.me.account,fields,ctx),
 async view(env,s,{now,zone}){
  if(!s?.me)return s?'':'<p>Sign in to see who is looking for players on our servers, join them, or post what you want to play.</p>';
  const all=await fireteams(env,s.me.account,now),own=all.some(p=>p.mine),act=(action,inner)=>form(s,'/fireteams',action,inner);
  const when=p=>p.starts==='tonight'?`Tonight, from ${time(Date.parse(p.starts_at),zone,DAY)}`:Date.parse(p.starts_at)<=now?'Now':time(Date.parse(p.starts_at),zone,DAY);
  const change=p=>p.mine?act('close','<button class="button sm">Take it down</button>'):p.joined?act('leave',hidden('id',p.id)+`<button class="button sm" aria-label="Leave ${escape(p.name)}’s fireteam">Leave</button>`)
   :p.members.length<p.wanted?act('join',hidden('id',p.id)+`<button class="button sm" aria-label="Join ${escape(p.name)}’s fireteam">Join</button>`):'Full';
  const choice=(value,label,more='')=>`<label><input type="radio" name="starts" value="${value}"${more}> ${label}</label>`;
  return `<h2>Looking for players</h2>`+(all.length?table(['What','When','Who','Joined','Change'],all.map(p=>[`${escape(p.activity)}${p.note?`<br><span class="caption">${escape(p.note)}</span>`:''}`,`${when(p)}<br><span class="caption">ends ${time(Date.parse(p.ends_at),zone,DAY)}</span>`,escape(p.name),`${p.members.length} of ${p.wanted}${p.members.length?': '+p.members.map(escape).join(', '):''}`,change(p)]),'Open posts'):'<p>Nobody is looking right now.</p>')+
   `<p class="caption">Times are for ${escape(zone.replaceAll('_',' '))}.</p>`+
   (own?'':`<h2>Post your own</h2>${act('post',field('activity','What do you want to play?',`minlength="3" maxlength="${ACTIVITY_MAX}"`)+
    `<fieldset><legend>When</legend>${choice('now','Now',' checked')}${choice('tonight','Tonight, from 19:00')}${choice('at','At this time:')}<label for="at">Day and time</label><input id="at" name="at" type="datetime-local"></fieldset>`+
    field('zone','Your time zone',`value="${escape(zone)}" maxlength="40"`)+field('wanted','How many players do you look for?',`type="number" min="1" max="${MOST_WANTED}" value="2"`)+
    `<label for="note">Note, if you like (one line)</label><input id="note" name="note" maxlength="${NOTE_MAX}" autocomplete="off">`+button('Post',true))}<p class="caption">A post ends by itself: 2 hours after its start, or 5 hours for tonight. Signed-in players see it with your Guardian’s name.</p>`);
 }
};

// The Project Tiger account itself (web-session.mjs does what its forms ask). Accounts are made in the launcher, which knows the Guardian.
const LOST='<p>If you lose both the password and the recovery code, nobody can get into the account any more, not even we.</p>';
const password=(id,label,name,isNew)=>field(id,label,`type="password" maxlength="128"${isNew?' minlength="10"':''}`,name,isNew?'new-password':'current-password');
const loginName=id=>field(id,'Account name','maxlength="16" autocapitalize="none" spellcheck="false"','name','username');
const account={
 noindex:true,
 done:{'sign-out':'You are signed out.','sign-out-all':'You are signed out on all PCs and in all browsers.',change:'Your password is changed.','delete':'Your account is deleted. Your Guardian stays stored, and PCs that are signed in play on with it.'},
 view(env,s,{to}){
  if(!s)return `<form class="web-form" method="post" action="/account${to?'?to='+encodeURIComponent(to):''}">${hidden('action','sign-in')}${loginName('name')}${password('password','Password','password')}${button('Sign in',true)}</form>`+
   `<p class="caption">This sets a sign-in cookie for 24 hours (<a href="/privacy.html">privacy</a>).</p>`+
   `<h2>No account yet?</h2><p>You need none to play. An account keeps your Guardian so that you can play it on another PC, and opens the players’ pages here. Make one in the launcher: Options, Servers, Project Tiger account (not there? Update the launcher). It is a name and a password, nothing else.</p>`+
   `<details><summary>Forgot your password?</summary><p>Use the recovery code you got with your account. You are then signed out everywhere.</p>${LOST}<form class="web-form" method="post" action="/account">${hidden('action','reset')}${loginName('reset-name')}${field('code','Recovery code','maxlength="40" autocapitalize="characters" spellcheck="false"')}${password('reset-new','New password, at least 10 characters','new',true)}${button('Set the new password',true)}</form></details>`;
  return `<h2>Change your password</h2>${form(s,'/account','change',password('password','Password now','password')+password('new','New password, at least 10 characters','new',true)+button('Change it',true))}`+
   `<h2>Sign out on all PCs</h2>${form(s,'/account','sign-out-all','<p>Every PC and browser has to sign in again. A game that is running may lose its connection.</p>'+button('Sign out on all PCs'))}`+
   `<h2>Delete your account</h2><details><summary>Delete it</summary>${form(s,'/account','delete','<p>The name and the password are deleted at once. Your Guardian stays stored, and PCs that are signed in play on with it. On any other PC you can’t get it back.</p>'+password('delete-password','Password','password')+button('Delete my account'))}</details>`;
 }
};
const recovered=r=>`<p class="notice" role="status">The new password is set, ${escape(r.name)}. This is your new recovery code. It is shown only now and the old one no longer works, so write it down:</p><p class="lead"><strong>${escape(r.recovery)}</strong></p>${LOST}<div class="actions"><a class="button primary" href="/account">Sign in</a></div>`;

const pages={'/account':account,'/clans':clans,'/week':week,'/guardian':guardian,'/fireteams':teams};
export const isCompanion=path=>Object.hasOwn(pages,path);

const text=(status,message)=>new Response(message,{status,headers:{'Content-Type':'text/plain; charset=utf-8','Cache-Control':'no-store'}});
export async function companion(request,env,{now=Date.now()}={}){
 const url=new URL(request.url),path=url.pathname,page=pages[path],post=request.method==='POST';
 const real=url.hostname==='d1reimagined.com';// preview hosts run on the real database: nobody is signed in there
 if(!['GET','HEAD'].includes(request.method)&&!(post&&(page.act||page===account)&&real))return text(405,'This page does not take that.');
 const own=page===account,s=(page.act||own)&&real?await webSession(request,env,now):null,zone=zoneOf(request),ip=request.headers.get('cf-connecting-ip')||'unknown';
 let status=200,wrong='',once='';
 if(post&&own){
  const r=await accountForm(request,env,s,now);
  if(r instanceof Response)return r;
  if(r.recovery)once=recovered(r);else [status,wrong]=[r.status,r.message];
 }else if(post){
  const fields=s&&await webForm(request,s);
  if(!s)[status,wrong]=[401,'You are not signed in any more. Sign in again.'];
  else if(!fields)[status,wrong]=[403,'That did not come from this page. Try again.'];
  else if(!s.me)[status,wrong]=[403,'You need a Guardian on our servers for that.'];
  else if(await overLimit(env,ip,s.token,now,{bucket:'wfo',perKey:PER_SESSION_HOUR,perIp:PER_IP_HOUR}).catch(()=>0))[status,wrong]=[429,'Too many tries. Wait a while and try again.'];
  else{
   wrong=await page.act(env,s,fields,{now,ip});
   if(!wrong)return new Response(null,{status:303,headers:{Location:`${path}?done=${fields.get('action')}`,'Cache-Control':'no-store'}});
   status=400;
  }
 }
 const done=url.searchParams.get('done'),said=wrong?`<p class="notice" role="alert">${escape(wrong)}</p>`:page.done&&Object.hasOwn(page.done,done||'')?`<p class="notice" role="status">${page.done[done]}</p>`:'';
 const body=once||said+(page.act&&real||own&&s?signInBar(s,path.slice(1)):'')+await page.view(env,s,{now,zone,to:url.searchParams.get('to')||''});
 const asset=await env.ASSETS.fetch(new Request(new URL(path+'/index.html',url),{headers:{Accept:'text/html'}}));
 if(!asset.ok)return asset;
 const html=(await asset.text()).replace('<div data-companion></div>',()=>`<div data-companion>${body}</div>`);
 return new Response(request.method==='HEAD'?null:html,{status,headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':page.act||own?'private, no-store':'private, max-age=60',...page.noindex?{'X-Robots-Tag':'noindex'}:{}}});
}
