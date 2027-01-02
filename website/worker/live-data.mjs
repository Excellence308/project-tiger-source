// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
// Live project status from the source repository, refreshed by the five-minute cron at most every 15 minutes and kept
// in automation_state, so a page view never calls GitHub and never writes. Sources (owner's rule: status figures come only
// from the source repo's own docs, with their date shown):
//  - ps4/status/ROADMAP.md, "Where we are": each milestone's state, in the doc's own words, and the doc's Updated date;
//  - ps4/status/progress-history.tsv: the register's latest state counts and their date;
//  - the latest GitHub release, and recently merged pull requests (titles and dates only, never bodies).
// Parsers are strict. On any mismatch they log live_data_parse_failed with the field and the section is dropped (the
// stored copy is cleared), so the site never shows a figure it could not read. A failed fetch keeps the last good copy,
// which still carries its own date.
import {githubFetch,GITHUB_OWNER} from './github.mjs';

export const SOURCE_REPO=`${GITHUB_OWNER}/project-tiger-source`;
const raw=path=>`https://raw.githubusercontent.com/${SOURCE_REPO}/main/${path}`;
export const ROADMAP_URL=`https://github.com/${SOURCE_REPO}/blob/main/ps4/status/ROADMAP.md`;
export const HISTORY_URL=`https://github.com/${SOURCE_REPO}/blob/main/ps4/status/progress-history.tsv`;
const REFRESH_MS=15*60*1000;
const failed=field=>{console.log(JSON.stringify({event:'live_data_parse_failed',field}));return null;};
const esc=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
// Markdown inline to plain text: links keep their text; code ticks, emphasis and HTML tags go.
const plain=s=>s.replace(/\[([^\]]*)\]\([^)]*\)/g,'$1').replace(/<[^>]+>/g,' ').replace(/[`*]/g,'').replace(/\s+/g,' ').trim();
const MONTHS=['January','February','March','April','May','June','July','August','September','October','November','December'];
const isoToLong=iso=>{const [y,m,d]=iso.slice(0,10).split('-').map(Number);return `${d} ${MONTHS[m-1]} ${y}`;};

// Cut at the last sentence end that fits, else at a word, with an ellipsis.
const LEFT_MAX=320,NEXT_MAX=260;
export function clipText(s,n){
 if(s.length<=n)return s;
 const cut=s.slice(0,n),end=cut.search(/[.;](?=[^.;]*$)/);
 return end>n*0.5?cut.slice(0,end+1):cut.replace(/\s+\S*$/,'')+'…';
}
// "Next, in order": numbered items, each a bold title then its text. Optional: an empty list if the section is missing.
export function nextSteps(md){
 const section=md.split(/^## Next, in order[ \t]*$/m)[1];
 if(!section)return [];
 const items=[];
 for(const block of section.split(/^## /m)[0].split(/^(?=\d{1,2}\. )/m)){
  const m=block.match(/^(\d{1,2})\. \*\*([^*]{2,160})\*\*([\s\S]*)$/);
  if(m&&items.length<12)items.push({n:Number(m[1]),title:plain(m[2]).replace(/\.$/,''),text:clipText(plain(m[3]),NEXT_MAX)});
 }
 return items;
}
export function roadmapState(md){
 if(typeof md!=='string')return failed('roadmap.document');
 const updated=md.match(/^Updated:? (\d{1,2} (?:January|February|March|April|May|June|July|August|September|October|November|December) \d{4})\.?/m);
 if(!updated)return failed('roadmap.updated');
 const section=md.split(/^## Where we are[ \t]*$/m)[1];
 if(!section)return failed('roadmap.where_we_are');
 const lines=section.split(/^## /m)[0].split('\n').map(l=>l.trim()).filter(l=>l.startsWith('|'));
 if(!/^\|\s*Milestone\s*\|\s*State\s*\|\s*What is left\s*\|$/.test(lines[0]||''))return failed('roadmap.header');
 if(!/^\|[-\s|]+\|$/.test(lines[1]||''))return failed('roadmap.separator');
 const rows=lines.slice(2);
 if(rows.length<1||rows.length>20)return failed('roadmap.rows');
 const milestones=[];
 for(const [i,row] of rows.entries()){
  const cells=row.replace(/^\|\s*/,'').replace(/\s*\|$/,'').split(/\s+\|\s+/);
  if(cells.length!==3)return failed(`roadmap.row${i+1}.cells`);
  const head=cells[0].match(/^\*\*(\d{1,2})\. ([^*]{2,120})\*\*(.*)$/);
  if(!head||Number(head[1])!==i+1)return failed(`roadmap.row${i+1}.milestone`);
  const state=cells[1].match(/^\*\*([^*]{2,600})\*\*/);
  if(!state)return failed(`roadmap.row${i+1}.state`);
  milestones.push({n:i+1,name:plain(head[2]),note:plain(head[3]).replace(/^\((.*)\)$/,'$1'),state:plain(state[1]),left:clipText(plain(cells[2]),LEFT_MAX)});
 }
 return {updated:updated[1],notPlayable:/\*\*The complete game is not playable yet\.\*\*/.test(md),milestones,next:nextSteps(md)};
}

// The file's own column names; a `unit` column joined them on 21 December (rows of either shape are read).
const HISTORY_COLUMNS='date\tsource\ta_works\ta_partial\ta_offline\ta_stub\ta_missing\ts_works\ts_partial\ts_offline\ts_stub\ts_missing';
// The state words, as the file's own header defines them: works (works in game), partial, offline (offline only), stub, missing.
const SHORT_MAX=90;
export const STATE_WORDS={works:'works in game',partial:'partial',offline:'offline only',stub:'stub',missing:'missing'};
export function progressRow(tsv){
 if(typeof tsv!=='string')return failed('progress.document');
 const lines=tsv.split('\n').map(l=>l.replace(/\r$/,'')).filter(l=>l&&!l.startsWith('#'));
 const unit=lines[0]===HISTORY_COLUMNS.replace('source\t','source\tunit\t');
 if(!unit&&lines[0]!==HISTORY_COLUMNS)return failed('progress.columns');
 if(!/works \(works in game\), partial, offline \(offline only\), stub, missing\./.test(tsv))return failed('progress.state_words');
 const last=lines.at(-1)?.split('\t');
 if(lines.length<2||last.length!==(unit?13:12))return failed('progress.row');
 if(unit)last.splice(2,1);
 const [date,source,...counts]=last;
 if(!/^\d{4}-\d{2}-\d{2}$/.test(date))return failed('progress.date');
 if(!/^(#\d{1,6}|Our servers)$/.test(source))return failed('progress.source');
 if(!counts.every(c=>/^\d{1,6}$/.test(c)))return failed('progress.counts');
 const n=counts.map(Number),keys=Object.keys(STATE_WORDS);
 return {date,source,activities:Object.fromEntries(keys.map((k,i)=>[k,n[i]])),systems:Object.fromEntries(keys.map((k,i)=>[k,n[i+5]]))};
}

// Every activity once with its best state, from ps4/status/coverage.tsv (a row per difficulty or level): the list on the progress
// page and Discord's #mission-status. Only names and state words, never the evidence text.
const KINDS={story:'Story missions',quest:'Quests',strike:'Strikes',raid:'Raids',arena:'Prison of Elders',patrol:'Patrols',social:'Social spaces'};
export function activityStates(tsv){
 const words=Object.values(STATE_WORDS),best=new Map();
 for(const l of String(tsv||'').replace(/\r/g,'').split('\n')){
  const [scope,,name,kind,state]=l.split('\t'),rank=words.indexOf(state);
  if(scope!=='activity'||!KINDS[kind])continue;
  if(rank<0||!name)return failed('activities.row');
  const key=kind+'\t'+name;best.set(key,Math.min(best.get(key)??9,rank));
 }
 if(!best.size)return failed('activities.document');
 return Object.entries(KINDS).map(([kind,label])=>({label,states:words.map((state,i)=>({state,names:[...best].filter(([k,r])=>r===i&&k.startsWith(kind+'\t')).map(([k])=>k.split('\t')[1]).sort((a,b)=>a.localeCompare(b))})).filter(s=>s.names.length)})).filter(g=>g.states.length);
}

export function releaseInfo(r){
 if(!r||typeof r!=='object')return failed('release.document');
 if(!/^v\d{1,3}\.\d{1,3}\.\d{1,3}$/.test(r.tag_name||''))return failed('release.tag');
 if(!/^\d{4}-\d{2}-\d{2}T/.test(r.published_at||''))return failed('release.date');
 if(!String(r.html_url||'').startsWith(`https://github.com/${SOURCE_REPO}/releases/tag/`))return failed('release.url');
 return {version:r.tag_name.slice(1),published_at:r.published_at,url:r.html_url};
}

export function mergedPulls(list){
 if(!Array.isArray(list))return failed('pulls.document');
 const out=[];
 for(const p of list){
  if(!p?.merged_at)continue;// closed without merging
  if(!Number.isInteger(p.number)||typeof p.title!=='string'||!/^\d{4}-\d{2}-\d{2}T/.test(p.merged_at))return failed('pulls.item');
  if(!String(p.html_url||'').startsWith(`https://github.com/${SOURCE_REPO}/pull/`))return failed('pulls.url');
  out.push({number:p.number,title:p.title.replace(/\s+/g,' ').trim().slice(0,160),merged_at:p.merged_at,url:p.html_url});
 }
 return out.sort((a,b)=>b.merged_at.localeCompare(a.merged_at)).slice(0,5);
}

const SOURCES={
 roadmap:{load:env=>githubFetch(env,raw('ps4/status/ROADMAP.md'),{text:true,throws:true}),parse:roadmapState},
 progress:{load:env=>githubFetch(env,raw('ps4/status/progress-history.tsv'),{text:true,throws:true}),parse:progressRow},
 activities:{load:env=>githubFetch(env,raw('ps4/status/coverage.tsv'),{text:true,throws:true}),parse:activityStates},
 release:{load:env=>githubFetch(env,`/repos/${SOURCE_REPO}/releases/latest`,{throws:true}),parse:releaseInfo},
 pulls:{load:env=>githubFetch(env,`/repos/${SOURCE_REPO}/pulls?state=closed&sort=updated&direction=desc&per_page=30`,{throws:true}),parse:mergedPulls},
};

// Cron only. Returns what happened per source, for logs and tests.
export async function refreshLiveData(env,{now=Date.now(),load}={}){
 const db=env.DB,stamp=new Date(now).toISOString();
 const claim=await db.prepare("INSERT INTO automation_state(key,value,updated_at) VALUES('live:checked',?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value,updated_at=excluded.updated_at WHERE automation_state.updated_at<=?")
  .bind(stamp,stamp,new Date(now-REFRESH_MS).toISOString()).run();
 if(!claim?.meta?.changes)return {skipped:'fresh'};
 const out={};
 for(const [key,source] of Object.entries(SOURCES)){
  let doc;
  try{doc=await (load?load(key,env):source.load(env));}catch{out[key]='fetch_failed';continue;}// keep the last good copy
  const parsed=source.parse(doc);
  if(parsed){await db.prepare("INSERT INTO automation_state(key,value,updated_at) VALUES(?,?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value,updated_at=excluded.updated_at").bind('live:'+key,JSON.stringify(parsed),stamp).run();out[key]='ok';}
  else{await db.prepare('DELETE FROM automation_state WHERE key=?').bind('live:'+key).run();out[key]='parse_failed';}
 }
 return out;
}

// One read per page; anything missing or unreadable is simply absent.
export async function readLiveData(env){
 try{
  const {results=[]}=await env.DB.prepare("SELECT key,value FROM automation_state WHERE key IN ('live:roadmap','live:progress','live:activities','live:release','live:pulls','missions:played')").all();
  const data={};
  for(const r of results){if(typeof r?.key==='string'&&r.key.startsWith('live:'))try{data[r.key.slice(5)]=JSON.parse(r.value);}catch{}}
  const played=results.find(r=>r?.key==='missions:played');
  if(data.activities&&played){const {readPlayed,withPlayed}=await import('./played.mjs');data.activities=withPlayed(data.activities,await readPlayed({get:async()=>played.value}));}
  return data;
 }catch{return {};}
}

const shortDate=iso=>{const [y,m,d]=iso.slice(0,10).split('-').map(Number);return `${d} ${MONTHS[m-1].slice(0,3)} ${y}`;};
const ext='rel="noopener noreferrer"';

// A milestone state cut short for a summary (home page, Discord): at its first colon when that comes early enough;
// else without its bracketed asides, then at the colon, else at a sentence or word end.
export const shortState=(state,n)=>{
 if(state.length<=n)return state;
 const cut=t=>{const colon=t.indexOf(': ');return colon>20&&colon<n?t.slice(0,colon).replace(/[;,]$/,''):null;};
 const whole=cut(state);if(whole)return whole;// keeps its asides ("nobody played them") when the colon comes early enough
 const bare=state.replace(/\s*\([^()]*\)/g,'').replace(/\s+([.,;:])/g,'$1');// else asides in brackets go
 return bare.length<=n?bare:cut(bare)||clipText(bare,n).replace(/[;,]$/,'');
};
// How many milestones are done, mostly done, under way or not started, read from each state's opening words.
export function milestoneTally(r){
 const t={done:0,mostly:0,under:0,none:0};
 for(const m of r?.milestones||[]){const s=m.state.toLowerCase();t[/^done\b/.test(s)?'done':/^mostly done\b/.test(s)?'mostly':/^not started\b/.test(s)?'none':'under']++;}
 return t;
}
// The hero's status sentence: the roadmap's milestones counted, dated (the same roadmap as the roadmap page and #roadmap);
// without a roadmap, the register's figures in its own words; else a neutral pointer.
export function homeLine(data){
 const r=data.roadmap;
 if(r?.milestones?.length){
  const t=milestoneTally(r),parts=[`${t.done} of ${r.milestones.length} milestones done`];
  if(t.mostly)parts.push(`${t.mostly} mostly done`);if(t.under)parts.push(`${t.under} under way`);if(t.none)parts.push(`${t.none} not started`);
  return `Roadmap, updated ${esc(r.updated)}: ${esc(parts.join(', '))}. <a href="/roadmap">What is left</a>.`;
 }
 const p=data.progress;
 if(!p)return 'See <a href="/progress">dated progress</a>.';
 const a=p.activities,parts=Object.keys(STATE_WORDS).filter(k=>a[k]>0).map(k=>`${a[k]} ${STATE_WORDS[k]}`);
 return `Status register, ${esc(isoToLong(p.date))}, activities: ${esc(parts.join(', '))}. <a href="/progress#register">What that means</a>.`;
}

export function releaseLine(data){
 const r=data.release;
 if(!r)return null;
 return `<a href="${esc(r.url)}" ${ext}>Tester build ${esc(r.version)}</a>, published ${esc(isoToLong(r.published_at))}`;
}

// "Where we are", as a ledger: milestone, then its state in the doc's own words.
// short: each state cut to a line, as #roadmap shows it (the home page), with a pointer to the full roadmap page.
export function roadmapLedger(data,{id='roadmap-ledger',short=false}={}){
 const r=data.roadmap;
 if(!r)return '';
 const rows=r.milestones.map(m=>`<tr><th scope="row"><span class="ledger-n">${String(m.n).padStart(2,'0')}</span>${esc(m.name)}</th><td>${esc(short?shortState(m.state,SHORT_MAX):m.state)}</td></tr>`).join('');
 const cap=short?`From the project’s <a href="${ROADMAP_URL}" ${ext}>roadmap</a> on GitHub, updated ${esc(r.updated)}: the same roadmap the <a href="/roadmap">roadmap page</a> shows in full and the Discord server’s #roadmap channel pins.${r.notPlayable?' In its own words: “The complete game is not playable yet.”':''}`
  :`Where we are. From the project’s <a href="${ROADMAP_URL}" ${ext}>roadmap</a>, updated ${esc(r.updated)}.${r.notPlayable?' The roadmap’s own words: “The complete game is not playable yet.”':''}`;
 return `<div class="ledger" id="${id}"><table><caption>${cap}</caption><thead><tr><th scope="col">Milestone</th><th scope="col">State</th></tr></thead><tbody>${rows}</tbody></table></div>`;
}

// The roadmap page: every milestone with its state and what is left, then the next steps in order, all quoted.
export function roadmapPlan(data){
 const r=data.roadmap;
 if(!r)return '';
 const rows=r.milestones.map(m=>`<tr><th scope="row"><span class="ledger-n">${String(m.n).padStart(2,'0')}</span>${esc(m.name)}</th><td>${esc(m.state)}</td><td>${esc(m.left||'')}</td></tr>`).join('');
 const next=(r.next||[]).length?`<h2 id="next">Next, in order</h2><ol class="roadmap-next">${r.next.map(n=>`<li><strong>${esc(n.title)}.</strong> ${esc(n.text)}</li>`).join('')}</ol>`:'';
 return `<h2 id="where">Where we are</h2><div class="ledger" id="roadmap-plan"><table><caption>From the project’s <a href="${ROADMAP_URL}" ${ext}>roadmap</a> on GitHub, updated ${esc(r.updated)}, checked every 15 minutes.${r.notPlayable?' The roadmap’s own words: “The complete game is not playable yet.”':''}</caption><thead><tr><th scope="col">Milestone</th><th scope="col">Where it stands</th><th scope="col">What is left</th></tr></thead><tbody>${rows}</tbody></table></div>${next}`;
}

// The register's latest counts, activities and systems, in the file's own state words.
export function registerTable(data){
 const p=data.progress;
 if(!p)return '';
 const keys=Object.keys(STATE_WORDS),row=(label,c)=>`<tr><th scope="row">${label}</th>${keys.map(k=>`<td>${c[k]}</td>`).join('')}</tr>`;
 return `<div class="ledger register" id="register"><table><caption>The status register on ${esc(isoToLong(p.date))} (${esc(p.source)}), from <a href="${HISTORY_URL}" ${ext}>progress-history.tsv</a>. Works in game means finished by a tester, or seen in a lab run on build 56578; offline only means unit tests, static exports or synthetic responses.</caption><thead><tr><th scope="col">Rows</th>${keys.map(k=>`<th scope="col">${STATE_WORDS[k][0].toUpperCase()+STATE_WORDS[k].slice(1)}</th>`).join('')}</tr></thead><tbody>${row('Activities',p.activities)}${row('Systems',p.systems)}</tbody></table></div>`;
}

export function activityList(data){
 return (data.activities||[]).map(g=>`<h3>${esc(g.label)}</h3><ul>${(g.played||[]).map(p=>`<li><strong>${esc(p.text)}</strong> ${esc(p.names.join(', '))}</li>`).join('')}${g.states.map(s=>`<li><strong>${esc(s.state[0].toUpperCase()+s.state.slice(1))} (${s.names.length}):</strong> ${esc(s.names.join(', '))}</li>`).join('')}</ul>`).join('');
}

// Recent work: the newest merged pull requests (a Dev Blog only if one is passed), titles as written, at most five, each dated.
export function recentActivity(data,latestBlog){
 const items=[];
 if(latestBlog?.slug&&latestBlog?.title&&latestBlog?.published_at)items.push({at:latestBlog.published_at,kind:'Dev Blog',html:`<a href="/devblogs/${esc(latestBlog.slug)}">${esc(latestBlog.title)}</a>`});
 for(const p of data.pulls||[])items.push({at:p.merged_at,kind:`Merged #${p.number}`,html:`<a href="${esc(p.url)}" ${ext}>${esc(p.title)}</a>`});
 if(!items.length)return '';
 const shown=items.sort((a,b)=>b.at.localeCompare(a.at)).slice(0,5);
 if(latestBlog&&items.some(i=>i.kind==='Dev Blog')&&!shown.some(i=>i.kind==='Dev Blog'))shown[4]=items.find(i=>i.kind==='Dev Blog');
 return `<ol class="activity">${shown.map(i=>`<li><time datetime="${esc(i.at.slice(0,10))}">${esc(shortDate(i.at))}</time><span class="activity-kind">${esc(i.kind)}</span><span class="activity-title">${i.html}</span></li>`).join('')}</ol>`;
}

// Fills the static slots; each keeps its fallback when its data is missing.
export function fillLive(html,data,latestBlog){
 html=html.replace(/<span data-live-line>[\s\S]*?<\/span>/,()=>`<span data-live-line>${homeLine(data)}</span>`);
 const rel=releaseLine(data);if(rel)html=html.replace(/(<dd data-live-release>)[\s\S]*?(<\/dd>)/,(_,a,b)=>a+rel+b);
 html=html.replace(/<div data-live-roadmap-short>[\s\S]*?<\/div>/,()=>`<div data-live-roadmap-short>${roadmapLedger(data,{id:'home-roadmap',short:true})||`<p class="caption">The roadmap is on <a href="/roadmap">its own page</a>.</p>`}</div>`);
 html=html.replace(/<div data-live-roadmap>[\s\S]*?<\/div>/,()=>`<div data-live-roadmap>${roadmapLedger(data)||`<p class="caption">The roadmap is on <a href="${ROADMAP_URL}" ${ext}>GitHub</a>.</p>`}</div>`);
 html=html.replace(/<div data-live-plan>[\s\S]*?<\/div>/,()=>{const plan=roadmapPlan(data);return plan?`<div data-live-plan>${plan}</div>`:`<div data-live-plan><p class="caption">The roadmap is on <a href="${ROADMAP_URL}" ${ext}>GitHub</a>.</p></div>`;});
 html=html.replace(/<div data-live-register>[\s\S]*?<\/div>/,()=>`<div data-live-register>${registerTable(data)}</div>`);
 html=html.replace(/<div data-live-activities>[\s\S]*?<\/div>/,()=>`<div data-live-activities>${activityList(data)||`<p class="caption">The list is in <a href="https://github.com/${SOURCE_REPO}/blob/main/docs/STATUS.md" ${ext}>STATUS.md</a>.</p>`}</div>`);
 html=html.replace(/<div data-live-activity>[\s\S]*?<\/div>/,()=>`<div data-live-activity>${recentActivity(data,latestBlog)||`<p class="caption">Merged changes are listed on <a href="https://github.com/${SOURCE_REPO}/pulls?q=is%3Amerged" ${ext}>GitHub</a>.</p>`}</div>`);
 return html;
}
