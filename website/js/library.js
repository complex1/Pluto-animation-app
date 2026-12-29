'use strict';
const filters = {university:{query:'',topic:'All',level:'All levels'},projects:{query:'',topic:'All',level:'All media'}};
const progress = new Map();
function completeSteps(lesson) {
    if (!progress.has(lesson.id)) {
        try {
            const stored = JSON.parse(localStorage.getItem('pluto.lesson.'+lesson.id)||'[]');
            progress.set(lesson.id,new Set(stored.filter(i => Number.isInteger(i) && lesson.steps[i])));
        } catch { progress.set(lesson.id,new Set()); }
    }
    return progress.get(lesson.id);
}
function downloadProject(p, small=false) {
    return `<a class="btn ${small?'secondary':'primary'}" href="${esc(p.download)}" download="${esc(p.title)}.zip" title="Download ${esc(p.title)}" aria-label="Download ${esc(p.title)} project ZIP">${icon('download',18)}${small?'Download ZIP':'Download project'} <span>${bytes(p.bytes)}</span></a>`;
}
function projectTile(p,front=false) {
    return `<article class="project-tile">
      <div class="thumb"><a href="#/projects/${p.id}" aria-label="Open ${esc(p.title)}"><img src="${p.poster}" ${front?'':'loading="lazy"'} alt=""></a>
        ${p.video ? `<button class="thumb-play" data-play="${p.id}" aria-label="Play ${esc(p.title)}">${icon('play',15,'filled')}</button><span class="length">${timecode(p.duration)}</span>` : `<button class="thumb-play" data-zoom="${p.poster}" aria-label="View ${esc(p.title)} artwork">${icon('expand',16)}</button>`}
      </div>
      <div class="card-label"><a href="#/projects/${p.id}"><h3>${esc(p.title)}</h3><p>${p.category}${front?'':' · '+(p.video ? p.fps+' fps' : 'Still study')}</p></a>
       ${front?`<a class="icon-btn" aria-label="Open ${esc(p.title)} project" href="#/projects/${p.id}">${icon('arrow-up-right',18)}</a>`:`<a href="${esc(p.download)}" class="icon-btn" download="${esc(p.title)}.zip" title="Download project ZIP · ${bytes(p.bytes)}" aria-label="Download ${esc(p.title)} ZIP">${icon('download',18)}</a>`}
      </div></article>`;
}
function openProjectPlayer(p,start=0,muted=false) {
    showDialog('player-modal',`<video class="movie" aria-label="${esc(p.title)}" playsinline controls loop autoplay preload="metadata" poster="${esc(p.poster)}" src="${esc(p.video)}"></video>
       <div class="movie-bar"><div><h2 id="dialog-title">${esc(p.title)}</h2><p>${p.category} · ${p.frames} frames · ${p.fps} fps</p></div>
       <div class="actions">${tabLink('Project details','#/projects/'+p.id)}${downloadProject(p,true)}</div></div>`);
    const video = $('video',modal);
    video.muted = muted;
    if(start) video.currentTime = start;
    video.play().catch(()=>{});
}
function projectPage(p) {
    const ownLessons = lessons.filter(l=>l.project===p.title);
    const related = projects.filter(s=>s.category===p.category && s!==p).slice(0,3);
    return `<div class="wrap article-page">
        <a class="back-link" href="#/projects">${icon('arrow-left',16)} Sample projects</a>
        <div class="project-view">
         <div class="full-media">${p.video ? `<video src="${p.video}" controls playsinline preload="metadata" loop poster="${p.poster}" aria-label="${esc(p.title)}"></video>` : still(p.poster,p.title,true)}</div>
         <div class="project-details">${markTitle(p.category,categoryIcons[p.category])}
           <h1>${esc(p.title)}</h1><p>${esc(p.description)}</p>
           <dl class="specs">
             <div><dt>Output size</dt><dd>${p.width} × ${p.height}</dd></div>
             <div><dt>Preview</dt><dd>${p.video?timecode(p.duration)+' · '+p.videoFps+' fps':'Still artwork'}</dd></div>
             <div><dt>Timeline</dt><dd>${p.frames} frame${p.frames===1?'':'s'} · ${p.fps} fps</dd></div>
           </dl>
           <div class="actions">${downloadProject(p)}${iconButton('link','copy','Copy project link',18)}</div>
           <p class="small">Unzip the download. Choose <a href="#/docs/projects">Projects → Import copy…</a> on Home and select the entire <b>${esc(p.title)}.celproj</b> folder.</p>
         </div>
        </div>
        ${ownLessons.length?`<section class="related"><h2>Try it in this project</h2><div class="tile-grid">${ownLessons.map(lessonTile).join('')}</div></section>`:''}
        <section class="related"><h2>More ${p.category.toLowerCase()} projects</h2><div class="tile-grid">${related.map(s=>projectTile(s)).join('')}</div></section>
    </div>`;
}
function lessonTile(lesson) {
    const p = projectNamed(lesson.project);
    const done = completeSteps(lesson).size;
    const cover = ['mesh-deformation','bind-artwork','inverse-kinematics','timing-spacing','inbetween-assist','wet-paint','reference-board'].includes(lesson.id) ? uiSrc(lesson.image) : p?.poster || uiSrc(lesson.image);
    return `<a class="lesson-tile" href="#/university/${lesson.id}">
        <div class="thumb"><img src="${esc(cover)}" loading="lazy" alt=""><span class="lesson-length">${icon('clock',13)}${lesson.minutes} min</span>
        ${done ? `<div class="meter"><i style="width:${done*100/lesson.steps.length}%"></i></div>` : ''}</div>
        <div class="lesson-meta">${lesson.category} <span>·</span> ${lesson.level} ${done ? `<b>${done===lesson.steps.length ? 'Completed' : done+'/'+lesson.steps.length+' steps'}</b>` : ''}</div>
        <h3>${esc(lesson.title)}</h3>
        <p>${esc(lesson.summary)}</p>
    </a>`;
}
function catalogPage(type) {
    const isLessons = type === 'university';
    const data = isLessons ? lessons : projects;
    const state = filters[type];
    const levels = isLessons ? ['All levels','Beginner','Intermediate','Advanced','In progress','Completed'] : ['All media','Animation only','Stills only','With audio'];
    return `<section class="wrap catalog" data-catalog="${type}">
      ${isLessons? pageHeading('Pluto University','Learn by animating.','Follow a lesson from first sketch to final export. Each one includes a project to practice with.','graduation-cap') :
      pageHeading('Made with Pluto','Sample projects','Watch the animations, explore the artwork, then open the original projects in Pluto.','clapperboard')}
      <div class="catalog-tools">
        <div class="topics">${['All',...topics(data)].map(topic=>`<button class="chip" data-topic="${esc(topic)}" aria-pressed="${topic===state.topic}">${topic}</button>`).join('')}</div>
        <div class="refine">${searchInput('catalog-query',isLessons?'Search lessons':'Search projects',state.query)}
        <select aria-label="${isLessons?'Level or progress':'Media format'}" id="level">${levels.map(name=>`<option ${name===state.level?'selected':''}>${esc(name)}</option>`).join('')}</select></div>
      </div>
      <div class="count" role="status"></div>
      <div class="tile-grid" id="catalog-results"></div>
    </section>`;
}
function bindCatalog(type) {
    const isLessons = type==='university';
    const data = isLessons ? lessons : projects;
    const state = filters[type];
    function update() {
        const filtered = data.filter(item=>{
            if(state.topic!=='All' && item.category!==state.topic) return false;
            if (isLessons) {
                const done=completeSteps(item).size;
                if (state.level==='In progress' && !(done>0 && done<item.steps.length)) return false;
                if (state.level==='Completed' && done!==item.steps.length) return false;
                if (['Beginner','Intermediate','Advanced'].includes(state.level) && state.level!==item.level) return false;
            } else {
                if(state.level==='Animation only' && !item.video || state.level==='Stills only' && item.video || state.level==='With audio' && !item.audio) return false;
            }
            return wordsMatch([item.title,item.category,item.project,item.description,item.summary,item.level, ...(item.steps||[]).map(s=>s.title)].join(' '),state.query);
        });
        $('.count').textContent = `${filtered.length} ${isLessons?'lesson':'project'}${filtered.length===1?'':'s'}`;
        $('#catalog-results').innerHTML = filtered.length ? filtered.map(i=>isLessons?lessonTile(i):projectTile(i)).join('') : `<div class="empty"><h3>No matches</h3><p>Try a different search or remove your filters.</p><button class="btn secondary" id="clear">Clear filters</button></div>`;
        if($('#clear')) $('#clear').onclick=()=> {
            state.topic='All';state.query=$('#catalog-query').value='';$('#level').selectedIndex=0;state.level=$('#level').value; update();
        };
        $$('[data-topic]').forEach(b=>b.setAttribute('aria-pressed',b.dataset.topic===state.topic));
    }
    $('[data-catalog] .topics').onclick=event=>{
        const b=event.target.closest('[data-topic]');
        if(b) {state.topic=b.dataset.topic; update();}
    };
    $('#catalog-query').oninput = e=>{state.query=e.target.value;update();};
    $('#level').onchange = e=>{state.level=e.target.value;update();};
    update();
}

