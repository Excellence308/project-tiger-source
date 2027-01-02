// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// First-look triage for new #bug-reports posts, run from the five-minute automation cron.
// For each new post it reads the poster's own attachments (the launcher's report zip, shad_log.txt, *.log) inside the
// Worker, matches them against the fixed SIGNATURES table and posts ONE reply: fixed text from the table plus a few
// strictly checked values (release number, setup check names from a fixed list, GPU model). It never quotes a log line
// or anything the poster wrote, never pings (allowed_mentions parse []), and adds "Needs info" only when there is no report.
// When the poster attaches something new later, the bot edits its reply instead of posting again (at most 5 edits).
// Attachments are untrusted: download, entry count and unpacked size are capped while reading, only known names are read,
// and no path from a zip is ever used.
// Own switch: live only when DISCORD_TRIAGE_DRY_RUN is "0". State advances in dry run too, so going live never replays a backlog.
import {discordApi,guildNames,makeState,snowflakeTime,tagId,activeBugPosts} from './discord-automation.mjs';
import {github} from './discord-updates.mjs';
import {bugId} from './bug-intake.mjs';

const HOUR=3600000,DAY=86400000;
export const triageEnv=env=>({...env,DISCORD_AUTOMATION_DRY_RUN:String(env.DISCORD_TRIAGE_DRY_RUN??'1')});
const parse=raw=>{try{return raw?JSON.parse(raw):null;}catch{return null;}};

// ---- Untrusted input limits.
// download: one attachment (reports may be stored uncompressed, up to Discord's 25 MB); keep: head and tail kept per file;
// scan: the most inflated per entry before giving up on the rest of it; total: all kept text.
// zipScan: inflated bytes over a whole zip, entries that end in an error included. tries: reads of one post before giving up.
export const LIMITS={download:26<<20,entries:256,keep:256<<10,scan:8<<20,zipScan:12<<20,total:3<<20,attachments:4,tries:3};
// High-signal entries inspected by facts() and SIGNATURES; skipping previous-* and unrelated server logs keeps Worker CPU under budget.
const READ_NAME=/^(report\.txt|receipt\.json|boot-refused\.txt|emulator-exit\.log|destiny-launcher-events\.log|d1-lab-net.*\.log|system\.txt|launcher\.log|boot-progress\.log|emulator\.log|shad_log\.txt)$/i;

