// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {serve as serveClientKnobs,write as writeClientKnobs} from './client-knobs.mjs';
import {serve as serveNotice,write as writeNotice} from './notice.mjs';
import {triageNotes,serveNotesTsv} from './mission-notes.mjs';
import {serveStatusEmbeds,writeKnown,STATUS_PATHS} from './status-embeds.mjs';
import {serveStatus,writeStatus} from './mission-status.mjs';
import {serveCompletions,writeCompletions} from './completions.mjs';
import {latest as latestRelease,download as releaseDownload,upload as releaseUpload,publish as releasePublish,retention as releaseRetention} from './releases.mjs';
import {Rejection,kinds,validate,readLimited,cleanWebP,londonDay} from './validation.mjs';
import {discovery,staticPaths,structured,displayDate,links,channelFeed} from './discovery.mjs';
import {receive,queue} from './mail.mjs';
import {publicData,publicImage,blogRecords,publicBlog,devBlogAnnouncement,milestoneAnnouncement,videoPoll,videoAnnouncement,weeklyDigest,webhookUrl} from './audience.mjs';
import {discordInteraction} from './discord-bot.mjs';
import {runAutomation,automationCron,summaryCron} from './discord-automation.mjs';
import {countVisit,referralReport} from './referrals.mjs';
import {recordGrowth,saveGrowth,growthBody,topGainer} from './growth.mjs';
import {aheadOfVideo} from './mission.mjs';
import {readRegisterCounts} from './mission-status.mjs';
import {liveBody,saveLive,announceLab,unmappedSteps} from './live.mjs';
import {share,devBlogPost,shortPost,celebrate} from './social.mjs';
import {githubFetch,GITHUB_OWNER} from './github.mjs';
import {refreshLiveData} from './live-data.mjs';
import {handleReport,pruneReportLimits,pruneReportUploads} from './reports.mjs';
import {keysFeed,pruneTesterKeys,testerNew} from './tester-keys.mjs';
import {testerRelay,pruneRelayLimits} from './tester-relay.mjs';
import {worldRecord,startsByCountry,pruneStarts} from './world.mjs';
import {testerAccount,pruneTesterAccounts} from './tester-account.mjs';
import {serveDoc} from './source-docs.mjs';
import {testerClans,clansFeed,pruneClans} from './clans.mjs';
import {testerFriends,friendsFeed,writePresence,playersOnline,rotation,pruneFriends} from './friends.mjs';
import {writeFleet,fleetStatus} from './fleet-status.mjs';
import {bugIntake} from './bug-intake.mjs';
import {testerLink,pruneTesterLinks} from './tester-link.mjs';
import {webSignIn,webCallback,isWebState,pruneWebSessions} from './web-session.mjs';
import {companion,isCompanion} from './companion.mjs';
import {writeGuardians,pruneGuardians} from './guardians.mjs';
import {pruneFireteams} from './fireteams.mjs';
export const securityHeaders={
 'Content-Security-Policy':"default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self'; font-src 'self'; connect-src 'self'; frame-src https://www.youtube-nocookie.com; base-uri 'none'; form-action 'self'; frame-ancestors 'none'; object-src 'none'; upgrade-insecure-requests",
 'Strict-Transport-Security':'max-age=31536000; includeSubDomains',
 'X-Content-Type-Options':'nosniff','Referrer-Policy':'strict-origin-when-cross-origin',
 'Permissions-Policy':'camera=(), microphone=(), geolocation=(), payment=(), usb=()',
 'X-Frame-Options':'DENY'
};
const origin='https://d1reimagined.com';
const secure=response=>{const headers=new Headers(response.headers);for(const [k,v] of Object.entries(securityHeaders))headers.set(k,v);return new Response(response.body,{status:response.status,headers});};
const json=(value,status=200,cache='no-store')=>secure(new Response(JSON.stringify(value),{status,headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':cache,'X-Robots-Tag':'noindex'}}));
const redirect=(location,cache='public, max-age=300')=>secure(new Response(null,{status:301,headers:{Location:location,'Cache-Control':cache}}));
const hash=async value=>Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',typeof value==='string'?new TextEncoder().encode(value):value)),b=>b.toString(16).padStart(2,'0')).join('');
async function authorised(request,secret){if(!secret||secret.length<32)return false;const token=request.headers.get('authorization')||'';const a=await hash(token),b=await hash('Bearer '+secret);let difference=0;for(let i=0;i<a.length;i++)difference|=a.charCodeAt(i)^b.charCodeAt(i);return difference===0;}
const escape=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
// Membership was retired when the project went open source. Former member links lead to the public equivalents.
// The Dev Blogs, their feed and the media page were retired on 13 December 2026: their links lead to dated progress.
export function legacyDestination(path){
 if(path==='/sign-in'||path==='/request-membership')return '/community';
 if(/^\/(?:members\/)?devblogs(?:\/[a-z0-9]+(?:-[a-z0-9]+)*)?\/?$/.test(path)||['/members','/members/owner','/media','/media/','/feed.xml','/latest'].includes(path))return '/progress';
 return '';
}
// Search results cut titles at about 60 characters and descriptions at about 160, so long headlines drop the site
// suffix and long summaries are shortened to their first sentence (or a word boundary) for the search snippet only.
export const searchTitle=title=>title.length<=47?title+' — Project Tiger':title;
export function searchSnippet(text){
 if(text.length<=160)return text;
 const first=text.match(/^.{40,159}?[.!?](?=\s|$)/)?.[0];if(first)return first;
 return text.slice(0,157).replace(/\s+\S*$/,'')+'…';
}
async function notFound(request,env){const page=await env.ASSETS.fetch(new Request(new URL('/404.html',request.url),request));return secure(new Response(request.method==='HEAD'?null:page.body,{status:404,headers:page.headers}));}
async function article(request,env,slug){
 const rows=await blogRecords(env);
 const found=rows.find(r=>r.blog.slug===slug)||rows.find(r=>r.raw.slug===slug||r.raw.id===slug);
 if(!found)return notFound(request,env);
 const b=found.blog;if(b.slug!==slug)return redirect('/devblogs/'+b.slug);
 const template=await (await env.ASSETS.fetch(new Request(new URL('/devblogs/index.html',request.url),{headers:{Accept:'text/html'}}))).text();
 // Section headings get stable anchors (#whats-next) so a section can be linked from Discord or YouTube.
 const anchors=new Map(),anchor=text=>{const base=text.toLowerCase().replace(/['’]/g,'').replace(/[^a-z0-9]+/g,'-').replace(/^-|-$/g,'')||'section',n=(anchors.get(base)||0)+1;anchors.set(base,n);return n>1?base+'-'+n:base;};
 const blocks=b.article.map(v=>v.type==='heading'?`<h2 id="${anchor(v.text)}">${escape(v.text)}</h2>`:`<p>${v.type==='bullet'?'• ':''}${escape(v.text)}</p>`).join('');
 const minutes=Math.max(1,Math.round(b.article.reduce((n,v)=>n+v.text.split(' ').length,0)/220));
 const hero=b.hero||b.thumbnail||b.screenshots[0]?.src;
 const images=b.screenshots.filter(v=>v.src!==hero).map(v=>`<figure><a class="gallery-trigger" href="${escape(v.src)}" data-gallery data-caption="${escape(v.alt)}" aria-label="View ${escape(v.alt)}"><img class="media-art" src="${escape(v.src)}" width="1200" height="675" alt="${escape(v.alt)}" loading="lazy"><span class="image-expand" aria-hidden="true">↗</span></a><figcaption class="caption">${escape(v.alt)}</figcaption></figure>`).join('');
 const comparisons=b.before_after.map(v=>`<figure><div class="two-column"><div><p class="eyebrow">Before</p><img src="${escape(v.before)}" loading="lazy" alt="Before restoration"></div><div><p class="eyebrow">After</p><img src="${escape(v.after)}" loading="lazy" alt="After restoration"></div></div><figcaption class="caption">${escape(v.caption)}</figcaption></figure>`).join('');
 const video=b.youtube_id?`<div class="article-video video-placeholder">${b.thumbnail?`<img class="video-poster" src="${escape(b.thumbnail)}" width="1200" height="675" alt="Development video preview">`:''}<button class="button primary" data-youtube="${b.youtube_id}">Play development video</button></div><p class="caption">Playing loads YouTube’s video player. <a href="https://www.youtube.com/watch?v=${b.youtube_id}" rel="noopener noreferrer">Watch on YouTube</a></p>`:'';
 const meta=[`<time datetime="${escape(b.published_at)}">${escape(displayDate(b.published_at))}</time>`,found.updated_at&&found.updated_at!==b.published_at?'Updated '+escape(displayDate(found.updated_at)):'',`${minutes} min read`,b.build?'Build '+escape(b.build):'',b.commit?'Commit '+escape(b.commit.slice(0,10)):''].filter(Boolean).join(' · ');
 const tags=b.tags.length?`<ul class="tag-list" aria-label="Topics">${b.tags.map(t=>`<li class="badge">${escape(t)}</li>`).join('')}</ul>`:'';
 const current=rows.findIndex(r=>r.blog.slug===b.slug),adjacent=current<0?'':`<nav class="article-pagination" aria-label="Adjacent updates">${[rows[current+1],rows[current-1]].filter(Boolean).map(r=>`<a href="/devblogs/${escape(r.blog.slug)}">${escape(r.blog.title)}</a>`).join('')}</nav>`;
 const main=`<main id="main"><section class="page-hero"><div class="ambient" aria-hidden="true"><div class="grid"></div><div class="blob blob-a"></div></div><div class="page-hero-content"><span class="eyebrow">${escape(b.category||'Development journal')}</span><h1>${escape(b.title)}</h1><p>${escape(b.summary)}</p></div></section>${hero&&!video?`<div class="article-hero"><a class="gallery-trigger" href="${escape(hero)}" data-gallery data-caption="${escape(b.title)}" aria-label="View development screenshot"><img class="media-art" src="${escape(hero)}" width="1200" height="675" fetchpriority="high" alt="Development screenshot"><span class="image-expand" aria-hidden="true">↗</span></a></div>`:''}<article class="content article-content"><p class="eyebrow">${meta}</p>${video}${blocks}${images}${comparisons}${tags}<aside class="article-cta" aria-labelledby="discuss-heading"><h2 id="discuss-heading">Follow the restoration</h2><p>Questions, ideas or something you noticed? Talk it through on Discord, catch the next video on YouTube, or dig into the source on GitHub.</p><div class="actions"><a class="button primary" href="${links.discord}" rel="noopener noreferrer">Join the Discord</a><a class="button" href="${links.youtubeSubscribe}" rel="noopener noreferrer">Subscribe on YouTube</a><a class="button" href="${links.github}" rel="noopener noreferrer">View the source</a><button class="button" type="button" data-share data-share-title="${escape(b.title)}" hidden>Share this update</button></div></aside><p><a href="/devblogs">All Dev Blogs</a></p>${adjacent}</article></main>`;
 let html=template.replace(/<main id="main">[\s\S]*?<\/main>/,main).replace(/<title>[^<]*<\/title>/,`<title>${escape(searchTitle(b.title))}</title>`).replace(/(name="description" content=")[^"]*/,`$1${escape(searchSnippet(b.summary))}`).replace(/(property="og:title" content=")[^"]*/,`$1${escape(b.title)} — Project Tiger`).replace(/(property="og:description" content=")[^"]*/,`$1${escape(b.summary)}`).replaceAll(origin+'/devblogs"',origin+'/devblogs/'+b.slug+'"');
 // A video's own YouTube still leads the share preview: it is a JPEG, which every network shows (some skip WebP), and
 // og:video lets networks that support it offer the player. The article's WebP picture follows as a second image.
 const youtube=/^[A-Za-z0-9_-]{11}$/.test(b.youtube_id||'')?b.youtube_id:null,still=youtube?`https://i.ytimg.com/vi/${youtube}/maxresdefault.jpg`:null;
 if(still)html=html.replace(`<meta property="og:image" content="${origin}/assets/social.jpg">`,`<meta property="og:image" content="${still}"><meta property="og:image:width" content="1280"><meta property="og:image:height" content="720">${b.thumbnail?`<meta property="og:image" content="${origin+b.thumbnail}">`:''}<meta property="og:video" content="https://www.youtube.com/embed/${youtube}"><meta property="og:video:type" content="text/html"><meta property="og:video:width" content="1280"><meta property="og:video:height" content="720">`);
 else if(b.thumbnail)html=html.replace(origin+'/assets/social.jpg',origin+b.thumbnail);
 if(still||b.thumbnail)html=html.replace('A Project Tiger development screenshot from the Cosmodrome, in the shadPS4 emulator',escape(b.title));
 html=html.replace('property="og:type" content="website"','property="og:type" content="article"');
 const schema={'@context':'https://schema.org','@type':'BlogPosting',headline:b.title,description:b.summary,datePublished:b.published_at,dateModified:found.updated_at||b.published_at,mainEntityOfPage:origin+'/devblogs/'+b.slug,author:{'@type':'Organization',name:'Project Tiger'},...(b.tags.length?{keywords:b.tags.join(', ')}:{}),...(b.thumbnail?{image:origin+b.thumbnail}:{})};
 if(youtube)schema.video={'@type':'VideoObject',name:b.title,description:b.summary,thumbnailUrl:b.thumbnail?origin+b.thumbnail:still,uploadDate:b.published_at,embedUrl:'https://www.youtube-nocookie.com/embed/'+b.youtube_id};
 html=html.replace('</head>',structured([schema,{'@context':'https://schema.org','@type':'BreadcrumbList',itemListElement:[{'@type':'ListItem',position:1,name:'Project Tiger',item:origin+'/'},{'@type':'ListItem',position:2,name:'Dev Blogs',item:origin+'/devblogs'},{'@type':'ListItem',position:3,name:b.title,item:origin+'/devblogs/'+b.slug}]}])+'</head>');
 return secure(new Response(request.method==='HEAD'?null:html,{headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'public, max-age=60'}}));
}
// Discord posting logs Discord's own error text (never the webhook URL) when it refuses.
async function postDiscord(secret,payload){
 const url=webhookUrl(secret);if(!url)return {sent:false,status:'not_configured'};
 try{const sent=await fetch(url,{method:'POST',headers:{'Content-Type':'application/json','User-Agent':'ProjectTigerSite (https://d1reimagined.com, 1.0)'},body:JSON.stringify(payload),signal:AbortSignal.timeout(5000)});
  if(!sent.ok)console.log(JSON.stringify({event:'discord_post_failed',status:sent.status,detail:(await sent.text()).slice(0,200)}));return {sent:sent.ok,status:sent.status};}
 catch(error){console.log(JSON.stringify({event:'discord_post_failed',detail:String(error?.name||'error')}));return {sent:false,status:'network_error'};}
}
// New Dev Blog: a card in #dev-updates, and for milestones an announcement in #announcements.
async function announceDevBlog(env,record,{milestone=true}={}){
 const card=await postDiscord(env.DISCORD_DEVBLOG_WEBHOOK,devBlogAnnouncement(record,origin));
 const message=milestone?milestoneAnnouncement(record,origin,env.DISCORD_UPDATE_ROLE_ID):null;
 return {...card,milestone:message?await postDiscord(env.DISCORD_ANNOUNCE_WEBHOOK,message):null};
}
// Tells Bing and the other IndexNow engines about a new Dev Blog so it is crawled within hours. The key is public by design
// (it is served at /KEY.txt); without INDEXNOW_KEY, as in tests, nothing is sent. A failure never fails the publish.
async function pingIndexNow(env,record){
 const key=env.INDEXNOW_KEY;if(!/^[a-f0-9]{32}$/.test(key||''))return;
 try{const sent=await fetch('https://api.indexnow.org/indexnow',{method:'POST',headers:{'Content-Type':'application/json; charset=utf-8','User-Agent':userAgent},body:JSON.stringify({host:'d1reimagined.com',key,keyLocation:origin+'/'+key+'.txt',urlList:[origin+'/devblogs/'+publicBlog(record).slug,origin+'/devblogs',origin+'/progress',origin+'/']}),signal:AbortSignal.timeout(5000)});
  console.log(JSON.stringify({event:'indexnow_ping',status:sent.status}));}
 catch(error){console.log(JSON.stringify({event:'indexnow_ping',detail:String(error?.name||'error')}));}
}
// Re-sends the Discord card for an existing Dev Blog (backfill and diagnosis); same credentials as content writes.
async function reannounce(request,env){
 if(!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);
 if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);
 if(request.method!=='POST')throw new Rejection('method_not_allowed',405);
 let slug,milestone;try{({slug,milestone}=JSON.parse(new TextDecoder().decode(await readLimited(request,2000))));}catch{throw new Rejection('invalid_json');}
 const found=(await blogRecords(env)).find(r=>r.blog.slug===slug);if(!found)throw new Rejection('not_found',404);
 const result=await announceDevBlog(env,found.raw,{milestone:milestone===true});return json({ok:result.sent,status:result.status,milestone:result.milestone},result.sent?200:result.status==='not_configured'?409:502);
}
// The Sunday digest reads public GitHub data; a GitHub failure only leaves that section out.
// GitHub goes through worker/github.mjs (GITHUB_TOKEN, User-Agent and rate limits live there); commits fall back to the
// public Atom feed (latest 20 entries).
const weeklyCron='0 18 * * SUN';
const userAgent='ProjectTigerSite (https://d1reimagined.com, 1.0)';
const github=(env,path)=>githubFetch(env,'/repos/'+GITHUB_OWNER+'/'+path);
const feedCommits=async since=>{try{const body=await githubFetch(null,'https://github.com/'+GITHUB_OWNER+'/project-tiger-source/commits.atom',{text:true});if(body===null)return {count:0};const entries=[...body.matchAll(/<entry>[\s\S]*?<updated>([^<]+)<\/updated>/g)],count=entries.filter(m=>new Date(m[1]).toISOString()>=since).length;return {count,more:count>=20&&count===entries.length};}catch{return {count:0};}};
async function digest(env,now=new Date()){
 const since=new Date(now.getTime()-7*86400000).toISOString();
 const [commits,...lists]=await Promise.all([github(env,'project-tiger-source/commits?per_page=100&since='+since),github(env,'project-tiger-source/issues?state=open&per_page=50')]);
 const issues=lists.flatMap(l=>Array.isArray(l)?l:[]).filter(i=>!i.pull_request&&i.labels?.some(l=>['help wanted','good first issue'].includes(l.name))).map(i=>({title:String(i.title),url:String(i.html_url)}));
 const blogs=(await blogRecords(env)).map(r=>r.blog);
 return weeklyDigest({blogs,top:await topGainer(env),mission:await readRegisterCounts(env),...(Array.isArray(commits)?{commits:commits.length,commitsMore:commits.length>=100}:await feedCommits(since).then(f=>({commits:f.count,commitsMore:f.more}))),issues,issuesKnown:lists.every(Array.isArray),videos:await channelFeed(env),now,origin});
}
// Previews this week's digest; {"send":true} also posts it. Same credentials as content writes.
async function digestRequest(request,env){
 if(!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);
 if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);
 if(request.method!=='POST')throw new Rejection('method_not_allowed',405);
 let send;try{({send}=JSON.parse(new TextDecoder().decode(await readLimited(request,2000))||'{}'));}catch{throw new Rejection('invalid_json');}
 const payload=await digest(env);if(!payload||send!==true)return json({ok:true,payload});
 const result=await postDiscord(env.DISCORD_ANNOUNCE_WEBHOOK,payload);return json({ok:result.sent,status:result.status},result.sent?200:result.status==='not_configured'?409:502);
}
async function writeContent(request,env,kind){
 if(!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);
 if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);
 if(request.method!=='POST')throw new Rejection('method_not_allowed',405);
 const key=request.headers.get('idempotency-key');if(!key||!/^[a-zA-Z0-9_-]{16,100}$/.test(key))throw new Rejection('idempotency_key_required');
 const tokenHash=await hash(env.PUBLISH_TOKEN),bucket=tokenHash.slice(0,12)+':'+Math.floor(Date.now()/60000);
 const count=await env.DB.prepare('INSERT INTO rate_limits(bucket,count) VALUES(?,1) ON CONFLICT(bucket) DO UPDATE SET count=count+1 WHERE count<=30 RETURNING count').bind(bucket).first();if(!count||count.count>30)throw new Rejection('rate_limited',429);
 const now=new Date().toISOString();let record,payloadHash,body;
 if(kind==='media-upload'){
  if(request.headers.get('content-type')!=='image/webp')throw new Rejection('unsupported_media',415);const bytes=await readLimited(request,700000);const dimensions=cleanWebP(bytes);payloadHash=await hash(bytes);record={id:payloadHash,src:'/media/'+payloadHash+'.webp',...dimensions};body=bytes;
 }else{
  if(!kinds.has(kind))throw new Rejection('not_found',404);if(!request.headers.get('content-type')?.startsWith('application/json'))throw new Rejection('unsupported_media',415);
  const bytes=await readLimited(request,256000);let parsed;try{parsed=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(bytes));}catch{throw new Rejection('invalid_json');}
  record=validate(kind,parsed,env.PUBLIC_DENY_TERMS||'');body=JSON.stringify(record);payloadHash=await hash(kind+':'+body);
  const paths=new Set([record.thumbnail,record.hero,record.src,...(record.public_screenshots||[]).map(v=>v.src),...(record.screenshots||[]).map(v=>v.src),...(record.before_after||[]).flatMap(v=>[v.before,v.after])].filter(Boolean));
  for(const path of paths){if(!await env.DB.prepare('SELECT hash FROM media WHERE hash=?').bind(path.slice(7,-5)).first())throw new Rejection('missing_media');}
 }
 const previous=await env.DB.prepare('SELECT payload_hash FROM deliveries WHERE key=?').bind(key).first();if(previous){if(previous.payload_hash!==payloadHash)throw new Rejection('idempotency_conflict',409);return json({ok:true,id:record.id,...(record.src?{src:record.src}:{}),duplicate:true});}
 const insertDelivery=env.DB.prepare('INSERT INTO deliveries(key,payload_hash,kind,record_id,created_at) VALUES(?,?,?,?,?)').bind(key,payloadHash,kind,record.id,now);
 const mutation=kind==='media-upload'?env.DB.prepare('INSERT OR IGNORE INTO media(hash,bytes,width,height,created_at) VALUES(?,?,?,?,?)').bind(record.id,body.buffer,record.width,record.height,now):env.DB.prepare('INSERT INTO records(kind,id,slug,payload,updated_at) VALUES(?,?,?,?,?) ON CONFLICT(kind,id) DO UPDATE SET slug=excluded.slug,payload=excluded.payload,updated_at=excluded.updated_at').bind(kind,record.id,record.slug||record.id,body,now);
 const dailyClaim=kind==='devblogs'?[env.DB.prepare("INSERT INTO daily_editions(publication_day,record_id,created_at) SELECT ?,?,? WHERE NOT EXISTS(SELECT 1 FROM records WHERE kind='devblogs' AND id=?)").bind(londonDay(now),record.id,now,record.id)]:[];
 const existing=kind==='devblogs'?await env.DB.prepare("SELECT json_extract(payload,'$.youtube_id') AS youtube_id FROM records WHERE kind='devblogs' AND id=?").bind(record.id).first():null;
 const fresh=kind==='devblogs'&&!existing,videoReleased=kind==='devblogs'&&!!record.youtube_id&&!existing?.youtube_id;
 const announce=fresh&&(webhookUrl(env.DISCORD_DEVBLOG_WEBHOOK)||webhookUrl(env.DISCORD_ANNOUNCE_WEBHOOK));
 try{await env.DB.batch([...dailyClaim,insertDelivery,mutation,env.DB.prepare('INSERT INTO audit(event,kind,created_at) VALUES(?,?,?)').bind('accepted',kind,now)]);}catch{
  const winner=await env.DB.prepare('SELECT payload_hash FROM deliveries WHERE key=?').bind(key).first();if(winner?.payload_hash===payloadHash)return json({ok:true,id:record.id,...(record.src?{src:record.src}:{}),duplicate:true});
  if(kind==='devblogs'&&!winner&&!await env.DB.prepare("SELECT 1 FROM records WHERE kind='devblogs' AND id=?").bind(record.id).first()&&await env.DB.prepare('SELECT 1 FROM daily_editions WHERE publication_day=?').bind(londonDay(now)).first())throw new Rejection('daily_update_limit',429);
  throw new Rejection(winner?'idempotency_conflict':'record_conflict',409);
 }
 // Retain only bounded operational history; published content and delivery keys remain durable.
 await env.DB.batch([env.DB.prepare('DELETE FROM rate_limits WHERE bucket < ?').bind(tokenHash.slice(0,12)+':'+(Math.floor(Date.now()/60000)-60)),env.DB.prepare('DELETE FROM audit WHERE created_at < ?').bind(new Date(Date.now()-30*86400000).toISOString())]);
 // A new Dev Blog is also posted to #dev-updates; a Discord failure never fails the publish.
 if(announce)await announceDevBlog(env,record);
 // Bluesky and Mastodon get the same news once their secrets are set (worker/social.mjs).
 if(fresh)await share(env,devBlogPost(record));
 if(fresh)await pingIndexNow(env,record);
 // The first delivery that carries the video also opens the next-episode poll in #polls (optional DISCORD_POLLS_WEBHOOK).
 // A video added to an existing article gets its own #dev-updates post; a new article's card already links its video.
 if(videoReleased&&!fresh){const news=videoAnnouncement(record,origin);if(news)await postDiscord(env.DISCORD_DEVBLOG_WEBHOOK,news);await share(env,devBlogPost(record,{video:true}));}
 const poll=videoReleased?videoPoll(record,origin):null;if(poll)await postDiscord(env.DISCORD_POLLS_WEBHOOK,poll);
 console.log(JSON.stringify({event:'content_accepted',kind}));return json({ok:true,id:record.id,...(record.src?{src:record.src}:{})},201);
}
// Every half hour: a Short that appeared on the channel in the last three days and hasn't been posted yet goes to
// #dev-updates once. The first run only records what is already there, so old Shorts are never posted.
const shortsCron='*/30 * * * *';
export async function announceShorts(env,load=fetch){
 const shorts=(await channelFeed(env,load)).filter(v=>v.short);
 if(!shorts.length)return 0;
 const known=new Set((await env.DB.prepare('SELECT id FROM announced_videos').all()).results.map(r=>r.id)),now=new Date().toISOString();
 const seeding=!known.size,recent=new Date(Date.now()-3*86400000).toISOString();let posted=0;
 for(const s of shorts.filter(v=>!known.has(v.id)).reverse()){
  if(!seeding&&s.published>=recent){const sent=await postDiscord(env.DISCORD_DEVBLOG_WEBHOOK,{username:'Project Tiger',allowed_mentions:{parse:[]},content:`**New Short: ${s.title.slice(0,150)}**\nhttps://youtube.com/shorts/${s.id}`});if(!sent.sent)continue;posted++;await share(env,shortPost(s));}
  await env.DB.prepare('INSERT OR IGNORE INTO announced_videos(id,announced_at) VALUES(?,?)').bind(s.id,now).run();
 }
 return posted;
}
export default {email:receive,async scheduled(event,env){if(event.cron===automationCron){try{console.log(JSON.stringify({event:'live_data_refresh',...await refreshLiveData(env)}));}catch(error){console.log(JSON.stringify({event:'live_data_refresh_failed',detail:String(error?.message||error).slice(0,200)}));}}if(event.cron===automationCron||event.cron===summaryCron){await runAutomation(env,event);return;}if(event.cron==='17 3 * * *'&&env.RELEASES){try{console.log(JSON.stringify({event:'release_retention',...await releaseRetention(env)}));}catch(error){console.log(JSON.stringify({event:'release_retention_failed',detail:String(error?.message||error).slice(0,200)}));}}if(event.cron===shortsCron){await announceShorts(env);if(new Date(event.scheduledTime||Date.now()).getUTCMinutes()<30)await celebrate(env,await recordGrowth(env),payload=>postDiscord(env.DISCORD_DEVBLOG_WEBHOOK,payload));return;}if(event.cron===weeklyCron){const payload=await digest(env);if(payload)await postDiscord(env.DISCORD_ANNOUNCE_WEBHOOK,payload);return;}await env.DB.batch([env.DB.prepare('DELETE FROM quarantine WHERE created_at < ?').bind(new Date(Date.now()-30*86400000).toISOString()),env.DB.prepare('DELETE FROM referral_daily WHERE day < ?').bind(new Date(Date.now()-400*86400000).toISOString().slice(0,10))]);await pruneReportLimits(env).catch(()=>{});await pruneReportUploads(env).catch(()=>{});await pruneTesterKeys(env).catch(()=>{});await pruneRelayLimits(env).catch(()=>{});await pruneStarts(env).catch(()=>{}); pruneTesterLinks(env).catch(()=>{});await pruneTesterAccounts(env).catch(()=>{});await pruneFriends(env).catch(()=>{});await pruneClans(env).catch(()=>{});await pruneWebSessions(env).catch(()=>{});await pruneGuardians(env).catch(()=>{});await pruneFireteams(env).catch(()=>{});},async fetch(request,env,ctx){
 const response=await route(request,env,ctx);
 if(!onProduction(request))return previewResponse(response);// review clicks on preview hosts are not counted and not indexed
 ctx?.waitUntil?.(countVisit(request,env,response));return response;
}};
// Preview versions (<alias>-d1reimagined.*.workers.dev) run with production bindings, so public routes must not write there.
export const onProduction=request=>new URL(request.url).hostname==='d1reimagined.com';
export function previewResponse(response){const headers=new Headers(response.headers);headers.set('X-Robots-Tag','noindex, nofollow');return new Response(response.body,{status:response.status,statusText:response.statusText,headers});}
async function route(request,env,ctx){
 try{
  const url=new URL(request.url),path=url.pathname;
  if(path.includes('%')||path.includes('//'))throw new Rejection('not_found',404);
  if(url.protocol==='http:')return secure(Response.redirect(origin+path+url.search,301));
  if(path!=='/'&&path.endsWith('/'))return secure(Response.redirect(origin+path.slice(0,-1)+url.search,301));
  if(path.endsWith('/index.html'))return secure(Response.redirect(origin+(path.slice(0,-11)||'/')+url.search,301));
  if(path==='/.well-known/security.txt'&&['GET','HEAD'].includes(request.method))return secure(new Response(request.method==='HEAD'?null:'Contact: mailto:security@d1reimagined.com\nPolicy: https://d1reimagined.com/security\nExpires: 2027-10-01T00:00:00Z\nCanonical: https://d1reimagined.com/.well-known/security.txt\nPreferred-Languages: en\n',{headers:{'Content-Type':'text/plain; charset=utf-8','Cache-Control':'public, max-age=3600'}}));
  // Google Search Console ownership file (property https://d1reimagined.com/, added 28 October 2026); removing it unverifies the site.
  if(path==='/google71706c316aec76d5.html'&&['GET','HEAD'].includes(request.method))return secure(new Response(request.method==='HEAD'?null:'google-site-verification: google71706c316aec76d5.html',{headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'public, max-age=86400'}}));
  if(env.INDEXNOW_KEY&&path==='/'+env.INDEXNOW_KEY+'.txt'&&['GET','HEAD'].includes(request.method))return secure(new Response(request.method==='HEAD'?null:env.INDEXNOW_KEY,{headers:{'Content-Type':'text/plain; charset=utf-8','Cache-Control':'public, max-age=86400'}}));
  if(path==='/api/releases/latest'&&['GET','HEAD'].includes(request.method))return json(await latestRelease(env,origin),200,'public, max-age=60');
  if(path.startsWith('/downloads/'))return await releaseDownload(request,env,ctx);
  if(STATUS_PATHS.has(path)&&['GET','HEAD'].includes(request.method)){const r=await serveStatusEmbeds(request,env,ctx,path);if(r)return path.startsWith('/embed/')?r:secure(r);}
  if(path==='/api/internal/known-issues'){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('forbidden',403);if(request.method!=='PUT')throw new Rejection('method',405);return json(await writeKnown(request,env));}
  if(path==='/api/mission-notes.tsv'&&['GET','HEAD'].includes(request.method))return secure(await serveNotesTsv(request,env,ctx));
  if(path==='/api/completions.tsv'&&['GET','HEAD'].includes(request.method))return secure(await serveCompletions(request,env,ctx));
  if(path==='/api/internal/completions'){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='PUT')throw new Rejection('method',405);return json(await writeCompletions(request,env));}
  if(path==='/api/mission-status'&&['GET','HEAD'].includes(request.method))return secure(await serveStatus(request,env,ctx));
  if(path==='/api/internal/mission-status'){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='PUT')throw new Rejection('method',405);return json(await writeStatus(request,env));}
  if(path==='/api/client-knobs'&&['GET','HEAD'].includes(request.method))return secure(await serveClientKnobs(request,env,ctx));
  if(path==='/api/notice'&&['GET','HEAD'].includes(request.method))return secure(await serveNotice(request,env));
  if(path==='/api/internal/notice'){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(!['PUT','DELETE'].includes(request.method))throw new Rejection('method',405);return json(await writeNotice(request,env));}
  if(path==='/api/internal/mission-notes'){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(!['GET','PUT'].includes(request.method))throw new Rejection('method',405);return json(await triageNotes(request,env));}
  if(path==='/api/internal/client-knobs'){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);if(request.method==='PUT')return json(await writeClientKnobs(request,env));throw new Rejection('method',405);}
  if(path.startsWith('/api/internal/releases/')){if(!await authorised(request,env.RELEASES_TOKEN))throw new Rejection('unauthorised',401);const rest=path.slice(23);if(rest==='publish'&&request.method==='POST')return json(await releasePublish(request,env));if(rest==='retention'&&request.method==='POST')return json(await releaseRetention(env));const m=rest.match(/^upload\/([^/]+)$/);if(m)return json(await releaseUpload(request,env,m[1]));throw new Rejection('not_found',404);}
  if(path==='/api/reports')return secure(await handleReport(request,env,ctx));
  if(path==='/api/tester/relay')return secure(await testerRelay(request,env));
  if(path==='/api/tester/new')return secure(await testerNew(request,env));
  if(path==='/api/tester/account')return secure(await testerAccount(request,env));
  if(['/api/roadmap','/api/status','/api/todo'].includes(path)&&request.method==='GET')return secure(await serveDoc(env,path.slice(5)));
  if(path==='/api/friends'||path.startsWith('/api/friends/'))return secure(await testerFriends(request,env));
  if(path==='/api/clans'||path.startsWith('/api/clans/'))return secure(await testerClans(request,env));
  if(path==='/api/internal/clans'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='GET')throw new Rejection('method_not_allowed',405);return json(await clansFeed(env));}
  if(path==='/api/internal/guardians'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='PUT')throw new Rejection('method_not_allowed',405);const r=await writeGuardians(request,env);if(r.error)throw new Rejection(r.error,400);return json(r);}
  if(path==='/api/players-online'&&request.method==='GET')return secure(await playersOnline(env));
  if(path==='/api/rotation'&&request.method==='GET')return secure(rotation());
  if(path==='/api/internal/fleet'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='PUT')throw new Rejection('method_not_allowed',405);const r=await writeFleet(request,env);if(r.error)throw new Rejection(r.error,400);return json(r);}
  if(path==='/api/internal/world'||path==='/api/internal/countries'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);const world=path.endsWith('world');if(!(world?['GET','PUT']:['GET']).includes(request.method))throw new Rejection('method_not_allowed',405);if(!world)return json(await startsByCountry(env));const r=await worldRecord(request,env);return json(r.body,r.status);}
  if(path==='/api/internal/bug-intake'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.method!=='GET')throw new Rejection('method_not_allowed',405);return json(await bugIntake(env,Number(new URL(request.url).searchParams.get('since'))||0));}
  if(path==='/api/fleet-status'){if(request.method!=='GET')throw new Rejection('method_not_allowed',405);return fleetStatus(env);}
  if(path==='/api/internal/friends'||path==='/api/internal/presence'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(path.endsWith('friends')){if(request.method!=='GET')throw new Rejection('method_not_allowed',405);return json(await friendsFeed(env));}if(request.method!=='PUT')throw new Rejection('method_not_allowed',405);const r=await writePresence(request,env);if(r.error)throw new Rejection(r.error,400);return json(r);}
  if(path.startsWith('/api/web/'))return secure(await webSignIn(request,env));
  if(path==='/api/tester/link/callback'&&isWebState(url.searchParams.get('state')))return secure(await webCallback(request,env));
  if(isCompanion(path))return secure(await companion(request,env));
  if(path.startsWith('/api/tester/link'))return secure(await testerLink(request,env));
  // The VPS pulls the active tester keys (hashes and tester ids only) every minute, and when somebody it does not know connects.
  if(path==='/api/internal/tester-keys'){if(!await authorised(request,env.TESTER_KEYS_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='GET')throw new Rejection('method_not_allowed',405);return json(await keysFeed(env));}
  if(path==='/api/internal/mail'){if(!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);return json(await queue(request,env));}
  if(path==='/api/internal/discord-announce')return await reannounce(request,env);
  if(path==='/api/internal/discord-digest')return await digestRequest(request,env);
  if(path==='/api/internal/referrals'){if(!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);return json(await referralReport(env,Math.min(Math.max(Number(url.searchParams.get('days'))||30,1),400)));}
  if(path==='/api/internal/growth'){if(!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);if(request.method!=='POST')throw new Rejection('method_not_allowed',405);const {day,values,sources,videos}=await growthBody(request);return json({ok:true,saved:await saveGrowth(env,day,values,sources,videos)});}
  // Lab notes come from the always-on server with a token that can do nothing else (LIVE_TOKEN), or from the PC.
  if(path==='/api/internal/live'){if(!await authorised(request,env.LIVE_TOKEN)&&!await authorised(request,env.PUBLISH_TOKEN))throw new Rejection('unauthorised',401);if(request.headers.get('origin'))throw new Rejection('browser_write_forbidden',403);
   if(request.method==='GET')return json({unmapped:await unmappedSteps(env)});
   if(request.method!=='POST')throw new Rejection('method_not_allowed',405);
   const note=await liveBody(request),saved=await saveLive(env,note);
   const announced=saved&&!note.unmapped&&await announceLab(env,note,aheadOfVideo((await blogRecords(env)).map(r=>r.blog),note.step),payload=>postDiscord(env.DISCORD_DEVBLOG_WEBHOOK,payload));
   return json({ok:true,saved,announced,...note.unmapped?{unmapped:note.step}:{}});}
  if(path==='/api/discord/interactions')return secure(await discordInteraction(request,env,ctx));
  if(path.startsWith('/api/internal/'))return await writeContent(request,env,path.slice(14));
  if(!['GET','HEAD'].includes(request.method))throw new Rejection('method_not_allowed',405);
  if(path==='/discord'||path==='/github'||path==='/youtube')return secure(new Response(null,{status:302,headers:{Location:path==='/discord'?links.discordShortLink:links[path.slice(1)],'Cache-Control':'public, max-age=300'}}));
  const legacy=legacyDestination(path);if(legacy)return redirect(legacy);
  if(path==='/members'||path.startsWith('/members/'))throw new Rejection('not_found',404);
  if(path==='/api/public/content')return json(await publicData(env),200,'public, max-age=60');
  if(path.startsWith('/api/'))throw new Rejection('not_found',404);
  if(path==='/sitemap.xml'||path==='/feed.xml'||path==='/llms.txt'||path==='/latest'||path==='/latest/thumbnail'||path==='/latest/short'||path==='/badge/short.json'||path==='/badge/lab.json'||path==='/badge/mission.json'||path==='/badge/latest.json'||path==='/badge/youtube.json'||path==='/badge/discord.json'||staticPaths.includes(path))return secure(await discovery(request,env));
  // Media URLs carry the image's SHA-256, so the bytes behind one never change.
  const media=path.match(/^\/media\/([a-f0-9]{64})\.webp$/);if(media){if(!await publicImage(env,path))throw new Rejection('not_found',404);const row=await env.DB.prepare('SELECT bytes FROM media WHERE hash=?').bind(media[1]).first();if(!row)throw new Rejection('not_found',404);return secure(new Response(request.method==='HEAD'?null:new Uint8Array(row.bytes),{headers:{'Content-Type':'image/webp','Cache-Control':'public, max-age=31536000, immutable'}}));}
  const blog=path.match(/^\/devblogs\/([a-z0-9]+(?:-[a-z0-9]+)*)\/?$/);if(blog)return await article(request,env,blog[1]);
  const versionedAsset=/^\/assets\/[a-z0-9-]+\.(?:css|js)$/.test(path)&&/^[a-f0-9]{12}$/.test(url.searchParams.get('v')||'');
  const asset=await env.ASSETS.fetch(versionedAsset&&request.method==='HEAD'?new Request(request,{method:'GET'}):request);
  if(asset.ok&&versionedAsset){const body=await asset.arrayBuffer(),headers=new Headers(asset.headers);if((await hash(body)).slice(0,12)===url.searchParams.get('v'))headers.set('Cache-Control','public, max-age=31536000, immutable');return secure(new Response(request.method==='HEAD'?null:body,{status:asset.status,headers}));}
  return secure(asset);
 }catch(error){
  const known=error instanceof Rejection;
  if(!known){console.log(JSON.stringify({event:'request_failed'}));if(request.headers.get('Accept')?.includes('text/html')&&!new URL(request.url).pathname.startsWith('/api/')){try{const page=await env.ASSETS.fetch(new Request(new URL('/503.html',request.url)));return secure(new Response(request.method==='HEAD'?null:page.body,{status:503,headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store','X-Robots-Tag':'noindex'}}));}catch{}}}
  return json({error:known?error.code:'temporarily_unavailable'},known?error.status:503);
 }
}
