// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Who is who on our servers. The launcher keeps an identity (a "tester key", d1t_…) that no player asks for or sees.
//  - POST /api/tester/new -> 200 {"key","tester"}: the launcher's own at the first Play, for anybody. It is who you are, not a
//    permission. 403 refused (a banned player's address), 429 rate_limited (Retry-After), 503 paused. At most 5 an hour from one
//    address and TESTER_NEW_PER_DAY a day in all; "0" there switches new ones off. Every answer but 200 carries "message".
//  - Sign in with Discord (tester-link.mjs) ties it to a Discord account, or brings that account's Guardian to this PC.
//  - /tester-key: says that no key is needed.
//  - /revoke-tester-key user: or tester: (staff: Manage Server): switches every key of that player off.
//  - GET /api/internal/tester-keys (Bearer TESTER_KEYS_TOKEN): the active keys in the relay's keys.json format,
//    {"keys":[{"key_sha256","tester"[,"account","name","start"]}]} (the account fields when the tester has one).
//    The VPS pulls it every minute, and at once when somebody it does not know connects.
// Only the SHA-256 of a key is stored. tester is a random project id, stable per person, so the relay and its logs never
// see a Discord id. Revoked rows are deleted 30 days after revocation (pruneTesterKeys, daily cron).
export const SCOUT_ROLE_FALLBACK='1559642597973299200';
const ALPHABET='0123456789ABCDEFGHJKMNPQRSTVWXYZ',DAY=86400000,DAILY_LIMIT=3,EPHEMERAL=64;
const hex=buf=>[...new Uint8Array(buf)].map(b=>b.toString(16).padStart(2,'0')).join('');
export const sha256=async s=>hex(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(s)));
const base32=bytes=>{let bits=0,val=0,out='';for(const b of bytes){val=(val<<8)|b;bits+=8;while(bits>=5){out+=ALPHABET[(val>>>(bits-5))&31];bits-=5;}}if(bits)out+=ALPHABET[(val<<(5-bits))&31];return out;};
export const newKey=()=>'d1t_'+base32(crypto.getRandomValues(new Uint8Array(20)));// 160 bits
const newTesterId=()=>'t'+base32(crypto.getRandomValues(new Uint8Array(5))).toLowerCase();

export const testerKeyCommands=[
 {name:'tester-key',description:'A key, if your launcher still asks for one',dm_permission:false},
 {name:'revoke-tester-key',description:'Staff: sign a player out of our servers on every PC',dm_permission:false,default_member_permissions:'32',
  options:[{type:6,name:'user',description:'The player, when they signed in with Discord',required:false},
           {type:3,name:'tester',description:'Or their tester id from the dashboard or a report (t…)',required:false,max_length:16}]},
 {name:'tester-info',description:'Staff: who holds a tester id, or which tester id a member has',dm_permission:false,default_member_permissions:'32',
  options:[{type:3,name:'tester',description:'Tester id from the dashboard or a report (t…)',required:false,max_length:16},
           {type:6,name:'user',description:'A member, to find their tester id',required:false},
           {type:3,name:'at',description:'UTC time Play was pressed, e.g. 2026-12-07 19:59 (from a report or the dashboard)',required:false,max_length:25}]},
];

// Staff lookup: tester id <-> Discord member, from the key table only (sessions and reports stay on the VPS dashboard).
export async function testersAt(env,at){
 const m=/^(\d{4}-\d{2}-\d{2})[ T](\d{2}):(\d{2})(?::(\d{2}))?/.exec(at||'');
 if(!m)return 'Give the time as `2026-12-07 19:59` (UTC).';
 const t=Date.parse(`${m[1]}T${m[2]}:${m[3]}:${m[4]||'00'}Z`);if(!t)return 'That time could not be read.';
 const {results=[]}=await env.DB.prepare('SELECT u.tester,u.at,k.discord_user FROM tester_key_uses u LEFT JOIN (SELECT DISTINCT tester,discord_user FROM tester_keys) k ON k.tester=u.tester WHERE u.at BETWEEN ? AND ? ORDER BY u.at').bind(new Date(t-180000).toISOString(),new Date(t+180000).toISOString()).all();
 if(!results.length)return `Nobody pressed Play between ${new Date(t-180000).toISOString().slice(11,16)} and ${new Date(t+180000).toISOString().slice(11,16)} UTC.`;
 return [`Play pressed within 3 minutes of ${m[1]} ${m[2]}:${m[3]} UTC:`,
  ...results.slice(0,15).map(r=>`- ${r.at.slice(11,19)}: \`${r.tester}\` ${/^\d{17,20}$/.test(r.discord_user||'')?`<@${r.discord_user}>`:'(no Discord sign-in)'}`)].join('\n');
}

