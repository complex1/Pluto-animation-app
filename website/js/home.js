'use strict';

const features = [
    {id:'brush',name:'Drawing',icon:'brush',image:'docs/p8.4/brush-picker.png',
        title:'Find your brushstroke.', description:'Layer a chalk texture over a sketch, blend wet paint or design a brush from your own tip. Preview every stroke before it touches the canvas.'},
    {id:'onion-skin',name:'Frame by frame',icon:'film',image:'docs/releases/1.38.1/onion-transform.png',
        title:'See the space between poses.', description:'Move or resize a drawing while the poses on either side stay visible. Use timing guides to place the next inbetween.'},
    {id:'bones',name:'Rigging',icon:'bone',image:'docs/p8.4/ik.png',
        title:'Pose a character in motion.', description:'Build joint chains, bind artwork and keep a foot planted with inverse kinematics. A mesh gives fabric and hair a softer bend.'},
    {id:'keyframes',name:'Keyframes',icon:'diamond',image:'docs/p7.4/key-tracks.png',
        title:'Give each move its own rhythm.', description:'Animate a transform, refine its spacing and adjust easing. Keep the playhead, keyframes and canvas in the same view.'},
    {id:'effects',name:'Effects',icon:'sparkles',image:'docs/p8.4/grade.png',
        title:'Light the scene as it plays.', description:'Stack shadows, blur and adjustments. Key a glow or a color shift on the timeline and see the result on your artwork.'},
    {id:'workspace',name:'Workspace',icon:'panels-top-left',image:'docs/p7.9/workspace.png',
        title:'Make room for the way you draw.', description:'Pin a drawer, move the inspector to your drawing side, remap shortcuts and save the layout for your next session.'}
];
const demoIds = ['stride', 'afterglow', 'bloom', 'alpine-crossing', 'kingfisher'];
function sparkleSky() {
    const stars = [[4,22,5],[13,9,3],[33,17,8],[38,8,4],[46,22,3],[53,5,5],[66,7,3],[77,6,4],[93,12,15],[97,44,4],[96,71,8],[90,89,4],[81,91,3],[68,89,6],[58,93,4],[42,85,17],[37,75,4],[31,94,3],[6,86,3],[49,9,14],[3,68,8]];
    return `<div class="sky" aria-hidden="true">
       <svg class="orbit" viewBox="0 0 1370 730" preserveAspectRatio="xMidYMid slice" fill="none">
         <defs><linearGradient id="ring"><stop stop-color="#9679ef" stop-opacity="0"/><stop offset=".4" stop-color="#9186ed" stop-opacity=".64"/><stop offset="1" stop-color="#d4a8e1" stop-opacity=".1"/></linearGradient></defs>
         <ellipse cx="900" cy="360" rx="703" ry="217" transform="rotate(-23 900 360)" stroke="url(#ring)"/>
         <ellipse cx="935" cy="406" rx="655" ry="259" transform="rotate(-30 935 406)" stroke="url(#ring)" opacity=".43"/>
       </svg>
       ${stars.map(([x,y,s],i)=>`<i class="twinkle" style="left:${x}%;top:${y}%;width:${s}px;animation-delay:-${i*.68}s"></i>`).join('')}
    </div>`;
}
function miniEditor() {
    const initial = project('stride');
    const toolLinks = [['pen-tool','brush','Brush'],['eraser','eraser','Eraser'],['paint-bucket','fill','Fill'],['lasso','selection','Select'],['move','transform','Transform'],['pipette','color-picker','Color picker'],['type','text','Text'],['bone','bones','Bones']];
    return `<div class="studio-wrap">
      <section class="studio" aria-label="Interactive animation preview">
        <div class="studio-head">
          <div class="mac-lights" aria-hidden="true"><i></i><i></i><i></i></div>
          <details id="scene-select"><summary title="Choose a scene" aria-label="Choose preview project"><span id="scene-name">Stride</span><span class="extension">.celproj</span>${icon('chevron-down',14)}</summary>
             <div class="scene-options">${demoIds.map(id=>`<button data-scene="${id}"><img src="${project(id).poster}" alt="">${esc(project(id).title)}${icon('check',15)}</button>`).join('')}</div>
          </details>
          ${iconButton('maximize','expand','Open full preview',16)}
        </div>
        <div class="viewport">
          <aside class="demo-tools" aria-label="Explore these tools in the documentation">${toolLinks.map(([glyph,id,label])=>`<a href="#/docs/${id}" title="${label} guide" aria-label="${label} guide">${icon(glyph,18)}</a>`).join('')}
            <a href="#/docs/color-studio" title="Color Studio guide" aria-label="Color Studio guide" class="demo-ink"></a>
          </aside>
          <div class="picture">
            <video playsinline muted loop preload="metadata" id="preview" poster="${initial.poster}" src="${initial.video}" aria-label="Stride animation"></video>
            <button class="tap-play" data-action="toggle" aria-label="Play animation"><span>${icon('play',23,'filled')}</span></button>
          </div>
        </div>
        <div class="transport">
          <div class="left-controls">${iconButton('step-back','back-frame','Previous frame',15)}${iconButton('play','toggle','Play animation',19,'transport-toggle') }${iconButton('step-forward','forward-frame','Next frame',15)}</div>
          <div class="tc"><span id="current-frame">1</span><span class="frame-divider">/</span><span id="total-frames">144</span></div>
          <span id="play-speed">24 fps</span>
          ${iconButton('repeat','loop','Loop playback',16)}${iconButton('volume-x','audio','Unmute',16)}
        </div>
        <div class="demo-tracks">
          <div class="track-names"><span>${icon('layers',13)}<b>Layers</b></span><span>${icon('eye',13)}<b id="track-one">Mira</b></span><span>${icon('eye',13)}<b id="track-two">Background</b></span></div>
          <div class="ruler">
             <div class="ticks"></div><div class="lane one"></div><div class="lane two"></div>
             <div class="playhead"></div>
             <input type="range" aria-label="Preview frame" min="1" max="144" value="1" step="1" id="seek">
          </div>
        </div>
      </section>
    </div>`;
}