// Head and tail of a stream: the first and last `keep` bytes, reading at most `scan` bytes. Signature lines sit near
// the start of a log or at its very end, so a 21 MB emulator log still yields both.
async function headTail(stream,keep=LIMITS.keep,scan=LIMITS.scan,budget=null){
 const reader=stream.getReader(),head=[],tail=[];let h=0,t=0,seen=0,cut=false;
 for(;;){
  let chunk;try{chunk=await reader.read();}catch{return null;}// corrupt: what was inflated still counted against the budget
  const {done,value}=chunk;if(done)break;
  seen+=value.length;if(budget)budget.left-=value.length;
  if(seen>scan||budget&&budget.left<0){cut=true;await reader.cancel().catch(()=>{});break;}
  let v=value;
  if(h<keep){const take=v.subarray(0,keep-h);head.push(take);h+=take.length;v=v.subarray(take.length);}
  if(v.length){tail.push(v);t+=v.length;while(tail.length>1&&t-tail[0].length>=keep){t-=tail[0].length;tail.shift();}}
 }
 const join=a=>{const n=a.reduce((x,y)=>x+y.length,0),o=new Uint8Array(n);let i=0;for(const p of a){o.set(p,i);i+=p.length;}return o;};
 let tl=join(tail);if(tl.length>keep)tl=tl.subarray(tl.length-keep);
 const dec=new TextDecoder();
 return {text:dec.decode(join(head))+(tl.length?(t>tl.length||cut?'\n…\n':'')+dec.decode(tl):''),size:seen,cut};
}
async function readCapped(response,cap){
 const len=Number(response.headers.get('content-length'));
 if(len>cap)return null;
 const reader=response.body?.getReader();if(!reader)return null;
 const parts=[];let size=0;
 for(;;){const {done,value}=await reader.read();if(done)break;size+=value.length;if(size>cap){await reader.cancel().catch(()=>{});return null;}parts.push(value);}
 const out=new Uint8Array(size);let o=0;for(const p of parts){out.set(p,o);o+=p.length;}
 return out;
}
const entryText=(raw,method,budget)=>headTail(method===0?new Blob([raw]).stream():new Blob([raw]).stream().pipeThrough(new DecompressionStream('deflate-raw')),LIMITS.keep,LIMITS.scan,budget);
// Read order matters: inflate small high-signal metadata/logs before multi-megabyte emulator logs.
const rank=name=>{
 const low=name.toLowerCase();
 if(low==='report.txt')return 0;
 if(low==='receipt.json'||low==='boot-refused.txt'||low==='emulator-exit.log')return 1;
 if(low==='destiny-launcher-events.log'||/^d1-lab-net/.test(low)||low==='boot-progress.log'||low==='launcher.log'||low==='system.txt')return 2;
 if(low==='emulator.log'||low==='shad_log.txt')return 4;
 return 3;
};
// The text files in a zip, as [{name, dir, text}]. Reads the central directory, trusts no size it gives (inflation stops at
// the scan cap, only head and tail are kept), and returns only base names of *.txt / *.log entries plus their top folder
// (so previous-1/ runs can be told apart). Anything malformed ends the read with what was read so far.
export async function zipTexts(bytes,match=READ_NAME){
 const dv=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),out=[];
 let eocd=-1;
 for(let i=bytes.length-22;i>=Math.max(0,bytes.length-65557);i--)if(dv.getUint32(i,true)===0x06054b50){eocd=i;break;}
 if(eocd<0)return out;
 const count=dv.getUint16(eocd+10,true),todo=[];let p=dv.getUint32(eocd+16,true),total=0;
 const dec=new TextDecoder('utf-8',{fatal:false});
 for(let n=0;n<Math.min(count,LIMITS.entries);n++){
  if(p+46>bytes.length||dv.getUint32(p,true)!==0x02014b50)break;
  const method=dv.getUint16(p+10,true),csize=dv.getUint32(p+20,true),nlen=dv.getUint16(p+28,true),elen=dv.getUint16(p+30,true),clen=dv.getUint16(p+32,true),local=dv.getUint32(p+42,true);
  const full=dec.decode(bytes.subarray(p+46,p+46+nlen));p+=46+nlen+elen+clen;
  const parts=full.split(/[\\/]/),name=parts.pop();
  const dir=parts.length?parts[0]:'';
  if(/^previous-/i.test(dir)||!match.test(name)||full.endsWith('/')||(method!==0&&method!==8))continue;
  if(local+30>bytes.length||dv.getUint32(local,true)!==0x04034b50)continue;
  const start=local+30+dv.getUint16(local+26,true)+dv.getUint16(local+28,true);
  if(start+csize>bytes.length)continue;
  todo.push({name,dir,raw:bytes.subarray(start,start+csize),method});
 }
 todo.sort((a,b)=>rank(a.name)-rank(b.name));
 const budget={left:LIMITS.zipScan};
 for(const e of todo){
  if(budget.left<=0)break;
  const r=await entryText(e.raw,e.method,budget).catch(()=>null);if(!r)continue;
  total+=r.text.length;if(total>LIMITS.total)break;
  out.push({name:e.name,dir:e.dir,text:r.text});
 }
 return out;
}