export async function testerInfo(env,{tester,user}){
 if(tester&&!/^t[0-9a-z]{8}$/.test(tester))return 'That is not a tester id (it looks like `t` and 8 letters or digits).';
 const {results=[]}=tester
  ?await env.DB.prepare('SELECT tester,discord_user,issued_at,revoked_at,role_ok_at FROM tester_keys WHERE tester=? ORDER BY issued_at DESC').bind(tester).all()
  :await env.DB.prepare('SELECT tester,discord_user,issued_at,revoked_at,role_ok_at FROM tester_keys WHERE discord_user=? ORDER BY issued_at DESC').bind(user).all();
 if(!results.length)return tester?`Nobody has tester id \`${tester}\`. Switched-off ones are deleted after 30 days.`:`<@${user}> has never signed in on our servers.`;
 const who=/^\d{17,20}$/.test(results[0].discord_user)?`<@${results[0].discord_user}> (id ${results[0].discord_user})`:'somebody who has not signed in with Discord';
 const day=t=>t?t.slice(0,16).replace('T',' ')+' UTC':'-';
 return [`Tester id \`${results[0].tester}\` belongs to ${who}.`,
  ...results.slice(0,5).map(r=>`- PC added ${day(r.issued_at)}: ${r.revoked_at?'switched off '+day(r.revoked_at):'**active**'}; Discord last checked ${day(r.role_ok_at)}`),
  ...await lastUses(env,results[0].tester),
  'Sessions and reports for this tester id are on the VPS dashboard.'].join('\n');
}

async function lastUses(env,tester){
 const {results=[]}=await env.DB.prepare('SELECT at FROM tester_key_uses WHERE tester=? ORDER BY at DESC LIMIT 5').bind(tester).all();
 return results.length?[`Last Play presses (UTC): ${results.map(r=>r.at.slice(0,16).replace('T',' ')).join(', ')}`]:['No Play presses recorded yet.'];
}

const say=(content)=>({type:4,data:{content,flags:EPHEMERAL,allowed_mentions:{parse:[]}}});

const answer=(status,body,headers={})=>new Response(JSON.stringify(body),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'no-store',...headers}});
const QUIET='quiet:';
// The address as a keyed hash: no address is stored, and without the secret none can be looked up. An IPv6 home is its first four groups.
export const seenFrom=(env,request)=>{const ip=request.headers.get('cf-connecting-ip')||'unknown';return sha256(`d1-seen|${env.TESTER_KEYS_TOKEN||''}|${ip.includes(':')?ip.split(':').slice(0,4).join(':'):ip}`).then(h=>h.slice(0,24));};

