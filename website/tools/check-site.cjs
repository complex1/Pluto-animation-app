// Run with Playwright Core and an installed Chrome. Accepts a static site URL
// as the first argument. With no argument, also works from the local HTML file.
'use strict';
const {chromium} = require('playwright-core');
const path = require('node:path');
const fs = require('node:fs');
const {pathToFileURL} = require('node:url');
const assert = require('node:assert/strict');
const url = process.argv[2] || pathToFileURL(path.resolve(__dirname,'../index.html')).href;
const errors=[];
async function check(browser) {
    const page = await browser.newPage({viewport:{width:1440,height:925},acceptDownloads:true});
    page.setDefaultTimeout(url.startsWith('https:') ? 45000 : 8000);
    page.on('pageerror',e=>errors.push(e.stack));
    page.on('response',r=>{if(r.status()>=400) errors.push(r.url()+' '+r.status());});
    page.on('console',msg=>{if(msg.type()==='error') errors.push(msg.text());});
    const click=selector=>page.locator(selector).first().click();
    async function playing(sel) {
        await page.waitForFunction(selector=>{const v=document.querySelector(selector);return v&&!v.paused&&v.currentTime>0;},sel);
    }
    async function download(selector) {
        const link=page.locator(selector).first();
        const file=await link.getAttribute('href');
        const [dl]=await Promise.all([page.waitForEvent('download'),link.click()]);
        const filepath = await dl.path();
        assert.equal(fs.statSync(filepath).size,fs.statSync(path.resolve(__dirname,'..',file)).size);
        await dl.delete();
    }
    await page.goto(url);
    await page.waitForSelector('.studio');
    await playing('#preview');
    await click('.transport-toggle');
    await page.waitForFunction(()=>document.querySelector('#preview').paused);
    await page.locator('#seek').press('Home');
    await click('[data-action="forward-frame"]');
    assert.equal(await page.locator('#current-frame').textContent(),'2');
    await click('[data-action="back-frame"]');
    assert.equal(await page.locator('#current-frame').textContent(),'1');
    await page.locator('#seek').press('End');
    assert.equal(await page.locator('#current-frame').textContent(),'144');
    await click('[data-action="loop"]');
    assert.equal(await page.locator('#preview').evaluate(v=>v.loop),false);
    await click('[data-action="audio"]');
    assert.equal(await page.locator('#preview').evaluate(v=>v.muted),false);
    for (const id of ['bloom','alpine-crossing','kingfisher','afterglow','stride']) {
        await click('#scene-select summary');
        await click('[data-scene="'+id+'"]');
        await playing('#preview');
        assert.ok((await page.locator('#preview').getAttribute('src')).includes(id));
    }
    await click('[data-action="expand"]');
    await playing('dialog video');
    await page.keyboard.press('Escape');
    await click('[data-action="reel"]');
    await playing('dialog video');
    await page.locator('dialog video').evaluate(v=>v.currentTime=21);
    await page.waitForFunction(()=>document.querySelector('#reel-label')?.textContent.includes('Afterglow'));
    await click('#reel-action');
    await page.waitForSelector('.project-details');
    assert.equal(await page.locator('main h1').textContent(),'Afterglow');
    await download('.project-details a[download]');
    await click('.nav-actions .btn');
    await download('dialog .btn');
    await page.keyboard.press('Escape');
    console.log('Home preview, controls, five scenes, showreel, direct links and downloads passed');
    await click('[data-page="features"]');
    for(let i=0;i<6;i++){
        await click('[data-feature="'+i+'"]');
        const img=page.locator('.feature-shot img');
        await img.evaluate(el=>el.decode());
    }
    await click('.feature-shot button');
    await page.waitForSelector('.zoom-image');
    await click('.close');
    await page.keyboard.press('Control+k');
    await page.fill('#global-query','inverse kinematics');
    await page.keyboard.press('Enter');
    await page.waitForSelector('.doc-content');
    assert.match(page.url(),/docs\/ik/);
    await page.fill('#doc-search','brush');
    await click('[data-doc="brush"]');
    await page.waitForURL('**#/docs/brush');
    await click('[data-page="university"]');
    await click('[data-topic="Rigging"]');
    assert.equal(await page.locator('.lesson-tile').count(),4);
    await click('[href="#/university/draw-bones"]');
    await page.check('[data-step="0"]');
    await page.reload();
    await page.waitForSelector('[data-step="0"]');
    assert.ok(await page.locator('[data-step="0"]').isChecked());
    for(const box of await page.locator('[data-step]').all())await box.check();
    assert.match(await page.locator('.progress-text').textContent(),/Lesson complete/);
    await click('.practice a');
    await page.waitForSelector('.project-details');
    assert.equal(await page.locator('h1').textContent(),'Stride');
    await click('.back-link');
    await page.selectOption('#level','Stills only');
    assert.equal(await page.locator('.project-tile').count(),7);
    await page.selectOption('#level','With audio');
    assert.equal(await page.locator('.project-tile').count(),11);
    await page.fill('#catalog-query','zzzzz');
    await click('#clear');
    assert.equal(await page.locator('.project-tile').count(),29);
    await page.locator('[data-play="afterglow"]').hover();
    await page.waitForSelector('.hover-clip.visible');
    await click('[data-play="afterglow"]');
    await playing('dialog video');
    await click('.close');
    console.log('Features, zoom, global search, docs, lesson progress, filters and player passed');
    await page.emulateMedia({reducedMotion:'reduce'});
    await page.setViewportSize({width:375,height:812});
    await click('.burger');await click('[data-page="docs"]');
    await click('[data-action="doc-menu"]');
    await page.fill('#doc-search','bones');
    await click('[data-doc="bones"]');
    await page.waitForURL('**#/docs/bones');
    await page.waitForSelector('[data-doc="bones"][aria-current]', {state:'attached'});
    await page.waitForSelector('.doc-nav',{state:'hidden'});
    await click('.brand');
    await page.waitForSelector('#preview');
    assert.equal(await page.locator('#preview').evaluate(v=>v.paused),true);
    console.log('Mobile navigation, tool finder and reduced motion passed');
    const routes=['','features','docs/bones','university','university/draw-bones','projects','projects/alpine-crossing'];
    for(const width of [320,360,375,390,430,620,720,768,901,1024,1280,1440,1920]){
        await page.setViewportSize({width,height:860});
        for(const route of routes) {
            await page.evaluate(route=>{location.hash='#/'+route;},route);
            await page.waitForFunction(route=>previousPage===route.split('/')[0] && !document.querySelector('dialog[open]'),route);
            const layout = await page.evaluate(()=>({width:document.body.scrollWidth,inner:innerWidth}));
            if(layout.width>layout.inner+1) errors.push(width+' '+route+' overflow '+layout.width);
        }
    }
    console.log('Seven layouts checked at 13 widths');
    await page.close();
    const touch=await browser.newPage({isMobile:true,hasTouch:true,deviceScaleFactor:2,viewport:{width:390,height:844}});
    touch.setDefaultTimeout(url.startsWith('https:') ? 45000 : 8000);
    touch.on('pageerror',e=>errors.push(e.stack));
    await touch.goto(url+'#/projects');
    await touch.locator('[data-play="stride"]').tap();
    await touch.waitForFunction(()=>document.querySelector('dialog video')?.currentTime > .08);
    await touch.locator('.close').tap();
    await touch.locator('.burger').tap();
    await touch.locator('[data-page="university"]').tap();
    await touch.locator('[data-topic="Audio"]').tap();
    await touch.locator('[href="#/university/add-audio"]').tap();
    await touch.locator('[data-step="0"]').tap();
    assert.equal(await touch.locator('[data-step="0"]').isChecked(),true);
    assert.equal(await touch.locator('.hover-clip').count(),0);
    await touch.close();
    console.log('Emulated phone touch, media playback and tutorial actions passed');
}
(async()=>{
    const browser=await chromium.launch({channel:'chrome',headless:true});
    try{await check(browser);}finally{await browser.close();if(errors.length)console.error([...new Set(errors)].slice(0,20));}
    assert.equal(errors.length,0);
    console.log('All browser checks passed');
})().catch(err=>{console.error(err);process.exitCode=1;});