// ---- Facts: only strictly checked values ever reach the reply.
export const SETUP_CHECKS=['pwsh','game','eboot_pin','param_sfo','packages','manifest','eboot_elf','emulator','emulator_config','servers','network'];
const FAIL_STATUS=/^(fail|failed|error)$/i;
const RELEASE=/^\d{1,3}\.\d{1,3}\.\d{1,3}$/;
export function facts(files,post=''){
 files=files.filter(f=>!/^previous-/i.test(f.dir||''));// logs of earlier runs never describe this one
 const all=files.map(f=>f.text).join('\n');
 const report=files.find(f=>f.name==='report.txt')?.text||'';
 const f={post:String(post||''),hasReport:!!report,release:null,checks:null,failed:[],gpu:null,emuLog:false,onedrive:false,text:all};
 const rel=/^launcher: Tester release (\S+)\s*$/m.exec(report)?.[1];
 if(rel&&RELEASE.test(rel))f.release=rel;
 const sc=/^setup checks \((\d{1,2}) of (\d{1,2}) passed\)/m.exec(report);
 if(sc)f.checks={passed:+sc[1],total:+sc[2]};
 // Only real failures: a warning (e.g. the coming sku_config check) is not one.
 for(const m of report.matchAll(/^ {2}(\S+) +([a-z_]+): /gm))if(FAIL_STATUS.test(m[1])&&SETUP_CHECKS.includes(m[2])&&!f.failed.includes(m[2]))f.failed.push(m[2]);
 const gpu=/GPU_Model: ([^\r\n]+)/.exec(all)?.[1]?.trim();
 if(gpu&&/^[A-Za-z0-9 ().,-]{2,60}$/.test(gpu))f.gpu=gpu;
 f.emuLog=/\[Render\.Vulkan\]|\(shadPS4:Main\)/.test(all);
 f.onedrive=/%ONEDRIVE%|\\OneDrive\\/i.test(all);
 // 0.1.6 emulator-exit.log line 2: only the checked hex code and window flag are kept. A missing line 2 after a normal close is not a crash.
 const ex=/^exited \S+ pid=\d+ after=(\d{1,6})s code=-?\d+ hex=(0x[0-9A-Fa-f]{8}) window=(yes|no)\b/m.exec(files.filter(x=>/^emulator-exit\.log$/i.test(x.name)).map(x=>x.text).join('\n'));
 f.exit=ex?{after:+ex[1],hex:ex[2].toUpperCase().replace('0X','0x'),window:ex[3]==='yes',
  stopped:/^exited .* meaning=stopped by the session/m.test(files.filter(x=>/^emulator-exit\.log$/i.test(x.name)).map(x=>x.text).join('\n'))}:null;
 f.hosted=/^ {2}mode: our servers\s*$/m.test(report);
 // The boot's receipt: the contained-network gate never confirmed (kept even when the session was stopped before boot-refused.txt).
 f.containedUnconfirmed=files.some(x=>/^receipt\.json$/i.test(x.name)&&/"containedNetworkConfirmed"\s*:\s*false/.test(x.text)&&/contained network/.test(x.text));
 f.bootRefused=files.some(x=>/^boot-refused\.txt$/i.test(x.name)&&x.text.startsWith("The game's emulator "));
 // 0.1.6: the start script refuses when another program listens on one of the link's ports. Only the port numbers are kept.
 f.busyPorts=null;
 for(const x of files.filter(x=>/^boot-refused\.txt$/i.test(x.name))){
  const line=x.text.split(/\r?\n/)[0]||'',pre='Refusing: server ports already in use: ';
  if(!line.startsWith(pre))continue;
  // The address:port items come first; anything after them (0.1.7: a program name, a sentence) is ignored.
  const ports=[];
  for(const a of line.slice(pre.length).split(' ')){const p=/^(?:\d{1,3}(?:\.\d{1,3}){3}|\[[0-9A-Fa-f:]+\]|[0-9A-Fa-f:]*::?[0-9A-Fa-f]*):(\d{1,5})$/.exec(a.replace(/,$/,''))?.[1];if(!p)break;ports.push(p);}
  if(ports.length&&ports.every(p=>BUSY_PORTS.has(p)))f.busyPorts=[...new Set(ports)];
 }
 f.netLog=files.some(x=>/^d1-lab-net.*\.log$/i.test(x.name));
 f.skuSetup=/^ {2}(\S+) +sku_config: /m.test(report)&&!/^ {2}ok +sku_config: /m.test(report);
 // The launcher's event log keeps earlier sessions: only what follows the last "Play pressed" describes this one.
 const ev=files.filter(x=>/^destiny-launcher-events\.log$/i.test(x.name)).map(x=>x.text).join('\n');
 const lines=ev.split(/\r?\n/),last=lines.map(l=>/Play pressed/i.test(l)).lastIndexOf(true);
 f.lastSession=last<0?ev:lines.slice(last+1).join('\n');
 // The launcher's own verdict (summary block, first match) and whether the emulator was started in this session.
 f.outcome=/^ {2}last outcome: ([^\r\n]{1,300})$/m.exec(report)?.[1]||null;
 f.emuStarted=/process started: shadPS4\.exe/i.test(f.lastSession);
 return f;
}
// The launcher log wraps this throw and adds colour codes, so only the first, unbroken part is matched.
const BLANK_PATH=/has a blank and d1-agr-run\.ps1/;
const CONTAINED=/did not confirm the contained network \(none in \d+ s\)/;
// The same 30 s gate, when no boot-refused.txt was written (R-ABCDEFGH): the session stopped the emulator at about 30 s.
const gateStop=f=>f.containedUnconfirmed||(!!f.exit?.stopped&&f.exit.after>=29&&f.exit.after<=31&&f.hosted);
const cmpRelease=(a,b)=>{const x=a.split('.').map(Number),y=b.split('.').map(Number);for(let i=0;i<3;i++)if(x[i]!==y[i])return x[i]-y[i];return 0;};