export async function testerNew(request,env,{now=Date.now()}={}){
 const note=outcome=>console.log(JSON.stringify({event:'tester_new',outcome}));// never the key, an address or a tester id
 if(new URL(request.url).hostname!=='d1reimagined.com')return answer(404,{error:'not_found'});// preview hosts never answer
 if(request.method!=='POST')return answer(405,{error:'method_not_allowed'},{Allow:'POST'});
 const perDay=Number(env.TESTER_NEW_PER_DAY)||0;
 if(env.TESTER_HOSTED_ENABLED!=='1'||!perDay){note('paused');return answer(503,{error:'paused',message:'Our servers take no new players right now. Check the Project Tiger Discord for news.'});}
 const from=await seenFrom(env,request),hour=Math.floor(now/3600000);
 const full=async(bucket,most)=>(await env.DB.prepare('INSERT INTO rate_limits(bucket,count) VALUES(?,1) ON CONFLICT(bucket) DO UPDATE SET count=count+1 RETURNING count').bind(bucket).first()).count>most;
 if(await full(`tnw:${hour}:${from}`,5)){note('rate_limited');return answer(429,{error:'rate_limited',message:'Too many tries from here. Wait an hour and press Play again.'},{'Retry-After':String(3600-Math.floor(now/1000)%3600)});}
 if(await env.DB.prepare('SELECT 1 FROM tester_keys WHERE seen_from=? AND revoked_at IS NOT NULL LIMIT 1').bind(from).first()){note('refused');return answer(403,{error:'refused',message:'A new player can’t be added from here right now. Sign in with Discord, or ask in our Discord.'});}
 if(await full(`tnw:${hour-hour%24}:all`,perDay)){note('day_full');return answer(429,{error:'rate_limited',message:'So many new players today that we stopped for now. Sign in with Discord, or try again tomorrow.'},{'Retry-After':String((24-hour%24)*3600)});}
 const key=newKey(),tester=newTesterId();
 await env.DB.prepare('INSERT INTO tester_keys(key_sha256,tester,discord_user,issued_at,seen_from) VALUES(?,?,?,?,?)').bind(await sha256(key),tester,QUIET+tester,new Date(now).toISOString(),from).run();
 note('ok');
 return answer(200,{key,tester});
}

// The tester id behind a launcher's key while no Discord account holds it, else null.
export const quietTester=async(env,key)=>(await env.DB.prepare(`SELECT tester FROM tester_keys WHERE key_sha256=? AND revoked_at IS NULL AND discord_user LIKE '${QUIET}%'`).bind(await sha256(key)).first())?.tester||null;

// A key for this Discord account; the ones on the player's other PCs stay. `quiet`: the tester id of the launcher that signs in. It
// becomes the account's own unless the account has a Guardian already; then that one wins and the quiet one stays stored.
export async function issueKey(env,discordUser,now=Date.now(),quiet=null){
 const rows=(await env.DB.prepare('SELECT k.tester,k.issued_at,a.account FROM tester_keys k LEFT JOIN tester_accounts a ON a.tester=k.tester WHERE k.discord_user=? ORDER BY k.issued_at DESC').bind(discordUser).all()).results||[];
 if(rows.filter(r=>Date.parse(r.issued_at)>now-DAY).length>=DAILY_LIMIT)return {limited:true};
 const mine=rows.find(r=>r.account)||(quiet?null:rows[0]),tester=mine?.tester||quiet||newTesterId(),key=newKey(),at=new Date(now).toISOString();
 await env.DB.batch([
  ...(mine?[]:[env.DB.prepare('UPDATE tester_keys SET tester=? WHERE discord_user=?').bind(tester,discordUser),
   env.DB.prepare('UPDATE tester_keys SET discord_user=?,role_ok_at=? WHERE tester=? AND discord_user=?').bind(discordUser,at,tester,QUIET+tester)]),
  // The sign-in just checked the Discord account, so the key starts with a confirmed one (role_ok_at).
  env.DB.prepare('INSERT INTO tester_keys(key_sha256,tester,discord_user,issued_at,role_ok_at) VALUES(?,?,?,?,?)').bind(await sha256(key),tester,discordUser,at,at),
 ]);
 return {key,tester};
}

// `who`: a Discord user id, or a tester id.
export async function revokeKeys(env,who,now=Date.now()){
 const r=await env.DB.prepare('UPDATE tester_keys SET revoked_at=? WHERE (discord_user=? OR tester=?) AND revoked_at IS NULL').bind(new Date(now).toISOString(),who,who).run();
 return r?.meta?.changes||0;
}

