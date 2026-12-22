'use strict';
// Plain scripts let the same folder work on a static host or straight from disk.
const $ = (selector, root = document) => root.querySelector(selector);
const $$ = (selector, root = document) => Array.from(root.querySelectorAll(selector));
const projects = window.PLUTO_PROJECTS;
const docs = window.PLUTO_DOCS;
const lessons = window.PLUTO_LESSONS;
const project = id => projects.find(p => p.id === id);
const projectNamed = name => name && projects.find(p => p.title.toLowerCase() === name.trim().toLowerCase());
const esc = value => String(value ?? '').replace(/[&<>"']/g, c =>
    ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'}[c]));
const uiSrc = src => 'media/ui/' + src.replace(/\.[^./]+$/, '.webp');
const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
const main = $('#main');
const modal = $('#modal');
const icon = (name, size = 20, extra = '') => `<svg aria-hidden="true" class="icon ${extra}" width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">${window.PLUTO_ICONS[name] || ''}</svg>`;
const apple = `<svg width="20" height="22" viewBox="0 0 24 26" fill="currentColor" aria-hidden="true"><path d="M17.6 1.1c.2 1.5-.6 3.1-1.4 4.1-.9 1.1-2.4 1.9-3.9 1.8-.2-1.5.6-3 1.5-4C14.7 2 16.3 1.2 17.6 1.1ZM21.9 19c-.5 1.2-.8 1.8-1.5 2.8-1 1.5-2.3 3.3-4 3.3-1.5 0-2-.9-4.3-.9-2.1 0-2.8.9-4.3.9-1.7 0-2.9-1.6-4-3.2C.9 17.6.6 12.4 2.6 9.6 4 7.6 6.2 6.5 8.3 6.5c1.7 0 3.2 1.1 4.2 1.1 1 0 3-1.3 5.1-1.2.9 0 3.3.4 4.7 2.6-4.2 2.4-3.7 8.2-.4 10Z"/></svg>`;
const logo = `<a href="#/" class="brand" aria-label="Pluto home"><img src="media/brand/mark.png" width="42" height="42" alt="">Pluto</a>`;
const timecode = seconds => `${Math.floor(seconds / 60)}:${String(Math.floor(seconds) % 60).padStart(2, '0')}`;
const bytes = b => b >= 1e6 ? `${(b/1e6).toFixed(1)} MB` : `${Math.ceil(b / 1000)} KB`;
const downloadButton = (label = 'Download for Mac') => `<button class="btn primary" data-action="get">${apple}${label}</button>`;
const iconButton = (name, action, label, size = 20, extra = '') => `<button class="icon-btn ${extra}" type="button" aria-label="${esc(label)}" title="${esc(label)}" data-action="${action}">${icon(name,size)}</button>`;
const categoryIcons = {Essentials:'compass',Drawing:'pen-tool','Color & guides':'palette',Layers:'layers',Timeline:'film',Motion:'spline','Vector & text':'type',Rigging:'bone',Effects:'wand-sparkles','Media & export':'file-down',Audio:'audio-lines',Symbols:'boxes',Animation:'clapperboard',Finishing:'sparkles'};
const markTitle = (label, name = 'sparkles') => `<div class="eyebrow">${icon(name,16)}${esc(label)}</div>`;
const tabLink = (title, href) => `<a class="text-link" href="${href}">${title}${icon('arrow-right',17)}</a>`;
const pageHeading = (label, title, detail, glyph) => `<div class="page-head">${markTitle(label,glyph)}<h1>${title}</h1><p>${detail}</p></div>`;
const still = (path, title, priority = false) => `<button class="screenshot" type="button" data-zoom="${esc(path)}" aria-label="Enlarge ${esc(title)}">
    <img src="${esc(path)}" alt="${esc(title)}" ${priority ? '' : 'loading="lazy"'} decoding="async"><span>${icon('zoom-in',18)}</span></button>`;
const topics = items => [...new Set(items.map(i => i.category))];
const searchInput = (id, label, value = '') => `<label class="search-field">${icon('search',18)}<input id="${id}" type="search" placeholder="${esc(label)}" aria-label="${esc(label)}" autocomplete="off" spellcheck="false" value="${esc(value)}"></label>`;
const normalize = text => text.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g,'');
const wordsMatch = (what, search) => {
    const clean = normalize(what);
    return normalize(search).trim().split(/\s+/).every(word => clean.includes(word));
};
let timer;
function announce(text) {
    const el = $('#announce');
    el.textContent = text;
    el.classList.add('show');
    clearTimeout(timer);
    timer = setTimeout(() => el.classList.remove('show'), 2800);
}
async function copyPageLink() {
    try {
        await navigator.clipboard.writeText(location.href);
        announce('Link copied');
    } catch {
        showDialog('compact-modal', `<h2 id="dialog-title">Share this page</h2><input aria-label="Page address" readonly class="share-field" value="${esc(location.href)}">`);
        $('input',modal).select();
    }
}
// Release media resources when leaving an article or closing a player.
function stopMedia(root) {
    $$('video', root).forEach(v => { v.pause(); v.removeAttribute('src'); v.load(); });
}
function showDialog(className, html) {
    stopMedia(modal);
    modal.className = className;
    modal.innerHTML = `<div class="dialog-body">${iconButton('x','close','Close',20,'close')}${html}</div>`;
    if (!modal.open) modal.showModal();
    modal.scrollTop = 0;
    document.documentElement.classList.add('dialog-open');
    $('#scene-select')?.removeAttribute('open');
}
modal.addEventListener('click', event => {
    if (event.target === modal) modal.close();
});
modal.addEventListener('close', () => {
    if (modal.open) return;
    stopMedia(modal);
    modal.replaceChildren();
    document.documentElement.classList.remove('dialog-open');
});
function openDownload() {
    showDialog('compact-modal download-modal', `
        <img src="media/brand/icon.png" width="76" height="76" alt="">
        <h2 id="dialog-title">Pluto for Mac</h2>
        <p>Preview 1.31.0 · 26.8 MB</p>
        <p class="small">Shapes, Line Boil and timeline FPS editing require the newer source build linked below.</p>
        <div class="requirement">${icon('laptop',21)}<strong>Apple silicon · macOS 26 or later</strong></div>
        <p class="small">This preview build is locally signed and hasn’t been notarized by Apple. macOS may block it. Download only from a source you trust.</p>
        <a class="btn primary" href="downloads/Pluto-1.31.0-mac-arm64.zip" download>${icon('download')}Download ZIP</a>
        <a class="small-link" href="downloads/SHA256SUMS" download>Download SHA-256 checksum</a>
        <p class="small">Unzip and move Pluto to Applications. Keep the Qt licenses. Some media tools require FFmpeg.</p>
        <p class="small">Includes <a href="licenses/qt/README.txt">Qt 6.12.1 under LGPLv3</a> · <a href="https://download.qt.io/archive/qt/6.12/6.12.1/submodules/qtbase-everywhere-src-6.12.1.tar.xz">Qt source</a></p>
        <a class="small-link" href="https://github.com/complex1/Pluto-animation-app/blob/main/docs/SETUP.md">Build for macOS, Windows or Linux ↗</a>`);
}
function openZoom(src, label) {
    showDialog('zoom-modal', `<h2 id="dialog-title" class="sr">${esc(label)}</h2><img class="zoom-image" src="${esc(src)}" alt="${esc(label)}">`);
}
function openReel() {
    showDialog('player-modal', `<video class="movie" aria-label="Pluto animation reel" controls playsinline preload="auto" autoplay poster="media/projects/stride.jpg" src="media/reel.mp4"></video>
        <div class="movie-bar"><div><h2 id="dialog-title">Made with Pluto</h2><p id="reel-label"></p></div>
        <a id="reel-action" class="btn secondary" href="#/projects/stride">View project ${icon('arrow-right',16)}</a></div>`);
    const v = $('video', modal);
    function scene() {
        const [id] = [['afterglow',20],['kingfisher',16],['alpine-crossing',12],['bloom',6],['stride',0]].find(([,t])=> v.currentTime>=t);
        $('#reel-label', modal).textContent = project(id).title + ' · 24 second showreel';
        $('#reel-action', modal).href = '#/projects/' + id;
    }
    v.ontimeupdate = () => {if (v.isConnected) scene();};
    scene();
    v.play().catch(()=>{});
}
function motionEntrance(root = main) {
    const items = $$('[data-reveal]', root);
    if (reducedMotion.matches || !('IntersectionObserver' in window)) return;
    const obs = new IntersectionObserver(entries => {
        entries.forEach(e => {
            if(e.isIntersecting) { e.target.classList.remove('below'); obs.unobserve(e.target); }
        });
    },{rootMargin:'0px 0px 40px', threshold:0.02});
    items.forEach(el => {
        if (el.getBoundingClientRect().top > window.innerHeight) { el.classList.add('below'); obs.observe(el); }
    });
    return () => obs.disconnect();
}
