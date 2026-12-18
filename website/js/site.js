'use strict';
const nav = [['','Overview'],['features','Features'],['docs','Documentation'],['university','University'],['projects','Projects']];
const header = $('#header');
header.innerHTML = `<div class="wrap site-bar">${logo}
 <nav class="nav-links" id="nav" aria-label="Main">${nav.map(([key,title])=>`<a href="#/${key}" data-page="${key}">${title}</a>`).join('')}</nav>
 <div class="nav-actions">${iconButton('search','search','Search Pluto (⌘ K)',20)}
 <button class="btn" data-action="get">${icon('download',16)}Download</button>
 <button class="icon-btn burger" data-action="menu" aria-label="Menu" aria-expanded="false" aria-controls="nav">${icon('menu',22)}</button></div></div>`;
$('#footer').innerHTML=`<div class="wrap"><div class="footer-top">${logo}
   <nav class="footer-links" aria-label="Footer">${nav.slice(1).map(([key,title])=>`<a href="#/${key}">${title}</a>`).join('')}
   <a href="https://github.com/complex1/Pluto-animation-app">GitHub ↗</a>
   <button data-action="get">Download for Mac</button></nav></div>
   <div class="footer-end"><span>© ${new Date().getFullYear()} Pluto Animation Studio</span><button data-action="top">Back to top ↑</button></div></div>`;
