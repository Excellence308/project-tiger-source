// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Discord slash commands, answered over HTTP. Replying to commands never reads or posts unprompted; the separate scheduled
// helpers are in discord-automation.mjs. Replies are visible only to the person who asked unless they choose share.
import {blogRecords} from './audience.mjs';
import {readRegisterCounts} from './mission-status.mjs';
import {clanCommand,clanInteraction} from './clans.mjs';
import {friendsCommand,friendsInteraction} from './friends.mjs';
import {countsLine,kindsLine,labTime,labNote,stageLine} from './mission.mjs';
import {liveEntries} from './live.mjs';
import {cachedChannelIds,refreshNames} from './discord-automation.mjs';
import {pollCommand,pollInteraction} from './discord-updates.mjs';
import {testerKeyCommands,testerKeyInteraction} from './tester-keys.mjs';
import {githubFetch,GITHUB_OWNER} from './github.mjs';
import {statusParts,PART_COUNT_MAX} from './mission-notes.mjs';
import {readFleet,fleetLines} from './fleet-status.mjs';

const origin='https://d1reimagined.com';// site links carry ?ref=discord so visits from Discord are counted as such
const repo='https://github.com/p3n1cillin/project-tiger-source';
const EPHEMERAL=64;

export const commands=[
 {name:'status',description:'Where Project Tiger is right now: what works in the game and what’s being worked on',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'tasks',description:'Ways to help the project, no game files needed',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 // /video and /links appear once the commands are registered again (scripts/register-discord-commands.mjs).
 {name:'video',description:'The newest Project Tiger video on YouTube',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'links',description:'Every Project Tiger link in one place',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'faq',description:'Quick answers to common questions',options:[
  {type:3,name:'topic',description:'What do you want to know?',required:true,choices:[
   {name:'Is it playable?',value:'playable'},{name:'Why patch 1.33?',value:'version'},{name:'Where do I get the game files?',value:'files'},{name:'How can I help?',value:'help'},{name:'Which mode do I play in?',value:'modes'},{name:'Stuck, black screen or crash',value:'stuck'}]},
  {type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'where',description:'Which channel is right for what you want to do',options:[
  {type:3,name:'topic',description:'What do you want to do?',required:true,choices:[{name:'Set up the tester release',value:'setup'},{name:'Report a bug',value:'bug'},{name:'Report a crash',value:'crash'},{name:'Share an idea',value:'idea'},{name:'Work on code',value:'code'},{name:'Share research',value:'research'},{name:'Share screenshots',value:'screenshots'},{name:'Just chat',value:'chat'},{name:'Get help',value:'help'}]},
  {type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'report',description:'How to report a bug',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'setup',description:'How to set up the tester release',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'known',description:'Where known issues are listed',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'rules',description:'The server rules in short',options:[{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]},
 {name:'voice',description:'Call the bot to your voice channel to take bug reports, or send it away',options:[{type:3,name:'action',description:'What should it do?',required:true,choices:[{name:'Join my voice channel',value:'join'},{name:'Leave',value:'leave'}]}]},
 pollCommand,
 ...testerKeyCommands,
 clanCommand,
 friendsCommand,
 {name:'mission-status',description:'What works in each mission, from testers’ mission notes',options:[{type:3,name:'mission',description:'A mission name or world id (leave empty for the list)',max_length:80},{type:5,name:'share',description:'Post the answer in the channel instead of only showing it to you'}]}
];

const faq={
 playable:(blogs,counts)=>'Partly, and only for testers so far. '+stageLine(counts)+' See where it stands today at <'+origin+'/progress?ref=discord>. Testers play on our servers. There is no public release or release date yet.',
 version:'The project targets PS4 patch 1.33 (build 56578), the final update Destiny 1 received, so it’s the version most worth preserving. Earlier work on 1.29 is kept as a reference.',
 files:'Project Tiger never distributes game files, firmware or keys, and they can’t be shared here. You need your own copy of the game.',
 modes:'**Our servers**: everybody plays together in one world. **This PC**: the servers run on your own computer, for you alone, with every mod and tool: start any mission and give yourself items. You pick in the launcher, the same on Windows, Linux and Mac. Your Guardians are kept apart on the two.',
 stuck:'Close the game, press **Send report** in the launcher and post the report id in #bug-reports with the mission and spot, and where you played (Our servers or This PC).',
 help:'Anyone who wants to help is welcome: testing, research, documentation and code, including work you started in your own project. The getting-started guide takes about 15 minutes and needs no game files: <'+repo+'/blob/main/docs/GETTING-STARTED.md>. Then pick a good first issue <'+repo+'/labels/good%20first%20issue> and say hello in #contributing. More at <'+origin+'/collaborate?ref=discord>.'
};

// Link buttons under a reply (Discord allows five per row).
const button=(label,url)=>({type:2,style:5,label,url});
const site=path=>origin+path+(path.includes('?')?'&':'?')+'ref=discord';

const releaseUrl=repo+'/releases/latest';// GitHub sends this to the newest release
const where={
 setup:['tester-chat','Setting up the tester release? Ask the other testers here.'],
 bug:['bug-reports','Report a bug here, one post per bug, with the report id from **Send report**.'],
 crash:['bug-reports','Crashes go here too, one post per crash, with the report id from **Send report**.'],
 idea:['ideas','Share feature ideas here so they don’t get lost.'],
 code:['contributing','Talk code, pull requests and good first issues here.'],
 research:['contributing','Reverse engineering, file formats and findings go here too, never game files.'],
 screenshots:['screenshots','Show off your own screenshots here.'],
 chat:['general','General chat about the project goes here; off-topic things belong in #off-topic.'],
 help:['help','Ask for help here, one post per question.']
};

export function commandReply(name,options,blogs,{issues=null,live=[],channels={},fleet=[],counts=null}={}){
 const ch=n=>channels[n]?`<#${channels[n]}>`:'#'+n;
 const option=key=>options?.find(o=>o.name===key)?.value;
 const video=blogs.find(b=>b.youtube_id);
 let content,buttons=[];
 if(name==='status'){
  // The newest lab note (a week at most) about a step not yet on video shows what's happening between videos.
  const lab=labNote(blogs,live);
  content=[counts?`**In game:** ${countsLine(counts)}${kindsLine(counts)?`\n${kindsLine(counts)}`:''}`:'',
   lab?`**Live from the lab** (${labTime(lab.observed_at)}): ${lab.headline}`:'',
   video?`**Latest video:** ${video.title}`:'',...fleet].filter(Boolean).join('\n')||'In development: tester builds are out, and many missions run in part.';
  buttons=[button('Mission progress',site('/progress')),video&&button('Watch the video','https://youtu.be/'+video.youtube_id)];
 }else if(name==='video'){
  content=video?`**${video.title}**\n${video.summary}`:'No video yet.';
  buttons=video?[button('Watch on YouTube','https://youtu.be/'+video.youtube_id),button('Subscribe','https://www.youtube.com/@d1reimagined?sub_confirmation=1')]:[];
 }else if(name==='links'){
  content='Everything Project Tiger, in one place.';
  buttons=[button('Website',site('/')),button('Roadmap',site('/roadmap')),button('YouTube','https://www.youtube.com/@d1reimagined?sub_confirmation=1'),button('GitHub',repo),button('Invite a friend',origin+'/discord')];
 }else if(name==='tasks'){
  const open=Array.isArray(issues)?issues.slice(0,5):[];
  content=open.length?`Open tasks that need no game files:\n${open.map(i=>`• [${i.title}](<${i.url}>)`).join('\n')}`:'Ways to help, no game files needed: good first issues and help-wanted tasks on GitHub.';
  buttons=[button('Good first issues',repo+'/labels/good%20first%20issue'),button('Help wanted',repo+'/labels/help%20wanted'),button('How to contribute',site('/collaborate'))];

 }else if(name==='where'&&where[option('topic')]){
  const [channel,line]=where[option('topic')];content=`${ch(channel)}: ${line.replace(/#off-topic/,ch('off-topic'))}`;
 }else if(name==='report'){
  content=`Found a bug? Close the game, press **Send report** in the launcher and post the report id in ${ch('bug-reports')}: one post per bug, with what you did, what happened and the exact spot (mission, area, what was on screen), and where you played (Our servers or This PC). If the launcher can't send it, save the report as a zip and attach that. Never attach game files. Check ${ch('known-issues')} first.`;
 }else if(name==='setup'){
  content=`Tester setup: download the newest tester build, unzip it to a new folder with a short path, run Destiny.exe and press **Set up everything**. Then press **Play**: you play on our servers, with no key, no network setup and no administrator prompt. You need your own dump of Destiny for PS4 at update 01.33 (build 56578): US copies are confirmed, and Europe and Japan copies work when their executable is the supported build (Setup checks). The project never distributes game files, and you must not share them. Most story missions and many strikes can be finished; ${ch('mission-status')} shows which. The steps are pinned in ${ch('tester-chat')}, and that's the place to ask.`;
  buttons=[button('Newest tester build',releaseUrl)];
 }else if(name==='known'){
  content=`Known issues are listed in ${ch('known-issues')} (read-only). Check there before reporting a bug in ${ch('bug-reports')}.`;
 }else if(name==='rules'){
  content=`**Rules in short:** be kind and respectful; stay on topic and use the right channel; no game files, firmware, keys or links to them (bring your own game); no spam or unsolicited advertising; no piracy or account trading. Full rules in ${ch('rules')}.`;
 }else if(name==='faq'&&faq[option('topic')]){
  const answer=faq[option('topic')];content=typeof answer==='function'?answer(blogs,counts):answer;
 }else{
  content='Sorry, I don’t know that command.';
 }
 buttons=buttons.filter(Boolean);
 return {type:4,data:{content,allowed_mentions:{parse:[]},flags:option('share')===true?0:EPHEMERAL,...(buttons.length?{components:[{type:1,components:buttons.slice(0,5)}]}:{})}};
}

// The voice bot runs elsewhere: it sees this answer in the channel (so it's never ephemeral), acts on it and edits it to what happened.
export const voiceReply=options=>({type:4,data:{content:options?.find(o=>o.name==='action')?.value==='leave'?'Leaving voice.':'Coming to your voice channel.',allowed_mentions:{parse:[]}}});

// Open starter issues for /tasks. Discord wants an answer within three seconds, so GitHub gets one and a half.
async function starterIssues(env){
 const data=await githubFetch(env,'/repos/'+GITHUB_OWNER+'/project-tiger-source/issues?state=open&labels=good%20first%20issue&per_page=5',{timeout:1500});
 return Array.isArray(data)?data.filter(i=>!i.pull_request).map(i=>({title:String(i.title).slice(0,120),url:String(i.html_url)})):null;
}

const hexBytes=hex=>new Uint8Array(hex.match(/../g).map(h=>parseInt(h,16)));
export async function verifyDiscord(publicKey,signature,timestamp,body){
 if(!/^[0-9a-f]{64}$/i.test(publicKey||'')||!/^[0-9a-f]{128}$/i.test(signature||'')||!/^\d+$/.test(timestamp||''))return false;
 if(Math.abs(Date.now()/1000-Number(timestamp))>300)return false;
 const key=await crypto.subtle.importKey('raw',hexBytes(publicKey),{name:'Ed25519'},false,['verify']);
 return crypto.subtle.verify('Ed25519',key,hexBytes(signature),new TextEncoder().encode(timestamp+body));
}

// Follow-up messages after an interaction reply (same visibility flags, no mentions parsed). Discord allows 5 per interaction;
// they go one at a time with a short pause so the reply is always first and rate limits are never near.
export async function sendFollowups(parts,{app,token,flags,load=fetch,wait=ms=>new Promise(r=>setTimeout(r,ms)),delay=600}){
 const sent=[];
 for(const content of parts.slice(0,5)){
  await wait(delay);
  try{const r=await load(`https://discord.com/api/v10/webhooks/${app}/${encodeURIComponent(token)}`,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({content,allowed_mentions:{parse:[]},flags})});sent.push(r.status);if(r.status===429)break;}catch{break;}
 }
 return sent;
}

export async function discordInteraction(request,env,ctx){
 const reply=(value,status=200)=>new Response(JSON.stringify(value),{status,headers:{'Content-Type':'application/json'}});
 if(request.method!=='POST')return reply({error:'method_not_allowed'},405);
 const body=await request.text();
 if(body.length>20000||!await verifyDiscord(env.DISCORD_PUBLIC_KEY,request.headers.get('x-signature-ed25519'),request.headers.get('x-signature-timestamp'),body))return reply({error:'invalid_signature'},401);
 let interaction;try{interaction=JSON.parse(body);}catch{return reply({error:'invalid_json'},400);}
 if(interaction.type===1)return reply({type:1});
 if(interaction.type!==2)return reply({error:'unsupported'},400);
 if(interaction.data?.name==='voice')return reply(voiceReply(interaction.data.options));
 if(interaction.data?.name==='poll')return reply(await pollInteraction(interaction,env,{ctx}));
 if(['tester-key','revoke-tester-key','tester-info'].includes(interaction.data?.name))return reply(await testerKeyInteraction(interaction,env));
 if(interaction.data?.name==='clan')return reply(await clanInteraction(interaction,env));
 if(interaction.data?.name==='friends')return reply(await friendsInteraction(interaction,env));
 if(interaction.data?.name==='mission-status'){
  const opt=k=>interaction.data?.options?.find(o=>o.name===k)?.value;
  let rows=[];try{rows=(await env.DB.prepare('SELECT world,name,works,broken,other,release,message_url,posted_at FROM mission_notes ORDER BY posted_at DESC LIMIT 500').all()).results||[];}catch{/* table missing: no notes yet */}
  const parts=statusParts(rows,opt('mission')).slice(0,PART_COUNT_MAX),flags=opt('share')===true?0:EPHEMERAL;
  // Discord caps a message at 2000 characters: the first part is the reply, the rest (at most 5) follow as follow-up messages
  // with the same visibility, sent once the reply has gone out.
  const app=String(interaction.application_id||env.DISCORD_APPLICATION_ID||'');
  if(parts.length>1&&interaction.token&&/^\d{5,25}$/.test(app))ctx?.waitUntil?.(sendFollowups(parts.slice(1),{app,token:interaction.token,flags}));
  return reply({type:4,data:{content:parts[0],allowed_mentions:{parse:[]},flags}});
 }
 const blogs=(await blogRecords(env)).map(r=>r.blog);
 const issues=interaction.data?.name==='tasks'?await starterIssues(env):null;
 const live=interaction.data?.name==='status'?await liveEntries(env):[];
 const fleet=interaction.data?.name==='status'?fleetLines(await readFleet(env).catch(()=>null)):[];
 let channels={};
 if(['where','report','setup','known','rules'].includes(interaction.data?.name)){
  const cached=cachedChannelIds(env);channels=cached.ids;
  if(cached.stale)ctx?.waitUntil?.(refreshNames(env).catch(()=>null));// never wait on Discord: the answer is due in 3 s
 }
 return reply(commandReply(interaction.data?.name,interaction.data?.options,blogs,{issues,live,channels,fleet,counts:await readRegisterCounts(env)}));
}