const screenshotNote = 'Some images show Cel Studio, the earlier name for Pluto.';
function tipBox(text) {
    return text ? `<aside class="tip">${icon('sparkles',19)}<div><strong>Studio tip</strong><p>${esc(text)}</p></div></aside>` : '';
}
function neighbors(list, current, type) {
    const i = list.indexOf(current);
    return `<div class="neighbors">${[list[i-1],list[i+1]].map((item,j)=>item?`<a href="#/${type}/${item.id}"><span>${j?'Next':'Previous'}</span><strong>${j?'':icon('arrow-left',15)}${esc(item.title)}${j?icon('arrow-right',15):''}</strong></a>`:'<span></span>').join('')}</div>`;
}
function lessonPage(l) {
    const p = projectNamed(l.project);
    const done = completeSteps(l);
    return `<div class="wrap article-page lesson">
       <a class="back-link" href="#/university">${icon('arrow-left',16)} Pluto University</a>
       <div class="lesson-layout">
        <article class="prose">
         ${markTitle(l.category,categoryIcons[l.category])}
         <h1>${esc(l.title)}</h1><p class="lead">${esc(l.summary)}</p>
         <div class="lesson-info">${icon('chart-no-axes-column',16)}${l.level}${icon('clock',16)}${l.minutes} min ${icon('list',16)}${l.steps.length} steps</div>
         ${l.image?still(uiSrc(l.image),l.title,true):''}
         <div class="step-list">${l.steps.map((step,i)=>`<section class="step" id="lesson-${i}">
            <h2><span>${i+1}</span>${esc(step.title)}</h2>
            <p>${esc(step.body)}</p>
            ${step.image && step.image!==l.image?still(uiSrc(step.image),step.title):''}
            <label class="complete"><input type="checkbox" data-step="${i}" ${done.has(i)?'checked':''}><span>Step complete</span></label>
         </section>`).join('')}</div>
         ${tipBox(l.tip)}
         <p class="note">${screenshotNote}</p>
         ${neighbors(lessons,l,'university')}
        </article>
        <aside class="study-panel">
         <div class="study-card"><div class="study-head"><strong>Your progress</strong>${iconButton('link','copy','Copy lesson link',17)}</div>
         <div class="progress-text" aria-live="polite"></div><div class="meter"><i></i></div>
         <nav class="contents" aria-label="Lesson steps">${l.steps.map((step,i)=>`<button data-scroll="lesson-${i}"><span></span>${esc(step.title)}</button>`).join('')}</nav>
         ${p?`<div class="practice"><a href="#/projects/${p.id}"><img src="${p.poster}" alt=""><span>Practice project<strong>${esc(p.title)}</strong></span>${icon('arrow-up-right',16)}</a>${downloadProject(p,true)}</div>`:''}</div>
        </aside>
       </div>
    </div>`;
}
function bindLesson(lesson) {
    const set = completeSteps(lesson);
    function paint() {
        const finished = set.size===lesson.steps.length;
        $('.progress-text').textContent = finished?'Lesson complete':`${set.size} of ${lesson.steps.length} steps complete`;
        $('.study-panel .meter i').style.width=(100*set.size/lesson.steps.length)+'%';
        $$('.study-panel .contents button span').forEach((s,i)=>{s.innerHTML = set.has(i)?icon('circle-check',16):String(i+1);});
    }
    $('.step-list').onchange = e=>{
        const control=e.target.closest('[data-step]');
        if(!control)return;
        const i=Number(control.dataset.step);
        if(control.checked) set.add(i); else set.delete(i);
        try {localStorage.setItem('pluto.lesson.'+lesson.id,JSON.stringify([...set]));}
        catch{announce('Progress is stored for this visit only.');}
        paint();
        if(set.size===lesson.steps.length) announce('Lesson complete!');
    };
    paint();
}