function menu(open) {
    header.classList.toggle('open',open);
    $('.burger').setAttribute('aria-expanded',open);
    $('.burger').innerHTML=icon(open?'x':'menu',22);
}
function toggleDocNav() {
    const show=$('.doc-nav').classList.toggle('open');
    $('[data-action="doc-menu"]').setAttribute('aria-expanded',show);
    if(show) $('#doc-search').focus({preventScroll:true});
}
function searchSite() {
    menu(false);
    showDialog('search-dialog',`<h2 class="sr" id="dialog-title">Search Pluto</h2>
       ${searchInput('global-query','Search tools, lessons, and projects')}
       <div id="results" aria-live="polite"></div>
       <div class="search-tips">↑ ↓ to navigate &nbsp;&nbsp; Return to open &nbsp;&nbsp; Esc to close</div>`);
    const input=$('#global-query'), results=$('#results');
    const groups = [
        ['Documentation','docs',docs,'book-open'],
        ['University','university',lessons,'graduation-cap'],
        ['Sample projects','projects',projects,'clapperboard']
    ];
    let index=0;
    const render = () => {
        const query=input.value.trim();
        let choices=0;
        results.innerHTML=groups.map(([label,path,records,glyph])=>{
            const ranked = records.map(r=>{
                const title = [r.title,r.id].join(' ');
                const brief=[title,r.category,r.summary,r.project,r.description].join(' ');
                return {r,rank:wordsMatch(title,query)?3:wordsMatch(brief,query)?2:
                    wordsMatch(brief+' '+JSON.stringify(r.sections||r.steps||''),query)?1:0};
            }).filter(item=>item.rank).sort((a,b)=>b.rank-a.rank);
            const found=query?ranked.slice(0,10).map(item=>item.r):records.slice(0,3);
            if(!found.length) return '';
            choices+=found.length;
            return `<h3>${label}</h3>`+found.map(r=>`<a href="#/${path}/${r.id}">${icon(glyph,17)}${esc(r.title)}<span>${esc(r.category)}</span></a>`).join('');
        }).join('');
        if(!choices) results.innerHTML='<p>No results. Try “bones”, “brush” or “audio”.</p>';
        index=0;
        $('a',results)?.classList.add('current');
        results.scrollTop=0;
    };
    input.oninput=render;
    input.onkeydown=e=>{
        const items=$$('a',results);
        if(!items.length) return;
        if(e.key==='Enter') { e.preventDefault();items[index].click(); }
        if(['ArrowUp','ArrowDown'].includes(e.key)) {
            e.preventDefault();
            items[index].classList.remove('current');
            index=(index+(e.key==='ArrowDown'?1:-1)+items.length)%items.length;
            items[index].classList.add('current');
            items[index].scrollIntoView({block:'nearest'});
        }
    };
    render();
    input.focus();
}
function scrollPage(target, animated=true) {
    const top = target?target.getBoundingClientRect().top+window.scrollY-header.offsetHeight-16:0;
    window.scrollTo({top,behavior:animated&&!reducedMotion.matches?'smooth':'instant'});
}
function setActive(key) {
    $$('[data-page]').forEach(link=>{
        const active=link.dataset.page===key;
        link.classList.toggle('active',active);
        if(active) link.setAttribute('aria-current','page');
        else link.removeAttribute('aria-current');
    });
}
function notFound() {
    return `<div class="wrap empty">${markTitle('404')}<h1>Page not found</h1><p>This link doesn’t match a page in Pluto.</p>${tabLink('Back to overview','#/')}</div>`;
}
let dispose=[], previousPage=null;
const isOverview = key=>key===''||key==='features';
function renderPage() {
    const [key,id]=location.hash.replace(/^#\/?/,'').split('/');
    if(modal.open) modal.close();
    menu(false);
    setActive(key);
    if(previousPage!==null && isOverview(previousPage) && isOverview(key)){
        previousPage=key;
        scrollPage(key?$('#features'):null);
        return;
    }
    dispose.forEach(fn=>fn?.());
    dispose=[];
    stopMedia(main);
    const item=key==='docs'?docs.find(d=>d.id===(id||'getting-started')):
      key==='projects'?project(id):key==='university'?lessons.find(l=>l.id===id):null;
    let html='', setup;
    if(isOverview(key)) {html=homePage(); setup=startHome;}
    else if(key==='docs' && item){html=docsPage(item);setup=bindDocs;}
    else if(['university','projects'].includes(key) && !id){html=catalogPage(key);setup=()=>bindCatalog(key);}
    else if(key==='projects' && item){html=projectPage(item);}
    else if(key==='university' && item){html=lessonPage(item);setup=()=>bindLesson(item);}
    document.title=isOverview(key)?'Pluto · 2D Animation Studio':
      `${html?(item?.title || (key==='university'?'Pluto University':'Sample projects')):'Page not found'} · Pluto`;
    main.innerHTML=html||notFound();
    previousPage=key;
    main.focus({preventScroll:true});
    scrollPage(null,false);
    dispose.push(setup?.(),trackArticle());
    if(isOverview(key)) {
        const watch=()=>{
            const rect=$('#features').getBoundingClientRect();
            setActive(rect.top<innerHeight*.32 && rect.bottom>innerHeight*.32?'features':'');
        };
        window.addEventListener('scroll',watch,{passive:true});
        dispose.push(()=>window.removeEventListener('scroll',watch));
        if(key==='features')scrollPage($('#features'),false);
    }
    dispose.push(motionEntrance(),bindHoverPreviews());
}
document.addEventListener('click',e=>{
    const el=e.target.closest('a,button');
    if(!e.target.closest('.site-header') && header.classList.contains('open')) menu(false);
    if(!el || e.defaultPrevented || e.metaKey || e.ctrlKey || e.shiftKey || e.altKey)return;
    if(el.matches('.skip')) {e.preventDefault();main.focus();scrollPage(null);return;}
    if(el.matches('a[href^="#/"]')) {
        if(modal.open)modal.close();
        menu(false);
        if(el.hash===location.hash){
            e.preventDefault();
            if($('.doc-nav.open')) toggleDocNav();
            scrollPage(el.hash==='#/features'?$('#features'):null);
        }
    }
    const data=el.dataset;
    if(data.feature!=null) {
        featureSelect(Number(data.feature));
        if(el.parentNode.scrollWidth>el.parentNode.clientWidth) el.scrollIntoView({inline:'center',block:'nearest',behavior:reducedMotion.matches?'instant':'smooth'});
    }
    if(data.play) openProjectPlayer(project(data.play));
    if(data.zoom) openZoom(data.zoom,$('img',el)?.alt || el.getAttribute('aria-label'));
    if(data.scroll) scrollPage(document.getElementById(data.scroll));
    switch(data.action) {
        case 'close': modal.close();break;
        case 'copy': copyPageLink(); break;
        case 'top': scrollPage(null);break;
        case 'get': menu(false);openDownload();break;
        case 'menu': menu(!header.classList.contains('open'));break;
        case 'doc-menu': toggleDocNav();break;
        case 'search': searchSite();break;
        case 'reel': openReel();break;
    }
});
document.addEventListener('keydown',e=>{
    if((e.ctrlKey||e.metaKey) && e.key.toLowerCase()==='k'){
        e.preventDefault();searchSite();
    }
    if(e.key==='Escape'&&!modal.open){
        if(header.classList.contains('open')) {menu(false);$('.burger').focus();}
        if($('.doc-nav.open')) toggleDocNav();
    }
});
history.scrollRestoration='manual';
window.addEventListener('hashchange',renderPage);
renderPage();