export async function testerKeyInteraction(interaction,env,{now=Date.now()}={}){
 const user=interaction.member?.user?.id;
 // Commands are registered for every server the app is in; "Manage Server" elsewhere says nothing about ours.
 if(!env.DISCORD_GUILD_ID||interaction.guild_id!==env.DISCORD_GUILD_ID||!/^\d{17,20}$/.test(user||''))return say('Use this in the Project Tiger server.');
 if(interaction.data?.name==='revoke-tester-key'){
  // Discord hides the command from members without Manage Server; the permission is checked again here.
  if(!(BigInt(interaction.member?.permissions||'0')&32n))return say('Only staff can sign players out.');
  const opt=n=>String(interaction.data?.options?.find(o=>o.name===n)?.value||'').trim().toLowerCase(),target=opt('user')||opt('tester');
  if(!/^(\d{17,20}|t[0-9a-z]{8})$/.test(target))return say('Choose a member or give a tester id.');
  const who=target[0]==='t'?`\`${target}\``:`<@${target}>`;
  const n=await revokeKeys(env,target,now);
  return say(n?`Signed ${who} out on ${n} PC${n===1?'':'s'}. It takes about a minute. No new player can start from the address they last played from for 30 days; to keep a Discord account out, ban it.`:`${who} is not signed in anywhere.`);
 }
 if(interaction.data?.name==='tester-info'){
  // Hidden from members without Manage Server by Discord, and checked again here.
  if(!(BigInt(interaction.member?.permissions||'0')&32n))return say('Only staff can look up testers.');
  const opt=n=>interaction.data?.options?.find(o=>o.name===n)?.value;
  const tester=String(opt('tester')||'').trim().toLowerCase(),target=opt('user'),at=String(opt('at')||'').trim();
  if(at&&!tester&&!target)return say(await testersAt(env,at));
  if(!tester&&!/^\d{17,20}$/.test(target||''))return say('Give a tester id, choose a member, or give a time.');
  return say(await testerInfo(env,tester?{tester}:{user:target}));
 }
 // Launchers up to 0.1.49 can't start without a key, so this has to hand one out.
 const issued=await issueKey(env,user,now);
 if(issued.limited)return say('You have had 3 keys in the last 24 hours. Try again tomorrow, or ask staff if something is wrong.');
 return say(['If your launcher asks for a key, here is yours:','```',issued.key,'```',
  'Copy it and press **Paste** in the launcher (Setup, or Settings > Servers). It is shown only this once, so keep it to yourself.',
  'If your launcher does not ask for one, you need no key: choose Our servers and press Play.'].join('\n'));
}

// The relay's keys.json, active keys only.
export async function keysFeed(env){
 // With the tester's account (worker/tester-account.mjs) when there is one: the relay passes account, name and start to
 // the server set (D1R_ACCOUNT, D1R_NPID, D1R_START) and keys the player store by account.
 const {results=[]}=await env.DB.prepare('SELECT k.key_sha256,k.tester,a.account,a.name,a.start FROM tester_keys k LEFT JOIN tester_accounts a ON a.tester=k.tester WHERE k.revoked_at IS NULL ORDER BY k.issued_at').all();
 return {keys:results.filter(r=>/^[0-9a-f]{64}$/.test(r.key_sha256)).map(r=>({key_sha256:r.key_sha256,tester:r.tester,
  ...(r.account&&/^a[0-9a-f]{12}$/.test(r.account)&&/^[A-Za-z0-9_-]{3,16}$/.test(r.name||'')?{account:r.account,name:r.name,start:r.start==='fresh'||r.start==='geared'?r.start:null}:{})}))};
}

export const pruneTesterKeys=async(env,now=Date.now())=>{
 await env.DB.prepare('DELETE FROM tester_key_uses WHERE at < ?').bind(new Date(now-30*DAY).toISOString()).run().catch(()=>{});
 // Nothing of where somebody played from is kept longer than that.
 await env.DB.prepare('UPDATE tester_keys SET seen_from=NULL WHERE revoked_at IS NULL AND issued_at < ? AND tester NOT IN (SELECT tester FROM tester_key_uses)').bind(new Date(now-30*DAY).toISOString()).run().catch(()=>{});
 return env.DB.prepare('DELETE FROM tester_keys WHERE revoked_at IS NOT NULL AND revoked_at < ?').bind(new Date(now-30*DAY).toISOString()).run();
};
