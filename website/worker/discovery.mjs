// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
const origin='https://d1reimagined.com';
import {blogRecords} from './audience.mjs';
import {missionTracker,missionTeaser,countsLine,kindsLine,labTime,labNote,stepTitle,fillStage} from './mission.mjs';
import {readRegisterCounts} from './mission-status.mjs';
import {liveEntries} from './live.mjs';
import {readLiveData,fillLive} from './live-data.mjs';
const escape=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
// Community links; tests keep these equal to scripts/site-config.mjs.
export const links={discord:'https://discord.gg/SktgRbWvDd',discordShortLink:'https://discord.gg/Mdh9vEhyFG',github:'https://github.com/p3n1cillin/project-tiger-source',youtube:'https://www.youtube.com/@d1reimagined',youtubeSubscribe:'https://www.youtube.com/@d1reimagined?sub_confirmation=1'};
export const staticPaths=['/','/project','/emulation','/progress','/roadmap','/about','/community','/week','/clans','/mods','/collaborate','/press','/support','/security','/copyright','/privacy.html','/terms.html','/es','/pt-br','/de','/fr'];
export async function blogs(env){return (await blogRecords(env)).map(r=>r.blog);}
export const displayDate=value=>new Date(value).toLocaleDateString('en-GB',{timeZone:'Europe/London',day:'numeric',month:'long',year:'numeric'});
// Shorts come from the channel's public feed, which marks them with /shorts/ links; the edge caches it for 30 minutes.
// Without YOUTUBE_CHANNEL_ID (as in tests) or when YouTube doesn't answer, the section is simply left out.
const xmlText=s=>s.replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&quot;/g,'"').replace(/&#39;/g,"'").replace(/&amp;/g,'&');
// The channel's newest uploads (up to 15), long videos and Shorts alike, with their public view counts.
export async function channelFeed(env,load=fetch){
 if(!/^UC[\w-]{22}$/.test(env.YOUTUBE_CHANNEL_ID||''))return [];
 try{
  const r=await load('https://www.youtube.com/feeds/videos.xml?channel_id='+env.YOUTUBE_CHANNEL_ID,{cf:{cacheTtl:1800,cacheEverything:true},signal:AbortSignal.timeout(2500)});
  if(!r.ok)return [];
  return [...(await r.text()).matchAll(/<entry>[\s\S]*?<\/entry>/g)].map(([entry])=>{
   const link=entry.match(/youtube\.com\/(shorts\/|watch\?v=)([A-Za-z0-9_-]{11})"/);
   const views=entry.match(/<media:statistics views="(\d+)"/)?.[1];
   return {id:link?.[2],short:link?.[1]==='shorts/',title:xmlText(entry.match(/<title>([^<]*)<\/title>/)?.[1]||'').replace(/\s*#Shorts\b/i,'').trim(),published:entry.match(/<published>([^<]+)<\/published>/)?.[1]||'',views:views==null?null:Number(views)};
  }).filter(v=>v.id&&v.title);
 }catch{return [];}
}
export const channelShorts=async(env,load=fetch)=>(await channelFeed(env,load)).filter(v=>v.short).slice(0,8);
// Press kit: the newest milestone and ready-to-use images, so a writer can cover the latest news without asking.
export function pressLatest(items){
 const b=items.find(i=>i.milestone)||items[0];if(!b)return '';
 const video=/^[A-Za-z0-9_-]{11}$/.test(b.youtube_id||'')?` · <a href="https://www.youtube.com/watch?v=${b.youtube_id}" rel="noopener noreferrer">Watch the video</a>`:'';
 const images=items.flatMap(i=>i.screenshots.map(image=>({image,blog:i}))).slice(0,6);
 const grid=images.length?`<h2>Press images</h2><p>Recent development screenshots, free to use in coverage with credit to “Project Tiger”.</p><div class="art-gallery project-gallery press-images">${images.map(({image,blog})=>`<figure><a class="gallery-trigger" href="${escape(image.src)}" data-gallery data-caption="${escape(blog.title)} · ${escape(displayDate(blog.published_at))}" aria-label="View screenshot from ${escape(blog.title)}"><img class="media-art" src="${escape(image.src)}" width="1200" height="675" loading="lazy" alt="${escape(image.alt)}"></a><figcaption><p class="caption">${escape(blog.title)} · ${escape(displayDate(blog.published_at))} · <a href="${escape(image.src)}" download>Download</a></p></figcaption></figure>`).join('')}</div>`:'';
 return `<div data-press-latest><h2>Latest milestone</h2><p><strong>${escape(b.milestone||b.title)}</strong> (${escape(displayDate(b.published_at))}). <a href="/devblogs/${escape(b.slug)}">Read the Dev Blog</a>${video}</p>${grid}</div>`;
}
// Each Dev Blog with a video is listed with it in the sitemap, so search engines can show the article in video results.
const videoEntry=b=>/^[A-Za-z0-9_-]{11}$/.test(b.youtube_id||'')?`<video:video><video:thumbnail_loc>${b.thumbnail?origin+escape(b.thumbnail):`https://i.ytimg.com/vi/${b.youtube_id}/hqdefault.jpg`}</video:thumbnail_loc><video:title>${escape(b.title.slice(0,100))}</video:title><video:description>${escape((b.summary||b.title).slice(0,2048))}</video:description><video:player_loc>https://www.youtube.com/embed/${b.youtube_id}</video:player_loc><video:publication_date>${escape(b.published_at)}</video:publication_date><video:family_friendly>yes</video:family_friendly></video:video>`:'';
// /llms.txt: a plain summary for AI assistants and answer engines (llmstxt.org), current with every new Dev Blog.
export function llmsText(items,live=[],counts=null){
 const lab=labNote(items,live);
 return `# Project Tiger

> An independent, open-source project running the original Destiny (2014) on PC, where it was never released: its final PS4 version runs in the shadPS4 emulator against local stand-in services built on aknumbers' Destiny 1 Preservation Project, developed in the open on GitHub with its testers. Early tester builds are published on GitHub for people with their own legally obtained copy; the complete game is not playable. Not affiliated with or endorsed by Bungie. No game files, keys or extracted assets are distributed.

Current progress: ${counts?`${countsLine(counts)} (${kindsLine(counts)}), counted from the public register on GitHub`:'see the progress page for what works in the game'}. ${items.length} Dev Blogs published${items[0]?`, the latest on ${displayDate(items[0].published_at)}`:''}. It is experimental and not a playable release.${lab?`

Latest from the lab (${labTime(lab.observed_at)}, project time): ${lab.headline.replace(/[.!?]+$/,'')}. Reported from a lab run; not yet shown in a Dev Blog video.`:''}

## Project

- [Progress](${origin}/progress): dated status from the project's own files on GitHub
- [About the project](${origin}/project): what is being restored and how
- [How it works](${origin}/emulation): Destiny 1 on PC, in the shadPS4 emulator, against local stand-in services
- [Mods](${origin}/mods): the optional extras that come with the game, all off by default
- [Roadmap](${origin}/roadmap): every milestone, where it stands, what is left and what comes next
- [Press kit](${origin}/press): facts, images and links for writers and creators
- [Collaborate](${origin}/collaborate): how to help with code, testing and research

## Elsewhere

- [Source code on GitHub](${links.github}): open source
- [YouTube channel](${links.youtube}): videos and Shorts
- [Discord community](${links.discordShortLink})
- [Tester builds on GitHub](${links.github}/releases): early tester builds; you need your own copy of the game

## Other languages

- [Español](${origin}/es) · [Português (Brasil)](${origin}/pt-br) · [Deutsch](${origin}/de) · [Français](${origin}/fr)
`;
}
export function structured(data){return `<script type="application/ld+json">${JSON.stringify(data).replaceAll('<','\\u003c')}</script>`;}
export async function discovery(request,env){
 const url=new URL(request.url),path=url.pathname,items=await blogs(env),query=(url.searchParams.get('q')||'').trim().slice(0,100);
 if(path==='/sitemap.xml')return new Response(`<?xml version="1.0" encoding="UTF-8"?><urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:video="http://www.google.com/schemas/sitemap-video/1.1">${staticPaths.map(p=>`<url><loc>${origin+p}</loc>${['/','/progress'].includes(p)&&items[0]?`<lastmod>${escape(items.map(b=>b.modified_at||b.published_at).sort().pop())}</lastmod>`:''}</url>`).join('')}</urlset>`,{headers:{'Content-Type':'application/xml; charset=utf-8','Cache-Control':'public, max-age=60'}});
 if(path==='/llms.txt')return new Response(request.method==='HEAD'?null:llmsText(items,await liveEntries(env),await readRegisterCounts(env)),{headers:{'Content-Type':'text/plain; charset=utf-8','Cache-Control':'public, max-age=300'}});
 // Always the newest Dev Blog and its picture, and live badges (shields.io endpoint format): the GitHub README shows these,
 // so it stays current without commits. A ?ref= on /latest is passed on to the article for the referral counts.
 if(path==='/latest'||path==='/latest/thumbnail'){
  const ref=(url.searchParams.get('ref')||'').replace(/[^a-z0-9-]/gi,'').slice(0,32),pictured=items.find(b=>b.thumbnail);
  const to=path==='/latest'?(items[0]?origin+'/devblogs/'+items[0].slug+(ref?'?ref='+ref:''):origin+'/devblogs'):pictured?origin+pictured.thumbnail:origin+'/assets/project-tiger-mark-1024.png';
  return new Response(null,{status:302,headers:{Location:to,'Cache-Control':'public, max-age=300'}});
 }
 // The newest Short and its badge, so the README always points at the latest footage.
 if(path==='/latest/short'||path==='/badge/short.json'){
  const short=(await channelShorts(env))[0];
  if(path==='/latest/short')return new Response(null,{status:302,headers:{Location:short?'https://www.youtube.com/shorts/'+short.id:links.youtube+'/shorts','Cache-Control':'public, max-age=300'}});
  const title=short?.title.length>70?short.title.slice(0,69).trimEnd()+'…':short?.title;
  return new Response(JSON.stringify({schemaVersion:1,label:'newest Short',message:title||'on YouTube',color:'ff0000',namedLogo:'youtube',cacheSeconds:1800}),{headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'public, max-age=300','Access-Control-Allow-Origin':'*'}});
 }
 // The newest lab note's step, so the README shows what's happening between Dev Blogs.
 if(path==='/badge/lab.json'){
  // Lab work a Dev Blog has since shown on video reads as caught up rather than as news.
  const live=await liveEntries(env),note=labNote(items,live),recent=live.some(n=>Date.parse(n.observed_at)>Date.now()-7*86400000);
  const badge={label:'from the lab',message:note?`${note.state==='testing'?'testing':'works'}: ${stepTitle(note.step)}`:recent?'all shown on video':'quiet this week',color:note?'e9b949':recent?'5b8def':'8b949e'};
  return new Response(JSON.stringify({schemaVersion:1,...badge,cacheSeconds:600}),{headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'public, max-age=120','Access-Control-Allow-Origin':'*'}});
 }
 if(path==='/badge/mission.json'||path==='/badge/latest.json'||path==='/badge/youtube.json'||path==='/badge/discord.json'){
  // Community counts come from the hourly growth record (shields.io retired its YouTube badge, and its Discord one needs
  // the server widget switched on).
  const column={'/badge/youtube.json':'youtube_subscribers','/badge/discord.json':'discord_members'}[path];
  const count=column?(await env.DB.prepare(`SELECT ${column} AS n FROM growth_daily WHERE ${column} IS NOT NULL ORDER BY day DESC LIMIT 1`).first().catch(()=>null))?.n:null;
  const badge=path==='/badge/youtube.json'?{label:'YouTube',message:count==null?'subscribe':`${count} subscribers`,color:'ff0000',namedLogo:'youtube'}
   :path==='/badge/discord.json'?{label:'Discord',message:count==null?'join':`${count} members`,color:'5865f2',namedLogo:'discord'}:path==='/badge/mission.json'?(c=>c?{label:'In game',message:`${c.works} of ${c.total} activities`,color:'3fb950'}:{label:'In game',message:'updating',color:'8b949e'})(await readRegisterCounts(env))
   :{label:'latest Dev Blog',message:items[0]?new Date(items[0].published_at).toLocaleDateString('en-GB',{timeZone:'Europe/London',day:'numeric',month:'short',year:'numeric'}):'coming soon',color:'5b8cff'};
  return new Response(JSON.stringify({schemaVersion:1,...badge,cacheSeconds:1800}),{headers:{'Content-Type':'application/json; charset=utf-8','Cache-Control':'public, max-age=300','Access-Control-Allow-Origin':'*'}});
 }
 if(path==='/feed.xml')return new Response(`<?xml version="1.0" encoding="UTF-8"?><rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom" xmlns:media="http://search.yahoo.com/mrss/"><channel><title>Project Tiger Dev Blogs</title><link>${origin}/devblogs</link><atom:link href="${origin}/feed.xml" rel="self" type="application/rss+xml"/><description>Destiny 1 preservation and development updates.</description><language>en-gb</language>${items[0]?`<lastBuildDate>${new Date(items[0].modified_at||items[0].published_at).toUTCString()}</lastBuildDate>`:''}<image><url>${origin}/apple-touch-icon.png</url><title>Project Tiger Dev Blogs</title><link>${origin}/devblogs</link></image>${items.map(b=>`<item><title>${escape(b.title)}</title><link>${origin}/devblogs/${escape(b.slug)}</link><guid isPermaLink="true">${origin}/devblogs/${escape(b.slug)}</guid><description>${escape(b.summary+(/^[A-Za-z0-9_-]{11}$/.test(b.youtube_id||'')?' Watch the video: https://youtu.be/'+b.youtube_id:''))}</description>${b.thumbnail?`<media:thumbnail url="${origin}${escape(b.thumbnail)}"/>`:''}${b.tags.map(t=>`<category>${escape(t)}</category>`).join('')}<pubDate>${new Date(b.published_at).toUTCString()}</pubDate></item>`).join('')}</channel></rss>`,{headers:{'Content-Type':'application/rss+xml; charset=utf-8','Cache-Control':'public, max-age=60'}});
 const asset=path==='/'?'/index.html':path.endsWith('.html')?path:path+'/index.html';
 const page=await env.ASSETS.fetch(new Request(new URL(asset,request.url),{headers:{Accept:'text/html'}}));if(!page.ok)return page;let html=await page.text();
 if(items.length){
  if(path==='/press')html=html.replace('<div data-press-latest></div>',()=>pressLatest(items));
  const latest=items[0],fields={focus:'Destiny 1 on PC',latest_blog:latest.title,updated:displayDate(latest.published_at)};
  for(const [key,value] of Object.entries(fields))html=html.replace(new RegExp(`(data-status-field="${key}">)[^<]*`,'g'),`$1${escape(value)}`);
 }
 const live=['/','/press','/progress','/roadmap'].includes(path)?await liveEntries(env):[];
 const counts=await readRegisterCounts(env);
 html=fillStage(html,counts);
 if(['/','/progress','/roadmap'].includes(path))html=fillLive(html,await readLiveData(env));
 if(path==='/progress')html=html.replace(/<section class="mission-tracker" data-mission[\s\S]*?<\/ol><\/section>/,()=>missionTracker(counts,live,items));
 if(['/','/press','/roadmap'].includes(path))html=html.replace(/<a class="mission-teaser" data-mission-teaser[\s\S]*?<\/a>/,()=>missionTeaser(counts,live,items));
 html=html.replace('</head>',structured({'@context':'https://schema.org','@type':'WebSite',name:'Project Tiger',url:origin})+'</head>');
 const headers=new Headers(page.headers);
 // These describe the asset template, not the generated page.
 for(const name of ['ETag','Last-Modified','Content-Length','Content-Encoding','Content-Range','Accept-Ranges','Content-MD5','Digest','Age','Expires'])headers.delete(name);
 headers.set('Content-Type','text/html; charset=utf-8');
 headers.set('Cache-Control','public, max-age=60');
 return new Response(request.method==='HEAD'?null:html,{headers});
}