// ---- Known signatures, most specific first. `over` lists ids this one hides when both match.
// The sku_manager and guest-ud2 texts match the launcher's own wording (agreed with the developers); keep them in step.
// Room for the next launcher release: emulator-exit.log lines and the "The game's emulator " refusal text.
const WEASEL='The game shows this as the "weasel" connection error.';
const ENDED=[
 ['staff-ended',`The Project Tiger team ended this session on our servers. ${WEASEL} Press Play to start again.`],
 ['replaced',`A newer session started from this PC and took over this one. ${WEASEL} Press Play to start again.`],
 ['key-refused',`Our servers no longer accepted the Guardian on this PC. ${WEASEL} A team member will look at it; there is nothing to change on your side yet.`,true],
 ['servers-full',`The connection was lost, and our servers were full when it tried to come back. ${WEASEL} Press Play to wait for a place.`],
 ['ended',`The connection to our servers ended and could not be made again. ${WEASEL} Press Play to start again.`],
];
const BUSY_PORTS=new Set(['80','443','3075','4110','8080','8788','31313','31315','32556']);
export const SIGNATURES=[
 // 0.1.6: Mission 1 refuses to start from a folder path with spaces on a drive without 8.3 short names (source #599, fixed in 0.1.7).
 // Its outcome text looks like start-hang, so it hides that one.
 {id:'blank-path',tag:'launcher',over:['start-hang'],test:f=>BLANK_PATH.test(f.text)&&!(f.release&&cmpRelease(f.release,'0.1.7')>=0),
  text:'Mission 1 can\'t start in this launcher when the tester build is in a folder whose path has spaces (here: on a drive without short 8.3 names). Move the whole tester build folder to a path without spaces, for example `D:\\ProjectTiger`, and press Play again. Tester build 0.1.7 (out now) starts from any folder, so updating should fix it.'},
 {id:'blank-path-017',tag:'launcher',over:['start-hang'],staff:true,test:f=>BLANK_PATH.test(f.text)&&!!f.release&&cmpRelease(f.release,'0.1.7')>=0&&cmpRelease(f.release,'0.1.8')<0,
  text:'The start stopped on a folder path with spaces: 0.1.7 refuses such a folder by mistake (fixed in 0.1.8). For now, move the tester build to a folder with no spaces, e.g. `C:\\ProjectTiger\\` or `D:\\ProjectTiger\\`, or play on our servers.'},
 {id:'blank-path-018',tag:'launcher',over:['start-hang'],staff:true,test:f=>BLANK_PATH.test(f.text)&&!!f.release&&cmpRelease(f.release,'0.1.8')>=0,
  text:'The start stopped on a folder path with spaces, which this release should accept. A developer will look at the report; meanwhile a folder with no spaces (e.g. `C:\\ProjectTiger\\`) or our servers works.'},
 // 0.1.6: the launcher's 30 s wait for the emulator's "contained network" log line can miss it (4 KiB log flushes; PR #603 waits 120 s).
 {id:'contained-confirm',tag:'launcher',over:['start-hang','emulator-exit'],test:f=>(CONTAINED.test(f.text)||gateStop(f))&&!(f.release&&cmpRelease(f.release,'0.1.7')>=0),
  text:'The launcher stopped the game after 30 s because it couldn\'t read one start-up line from the emulator\'s log in time. This is our launcher\'s check, not your game or files. Pressing Play again usually works; tester build 0.1.7 (out now) waits longer, so updating should fix it.'},
 {id:'contained-confirm-017',tag:'launcher',over:['start-hang','emulator-exit'],staff:true,test:f=>CONTAINED.test(f.text)&&!!f.release&&cmpRelease(f.release,'0.1.7')>=0,
  text:'The launcher stopped the game while waiting for the emulator to confirm its network. A developer will look at the report.'},
 // 0.1.6: the start script hangs after the server link and before the emulator starts (source #598). The cause is not proven;
 // 0.1.7 bounds the suspected reachability probe and writes boot-progress.log, so from 0.1.7 on the report names the step and a developer looks at it.
 {id:'start-hang',tag:'launcher',over:[],test:f=>/^the start failed before a game window appeared/.test(f.outcome||'')&&!f.emuStarted&&!f.exit&&!f.busyPorts&&!f.bootRefused,
  text:f=>f.release&&cmpRelease(f.release,'0.1.7')>=0
   ?'The start stopped before the game opened. Your report records the last start step, so a developer can see where; they will follow up.'
   :`The start got stuck before the game opened. That is a known problem in the ${f.release?f.release+' ':''}launcher, not your game files. Tester build 0.1.7 (out now) records where the start stops and shortens a wait we suspect: please update, and if it still happens there, send a new report.`},
 {id:'sku-signature',tag:'crash',over:['guest-fatal','emulator-exit-1d','emulator-exit'],test:f=>f.skuSetup||/sku_manager: (file cannot be validated|failed to validate signature)/.test(f.text),
  text:'The game could not validate `sku_config.txt` in your game folder and closed itself. The file may be damaged, edited or from another copy of the game. If the dump was copied by FTP, copy `sku_config.txt` again with the transfer type set to Binary (on "Auto" or "ASCII" an FTP program changes it). It is not really a text file, so opening and saving it in Notepad breaks it too.'},
 // 0.1.6 emulator-exit.log: 0xC000001D is usually the game's own stop (proven with a text-mode sku_config.txt copy).
 {id:'emulator-exit-1d',tag:'crash',over:['guest-fatal','emulator-exit','boot-refused'],test:f=>f.exit?.hex==='0xC000001D',
  // sku_config is named only for an early stop: the proven case ended about 6 s in; a long run (e.g. the fan corridor) is something else.
  text:f=>f.exit.after<60?`The game stopped itself ${f.exit.after} s after the start (code 0xC000001D). That is usually the game's own stop rather than a processor problem; a common cause is a damaged \`sku_config.txt\` from an FTP copy in text mode. A developer will look at the report.`
   :`The game stopped itself ${f.exit.after} s after the start (code 0xC000001D). A developer will look at the report.`},
 {id:'emulator-exit',tag:'crash',over:['boot-refused'],test:f=>!!f.exit&&f.exit.hex!=='0x00000000',
  text:f=>`The emulator ended by itself with code ${f.exit.hex}${f.exit.window?' after the game window opened':' before the game window opened'}. A developer will look at the report.`},
 {id:'ports-busy',tag:'launcher',over:['boot-refused'],test:f=>!!f.busyPorts,
  text:f=>{const one=f.busyPorts.length===1,list=f.busyPorts.join(', ');
   return `Another program on your PC is using port${one?'':'s'} ${list}, so the launcher stopped before starting the game. Close that program (often a web server, Docker or a development tool) and press Play again. To find it, open Windows' Resource Monitor, Network tab, Listening Ports, and look for ${one?'that port number':'those port numbers'}. A later build should need fewer ports.`;}},
 {id:'boot-refused',tag:'launcher',test:f=>f.bootRefused,
  text:'The emulator stopped while the game was starting. A developer will look at the report.'},
 {id:'guest-fatal',tag:'crash',test:f=>/the guest's own fatal-error ud2/.test(f.text),
  text:'The game closed itself after a fatal error of its own (not an emulator crash). A developer will look at the lines just before it.'},
 // A session our servers ended shows as the game's own "weasel" connection error. The new launcher's event log names the
 // cause as `the servers ended the session: <word>`; only the latest session's part of that log is read (f.lastSession),
 // and nothing from the line is quoted. Each word hides the general weasel row.
 ...ENDED.map(([word,text,staff])=>({id:'session-ended-'+word,tag:'launcher',staff,over:['weasel'],
  test:f=>new RegExp('the servers ended the session: '+word+'\\b','i').test(f.lastSession),text})),
 {id:'weasel',tag:'launcher',test:f=>/\bweasel\b/i.test(f.text+'\n'+f.post),
  text:'"Weasel" is the game\'s error for a lost connection to the servers. On our servers that can mean the session was ended or the connection dropped. Press Play to start again; if it happens again, please press **Send report** straight after it and post the report id.'},
 {id:'no-window-onedrive',tag:'launcher',over:['no-window'],test:f=>/No shadPS4 window/i.test(f.text+'\n'+f.post)&&f.onedrive,
  text:'The emulator closed before opening its window, and the release folder is inside OneDrive. Try moving the whole folder out of OneDrive, for example to `C:\\ProjectTiger`, and start it from there.'},
 {id:'no-window',tag:'launcher',test:f=>/No shadPS4 window/i.test(f.text+'\n'+f.post),
  text:'The emulator closed before opening its window. Please attach `bin\\shadPS4\\user\\log\\shad_log.txt` from the release folder if it exists, and say which graphics card and driver version you have.'},
 // The launcher's Setup window: "The network setup ended with exit code N" (0.1.5). Matched in the poster's words or the logs;
 // only the digit is used. A 0.1.5 report has no d1-lab-net.log, so the reply asks for the window's two red lines.
 {id:'net-setup-code',tag:'setup',test:f=>netCode(f)!==null,
  text:f=>{const n=netCode(f),again="Press **Set up network** in the launcher's Setup again and say yes to the Windows prompt.";
   // What the 0.1.5 setup window shows differs per code: only code 3 prints the two red lines.
   const ask={1:`${again} If it happens again, please send a screenshot of the setup window.`,
    2:'Restart your PC first, then press **Set up network** again. If the window shows numbered steps, follow those. If it still fails, please send a screenshot of the setup window.',
    3:f.netLog?'Your report includes the setup log, so a developer can see which step failed.':`${again} If it fails, please send the two red lines from the window that stays open ("The network setup failed in this step: ..." and "Reason: ...").`,
    4:'Press **Set up network** again. If it fails again, please send a screenshot of the setup window.'}[n];
   return `The network setup stopped with code ${n}: ${NET_CODES[n]} ${ask}`;}},
 // Known issues of 0.1.6, matched in the poster's words only.
 {id:'known-fan-corridor',tag:'crash',test:f=>/\bfans?\b/i.test(f.post)&&/crash|closed|froze|freez/i.test(f.post),
  text:'One tester reported a crash in the fan corridor of Mission 1, before 0.1.6 came out. We don\'t have a log of it yet. If it happens to you in 0.1.6, please add the report id from **Send report** in the launcher, or tell us which build you use, so the developers can match it.'},
 {id:'known-moon-map',tag:'in-game',test:f=>/\b(patrol|director)\b/i.test(f.post)&&/\bmoon\b/i.test(f.post),
  text:'Reported before 0.1.6, and not changed in 0.1.6: patrol and most other Director picks open one Moon map for now.'},
 // emulator_config is rewritten at every start (Update-D1EmulatorConfig), so the check fails before a session: not a setup failure.
 {id:'setup-failed',tag:'setup',test:f=>f.failed.some(n=>n!=='emulator_config'),
  text:f=>`Some setup checks failed: ${f.failed.filter(n=>n!=='emulator_config').map(n=>'`'+n+'`').join(', ')}. Fix these first: the launcher's setup screen says what each one needs, and \`/setup\` here has the steps.`},
];
const NET_CODES={1:'either it was not run as administrator, or PowerShell could not start the setup script.',2:'the network adapter needs a restart or manual steps.',3:'one step failed, and the setup window names it.',4:'the server firewall rules had problems.'};
// The poster's own words first: an old code in an attached log must not beat what they just wrote.
export function netCode(f){
 for(const t of [f.post,f.text]){const n=netCodeIn(t);if(n!==null)return n;}
 return null;
}
function netCodeIn(t){
 const m=/network setup ended with exit code ([1-4])\b/i.exec(t)||/\b(?:error|exit) code ([1-4])\b[^\n]{0,60}\b(?:network|server) setup|\b(?:network|server) setup\b[^\n]{0,60}\b(?:error|exit) code ([1-4])\b/i.exec(t);
 if(!m)return null;
 return Number(m[1]||m[2]);
}
export function matchSignatures(f){
 const hit=SIGNATURES.filter(s=>s.test(f)),hidden=new Set(hit.flatMap(s=>s.over||[]));
 return hit.filter(s=>!hidden.has(s.id));
}

