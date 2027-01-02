// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Mission status notes, run from the five-minute automation cron after chatTriage.
// A tester attaches a .txt in #tester-chat with one block per mission:
//   [The Dark Within (act_cosmo_m1_dome_a):
//    What works:
//     > ...
//    What doesn't work:
//     > ...]
// The bot reads each block, saves it in mission_notes (one row per mission (world id + name) per poster: a newer file replaces their older
// entry) and replies once with what it read. A .txt with no block gets the format only when the poster mentions the bot.
// /mission-status reads the rows back. The text is the poster's own and is shown as written (no mentions are ever parsed).
// Own switch: live only when DISCORD_MISSION_NOTES_DRY_RUN is "0". State advances in dry run too.
import {discordApi,guildNames,makeState,snowflakeTime} from './discord-automation.mjs';
import {zipTexts} from './bug-triage.mjs';

const DAY=86400000;
export const notesEnv=env=>({...env,DISCORD_AUTOMATION_DRY_RUN:String(env.DISCORD_MISSION_NOTES_DRY_RUN??'1')});
export const CHANNELS=['tester-chat'];
// files: Discord's 10 attachments a message; a .zip of .txt files (zipBytes, zipFiles) counts as one, so a folder of notes goes in one post.
export const LIMITS={bytes:64<<10,zipBytes:2<<20,zipFiles:80,files:10,entries:200,items:25,item:300,name:80};
const CDN=/^https:\/\/(cdn|media)\.discordapp\.(com|net)\/attachments\//;
const WORKS=/^what\s+(?:works|is\s+working)\b/i;
const BROKEN=/^what\s+(?:doesn['’]?t|does\s+not|dont|don['’]t|isn['’]?t|is\s+not)\s+work/i;
const OTHER=/^(?:notes?|other|comments?|unsure(?:\s+of\s+placement)?)\b/i;
const clean=s=>String(s).replace(/[\u0000-\u001f\u007f]/g,' ').replace(/\s+/g,' ').trim();

// Every [Name (world_id): ...] block in a file. Lines under "What works" / "What doesn't work" (any bullet: > - * •)
// become items; lines under "Notes" or with no heading go to other. A block without a closing ] runs to the next [ or the end.
// Lines under "What works" / "What doesn't work" / "Notes" headings go to that list; lines before any heading go to `into`.
function fillItems(e,body,into){
 for(const raw of body.split('\n')){
  let line=clean(raw);if(!line)continue;
  const bare=line.replace(/^[>\-*•\s]+/,'');
  if(WORKS.test(bare)){into=e.works;line=bare.replace(/^[^:]*:\s*/,'');if(!line||WORKS.test(line))continue;}
  else if(BROKEN.test(bare)){into=e.broken;line=bare.replace(/^[^:]*:\s*/,'');if(!line||BROKEN.test(line))continue;}
  else if(OTHER.test(bare)&&/:/.test(bare)){into=e.other;line=bare.replace(/^[^:]*:\s*/,'');if(!line)continue;}
  const item=line.replace(/^[>\-*•\s]+/,'').replace(/:\s*$/,'');
  if(item&&into.length<LIMITS.items)into.push(item.slice(0,LIMITS.item));
 }
}
export function parseNotes(text){
 const src=String(text||'').replace(/\r\n?/g,'\n'),out=[];
 // [Name (world_id): ...] or, 13 Dec, [Name] (world_id) ... with the bracket closed after the name.
 const head=/\[\s*([^\[\]\n(]{1,120}?)\s*\]?\s*\(\s*([a-z0-9_]{3,64})\s*\)\s*:?/gi;
 const starts=[...src.matchAll(head)];
 starts.forEach((m,i)=>{
  if(out.length>=LIMITS.entries)return;
  const from=m.index+m[0].length,next=i+1<starts.length?starts[i+1].index:src.length;
  let body=src.slice(from,next);const close=body.lastIndexOf(']');if(close>=0)body=body.slice(0,close);
  // The rest of the heading line, e.g. " (Last tested on Tester Version 0.1.11):", names this entry's own release.
  const nl=body.indexOf('\n'),rest=nl<0?body:body.slice(0,nl),own=rest.match(VERSION);
  if(own||/^\s*(\([^)]*\)\s*)*:?\s*$/.test(rest))body=nl<0?'':body.slice(nl+1);
  const e={name:clean(m[1]).slice(0,LIMITS.name),world:m[2].toLowerCase(),release:own?own[1]:null,works:[],broken:[],other:[]};
  fillItems(e,body,e.other);
  if(e.works.length||e.broken.length||e.other.length)out.push(e);
 });
 // {Universally non-functional: > ... } (11 Dec, a tester; often left unclosed): what fails in every mission so far, kept once instead of per mission.
 // Saved as the pseudo-mission ALL_WORLD; /mission-status shows it in the list and under every mission.
 // It runs to the next mission heading (or the end) and any } inside is ignored: a stray } after one line (13 Dec) must not
 // drop the lines after it.
 const um=/\{\s*([^{}\[\]\n:]{1,80}?)\s*:/.exec(src);
 const uni=um&&[um[0],um[1],src.slice(um.index+um[0].length,(starts.find(s=>s.index>um.index)||{index:src.length}).index).replace(/[{}]/g,'')];
 if(uni&&out.length<LIMITS.entries){
  // Its own What works / What doesn't work headings are honoured; items before any heading count as not working.
  const u={name:'All missions ('+clean(uni[1]).slice(0,60)+')',world:ALL_WORLD,release:null,works:[],broken:[],other:[]};
  fillItems(u,uni[2],u.broken);
  if(u.works.length||u.broken.length||u.other.length)out.push(u);
 }
 return out;
}
export const ALL_WORLD='all_missions';
// One {} entry per post: the file that holds only that section, else the last one read.
export function oneUniversal(entries,solo=null){
 const keep=solo||entries.filter(e=>e.world===ALL_WORLD).pop();
 return entries.filter(e=>e.world!==ALL_WORLD||e===keep);
}

// The release a file speaks of ("version 0.1.11", "0.1.12"), else the one in the message, else none.
const VERSION=/\b(\d{1,2}\.\d{1,3}\.\d{1,3})\b/;
// A file that tries the notes format (a "What works" / "What doesn't work" heading, or a [Name (world_id) heading). Anything else,
// such as a launcher bug report sent to the bot, gets no format help: it was never meant as mission notes.
export function looksLikeNotes(text){
 const t=String(text||'');
 return /^\s*[>\-*•]?\s*what\s+(?:works|is\s+working|doesn|does\s+not|dont|don|isn|is\s+not)/im.test(t)||/\[[^\[\]\n]{1,120}\(\s*[a-z0-9_]{3,64}\s*\)/i.test(t);
}

export function releaseOf(text,content=''){
 const m=String(text||'').match(VERSION)||String(content||'').match(VERSION);
 return m?m[1]:null;
}

const isZip=a=>/\.zip$/i.test(a.filename||'');
export function noteFiles(m){
 return (m.attachments||[]).filter(a=>CDN.test(a.url||'')&&Number(a.size)>0&&(/\.txt$/i.test(a.filename||'')?Number(a.size)<=LIMITS.bytes:isZip(a)&&Number(a.size)<=LIMITS.zipBytes)).slice(0,LIMITS.files);
}

// The texts of one attachment: a .txt is one text; a .zip gives each .txt inside it (folders included), at most zipFiles.
async function readTexts(a,load){
 let r;try{r=await load(a.url,{redirect:'manual',signal:AbortSignal.timeout(8000)});}catch{return [];}
 if(!r.ok)return [];
 const buf=await r.arrayBuffer().catch(()=>null),zip=isZip(a);
 if(!buf||buf.byteLength>(zip?LIMITS.zipBytes:LIMITS.bytes))return [];
 if(!zip)return [new TextDecoder('utf-8',{fatal:false}).decode(buf)];
 const files=await zipTexts(new Uint8Array(buf),/\.txt$/i).catch(()=>[]);
 return files.filter(f=>f.text.length<=LIMITS.bytes).slice(0,LIMITS.zipFiles).map(f=>f.text);
}

export function savedText(entries,release){
 // Entries that name their own release show it per line; the file's release then stays off the heading.
 if(entries.some(e=>e.release))release=null;
 const lines=entries.slice(0,15).map(e=>`• **${e.name}** (\`${e.world}\`)${e.release?` · ${e.release}`:''}: ${e.works.length} working, ${e.broken.length} not working${e.other.length?`, ${e.other.length} other note${e.other.length>1?'s':''}`:''}`);
 if(entries.length>15)lines.push(`• …and ${entries.length-15} more`);
 return [`**Mission notes saved (automatic)**${release?` · ${release}`:''}`,...lines,
  'Anyone can read them with `/mission-status`. Post a newer file any time: it replaces your older entry for the same mission.'].join('\n').slice(0,1990);
}
export const FORMAT_HELP=['**Mission notes (automatic)**: I couldn’t find a mission entry in that file. Use one block per mission:',
 '```\n[The Dark Within (act_cosmo_m1_dome_a):\n What works:\n  > ...\n What doesn\'t work:\n  > ...]\n```',
 'The world id in brackets is the one the launcher shows when you pick the mission.'].join('\n');

export async function saveEntries(db,entries,{author,url,release,at}){
 if(!entries.length)return;
 await db.batch(entries.map(e=>db.prepare('INSERT INTO mission_notes(world,author_id,name,works,broken,other,release,message_url,posted_at) VALUES(?,?,?,?,?,?,?,?,?) ON CONFLICT(world,name,author_id) DO UPDATE SET name=excluded.name,works=excluded.works,broken=excluded.broken,other=excluded.other,release=excluded.release,message_url=excluded.message_url,posted_at=excluded.posted_at WHERE excluded.posted_at>=mission_notes.posted_at')
  .bind(canonWorld(e.world),author,e.name,JSON.stringify(e.works),JSON.stringify(e.broken),JSON.stringify(e.other),e.release||release,url,at)));
}

// State: notes:since = when this job started (first run looks back 12 h, so the files that asked for this are read);
// notes:<message id> = {at, entries}.
export async function missionNotes(env,{load=fetch,state=makeState(env.DB),now=Date.now(),budget=null}={}){
 const nenv=notesEnv(env),left=()=>budget?budget.left:Infinity,dry=String(nenv.DISCORD_AUTOMATION_DRY_RUN).trim()!=='0';
 let since=Number(await state.get('notes:since'));
 if(!since){since=now-12*3600000;await state.set('notes:since',since);}
 const names=await guildNames(env,load,now),done=[],botId=String(env.DISCORD_APPLICATION_ID||'1564403399628423330');
 for(const name of CHANNELS){
  const ch=names.channels[name];
  if(!ch||left()<4)continue;
  const got=await discordApi(env,'GET',`/channels/${ch.id}/messages`,{query:{limit:'50'}},load);
  if(!got.ok||!Array.isArray(got.data))continue;
  for(const m of got.data.sort((a,b)=>a.id.localeCompare(b.id))){
   const born=snowflakeTime(m.id);
   if(born<since||now-born>DAY||m.author?.bot)continue;
   const files=noteFiles(m);
   if(!files.length)continue;
   const key='notes:'+m.id;
   if(await state.get(key))continue;
   if(left()<6)break;
   await state.set(key,JSON.stringify({at:now,entries:null}));// saved first: a message is looked at once
   let entries=[],release=null,tried=false;
   let solo=null;// a file that holds only the {} section is the one kept, over copies inside mission files
   for(const a of files)for(const t of await readTexts(a,load)){tried||=looksLikeNotes(t);const got=parseNotes(t);if(got.length===1&&got[0].world===ALL_WORLD)solo=got[0];if(got.length){entries.push(...got);release??=releaseOf(t,m.content);}}
   entries=oneUniversal(entries,solo).slice(0,LIMITS.entries);
   const url=`https://discord.com/channels/${env.DISCORD_GUILD_ID}/${ch.id}/${m.id}`;
   const mentioned=(m.mentions||[]).some(u=>u.id===botId);
   if(entries.length&&!dry)await saveEntries(env.DB,entries,{author:String(m.author?.id||''),url,release,at:born});
   if(entries.length||(mentioned&&tried)){
    await discordApi(nenv,'POST',`/channels/${ch.id}/messages`,{body:{content:entries.length?savedText(entries,release):FORMAT_HELP,flags:4,
     message_reference:{message_id:m.id,fail_if_not_exists:false},allowed_mentions:{parse:[],users:[],replied_user:false}},reason:'Mission notes reply'},load);
   }
   const mod=names.channels['moderation-log'];
   if(mod)await discordApi(nenv,'POST',`/channels/${mod.id}/messages`,{body:{content:`Mission notes: ${url} · ${entries.length?entries.map(e=>'`'+e.world+'`').join(' ')+' (saved)':'no entry'+(mentioned?' (format sent)':' (no reply)')}`.slice(0,1990),allowed_mentions:{parse:[]}},reason:'Mission notes summary'},load);
   await state.set(key,JSON.stringify({at:now,entries:entries.map(e=>e.world)}));
   if(dry)console.log(JSON.stringify({event:'mission_notes_dry_run',message:m.id,entries:entries.map(e=>e.world)}));
   done.push({message:m.id,entries:entries.map(e=>e.world)});
  }
 }
 return {done};
}

// ---- #mission-status (a tester's idea, 11 Dec): a read-only channel the bot keeps as a board of every mission's newest
// notes, grouped by destination (worlds.tsv), rebuilt whenever a notes file is saved. Message ids live in notes:board:
// existing messages are edited in place, extra ones posted, leftovers deleted. No channel = nothing to do.
export const BOARD_CHANNEL='mission-status';
// World id -> destination, generated 11 Dec 2026 from the game's ps4/fixtures/56578/worlds/worlds.tsv (destination column).
// Inline because the Worker tests load a fixed module list. mission_darksnow (The Coming War) is on Phobos, so it is listed
// under Mars, as testers expect, though worlds.tsv files it under Earth.
const DESTINATIONS={"act_cosmo_m0_5_hangar":"Earth","act_cosmo_m0_highway":"Earth","act_cosmo_m1_dome_a":"Earth","act_cosmo_m2_dome_c":"Earth","act_cosmo_m4_dome_c":"Earth","act_cosmo_m5_refinery":"Earth","act_cosmo_m6_rasputin":"Earth","act_mars_m01_valley":"Mars","act_mars_m03_penthouse":"Mars","act_mars_m05_warbase":"Mars","act_mars_m06_subway":"Mars","act_mars_m07_lowergarden":"Mars","act_moon_m1_launchtubes":"Moon","act_moon_m3_lowercitadel":"Moon","act_moon_m4_uppercitadel":"Moon","act_moon_m5_strength":"Moon","act_moon_m6_reactor":"Moon","act_moon_m7_selection":"Moon","act_venus_m01_engineering":"Venus","act_venus_m02_southern_tides":"Venus","act_venus_m05_vault":"Venus","act_venus_m06_ketch":"Venus","act_venus_m07_northern_tides":"Venus","ambient_city_tower":"Tower","ambient_cosmo":"Earth","ambient_cosmo_plaguelands":"Earth","ambient_fenrir_fireworks":"Earth","ambient_fenrir_research":"Earth","ambient_hiveship":"Dreadnaught","ambient_impactsite":"Earth","ambient_marathon_titan":"Mercury","ambient_mars":"Mars","ambient_mercury":"Mercury","ambient_moon":"Moon","ambient_moon_hive_raid1":"Moon","ambient_observatory_iron":"Earth","ambient_reef":"The Reef","ambient_venus":"Venus","arena_angelfish":"The Reef","arena_champion":"The Reef","arena_goldfish":"The Reef","cinematic_efrideet":"Earth","cinematic_fall":"Earth","cinematic_peace":"Earth","city_tower_chalice":"Tower","city_tower_crimson":"Tower","city_tower_default1":"Tower","city_tower_fol":"Tower","city_tower_harvest":"Tower","city_tower_queen":"Tower","city_tower_srl":"Tower","cosmo_portal_1":"Earth","cosmo_portal_2":"Earth","fotl_mercury_social":"Mercury","fotl_observatory":"Earth","hiveship_patrols_1":"Dreadnaught","mars_portal_1":"Mars","mars_portal_1_com01":"Mars","mars_portal_2":"Mars","mars_portal_2_com01":"Mars","mars_portal_3":"Mars","mars_portal_3_com01":"Mars","mercury_social":"Mercury","mission_beagle":"Earth","mission_darksnow":"Mars","mission_deja":"Moon","mission_destroyer":"Dreadnaught","mission_elevator":"Earth","mission_fireworks":"Earth","mission_hound":"Earth","mission_marathon_titan":"Mercury","mission_memory":"Earth","mission_microwave":"Earth","mission_mutt":"Earth","mission_omen":"Dreadnaught","mission_pact":"Earth","mission_paradox":"Venus","mission_pitbull":"Mars","mission_pug":"Earth","mission_pursuit":"Venus","mission_research":"Earth","mission_rook":"Dreadnaught","mission_souvenir":"Moon","mission_toaster":"Dreadnaught","mission_topknot":"Dreadnaught","mission_touchdown":"Dreadnaught","mission_traitor":"Venus","mission_turing":"Earth","mission_word":"Earth","moon_portal_2":"Moon","moon_raid_1":"Moon","orbit":"Orbit","patrol_accel_com01":"Moon","patrol_deltas_com01":"Earth","patrol_plains_com01":"Mars","patrol_shat_com01":"Venus","plaguelands_patrol":"Earth","quest_apollo":"Mars","quest_bonzo_dlc01":"Earth","quest_catalyst":"Venus","quest_deadflower":"Dreadnaught","quest_helium":"Earth","quest_hydrogen":"Mars","quest_infidel":"Earth","quest_lithium":"Mars","quest_nightcrawler":"Moon","quest_nitrogen":"Mars","quest_oxygen":"Mars","quest_paper":"Mars","quest_peekaboo":"Earth","quest_radium":"Earth","quest_rock":"Venus","quest_safari":"Venus","quest_scissors":"Venus","quest_screw_dlc01":"Moon","quest_sightline":"Earth","raid_epiphany":"Dreadnaught","raid_promise":"Earth","social_fotl":"The Reef","social_landing":"The Reef","social_observatory":"Earth","social_observatory_iron_banner":"Earth","strike_dolphin_dlc03":"Earth","strike_kingpin":"Moon","strike_lobster":"Venus","strike_oath":"Earth","strike_overlord":"Dreadnaught","strike_oyster":"Moon","strike_pandora":"Dreadnaught","strike_reliquary":"Earth","strike_starfish":"Earth","strike_tracker":"Venus","strike_turtle_dlc03":"Moon","strike_vampire":"Moon","venus_portal_1":"Venus","venus_portal_2":"Venus","venus_portal_2_redux":"Venus","venus_raid_1":"Venus"};
// A world id a tester types with an extra or missing underscore (quest_bonzo_dlc_01) is filed under the known id it matches.
const SQUASHED=new Map(Object.keys(DESTINATIONS).map(k=>[k.replace(/_/g,''),k]));
export const canonWorld=w=>DESTINATIONS[w]||w===ALL_WORLD?w:SQUASHED.get(String(w).replace(/_/g,''))||w;
export async function notesRows(db){
 try{return (await db.prepare('SELECT world,name,works,broken,other,release,message_url,posted_at FROM mission_notes ORDER BY posted_at DESC LIMIT 500').all()).results||[];}catch{return [];}
}
// A tester can file two missions under one world id by mistake (The Sword of Crota was once posted as
// act_moon_m3_lowercitadel, The World's Grave's world; its own is act_moon_m4_uppercitadel), so a mission is its
// world id plus its name; the universal block is one mission whatever it is called.
export const missionKey=r=>r.world===ALL_WORLD?ALL_WORLD:r.world+'\n'+String(r.name||'').trim().toLowerCase();
export const destinationOf=world=>world===ALL_WORLD?'All missions':DESTINATIONS[canonWorld(world)]||'Other';
const ORDER=['All missions','Earth','Moon','Venus','Mars','The Reef','Mercury','Dreadnaught','Tower','Orbit','Other'];
// One line per mission (13 Dec): the board used to carry every note in full, which outgrew Discord's limits at ~45 missions
// (cut at 20 messages, Mars and the Dreadnaught fell off). The full notes are one `/mission-status mission:<name>` away.
const PLAYABLE=/^playability\s*:\s*/i;
export function playabilityOf(rs){for(const r of rs){const p=[...r.other,...r.broken,...r.works].find(x=>PLAYABLE.test(x));if(p)return p.replace(PLAYABLE,'').slice(0,90);}return '';}
// The newest entry per mission, grouped by destination in board order; shared by the Discord board and the site embed.
export function boardRows(rows){
 const all=rows.map(rowOf).sort((a,b)=>b.at-a.at),seen=new Map(),every=new Map();
 for(const r of all){const k=missionKey(r);if(!seen.has(k))seen.set(k,r);if(!every.has(k))every.set(k,[]);every.get(k).push(r);}
 const groups=new Map();
 for(const r of seen.values()){const g=destinationOf(r.world);if(!groups.has(g))groups.set(g,[]);groups.get(g).push({...r,playability:playabilityOf(every.get(missionKey(r))),sources:every.get(missionKey(r)).length});}
 const names=[...groups.keys()].sort((a,b)=>(ORDER.indexOf(a)+1||99)-(ORDER.indexOf(b)+1||99));
 return {updated:seen.size?Math.max(...[...seen.values()].map(r=>r.at)):0,
  groups:names.map(destination=>({destination,missions:groups.get(destination).sort((a,b)=>a.name.localeCompare(b.name)).map(r=>({...r,world:r.world===ALL_WORLD?null:r.world}))}))};
}
// Keeps a channel the bot owns showing exactly `want`: edits its messages in place, posts extra ones, deletes leftovers and
// any other post of its own there (a stale copy). Ids are saved as each message lands, so a run cut short can't lose
// track of what it posted (13 Dec: lost ids left stale copies of whole destinations on the board).
export async function syncBoard(env,{load=fetch,state,channel,stateKey,want,reason}){
 const names=await guildNames(env,load,Date.now()),ch=names.channels[channel];
 if(!ch)return {skipped:'no '+channel+' channel'};
 const nenv=notesEnv(env);
 let ids=[];try{ids=JSON.parse(await state.get(stateKey)||'[]');}catch{ids=[];}
 const kept=[];
 for(let i=0;i<want.length;i++){
  const body={content:want[i],allowed_mentions:{parse:[]},flags:4};// 4: no link previews
  if(ids[i]){const r=await discordApi(nenv,'PATCH',`/channels/${ch.id}/messages/${ids[i]}`,{body,reason},load);if(r.ok){kept.push(ids[i]);await state.set(stateKey,JSON.stringify([...kept,...ids.slice(i+1)]));continue;}}
  const r=await discordApi(nenv,'POST',`/channels/${ch.id}/messages`,{body,reason},load);
  if(!r.ok)break;kept.push(r.data?.id||'dry');await state.set(stateKey,JSON.stringify([...kept,...ids.slice(i+1)]));
 }
 for(const id of ids.slice(want.length))if(!kept.includes(id))await discordApi(nenv,'DELETE',`/channels/${ch.id}/messages/${id}`,{reason},load);
 await state.set(stateKey,JSON.stringify(kept));
 const me=String(env.DISCORD_APPLICATION_ID||'1564403399628423330');
 const listed=kept.length===want.length?await discordApi(nenv,'GET',`/channels/${ch.id}/messages`,{query:{limit:'50'}},load):null;
 let swept=0;
 if(listed?.ok&&Array.isArray(listed.data))for(const m of listed.data)if(m?.author?.id===me&&!kept.includes(m.id)&&swept<25){await discordApi(nenv,'DELETE',`/channels/${ch.id}/messages/${m.id}`,{reason:reason+' (stale copy)'},load);swept++;}
 return {messages:kept.length,swept};
}
// Since 31 December the channel shows the register on main (activityStates in live-data.mjs), so GitHub, the site and Discord agree.
// Testers' notes still count: they move the register (.github/workflows/progress-update.yml) and stay readable with /mission-status.
const MARK={'works in game':'✅','partial':'🟡','offline only':'🧪','stub':'⬜','missing':'⬜'};
export function registerMessages(groups){
 const out=[];let cur='# Mission status\n✅ works · 🟡 partly · 🧪 only tried without the game · ⬜ not built yet\nA mission that works can still have bugs: see #known-issues.';
 const add=t=>{if(cur.length+1+t.length>1950){out.push(cur);cur=t;}else cur+='\n'+t;};
 for(const g of groups){add('## '+g.label);for(const p of g.played||[])add(`${p.good?'✅':'🟡'} **${p.text}** ${p.names.join(', ')}`.slice(0,1900));for(const s of g.states)add(`${MARK[s.state]} ${s.names.join(', ')}`.slice(0,1900));}
 add('-# The sentences come from what players did on our servers in the last 7 days; where too few have played, the state is from the status register on GitHub. Details: `/mission-status mission:<name>`.');
 return [...out,cur];
}
export async function missionBoard(env,{load=fetch,state=makeState(env.DB),groups}={}){
 return syncBoard(env,{load,state,channel:BOARD_CHANNEL,stateKey:'notes:board',want:registerMessages(groups),reason:'Mission status board'});
}

// /mission-status [mission]: no mission = every mission with notes, newest first; a mission (name or world id, any part)
// = its newest entry in full, plus how many testers have sent one.
const rowOf=r=>({world:canonWorld(r.world),name:r.name,works:JSON.parse(r.works||'[]'),broken:JSON.parse(r.broken||'[]'),other:JSON.parse(r.other||'[]'),release:r.release,url:r.message_url,at:Number(r.posted_at)});
const day=ms=>new Date(ms).toISOString().slice(0,10);
// Discord rejects messages over 2000 characters. A reply is cut into parts of at most PART_MAX characters (a Discord reply
// plus up to 5 follow-ups = 6 parts), on section boundaries first, then bullet lines, then (one over-long bullet) words.
// Continuation parts repeat the title line with " (2/3)" numbering. blocks = [[line, ...], ...], one block per section
// (a bold heading line followed by bullets); a block that must be split repeats its heading with "(continued)".
export const PART_MAX=1900;
export const PART_COUNT_MAX=6;
const NUM_ROOM=' (99/99)'.length;
function wordPieces(line,width){
 const out=[];let rest=line;
 while(rest.length>width){
  let cut=rest.lastIndexOf(' ',width);if(cut<=2)cut=width;
  out.push(rest.slice(0,cut));rest=rest.slice(cut).replace(/^ /,'');
 }
 out.push(rest);return out;
}
export function splitMessage(title,blocks,{limit=PART_MAX,max=PART_COUNT_MAX}={}){
 blocks=blocks.map(b=>b.filter(l=>l!==''&&l!=null)).filter(b=>b.length);
 const whole=[title,...blocks.flat()].join('\n');
 if(whole.length<=limit)return [whole];
 const room=limit-title.length-1-NUM_ROOM;
 const parts=[];let cur=[],len=0;
 const flush=()=>{if(cur.length)parts.push(cur);cur=[];len=0;};
 const put=l=>{cur.push(l);len+=(cur.length>1?1:0)+l.length;};
 const fits=l=>len+(cur.length?1:0)+l.length<=room;
 for(const block of blocks){
  const size=block.join('\n').length;
  if(fits(block.join('\n'))){block.forEach(put);continue;}
  if(size<=room){flush();block.forEach(put);continue;}
  const heading=block.length>1&&/^\*\*[^*]+\*\*$/.test(block[0])?block[0]:null;
  const cont=heading?heading+' (continued)':null;
  let headed=false,first=true;
  block.forEach((line,i)=>{
   if(heading&&i===0)return;
   for(const piece of wordPieces(line,room-(cont?cont.length+1:0))){
    if(heading&&!headed){let h=first?heading:cont;if(!fits(h+'\n'+piece)){flush();h=cont;}put(h);headed=true;}
    else if(!fits(piece)){flush();if(heading)put(cont);}
    put(piece);first=false;
   }
  });
 }
 flush();
 let out=parts;
 if(out.length>max){
  out=out.slice(0,max);
  const note='-# The rest is cut: open the linked message for the full notes.';
  const last=out[max-1].join('\n');
  out[max-1]=[last.length+1+note.length<=room?last:last.slice(0,room-note.length-2)+' …',note];
 }
 return out.map((p,i)=>`${title} (${i+1}/${out.length})\n${p.join('\n')}`);
}
// The text a mission-status command answers with, as blocks, or {text} for a one-line answer.
function statusModel(rows,query){
 const all=rows.map(rowOf).sort((a,b)=>b.at-a.at);
 if(!all.length)return {text:'No mission notes yet. Testers can post a .txt in #tester-chat with one `[Mission (world_id): What works / What doesn\'t work]` block per mission.'};
 const q=clean(query||'').toLowerCase();
 if(!q){
  const seen=new Map();for(const r of all)if(!seen.has(missionKey(r)))seen.set(missionKey(r),{...r,count:all.filter(x=>missionKey(x)===missionKey(r)).length});
  const lines=[...seen.values()].slice(0,25).map(r=>`• **${r.name}** (\`${r.world}\`): ${r.works.length} working, ${r.broken.length} not${r.release?` · ${r.release}`:''} · ${day(r.at)}${r.count>1?` · ${r.count} testers`:''}`);
  return {title:'**Mission notes from testers**',blocks:[...lines.map(l=>[l]),[seen.size>25?`…and ${seen.size-25} more. Ask for one with \`/mission-status mission:<name>\`.`:'Ask for one with `/mission-status mission:<name>`.']]};
 }
 const hits=all.filter(r=>r.world.includes(q)||r.name.toLowerCase().includes(q));
 if(!hits.length)return {text:`No notes for “${q.slice(0,60)}” yet. \`/mission-status\` lists every mission with notes.`};
 const r=hits[0],count=all.filter(x=>missionKey(x)===missionKey(r)).length;
 const list=(title,xs)=>xs.length?[[`**${title}**`,...xs.map(x=>'• '+x)]]:[];
 const uni=r.world===ALL_WORLD?null:all.find(x=>x.world===ALL_WORLD);
 return {title:`**${r.name}** (\`${r.world}\`)${r.release?` · ${r.release}`:''} · ${day(r.at)}`,
  blocks:[...list('What works',r.works),...list('What doesn’t work',r.broken),...list('Other notes',r.other),
   ...(uni?[...list('Works in every mission so far',uni.works),...list('Not working in any mission yet',uni.broken)]:[]),
   [`-# From a tester's notes: <${r.url}>${count>1?` · ${count} testers have sent notes for this mission`:''}`]]};
}
// The complete answer as one string (may be longer than one Discord message); statusParts is what gets sent.
export function statusText(rows,query){
 const m=statusModel(rows,query);
 return m.text??[m.title,...m.blocks.flat()].join('\n');
}
export function statusParts(rows,query){
 const m=statusModel(rows,query);
 return m.text!==undefined?[m.text]:splitMessage(m.title,m.blocks);
}

// ---- Triage seat (12 Dec, penicillin: the triage seat keeps #mission-status, testers shouldn't have to).
// GET  /api/internal/mission-notes  -> every saved row (newest first), so the seat can merge before it writes.
// PUT  /api/internal/mission-notes  {text, release?, url?} -> the same [Mission (world_id): ...] blocks a tester's file uses,
//      saved under the author "triage-seat" (a newer PUT replaces the seat's older entry for that mission), then the board
//      is rebuilt. Same switch as the file path: rows and board are written only when DISCORD_MISSION_NOTES_DRY_RUN is "0".
export const TRIAGE_AUTHOR='triage-seat';
export async function triageNotes(request,env,{load=fetch,now=Date.now(),state=makeState(env.DB)}={}){
 if(request.method==='GET')return {ok:true,rows:(await notesRows(env.DB)).map(rowOf)};
 if(request.method!=='PUT')return {ok:false,error:'method'};
 let body;try{body=await request.json();}catch{return {ok:false,error:'json'};}
 const text=String(body?.text||'');
 if(!text||text.length>LIMITS.bytes)return {ok:false,error:'text'};
 const entries=parseNotes(text).slice(0,LIMITS.entries);
 if(!entries.length)return {ok:false,error:'no_entries'};
 const release=body.release?String(body.release).slice(0,20):releaseOf(text,'');
 const url=/^https:\/\/(discord\.com\/channels\/|d1reimagined\.com(\/|$))/.test(String(body.url||''))?String(body.url):'https://d1reimagined.com';
 const dry=String(notesEnv(env).DISCORD_AUTOMATION_DRY_RUN).trim()!=='0';
 if(dry)return {ok:true,dry:true,entries:entries.map(e=>e.world)};
 await saveEntries(env.DB,entries,{author:TRIAGE_AUTHOR,url,release,at:now});
 return {ok:true,entries:entries.map(e=>e.world)};
}

// ---- GET /api/mission-notes.tsv (21 Dec): the board's per-mission numbers as a public counts-only table, no note text, no names.
// world<TAB>build<TAB>date<TAB>passed<TAB>failed; one row per mission block on the board (the "All missions" block is left out).
export const NOTES_HEADER='world\tbuild\tdate\tpassed\tfailed';
export function notesTsv(rows){
 const out=[NOTES_HEADER];
 for(const g of boardRows(rows).groups)for(const r of g.missions){
  if(!r.world)continue;
  out.push([r.world,(String(r.release||'').match(/\d+\.\d+\.\d+/)||[''])[0],day(r.at),r.works.length,r.broken.length].join('\t'));
 }
 return out.join('\n')+'\n';
}
export async function serveNotesTsv(request,env,ctx,{cache=globalThis.caches?.default}={}){
 const key=new Request(new URL('/api/mission-notes.tsv',request.url).toString());
 if(cache){const hit=await cache.match(key);if(hit)return hit;}
 const res=new Response(notesTsv(await notesRows(env.DB)),{headers:{'content-type':'text/tab-separated-values; charset=utf-8','cache-control':'public, max-age=3600','access-control-allow-origin':'*'}});
 if(cache&&ctx?.waitUntil)ctx.waitUntil(cache.put(key,res.clone()));
 return res;
}