function docsPage(d) {
    return `<div class="wrap doc-layout">
       <div class="docs-mobile">
       <button data-action="doc-menu" aria-expanded="false" aria-controls="doc-nav">${icon('panel-left',17)} Browse guides ${icon('chevron-down',16)}</button>
       ${iconButton('search','search','Search the site')}</div>
       <aside class="doc-nav" id="doc-nav">
        <h2>Documentation</h2>
        ${searchInput('doc-search','Find a tool')}
        <nav aria-label="Tool documentation">
          ${topics(docs).map(cat=>`<details ${d.category===cat?'open':''}>
             <summary>${icon(categoryIcons[cat]||'book-open',17)}${esc(cat)}${icon('chevron-down',15)}</summary>
             ${docs.filter(item=>item.category===cat).map(item=>`<a href="#/docs/${item.id}" data-doc="${item.id}" ${d===item?'aria-current="page"':''}>${esc(item.title)}</a>`).join('')}
          </details>`).join('')}
          <p class="empty-doc" hidden>No matching tools.</p>
        </nav>
       </aside>
       <article class="prose doc-content">
          <div class="crumbs">Documentation ${icon('chevron-right',14)} ${esc(d.category)} ${iconButton('link','copy','Copy guide link',17)}</div>
          <h1>${esc(d.title)}</h1><p class="lead">${esc(d.summary)}</p>
          ${d.shortcut ? `<div class="shortcuts"><span>Shortcut</span><kbd>${esc(d.shortcut)}</kbd></div>`:''}
          ${d.image?still(uiSrc(d.image),d.title+' in the editor',true):''}
          ${d.practice ? `<p><a href="${esc(d.practice)}" class="btn secondary" download>${icon('download',18)}Download Sunset study</a></p>
          <p class="note">Unzip the project. In Home → Projects, choose Import copy… and select Sunset.celproj. Open Paths to edit the shapes.</p>` : ''}
          ${d.sections.map((s,i)=>`<section id="section-${i}"><h2>${esc(s.heading)}</h2>
          ${s.body?`<p>${esc(s.body)}</p>`:''}
          ${s.steps?.length ? `<ol>${s.steps.map(step=>`<li>${esc(step)}</li>`).join('')}</ol>`:''}
          </section>`).join('')}
          ${tipBox(d.tip)}
          <p class="note"><a href="https://github.com/complex1/Pluto-animation-app/blob/main/docs/SETUP.md">Set up Pluto 1.38.1</a>. ${screenshotNote}</p>
          ${neighbors(docs,d,'docs')}
       </article>
       <aside class="doc-aside"><h3>On this page</h3>
         <nav class="contents" aria-label="Article sections">${d.sections.map((s,i)=>`<button data-scroll="section-${i}">${esc(s.heading)}</button>`).join('')}</nav>
         <a href="#/university" class="uni-link">${icon('graduation-cap',18)} Pluto University ${icon('arrow-up-right',15)}</a>
       </aside>
    </div>`;
}
function bindDocs() {
    const links = $$('[data-doc]');
    const guideText = new Map(docs.map(d => [d.id, [
        d.title, d.category, d.summary, d.shortcut, d.id,
        ...d.sections.flatMap(s=>[s.heading,s.body,...s.steps])
    ].join(' ')]));
    $('#doc-search').oninput = e => {
        const q=e.target.value.trim();
        let count=0;
        links.forEach(a=>{
            a.hidden=!wordsMatch(guideText.get(a.dataset.doc),q);
            if(!a.hidden) count++;
        });
        $$('.doc-nav details').forEach(section=>{
            section.hidden=!$('a:not([hidden])',section);
            section.open=q!=='' || !!$('[aria-current="page"]',section);
        });
        $('.empty-doc').hidden=!!count;
    };
    const nav=$('.doc-nav nav'), active=$('[aria-current]',nav);
    if(active) nav.scrollTop=active.offsetTop-nav.clientHeight/2;
}
function trackArticle() {
    const buttons=$$('.contents button');
    if(!buttons.length) return;
    const sections=buttons.map(b=>document.getElementById(b.dataset.scroll));
    function track(){
        let active=0;
        sections.forEach((s,i)=>{if(s.getBoundingClientRect().top<window.innerHeight*.32)active=i;});
        buttons.forEach((b,i)=>b.classList.toggle('active',active===i));
    }
    window.addEventListener('scroll',track,{passive:true});
    track();
    return ()=>window.removeEventListener('scroll',track);
}