const ASK_ZIP='Please press **Send report** in the launcher and post the report id here: it has the logs needed to look into this. Never attach game files.';
// The reply: fixed text and checked values only.
const UNREAD='Your report is attached, but it is too big or damaged for the automatic check. A developer will look at it.';
export const HEAD='**First look (automatic)**';
export function triageText(f,hits,latest,{zip,log,unread=0,id=null}){
 const lines=[HEAD];
 if(id)lines.push(`Report id: **${id}** (quote it if you follow up)`);
 if(!zip&&!log){lines.push(unread?UNREAD:ASK_ZIP);}
 else{
  const bits=[];
  if(f.release)bits.push(`release ${f.release}`);
  if(f.checks)bits.push(`setup checks ${f.checks.passed} of ${f.checks.total} passed`);
  if(f.gpu)bits.push(`GPU ${f.gpu}`);
  bits.push(f.emuLog?'emulator log included':'no emulator log');
  lines.push('From your report: '+bits.join(' · ')+'.');
  if(latest&&f.release&&cmpRelease(f.release,latest.version)<0)lines.push(`• This report is from ${f.release}; the newest tester release is ${latest.version}. Please update and try again: <${latest.url}>`);
  for(const h of hits)lines.push('• '+(typeof h.text==='function'?h.text(f):h.text));
  if(!hits.length)lines.push('• Nothing in the report matches a known issue yet.');
  if(!zip)lines.push(unread?UNREAD:ASK_ZIP);
 }
 lines.push('-# A developer will follow up here. This reply was written by the bot from your attachments.');
 return lines.join('\n').slice(0,1990);
}

