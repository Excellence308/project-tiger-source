// SPDX-FileCopyrightText: Copyright 2026 Project Tiger contributors
// SPDX-License-Identifier: GPL-2.0-or-later
import {test,expect} from '@playwright/test';
import AxeBuilder from '@axe-core/playwright';
import {mkdir} from 'node:fs/promises';
const output=process.env.D1_QA_OUTPUT||'test-results/qa';
const publicPages=['/','/project','/progress','/roadmap','/about','/community','/week','/clans','/account','/mods','/collaborate','/press','/support','/privacy.html','/terms.html','/copyright','/security','/emulation','/es','/pt-br','/de','/fr'];
const retiredPattern=/href="\/(?:members|sign-in|request-membership)\b|Member access|Request membership|invitation-only/i;
// HTTPS browser semantics, with every project request fulfilled by isolated loopback fixtures.
async function localTransport(context){await context.route('https://d1reimagined.com/**',async route=>{
 const request=route.request(),url=new URL(request.url()),headers=await request.allHeaders();
 try{
  const response=await route.fetch({url:'http://127.0.0.1:8767'+url.pathname+url.search,headers,maxRedirects:0});
  // WebKit cannot fulfill intercepted redirects. The Worker tests assert the real 301 contract.
  if([301,302,303].includes(response.status())){const destination=response.headers().location.replaceAll('&','&amp;').replaceAll('"','&quot;');await route.fulfill({status:200,contentType:'text/html',body:`<!doctype html><meta http-equiv="refresh" content="0;url=${destination}"><a href="${destination}">Continue</a>`});}
  else await route.fulfill({response});
 }catch(error){if(!/already handled|Target page, context or browser has been closed/.test(String(error)))throw error;}
});}
test.beforeEach(async({context})=>localTransport(context));
test.afterEach(async({context})=>context.unrouteAll({behavior:'ignoreErrors'}));
test('public pages have accessible structure, clean network activity and no retired membership links',async({page})=>{
 const errors=[],requests=[];page.on('pageerror',error=>errors.push(error.message));page.on('request',request=>requests.push(new URL(request.url()).pathname));
 for(const path of publicPages){
  const response=await page.goto(path);expect(response.status(),path).toBe(200);
  await expect(page.locator('main')).toHaveCount(1);await expect(page.locator('main h1')).toHaveCount(1);
  expect(await page.content(),path).not.toMatch(retiredPattern);
  const result=await new AxeBuilder({page}).withTags(['wcag2a','wcag2aa','wcag21aa','wcag22aa']).analyze();
  expect(result.violations.map(v=>({id:v.id,nodes:v.nodes.map(n=>n.target)})),path).toEqual([]);
 }
 expect(errors).toEqual([]);expect(requests.filter(path=>path.startsWith('/members')||path.startsWith('/api/'))).toEqual([]);
});
test('responsive layouts fit every target width without clipped content',async({page},testInfo)=>{
 test.slow();
 const widths=testInfo.project.name==='chromium'?[320,375,430,600,768,1024,1280,1440,1920]:[375,768,1440];await mkdir(output,{recursive:true});
 for(const width of widths){
  await page.setViewportSize({width,height:width<600?812:1000});
  for(const path of ['/','/project','/progress','/roadmap','/about','/community','/week','/clans','/account']){
   await page.goto(path);
   if(process.env.QA_DEBUG&&width===320)console.log(JSON.stringify(await page.evaluate(()=>({width:innerWidth,scroll:document.documentElement.scrollWidth,overflow:[...document.querySelectorAll('body *')].filter(e=>e.getClientRects().length&&e.getBoundingClientRect().right>innerWidth).map(e=>({tag:e.tagName,class:e.className,right:e.getBoundingClientRect().right,width:e.getBoundingClientRect().width})).slice(0,20)}))));
   expect(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),`${path} at ${width}`).toBe(true);
   expect(await page.locator('main h1').evaluate(el=>{const r=el.getBoundingClientRect();return r.left>=0&&r.right<=innerWidth;}),`${path} heading at ${width}`).toBe(true);
   if(testInfo.project.name==='chromium'&&[375,768,1440].includes(width)){
    for(const image of await page.locator('main img').all()){await image.evaluate(el=>{el.scrollIntoView({block:'center'});return el.decode().catch(()=>{});});}
    await page.waitForTimeout(700);
    await page.evaluate(()=>scrollTo(0,0));
    await page.screenshot({path:`${output}/${path==='/'?'home':path.replaceAll('/','-').slice(1)}-${width}.png`,fullPage:true});
   }
  }
 }
});
test('mobile menu traps focus, closes with Escape and returns focus',async({page})=>{
 await page.setViewportSize({width:375,height:812});await page.goto('/');
 const opener=page.getByRole('link',{name:'Open navigation'});await opener.click();
 const dialog=page.getByRole('dialog',{name:'Main navigation'});await expect(dialog).toBeVisible();
 await expect(dialog.getByRole('link',{name:/Join Discord/})).toBeVisible();await expect(dialog.getByRole('link',{name:/View on GitHub/})).toBeVisible();
 expect(await page.locator('body').evaluate(el=>getComputedStyle(el).overflow)).toBe('hidden');
 for(let i=0;i<14;i++){await page.keyboard.press('Tab');expect(await page.evaluate(()=>!!document.activeElement.closest('#mobile-dialog'))).toBe(true);}
 await page.keyboard.press('Escape');await expect(dialog).not.toBeVisible();await expect(opener).toBeFocused();await expect(opener).toHaveAttribute('aria-expanded','false');
 expect(await page.locator('body').evaluate(el=>getComputedStyle(el).overflow)).not.toBe('hidden');
});
test('desktop navigation and community links are keyboard usable, with no retired sections',async({page})=>{
 await page.setViewportSize({width:1440,height:1000});await page.goto('/');
 const nav=page.getByRole('navigation',{name:'Main navigation'});await expect(nav).toBeVisible();for(const label of ['Project','Progress','Roadmap','Community','About'])await expect(nav.getByRole('link',{name:label,exact:true})).toBeVisible();
 for(const label of ['Dev Blogs','Media'])await expect(nav.getByRole('link',{name:label,exact:true})).toHaveCount(0);
 await expect(page.getByRole('link',{name:'Search the project'})).toHaveCount(0);
 await expect(page.locator('header').getByRole('link',{name:'Join Discord'})).toHaveAttribute('href',/^https:\/\/discord\./);
 await expect(page.locator('header').getByRole('link',{name:'Source code on GitHub'})).toHaveAttribute('href',/^https:\/\/github\.com\//);
 await nav.getByRole('link',{name:'Roadmap',exact:true}).focus();await page.keyboard.press('Enter');await expect(page).toHaveURL(/\/roadmap$/);
 await expect(page.locator('main h1')).toHaveText('From here to the whole game.');
});
test('retired Dev Blog, media and feed links lead to progress',async({page})=>{
 for(const path of ['/devblogs','/devblogs/visual-journal-0','/devblogs?q=character','/media','/members/devblogs/visual-journal-0']){
  await page.goto(path);await page.waitForURL(/\/progress$/);await expect(page.locator('main h1'),path).toHaveText('What runs today, and what is left.');
 }
 await page.goto('/sign-in');await page.waitForURL(/\/community$/);
});
test('reduced motion, visible focus, hover feedback and no-script routes remain useful',async({page,browser},testInfo)=>{
 await page.goto('/');const card=page.locator('.feature-card').first();await card.scrollIntoViewIfNeeded();const resting=await card.evaluate(el=>getComputedStyle(el).borderColor);await card.hover();await expect.poll(()=>card.evaluate(el=>getComputedStyle(el).borderColor)).not.toBe(resting);
 await page.emulateMedia({reducedMotion:'reduce'});expect(parseFloat(await card.evaluate(el=>getComputedStyle(el).transitionDuration))).toBeLessThan(0.001);
 // WebKit leaves links out of the Tab order by default (a browser preference), so it verifies the focus style directly.
 await page.goto('/');const skip=page.getByRole('link',{name:'Skip to content'});if(testInfo.project.name==='webkit')await skip.focus();else await page.keyboard.press('Tab');
 await expect(skip).toBeFocused();expect(await skip.evaluate(el=>getComputedStyle(el).top)).toBe('12px');await page.keyboard.press('Enter');await expect(page).toHaveURL(/#main$/);
 const context=await browser.newContext({javaScriptEnabled:false});await localTransport(context);const plain=await context.newPage();await plain.goto('https://d1reimagined.com/roadmap');await expect(plain.locator('main h1')).toHaveText('From here to the whole game.');await expect(plain.locator('[data-live-plan]')).toContainText('roadmap');
 await plain.goto('https://d1reimagined.com/');await expect(plain.locator('.steps')).toBeVisible();expect(await plain.locator('.section-head').first().evaluate(el=>getComputedStyle(el).opacity)).toBe('1');
 await context.unrouteAll({behavior:'wait'});await context.close();
});
test('home explains the open project and FAQ works with keyboard and no script',async({page,browser})=>{
 await page.goto('/');
 await expect(page.locator('.hero').getByRole('link',{name:/Open source on GitHub/})).toHaveAttribute('href',/github\.com/);
 await expect(page.locator('.hero').getByRole('link',{name:/See what works/})).toHaveAttribute('href','/progress');
 await expect(page.locator('.hero').getByRole('link',{name:/Join the Discord/})).toHaveAttribute('href',/discord/);
 await expect(page.locator('.hero')).toContainText('This PC');await expect(page.locator('.hero')).toContainText('Our servers');
 await expect(page.locator('#where').getByRole('link',{name:/Full roadmap/})).toHaveAttribute('href','/roadmap');
 await expect(page.locator('.cta-banner')).toHaveCount(0);
 const question=page.locator('.faq-list summary').filter({hasText:'Can I play Project Tiger?'});
 await page.locator('.faq-list').scrollIntoViewIfNeeded();await expect(page.locator('.faq-list')).toBeVisible();await question.focus();await page.keyboard.press('Enter');
 await expect(page.locator('.faq-list details').first()).toHaveAttribute('open','');
 await expect(page.locator('.faq-list details').first()).toContainText('Early tester builds are published on');
 await page.keyboard.press('Enter');await expect(page.locator('.faq-list details').first()).not.toHaveAttribute('open','');
 const context=await browser.newContext({javaScriptEnabled:false});await localTransport(context);const plain=await context.newPage();
 await plain.goto('https://d1reimagined.com/');await plain.locator('.faq-list summary').filter({hasText:'Is Project Tiger open source?'}).click();
 await expect(plain.locator('.faq-list details[open]')).toContainText('GitHub');
 await context.unrouteAll({behavior:'wait'});await context.close();
});
