// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {commandReply,verifyDiscord,commands} from '../worker/discord-bot.mjs';

const blogs=[{slug:'preservation-journal-2026-10-26-2011',title:'The Breach lights up',published_at:'2026-10-26T19:11:00Z'}];

test('bot replies only to the asker by default, never pings, and shares only on request',()=>{
 const C={works:32,total:653,kinds:{story:{works:2,partial:10,total:158}}};
 const status=commandReply('status',[],blogs,{counts:C});
 assert.equal(status.type,4);assert.equal(status.data.flags,64);assert.deepEqual(status.data.allowed_mentions,{parse:[]});
 assert.ok(!/Dev Blog/.test(status.data.content),'the Dev Blogs are retired');
 assert.ok(status.data.content.includes('**In game:** 32 of 653 activities work in game\nStory 2 of 158'));
 assert.ok(!/steps|Tower/.test(status.data.content));
 assert.ok(!commandReply('status',[],blogs).data.content.includes('In game'),'no counts yet, no claim');
 assert.ok(commandReply('status',[],[]).data.content,'never an empty reply');
 const buttons=status.data.components[0].components;
 assert.ok(buttons.every(b=>b.type===2&&b.style===5&&b.url.startsWith('https://')));
 assert.equal(buttons[0].url,'https://d1reimagined.com/progress?ref=discord');
 assert.equal(commandReply('status',[{name:'share',value:true}],blogs).data.flags,0);
 assert.ok(commandReply('faq',[{name:'topic',value:'files'}],blogs).data.content.includes('never distributes game files'));
 assert.ok(commandReply('faq',[{name:'topic',value:'nope'}],blogs).data.content.startsWith('Sorry'));
 assert.deepEqual(commands.map(c=>c.name),['status','tasks','video','links','faq','where','report','setup','known','rules','poll','tester-key','revoke-tester-key','tester-info','mission-status']);
});

test('tasks lists open starter issues when GitHub answers, and falls back to links when it does not',()=>{
 const live=commandReply('tasks',[],blogs,{issues:[{title:'Round-trip tests',url:'https://github.com/p3n1cillin/project-tiger-source/issues/4'}]});
 assert.ok(live.data.content.includes('[Round-trip tests](<https://github.com/p3n1cillin/project-tiger-source/issues/4>)'));
 const fallback=commandReply('tasks',[],blogs);
 assert.ok(fallback.data.content.startsWith('Ways to help'));
 assert.ok(fallback.data.components[0].components.some(b=>b.url.includes('good%20first%20issue')));
});

test('video and links answer with buttons; video waits for a video',()=>{
 const withVideo=[{...blogs[0],summary:'Lights on.',youtube_id:'abcdefghijk'}];
 assert.equal(commandReply('video',[],withVideo).data.components[0].components[0].url,'https://youtu.be/abcdefghijk');
 assert.equal(commandReply('video',[],blogs).data.content,'No video yet.');
 assert.equal(commandReply('links',[],blogs).data.components[0].components.length,5);
});

test('interaction signatures are checked with Ed25519 and stale or tampered requests fail',async()=>{
 const pair=await crypto.subtle.generateKey({name:'Ed25519'},true,['sign','verify']);
 const hex=b=>Buffer.from(b).toString('hex');
 const publicKey=hex(await crypto.subtle.exportKey('raw',pair.publicKey));
 const ts=String(Math.floor(Date.now()/1000)),body='{"type":1}';
 const sig=hex(await crypto.subtle.sign('Ed25519',pair.privateKey,new TextEncoder().encode(ts+body)));
 assert.equal(await verifyDiscord(publicKey,sig,ts,body),true);
 assert.equal(await verifyDiscord(publicKey,sig,ts,'{"type":2}'),false);
 assert.equal(await verifyDiscord(publicKey,sig,String(Number(ts)-1000),body),false);
 assert.equal(await verifyDiscord('',sig,ts,body),false);
});

test('all /faq answers fit in the one pinned #faq post (Discord allows 2000 characters)',()=>{
 const topics=commands.find(c=>c.name==='faq').options.find(o=>o.name==='topic').choices;
 const text=['**Frequently asked questions**',...topics.map(t=>`**${t.name}**\n${commandReply('faq',[{name:'topic',value:t.value}],blogs).data.content}`),'x'.repeat(140)].join('\n\n');
 assert.ok(text.length<=1900,`the #faq post would be ${text.length} characters`);
 assert.ok(commandReply('faq',[{name:'topic',value:'help'}],blogs).data.content.includes('docs/GETTING-STARTED.md'));
});

import {sendFollowups} from '../worker/discord-bot.mjs';
test('sendFollowups posts each extra part as a follow-up with the same flags and no parsed mentions, at most 5',async()=>{
 const calls=[];
 const load=async(url,init)=>{calls.push({url,body:JSON.parse(init.body)});return {status:200};};
 const sent=await sendFollowups(['b','c','d','e','f','g','h'],{app:'123456',token:'tok/en',flags:64,load,wait:async()=>{}});
 assert.equal(calls.length,5);assert.equal(sent.length,5);
 assert.equal(calls[0].url,'https://discord.com/api/v10/webhooks/123456/tok%2Fen');
 for(const c of calls){assert.equal(c.body.flags,64);assert.deepEqual(c.body.allowed_mentions,{parse:[]});}
 assert.deepEqual(calls.map(c=>c.body.content),['b','c','d','e','f']);
 const shared=[];await sendFollowups(['x'],{app:'123456',token:'t',flags:0,load:async(u,i)=>{shared.push(JSON.parse(i.body).flags);return {status:200};},wait:async()=>{}});
 assert.deepEqual(shared,[0]);
 const stop=[];await sendFollowups(['x','y'],{app:'1',token:'t',flags:64,load:async()=>{stop.push(1);return {status:429};},wait:async()=>{}});
 assert.equal(stop.length,1,'a rate limit stops the rest');
});