async function latestRelease(env,load,state,now){
 const cached=parse(await state.get('triage:latest'));
 if(cached&&now-cached.at<HOUR)return cached;
 const rel=await github(env,'/releases/latest',load);
 const v=/^v?(\d{1,3}\.\d{1,3}\.\d{1,3})$/.exec(rel?.tag_name||'')?.[1];
 if(!v)return cached||null;
 const out={version:v,url:'https://github.com/p3n1cillin/project-tiger-source/releases/latest',at:now};
 await state.set('triage:latest',JSON.stringify(out));
 return out;
}

const CDN=/^https:\/\/(cdn\.discordapp\.com|media\.discordapp\.net)\/attachments\//;
// The poster's readable attachments: report zips, shad_log.txt and other .txt/.log files.
export function wanted(messages,authorId){
 return messages.filter(m=>m.author?.id===authorId).flatMap(m=>m.attachments||[])
  .filter(a=>CDN.test(a.url||'')&&/\.(zip|txt|log)$/i.test(a.filename||''))
  // Only the newest zip (Discord lists newest first): an older report describes an earlier attempt.
  .filter((a,i,all)=>!/\.zip$/i.test(a.filename)||all.findIndex(x=>/\.zip$/i.test(x.filename))===i)
  .sort((a,b)=>(/\.zip$/i.test(b.filename)?1:0)-(/\.zip$/i.test(a.filename)?1:0)).slice(0,LIMITS.attachments);
}
// Returns {files, unread}: unread counts attachments that were there but could not be read (too big, damaged, refused).
// redirect 'manual': the CDN host check above cannot be sidestepped by a redirect (a 3xx is not ok, so it counts as unread).
// Not 'error': the Workers runtime throws on it ("Invalid redirect value") without the fetch_redirect_error flag, which made
// every attachment unreadable in production while Node (the tests) accepted it.
export async function readAttachments(atts,load){
 const files=[];let unread=0;
 for(const a of atts){
  const zip=/\.zip$/i.test(a.filename);
  if(zip&&a.size>LIMITS.download){unread++;continue;}
  let r;try{r=await load(a.url,{redirect:'manual',signal:AbortSignal.timeout(15000)});}catch{unread++;continue;}
  if(!r.ok||!r.body){unread++;continue;}
  if(zip){
   const bytes=await readCapped(r,LIMITS.download).catch(()=>null);
   const got=bytes?await zipTexts(bytes).catch(()=>[]):[];
   if(!got.length)unread++;else files.push(...got);
  }else{
   const base=a.filename.toLowerCase(),t=await headTail(r.body).catch(()=>null);
   if(t)files.push({name:/^shad_log\.txt$/.test(base)?'shad_log.txt':'attached.'+base.split('.').pop(),dir:'',text:t.text});else unread++;
  }
 }
 return {files,unread};
}