function homePage() {
    return `<section class="hero">
        ${sparkleSky()}
        <div class="wrap hero-grid">
          <div class="intro">
            <div class="kicker"><span class="tiny-planet">✦</span>2D animation studio</div>
            <h1>Draw it.<br><span>Make it <em>move.<svg class="swash" viewBox="0 0 222 24" fill="none" aria-hidden="true" preserveAspectRatio="none">
               <path d="M4 19Q84 -6 216 12" stroke="currentColor" stroke-width="5" stroke-linecap="round"/>
               <path d="M7 21Q107 1 203 12" stroke="currentColor" stroke-width="1.6" stroke-linecap="round"/>
            </svg></em></span></h1>
            <p>Pluto brings frame-by-frame drawing, character rigging, and motion graphics together on one canvas.</p>
            <div class="actions">${downloadButton()}<button class="btn secondary reel" data-action="reel">${icon('play',16,'filled')} Watch showreel</button></div>
            <div class="version">v1.38.1 <i></i> macOS 26+ <i></i> Apple silicon</div>
          </div>
          ${miniEditor()}
        </div>
      </section>
      <section class="wrap spotlight" aria-labelledby="spot-title">
        <div class="section-heading"><h2 id="spot-title">Made with Pluto</h2>${tabLink('All projects','#/projects')}</div>
        <div class="spot-grid">${['afterglow','kingfisher','alpine-crossing','bloom'].map(id => projectTile(project(id),true)).join('')}</div>
      </section>
      <section class="feature-area" id="features">
       <div class="wrap" data-reveal>
        <div class="title-group">${markTitle('Inside Pluto','panels-top-left')}<h2>One canvas, from sketch to scene.</h2></div>
        <div class="feature-tabs" role="group" aria-label="Feature highlights">${features.map((f,i)=>`<button class="chip" aria-pressed="${i===0}" data-feature="${i}">${icon(f.icon,17)}${f.name}</button>`).join('')}</div>
        <div class="feature-view"></div>
       </div>
      </section>
      <section class="wrap learn-tease" data-reveal>
        <div class="section-heading"><div>${markTitle('Pluto University','graduation-cap')}<h2>Pick up a new skill.</h2></div>${tabLink('All lessons','#/university')}</div>
        <div class="tile-grid">${['first-animation','draw-bones','add-audio'].map(id => lessons.find(l=>l.id===id)).filter(Boolean).map(l=>lessonTile(l)).join('')}</div>
      </section>
      <section class="wrap bottom-cta" data-reveal><div><h2>Ready to draw?</h2><p>Start with Pluto and a sample project you can take apart.</p></div><div class="actions">${downloadButton()}${tabLink('Read the docs','#/docs')}</div></section>`;
}
function featureSelect(i) {
    const f = features[i];
    const box = $('.feature-view');
    $$('[data-feature]').forEach(b => b.setAttribute('aria-pressed', Number(b.dataset.feature) === i));
    box.innerHTML = `<div class="feature-shot">${still(uiSrc(f.image),f.name+' in the Pluto editor',true)}</div>
       <div class="feature-text"><div class="feature-symbol">${icon(f.icon,27)}</div>
          <h3>${f.title}</h3><p>${f.description}</p>${tabLink(f.name+' guide','#/docs/'+f.id)}</div>`;
}
function startHome() {
    featureSelect(0);
    const video = $('#preview'), scrub = $('#seek'), studio = $('.studio');
    let current, wantsPlay = !reducedMotion.matches, inView = true;
    const stateBtn = (action, glyph, label) => {
        const b = $('[data-action="'+action+'"]',studio);
        b.setAttribute('aria-label',label);
        b.title = label;
        b.innerHTML = icon(glyph,16);
    };
    function transport() {
        const playing = !video.paused && !video.ended;
        const label = playing ? 'Pause animation' : 'Play animation';
        $$('.studio [data-action="toggle"]').forEach(b=>{b.setAttribute('aria-label',label); b.title = label;});
        studio.classList.toggle('playing',playing);
        $('.transport-toggle').innerHTML = icon(playing ? 'pause' : 'play',18,'filled');
        stateBtn('audio',video.muted?'volume-x':'volume-2',video.muted?'Unmute':'Mute');
        $('[data-action="audio"]',studio).disabled = !current.audio;
        $('[data-action="loop"]',studio).setAttribute('aria-pressed',video.loop);
    }
    let frameRequest;
    function follow() {
        drawTime();
        if(!video.paused) frameRequest=requestAnimationFrame(follow);
    }
    function drawTime() {
        const frame = Math.min(current.frames,1+Math.floor(video.currentTime*current.fps+1e-3));
        $('#current-frame').textContent = frame;
        scrub.value = frame;
        $('.ruler').style.setProperty('--pos',(frame-1)/(current.frames-1)*100+'%');
    }
    function playIfVisible() {
        if (wantsPlay && inView && !document.hidden && !modal.open) video.play().catch(transport);
        else video.pause();
    }
    function seek(n) {
        wantsPlay = false;
        video.pause();
        video.currentTime = (Math.max(1,Math.min(current.frames,n))-1)/current.fps;
        drawTime();
    }
    function choose(id) {
        current = project(id);
        if (video.getAttribute('src') !== current.video) {
            video.poster = current.poster;
            video.src = current.video;
            video.setAttribute('aria-label',current.title+' animation');
            wantsPlay = true;
        }
        $('#scene-select').open = false;
        $$('[data-scene]').forEach(b=>b.setAttribute('aria-pressed',b.dataset.scene===id));
        $('#scene-name').textContent = current.title;
        $('#total-frames').textContent = scrub.max = current.frames;
        $('#play-speed').textContent = current.fps+' fps';
        const tracks = {stride:['Mira','Mountain light'],afterglow:['Crane','Lanterns'],bloom:['Petals','Pond'], 'alpine-crossing':['Train','Mountains'],kingfisher:['Kingfisher','Petals']}[id];
        $('#track-one').textContent = tracks[0];
        $('#track-two').textContent = tracks[1];
        $('.ticks').innerHTML = Array.from({length:7},(_,i)=>`<span>${1+Math.floor(current.frames*i/7)}</span>`).join('');
        $$('.lane',studio).forEach((lane,idx) => {
            const count = idx===0 ? 15 : 7;
            lane.innerHTML = Array.from({length:count},(_,i)=>`<span style="flex:${idx ? [4,2,3][i%3] : [3,2,3,4,3][i%5]}"><i></i></span>`).join('');
        });
        drawTime();
        transport();
        playIfVisible();
    }
    function outside(e) { if(!e.target.closest('#scene-select')) $('#scene-select').open=false; }
    function onKey(e) { if(e.key === 'Escape') $('#scene-select').open=false; }
    studio.onclick = event => {
        const opt = event.target.closest('[data-scene]');
        if (opt) {choose(opt.dataset.scene); return;}
        switch(event.target.closest('[data-action]')?.dataset.action) {
            case 'toggle': wantsPlay = video.paused; if(video.ended) video.currentTime=0; playIfVisible(); break;
            case 'audio': video.muted = !video.muted; if(!video.muted) {wantsPlay=true;playIfVisible();} transport();break;
            case 'loop': video.loop = !video.loop; transport(); break;
            case 'back-frame': seek(Number(scrub.value)-1); break;
            case 'forward-frame': seek(Number(scrub.value)+1); break;
            case 'expand': openProjectPlayer(current,video.currentTime,video.muted); break;
        }
    };
    scrub.oninput = () => seek(Number(scrub.value));
    video.ontimeupdate = drawTime;
    video.onplay = () => {
        transport();
        cancelAnimationFrame(frameRequest);
        follow();
    };
    video.onpause = () => {cancelAnimationFrame(frameRequest);transport();};
    video.onended = () => {wantsPlay=false;transport();};
    const visible = new IntersectionObserver(([entry])=>{inView=entry.isIntersecting;playIfVisible();});
    const overlay = new MutationObserver(playIfVisible);
    choose(demoIds[0]);
    visible.observe(studio);
    overlay.observe(modal,{attributes:true,attributeFilter:['open']});
    document.addEventListener('visibilitychange',playIfVisible);
    document.addEventListener('click',outside);
    document.addEventListener('keydown',onKey);
    return () => {
        cancelAnimationFrame(frameRequest);
        visible.disconnect(); overlay.disconnect();
        document.removeEventListener('visibilitychange',playIfVisible);
        document.removeEventListener('click',outside);
        document.removeEventListener('keydown',onKey);
        video.ontimeupdate = video.onpause = video.onplay = video.onended = null;
    };
}
