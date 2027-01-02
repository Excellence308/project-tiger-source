// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {writeFile,mkdir} from 'node:fs/promises';
// The owner's names stay out of git: set PUBLISHER_OWNER_TERMS (|-separated) to scan for them.
const ownerTerms=process.env.PUBLISHER_OWNER_TERMS?new RegExp(process.env.PUBLISHER_OWNER_TERMS,'i'):null;
const origin='https://d1reimagined.com';
const browserAgent='Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/146.0.0.0 Safari/537.36';
const attempts=[
 ...['/','/project','/about','/progress','/roadmap','/community','/mods','/collaborate','/press','/support','/security','/copyright','/privacy.html','/terms.html','/sitemap.xml','/.well-known/security.txt','/api/public/content'].map(path=>({path,expected:[200],public:true})),
 ...['/.git/HEAD','/.env','/.dev.vars','/backup.sql','/database.sqlite3','/wrangler.jsonc','/README.md','/worker/index.mjs','/runtime/website-audit/development-readme.private.md','/assets/site.js.map','/assets/owner.js','/assets/account.js','/assets/%6fwner.js','//assets/owner.js','/api/debug','/api/requests','/api/requests/challenge','/api/auth/login','/members/api/content','/members/api/requests','/members/api/invitations','/members/media/'+'a'.repeat(64)+'.webp','/members/files/not-a-real-file','/missing-page-for-security-check'].map(path=>({path,expected:[404]})),
 // Every /api/internal/* path demands the publish token before anything else, so retired names answer 401 rather than 404.
 ...['/api/internal/devblogs','/api/internal/mail','/api/internal/invitations'].map(path=>({path,expected:[401]})),
 ...['/devblogs','/media','/feed.xml','/members','/members/devblogs','/members/owner','/sign-in','/request-membership'].map(path=>({path,expected:[301],retired:true})),
 {path:'/devblogs?q=%22%3E%3Csvg%20onload%3Dalert(98765)%3E',expected:[301],unsafe:'<svg onload=alert(98765)>'},
 {path:'/api/auth/login',method:'POST',headers:{Origin:'https://attacker.example','Content-Type':'application/json'},body:'{}',expected:[404,405]},
 {path:'/api/internal/devblogs',method:'POST',headers:{Origin:'https://attacker.example','Content-Type':'application/json'},body:'{}',expected:[401]}
];
const results=[],findings=[];
for(const attempt of attempts){
 try{
  const response=await fetch(origin+attempt.path,{method:attempt.method||'GET',headers:{'User-Agent':browserAgent,...attempt.headers},body:attempt.body,redirect:'manual',signal:AbortSignal.timeout(15000)}),body=await response.text(),entry={path:attempt.path,status:response.status,cache:response.headers.get('cache-control'),robots:response.headers.get('x-robots-tag'),location:response.headers.get('location')};
  if(!attempt.expected.includes(response.status))findings.push({path:attempt.path,issue:'unexpected_status',status:response.status});
  for(const header of ['Content-Security-Policy','Strict-Transport-Security','X-Content-Type-Options','Referrer-Policy','Permissions-Policy'])if(!response.headers.has(header))findings.push({path:attempt.path,issue:'missing_header',header});
  if(attempt.retired&&!/^\/(?:progress|community)/.test(entry.location||''))findings.push({path:attempt.path,issue:'retired_route_not_redirected'});
  if(attempt.unsafe&&body.includes(attempt.unsafe))findings.push({path:attempt.path,issue:'unescaped_input'});
  // Video identifiers are public now that the journal is open; only private infrastructure, identity and tooling references remain forbidden.
  if(attempt.public&&ownerTerms&&ownerTerms.test(body))findings.push({path:attempt.path,issue:'owner_identity'});
  // The privacy page names the provider of the project's AI assistants on purpose.
  if(attempt.public&&/(?:192\.168\.|BLES01857|RPCS3|openai|chatgpt|anthropic|\bcodex\b|member access|request membership|\/sign-in)/i.test(attempt.path==='/privacy.html'?body.replace(/anthropic/gi,''):body))findings.push({path:attempt.path,issue:'unexpected_private_or_retired_reference'});
  results.push(entry);
 }catch(error){findings.push({path:attempt.path,issue:'request_failed',type:error.name});}
}
const report={checked_at:new Date().toISOString(),scope:origin,method:'Bounded unauthenticated, non-destructive production checks; mutation and abuse tests run in isolated databases.',results,findings};
const target=new URL('../test-results/',import.meta.url);await mkdir(target,{recursive:true});await writeFile(new URL('security-live.json',target),JSON.stringify(report,null,2));console.log(JSON.stringify({requests:results.length,findings}));if(findings.length)process.exitCode=1;
