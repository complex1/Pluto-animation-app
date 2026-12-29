#!/usr/bin/env node
// Independent read-only audit. Run with node website/tools/check-content.cjs [Pluto repo path]
'use strict';
const fs=require('node:fs'), path=require('node:path'), vm=require('node:vm'), crypto=require('node:crypto'), sharp=require('sharp');
const {execFileSync}=require('node:child_process');
const repo=path.resolve(process.argv[2]||path.resolve(__dirname,'../..'));
const web=path.join(repo,'website');
const read=f=>fs.readFileSync(path.resolve(web,f),'utf8');
const src=f=>read('../src/'+f);
const errors=new Set, warnings=new Set, images=new Set, media=new Set, checks={}, facts=new Set;
const check=(ok,kind,name)=>{if(!ok) errors.add(kind+': '+name); checks[kind]=(checks[kind]||0)+1; return !!ok};
const hasText=x=>typeof x==='string' && x.trim().length>0 && !/[\uFFFD\u0000]|TODO|TBD|(?:^|\s)(?:lorem ipsum|undefined|null)(?:\s|$)/i.test(x);
const n=x=>Number.isInteger(x)&&x>0;
const files=new Map();
function file(name,context,opts={}) {
 if(!check(hasText(name)&&!name.includes('..')&&!/[\\?#:]/.test(name)&& !name.startsWith('/'),'relative path',String(name)+' in '+context))return false;
 if(!files.has(name)){
  let valid=true,base=web;
  for(const part of name.split('/')){
   if(!fs.readdirSync(base).includes(part)){valid=false;break;}
   base=path.join(base,part);
  }
  files.set(name, valid&&fs.statSync(base).isFile()&&fs.statSync(base).size>0);
 }
 if(opts.optional && !files.get(name)){warnings.add('Pending asset '+name);return false;}
 if(!check(files.get(name),'media exists (case sensitive)',name+' in '+context))return false;
 media.add(name);if(/\.(png|webp|jpg|jpeg)$/i.test(name)) images.add(name);
 return true;
}
function visual(s,key) {
 if(!s)return;
 check(/^(docs|assets|dist)\/[^\\?#]+?\.(?:png|webp|jpe?g)$/i.test(s),'screenshot key',s+' for '+key);
 file('media/ui/'+s.replace(/\.[^./]+$/,'.webp'),key);
}
const seenTags=new Set;
const sandbox=vm.createContext({window:{},matchMedia:()=>({matches:true}),document:{querySelector:()=>({addEventListener(){}})},localStorage:{getItem(){return null;}}});
const render=js=>vm.runInContext(js,sandbox);
for(const script of ['data/icons.js','data/projects.js','data/docs.js','data/lessons.js','js/core.js','js/home.js','js/library.js'])render(read(script));
const {PLUTO_PROJECTS:P,PLUTO_DOCS:D,PLUTO_LESSONS:L,PLUTO_ICONS:I}=sandbox.window;
const routes={'docs':D,'projects':P,'university':L};
for (const [section,total,groups] of [['docs',82,10],['projects',29,5],['university',22,6]]) {
 const data=routes[section];
 check(Array.isArray(data)&&data.length===total,'record counts',section);
 check(new Set(data.map(x=>x.category)).size===groups,'topics',section);
 for(const attr of ['id','title']) check(new Set(data.map(x=>x[attr].trim().toLowerCase())).size===total,'unique '+attr,section);
 for(const x of data){
  const id=section+'/'+x.id;
  check(/^[a-z][a-z0-9]*(?:-[a-z0-9]+)*$/.test(x.id),'slug',id);
  check([x.title,x.category,x.summary||x.description].every(hasText),'valid title and summary',id);
  const code=render('categoryIcons['+JSON.stringify(x.category)+']');
  check(!!I[code],'category icon',x.category);
  if(section==='projects')continue;
  check(hasText(x.tip)&&typeof x.image==='string','tip and image',id);
  visual(x.image,id);
  if(section==='docs'){
   check(typeof x.shortcut==='string'&&Array.isArray(x.sections)&&x.sections.length>=2,'article structure',id);
   for(const s of x.sections)check(hasText(s.heading)&&hasText(s.body)&&Array.isArray(s.steps)&&s.steps.length>0&&s.steps.every(hasText),'section content',id+'/'+s.heading);
  } else {
   check(n(x.minutes)&&['Beginner','Intermediate','Advanced'].includes(x.level)&&hasText(x.image)&&x.steps?.length>=4,'lesson structure',id);
   check(P.some(p=>p.title===x.project),'practice project',id+' -> '+x.project);
   for(const s of x.steps){
    check(hasText(s.title)&&hasText(s.body)&&typeof s.image==='string','lesson step',id+'/'+s.title);
    visual(s.image,id);
   }
  }
 }
}
const editor=src('editor.cpp');
const bindings=new Map;
for(const m of editor.matchAll(/command\(\w+,\s*"([^"]+)",\s*(?:QKeySequence\("([^"]+)"\)|Qt::Key_(\w+)|QKeySequence::(\w+))/g))
 bindings.set(m[1].replace(/…$/,''),m[2]||m[3]||({New:'Ctrl+N',Find:'Ctrl+F'})[m[4]]||m[4]);
for(const m of editor.matchAll(/output\("([^"]+)…",\w+::\w+,QKeySequence\("([^"]+)"\)/g))bindings.set(m[1],m[2]);
if(/Shape::Wand \? QKeySequence\("Alt\+W"\)/.test(editor)) bindings.set('Magic wand','Alt+W');
const keyIds={
 'getting-started':'New project',projects:'Open folder',workspace:'Workspace',shortcuts:'Keyboard shortcuts',navigator:'Navigator',canvas:'Extend canvas',references:'Reference boards',brush:'Brush','brush-studio':'Brush studio',eraser:'Eraser',fill:'Fill',shapes:'Shapes','shape-assist':'Shape Assist',selection:'Select','magic-wand':'Magic wand','puppet-warp':'Puppet Warp',liquify:'Liquify','color-picker':'Color picker','color-studio':'Color studio',rulers:'Ruler toolbar',guides:'Drawing guides',symmetry:'Enable symmetry',layers:'Find layer',transform:'Transform pixels',timeline:'Toggle timeline',scenes:'Scene duration',playback:'Play or pause','exposure-sheet':'Exposure sheet','timing-spacing':'Timing and spacing','onion-skin':'Onion skins','shift-trace':'Onion settings','inbetween-assist':'Onion settings',keyframes:'Motion mode','key-editing':'Motion mode',easing:'Custom easing','motion-paths':'Motion mode','property-loops':'Property loop',parenting:'New transform layer',camera:'Add or select camera',symbols:'Convert to symbol',poses:'Pose picker','group-playback':'Group playback',paths:'Draw paths',gradients:'Gradient',morph:'Morph paths',text:'New text',reveal:'Animate reveal',bones:'Set up bones',binding:'Bind artwork','animate-bones':'Animate bones',ik:'IK targets',mesh:'Mesh deformation',effects:'Layer effects','effect-keys':'Toggle property key',assets:'Project assets',audio:'Import sound',export:'Export MP4','image-sequences':'Export image sequence'
};
for(const [id,cmd] of Object.entries(keyIds)){
 const d=D.find(x=>x.id===id);
 const shown=(d?.shortcut||'').replaceAll(' ','').split('/').map(s=>s.replace('⌘','Ctrl').replace('⌥','Alt'));
 check(!!d&&shown.includes(bindings.get(cmd)),'native shortcut matches article',id+' / '+cmd+' (editor '+bindings.get(cmd)+', site '+d?.shortcut+')');
}
for(const d of D.filter(d=>d.shortcut))check(Object.hasOwn(keyIds,d.id),'shortcut audited',d.id);
const docsByCategory={
 'Essentials':'getting-started projects workspace shortcuts navigator canvas references',
 'Drawing':'brush brush-studio brush-library input-monitor brush-dynamics wet-mix eraser fill shapes shape-assist selection magic-wand puppet-warp liquify',
 'Color & guides':'color-picker color-studio background rulers guides fisheye symmetry',
 Layers:'layers groups blend-modes masks transform pixel-clipboard',
 Timeline:'timeline scenes playback retiming exposure-sheet timing-spacing onion-skin shift-trace inbetween-assist',
 Motion:'keyframes key-editing easing motion-paths property-loops parenting camera symbols poses group-playback',
 'Vector & text':'paths gradients morph text reveal svg',
 Rigging:'bones binding animate-bones ik mesh',
 Effects:'effects effect-keys stroke-shadow focus-color chroma-key stylize warp motion-effects parallax',
 'Media & export':'assets audio recording video psd export gif transparent-video image-sequences'
};
for(const [group,ids] of Object.entries(docsByCategory))for(const id of ids.split(' '))check(D.some(d=>d.id===id&&d.category===group),'article ids and topics',id+' expected '+group);
const iconLabels={Brush:'brush',Eraser:'eraser',Fill:'fill',Select:'selection',Transform:'transform','Color picker':'color-picker',Text:'text',Bones:'bones'};
for(const [glyph,id,label] of render('(()=>{'+read('js/home.js').match(/const toolLinks = .+?;/)[0]+'return toolLinks})()')){
 check(iconLabels[label]===id&&D.some(d=>d.id===id)&&I[glyph],'demo tool ID',label+' -> '+id);
}
for(const f of render('features')){
 check(D.some(d=>d.id===f.id)&&I[f.icon],'feature guide ID',f.id);
 visual(f.image,f.id);
}
for(const id of render('demoIds'))check(P.some(p=>p.id===id&&p.video),'demo movie ID',id);
function markup(html,where,title){
 check(hasText(html)&&!html.includes('undefined')&&!html.includes('NaN')&&!html.includes('[object Object]'),'rendered HTML',where);
 if(title){
  const text=render('esc('+JSON.stringify(title)+')');
  check(html.includes('<h1>'+text+'</h1>'),'page title',where);
 }
 for (const m of html.matchAll(/(?:href|src|poster|data-zoom)="([^"]+)"/g)){
  const dest=m[1];
  if(dest.startsWith('#/')){
   const [,route,key]=dest.split('/');
   if(route&&key){check(routes[route]?.some(r=>r.id===key),'route target',dest+' on '+where);seenTags.add(dest);}
   else check(!route||routes[route],'root route',dest);
  } else if(!dest.startsWith('#')&&!dest.startsWith('http'))file(dest,where,{optional:/^(?:js\/site\.js|css\/library\.css)$/.test(dest)});
 }
 for(const a of html.matchAll(/data-scroll="([^"]+)"/g)) check(html.includes('id="'+a[1]+'"'),'on-page target',where+':'+a[1]);
 check(!/<svg [^>]*class="icon [^>]*><\/svg>/.test(html),'rendered icons',where);
}
for(const [group,fn,items] of [['docs','docsPage',D],['university','lessonPage',L],['projects','projectPage',P]]){
 for(const [i,x] of items.entries()){
  const html=render(fn+'('+(group==='university'?'lessons':group)+'['+i+'])');
  markup(html,group+'/'+x.id,x.title);
  if(group==='docs')check([...html.matchAll(/data-doc="([a-z-]+)"/g)].length===D.length,'article navigation',x.id);
  if(group==='university')check([...html.matchAll(/data-step="/g)].length===x.steps.length,'lesson checklist',x.id);
  if(group==='projects')check(html.includes('href="'+x.download+'"')&&html.includes('src="'+(x.video||x.poster)+'"'),'detail page media and ZIP',x.id);
 }
}
markup(read('index.html'),'index');
markup(render('homePage()'),'home');
markup(render('lessons.map(lessonTile).join("")'),'lesson cards');
markup(render('projects.map(p=>projectTile(p)).join("")'),'sample cards');
for(const [group,data] of Object.entries(routes))for(const x of data)check(seenTags.has('#/'+group+'/'+x.id),'discoverable route',group+'/'+x.id);
for(const f of fs.readdirSync(path.join(web,'js')).filter(f=>f.endsWith('.js'))){
 const code=read('js/'+f);
 for(const m of code.matchAll(/(?:href|src|poster)="((?:media|downloads)\/[^"$]+)"/g))file(m[1],f);
 for(const m of code.matchAll(/\bicon\('([^']+)'/g)) check(!!I[m[1]],'static icon',m[1]);
 for(const m of code.matchAll(/#\/(projects|docs|university)\/([a-z0-9-]+)/g))check(routes[m[1]].some(x=>x.id===m[2]),'literal link',m[0]+' in '+f);
}

const dist=path.join(repo,'dist'), work=new Map, manifests={};
for(const release of fs.readdirSync(dist).filter(f=>/^P.*-sample$/.test(f))){
 const folder=path.join(dist,release);
 for(const f of fs.readdirSync(folder).filter(f=>f.endsWith('.celproj')))work.set(path.basename(f,'.celproj'),path.join(folder,f));
}
check(work.size===29&&[...work.keys()].every(k=>P.some(p=>p.title===k)),'all projects listed','dist');
function probe(f,expected){
 const tracks=JSON.parse(execFileSync('ffprobe',['-loglevel','error','-show_streams','-of','json',path.join(web,f)],{encoding:'utf8'})).streams;
 const v=tracks.find(s=>s.codec_type==='video'),a=tracks.filter(s=>s.codec_type==='audio');
 check(v?.codec_name==='h264'&&v.pix_fmt==='yuv420p'&&a.every(s=>s.codec_name==='aac'),'H264 and AAC',f);
 const bytes=fs.readFileSync(path.join(web,f));
 check(bytes.indexOf('moov')>0&&bytes.indexOf('moov')<bytes.indexOf('mdat'),'fast start',f);
 check(Math.abs(+v.duration-expected.duration)<0.02,'movie length',f);
 if(expected.width)check(Math.abs(v.width/v.height-expected.width/expected.height)<.01,'movie aspect',f);
 const [num,den]=v.avg_frame_rate.split('/').map(Number);
 if(expected.videoFps)check(Math.abs(num/den-expected.videoFps)<.001,'video rate',f);
 check(Boolean(a.length)===expected.audio,'audio flag',f);
}
let shots=0;
for(const p of P) {
 check(p.id===p.title.toLowerCase().replaceAll(' ','-')&&[p.width,p.height,p.frames,p.fps,p.scenes,p.bytes].every(n)&&typeof p.audio==='boolean','project properties',p.id);
 const dir=work.get(p.title);
 if(!check(dir,'sample exists',p.title))continue;
 const doc=manifests[p.id]=JSON.parse(fs.readFileSync(path.join(dir,'manifest.json'),'utf8'));
 const scenes=doc.scenes||[doc], frames=scenes.reduce((sum,s)=>sum+(s.length??s.frames),0);
 const [w,h]=doc.cameraRect?.slice(2)||[doc.width,doc.height];
 check(p.scenes===scenes.length&&p.fps===doc.fps&&p.frames===frames&&p.width===w&&p.height===h,'project matches manifest',p.title);
 check(p.poster==='media/projects/'+p.id+'.jpg'&&p.download==='media/projects/'+p.id+'.zip','media naming',p.title);
 if(file(p.poster,p.id))shots++;
 if(file(p.download,p.id))check(fs.statSync(path.join(web,p.download)).size===p.bytes,'ZIP size',p.id);
 if(p.video){
  check(p.video==='media/projects/'+p.id+'.mp4'&&p.videoFps>0&&Math.abs(p.duration-frames/doc.fps)<.001,'movie data',p.title);
  if(file(p.video,p.id))probe(p.video,p);
 } else check(p.video===null&&p.duration===0&&!p.audio&&p.videoFps===null&&(p.frames===1||p.id==='skyward'),'still data',p.id);
}
if(file('media/reel.mp4','showreel'))probe('media/reel.mp4',{duration:24,audio:true});
const mediaCode=read('js/library.js');
if(mediaCode.match(/<dt>Preview<\/dt>.*p\.fps\b/)&&P.some(p=>p.videoFps&&p.videoFps!==p.fps)) warnings.add('Project Preview shows editor fps on '+P.filter(p=>p.videoFps&&p.videoFps!==p.fps).length+' projects');
if(mediaCode.includes('<dt>Canvas</dt>')&&P.some(p=>p.width!==manifests[p.id].width)) warnings.add('Alpine crossing Canvas label uses output size');
const zipCheck=String.raw`
from pathlib import Path
from zipfile import ZipFile
import json,sys
sys.path.insert(0,sys.argv[1])
from projects import public_sample
samples=json.load(sys.stdin)
files=0
for sample in samples:
    with public_sample(Path(sample['folder'])) as folder, ZipFile(sample['zip']) as z:
        archived=z.namelist()
        assert len(archived)==len(set(archived)),sample
        source=[folder/'manifest.json']+[f for f in (folder/'objects').iterdir() if not f.name.startswith('.')]
        wanted={str(f.relative_to(folder.parent)):f for f in source}
        assert set(archived)==wanted.keys(),sample
        for name,item in wanted.items():
            assert z.read(name)==item.read_bytes(),name
            files+=1
print(len(samples),'sample ZIPs matched',files,'public project files')
`;
const zips=P.map(p=>({folder:work.get(p.title),zip:path.join(web,p.download)}));
console.log(execFileSync('python3',['-B','-c',zipCheck,path.join(web,'tools')],{input:JSON.stringify(zips),encoding:'utf8'}).trim());
const [sha,name]=read('downloads/SHA256SUMS').trim().split(/\s+/);
check(crypto.createHash('sha256').update(fs.readFileSync(path.join(web,'downloads',name))).digest('hex')===sha,'Mac archive checksum',name);
const S=id=>manifests[id].scenes[0], layer=(id,name)=>S(id).layers.find(x=>x.name===name),rig=layer('stride','Mira · Rig').skeleton;
function fact(id,pattern,cond){
 const valid=check(pattern.test(JSON.stringify(L.find(x=>x.id===id)))&&cond,'lesson fact',id+' '+pattern);
 if(valid)facts.add(id);
}
fact('first-animation',/frame 9/i,manifests['golden-hour'].fps===12&&layer('golden-hour','Flight')&&bindings.get('Add drawing')==='A'&&src('session.cpp').includes('poses[prior].end = frame;'));
fact('shape-assist',/500 ms/,layer('orbit','Practice · Draw here')&&bindings.get('Shape Assist')==='Shift+H'&&editor.includes('shapeAssist/delay",500'));
fact('wet-paint',/Wet blender/,!!layer('ink-and-water','Practice · Draw here')&&editor.includes('"Wet mix…"')&&src('brush_picker.cpp').includes('brushpreview::thumbnail'));
fact('select-and-paint',/Pastel · Try here/,!!layer('kingfisher','Pastel · Try here')&&bindings.get('Color picker')==='I'&&bindings.get('Select')==='V');
fact('reference-board',/Swallow studies/,JSON.stringify(manifests['field-notes'].references).includes('Swallow studies')&&bindings.get('Reference boards')==='Shift+I');
fact('perspective-guides',/1 Curve/,!!layer('skyward','Ink · Try the guides')&&editor.includes('"Fisheye perspective…"'));
fact('timing-spacing',/11–14/,S('paper-arc').spacing.paths[0].points.slice(4,6).map(x=>x[0]).join() ==='10,14'&&src('live_spacing.cpp').includes('p.last+=delta'));
fact('inbetween-assist',/frame 11/i,layer('between-flights','Ink').drawings.some(d=>d.begin===10&&d.end===14&&!d.artwork[0].tiles.length)&&!layer('between-flights','Plane poses').drawings.some(d=>d.end>10&&d.begin<14));
fact('exposure-sheet',/nine drawings/,layer('wing-beats','Plane').drawings.length===9&&layer('wing-beats','Plane').drawings[0].end===1&&layer('wing-beats','Birds').drawings[0].end===2);
fact('motion-keyframes',/frames 16 and 25/,layer('night-drift','Balloon').motion.find(t=>t.channel===1).keys.map(x=>x[0]+1).join()==='1,16,25,36');
fact('camera-pan',/3,072 × 720/,manifests['alpine-crossing'].width===3072&&manifests['alpine-crossing'].cameraRect.slice(2).join()==='1280,720'&&layer('alpine-crossing','Camera').motion[0].keys.slice(1,3).map(x=>x[0]+1).join()==='22,75');
fact('draw-bones',/tip/,src('live_rig.cpp').includes('start=tail')&&src('live_rig.cpp').includes('b.parent=root?0:selected')&&bindings.get('Animate bones')==='W');
fact('bind-artwork',/Near forearm/,layer('stride','Near · Sleeve').binding.bones.map(id=>rig.bones.find(b=>b.id===id).name).join()==='Near upper arm,Near forearm'&&layer('stride','Near · Hand').binding.bones.join()==='11');
fact('inverse-kinematics',/Near shin/,rig.chains.some(c=>c.count===2&&rig.bones.find(b=>b.id===c.tip).name==='Near shin')&&src('live_rig.cpp').includes('Pin tip with IK'));
fact('mesh-deformation',/Check coverage/,layer('stride','Scarf · Mesh').mesh.vertices.length===65&&src('live_mesh.cpp').includes('Protect selected vertices from Push'));
fact('reusable-symbols',/eight frames/,manifests['tidal-lights'].symbols[0].scene.layers[0].drawings.length===8&&bindings.get('Convert to symbol')==='Shift+B');
const head=manifests.stroll.symbols.find(s=>s.id==='head').scene.layers.find(l=>l.name==='Eyes · Poses');
fact('nested-symbols',/frame 114/,head.instance.time.some(k=>k.name==='Joy'&&k.at===113)&&head.instance.time.some(k=>k.name==='Look'&&k.at===73));
fact('add-audio',/frame 25/,24/manifests['night-drift'].fps===2&&!S('night-drift').audio.length&&src('sound.cpp').includes('frameSample(frame, doc.fps)'));
const cues=manifests.airtime.symbols.find(x=>x.scene.audio.length===3).scene.audio;
fact('mix-dialogue',/15, 67 and 127/,cues.map(x=>x.start/44100*24+1).join()==='15,67,127'&&S('airtime').audio[0].gainKeys.slice(1,3).map(x=>x[1]).join()==='-14,-14');
fact('animate-effects',/Far focus/,layer('afterglow','Faint wishes').effects.find(e=>e.name==='Far focus').params[0].slice(1).map(k=>k[0]+1).join()==='1,48,96');
fact('morph-paths',/Heart petals/,!!layer('bloom','Heart petals').morph&&src('live_paths.cpp').includes('Freeze at this frame'));
fact('export-animation',/eight files/,S('firefly').length/3===8&&src('export_dialog.cpp').includes('Frames')&&src('export_dialog.cpp').includes('step->value()'));
async function finish(){
 for(const f of images){
   try{
     const {data,info}=await sharp(path.join(web,f),{failOn:'error'}).removeAlpha().raw().toBuffer({resolveWithObject:true});
     check(info.width>0&&info.height>0&&data.length===info.width*info.height*info.channels,'image decode',f);
     const p=P.find(x=>x.poster===f);
     if(p)check(Math.abs(info.width/info.height-p.width/p.height)<.01,'image aspect',f);
     if(f.startsWith('media/ui/'))check(info.width>=160&&info.height>=120,'usable screenshot',f);
   }catch(e){check(false,'image decode',f+': '+e.message);}
 }
 console.log(JSON.stringify({docs:D.length,articlesWithImages:D.filter(d=>d.image).length,lessons:L.length,sampleProjects:P.length,stillProjects:P.filter(p=>!p.video).length,films:P.filter(p=>p.video).length,audioFilms:P.filter(p=>p.audio).length,media:media.size,images:images.size,verifiedFacts:facts.size,checks,totalChecks:Object.values(checks).reduce((a,b)=>a+b,0),issues:[...errors],warnings:[...warnings]},null,2));
 if(errors.size) process.exitCode=1;
}
finish().catch(e=>{console.error(e);process.exitCode=1;});