// State: triage:since = when triage started (older posts are left alone); triage:<thread> = {msg, ids, at}.
export async function bugTriage(env,{load=fetch,state=makeState(env.DB),now=Date.now(),budget=null}={}){
 const tenv=triageEnv(env),live=String(tenv.DISCORD_AUTOMATION_DRY_RUN).trim()==='0',left=()=>budget?budget.left:Infinity;
 let since=Number(await state.get('triage:since'));
 if(!since){await state.set('triage:since',now);return {seeded:true};}
 const {forum,threads}=await activeBugPosts(env,load);
 if(!forum)return {skipped:'no bug-reports forum'};
 const done=[];
 for(const t of threads.sort((a,b)=>a.id.localeCompare(b.id))){
  const born=snowflakeTime(t.id);
  if(born<since||now-born>3*DAY||t.thread_metadata?.locked||t.team)continue;
  const key='triage:'+t.id;let prev=parse(await state.get(key));
  if(prev&&(prev.last===t.last_message_id||prev.edits>=5))continue;
  if(left()<9)break;
  const msgs=await discordApi(env,'GET',`/channels/${t.id}/messages`,{query:{limit:'50'}},load);
  if(!msgs.ok||!Array.isArray(msgs.data))continue;
  const atts=wanted(msgs.data,t.owner_id),ids=atts.map(a=>a.id).sort().join(',');
  if(prev&&prev.ids===ids){await state.set(key,JSON.stringify({...prev,last:t.last_message_id}));continue;}
  // The poster's own words are matched (never quoted): the launcher's error dialog is often only typed or screenshotted.
  const post=msgs.data.filter(m=>m.author?.id===t.owner_id).map(m=>m.content||'').join('\n');
  // Saved before reading: a post whose attachments get the run cut off is read at most LIMITS.tries times, then reported unreadable.
  const tries=(prev?.tries||0)+1;
  await state.set(key,JSON.stringify({...(prev||{}),tries}));
  const {files,unread}=tries>LIMITS.tries?{files:[],unread:atts.length||1}:await readAttachments(atts,load),f=facts(files,post),hits=matchSignatures(f);
  const zip=files.some(x=>x.name==='report.txt'),log=files.length>0;
  // A run cut off after posting (CPU limit) left no state: find the bot's own reply so it is edited, never posted twice.
  const mine=msgs.data.find(m=>m.author?.bot&&String(m.content||'').startsWith(HEAD));
  if(mine&&!prev?.msg)prev={...(prev||{}),msg:mine.id,edits:prev?.edits||0};
  const latest=await latestRelease(env,load,state,now);
  const body={content:triageText(f,hits,latest,{zip,log,unread,id:bugId(t.id)}),allowed_mentions:{parse:[]},flags:4};
  let sent;
  if(prev?.msg)sent=await discordApi(tenv,'PATCH',`/channels/${t.id}/messages/${prev.msg}`,{body,reason:'Bug triage: new attachments'},load);
  else sent=await discordApi(tenv,'POST',`/channels/${t.id}/messages`,{body:{...body,message_reference:{message_id:t.id,fail_if_not_exists:false}},reason:'Bug triage: first look'},load);
  const applied=t.applied_tags||[],want=new Set(applied),needs=tagId(forum,'needs info');
  if(!log&&!unread&&needs)want.add(needs);
  if((log||unread)&&needs)want.delete(needs);
  for(const h of hits){const id=tagId(forum,h.tag);if(id)want.add(id);}
  const tags=[...want].slice(0,5);
  if(tags.length!==applied.length||tags.some(x=>!applied.includes(x)))await discordApi(tenv,'PATCH',`/channels/${t.id}`,{body:{applied_tags:tags},reason:'Bug triage tags'},load);
  if(!prev&&!mine){
   const mod=(await guildNames(env,load,now)).channels['moderation-log'];
   if(mod)await discordApi(tenv,'POST',`/channels/${mod.id}/messages`,{body:{content:`Bug triage: <#${t.id}> · ${hits.length?hits.map(h=>'`'+h.id+'`').join(' '):'no known signature'}${zip?'':unread?' · report unreadable':' · no report zip'}${f.release?' · '+f.release:''}${hits.some(h=>h.staff)?' · **needs staff**':''}`,allowed_mentions:{parse:[]}},reason:'Bug triage summary'},load);
  }
  const msg=prev?.msg||(sent.ok&&!sent.dry?sent.data?.id:null)||null;
  if(sent.ok)await state.set(key,JSON.stringify({msg,ids,last:t.last_message_id,edits:prev?.msg?(prev.edits||0)+1:0,tries:0,at:now,id:bugId(t.id),owner:t.owner_id,born:snowflakeTime(t.id)}));
  if(!live)console.log(JSON.stringify({event:'bug_triage_dry_run',thread:t.id,hits:hits.map(h=>h.id),release:f.release,zip}));
  done.push({thread:t.id,hits:hits.map(h=>h.id),edited:!!prev?.msg,ok:sent.ok});
 }
 return {done};
}