// Only fetch motion for the tile the pointer has settled on. Touch users
// have explicit play controls and never download a movie while scrolling.
function bindHoverPreviews() {
    if (reducedMotion.matches || !matchMedia('(hover:hover) and (pointer:fine)').matches || navigator.connection?.saveData) return;
    let timer, tile, video;
    function clear() {
        clearTimeout(timer);
        if (video) {
            video.pause();
            video.removeAttribute('src');
            video.load();
            video.remove();
        }
        tile = video = null;
    }
    function enter(event) {
        const thumb = event.target.closest('.project-tile .thumb');
        if (thumb === tile) return;
        clear();
        const action = thumb?.querySelector('[data-play]');
        if (!action || modal.open) return;
        tile = thumb;
        timer = setTimeout(() => {
            if (!tile.isConnected) return;
            const v = video = document.createElement('video');
            v.className = 'hover-clip';
            v.setAttribute('aria-hidden','true');
            v.muted = v.loop = v.playsInline = true;
            v.src = project(action.dataset.play).video;
            tile.querySelector('a').append(v);
            v.play().then(()=>v.classList.add('visible')).catch(()=>{ if(video===v) clear(); });
        },280);
    }
    main.addEventListener('pointerover',enter);
    main.addEventListener('pointerleave',clear);
    main.addEventListener('click',clear,true);
    window.addEventListener('scroll',clear,{passive:true});
    return () => {
        clear();
        main.removeEventListener('pointerover',enter);
        main.removeEventListener('pointerleave',clear);
        main.removeEventListener('click',clear,true);
        window.removeEventListener('scroll',clear);
    };
}
