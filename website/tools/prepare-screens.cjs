#!/usr/bin/env node
/*
 * Run from any directory with Sharp installed:
 *   node website/tools/prepare-screens.cjs
 * PLUTO_SCREENS points to a packaged screenshot directory. Optionally set
 * PLUTO_CAPTURE to the development Pluto binary (with the Qt offscreen plugin)
 * to refresh older tool views directly from the matching local sample project.
 * Use --force to recompress existing outputs after changing rendering options.
 */
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const { execFileSync } = require('node:child_process');
const sharp = require('sharp');

const site = path.resolve(__dirname, '..');
const root = path.dirname(site);
const ui = path.join(site, 'media/ui');
const stage = process.env.PLUTO_SCREENS || path.join(site, "tools", ".screenshots");
const capture = process.env.PLUTO_CAPTURE;
const force = process.argv.includes('--force');
const refs = new Set();
for (const entry of ['data/docs.js', 'data/lessons.js', 'js/home.js']) {
  const text = fs.readFileSync(path.join(site, entry), 'utf8');
  for (const match of text.matchAll(/["'`]((?:docs|dist|assets)\/[^"'\r\n`]+?\.(?:png|jpe?g|webp))["'`]/gi)) {
    const src = match[1];
    if (src.includes('\\') || src.split('/').some(part => !part || part.startsWith('.'))) {
      throw Error('Invalid screenshot path ' + src);
    }
    refs.add(src);
  }
}

// The same filename can represent different tools in different releases.
// Only substitute explicitly matched captures of the same tool and project.
const current = new Map();
function packaged(release, names) {
  for (const name of names.split(' ')) {
    current.set('docs/' + release + '/' + name + '.png', name + '.png');
  }
}
packaged('p6.11', 'rulers');
packaged('p4', 'paths title reveal');
packaged('p7', 'grade timeline');
packaged('p7.2', 'paths title reveal morph setup rig ik bind mesh compact-morph compact-mesh compact-ik compact-title');
packaged('p7.3', 'liquify liquify-grid liquify-push liquify-twirl liquify-result compact-liquify compact-liquify-twirl');
packaged('p7.4', 'tracks compact-tracks layer-search timing-loop duration key-tracks track-rename');
packaged('p7.5', 'spacing spacing-ink spacing-new compact-spacing');
packaged('p7.6', 'assist trace compact-assist onions assist-pins assist-path assist-draw compact-trace');
packaged('p7.7', 'sheet sheet-range sheet-onions sheet-hold compact-sheet compact-sheet-range');
packaged('p7.8', 'board board-draw board-color compact-board compact-board-color board-empty');
packaged('p7.9', 'workspace shortcuts workspace-tools workspace-left workspace-drawing shortcut-conflict compact-workspace compact-shortcuts');
packaged('p7.10', 'navigator navigator-rotate navigator-fit navigator-left compact-navigator');
packaged('p8', 'production');
packaged('p8.1', 'layers compact-layers tracks compact-tracks grade layer-search sheet navigator');
packaged('p8.2', 'parents transform compact-transform transform-preview compact-transform-preview transform-layer compact-transform-layer');
packaged('p8.3', 'transform-normal transform-free transform-skew transform-perspective compact-transform-free compact-transform-skew compact-transform-perspective');
for (const [release, sample] of Object.entries({
  '2':'Ready for takeoff', '3':'Night drift', '3.1':'Tidal lights', '3.2':'Duet',
  '3.3':'Clockwork', '3.4':'Stroll', '3.5':'Airtime'
})) {
  current.set('docs/p' + release + '/CelStudio_P' + release + '.png', sample + '.celproj.png');
}
current.set('docs/p4.1/morph.png', 'morph.png');
current.set('docs/pluto/editor.png', 'rulers.png');

const views = new Map();
function view(release, project, names) {
  for (const name of names.split(' ')) {
    views.set('docs/' + release + '/' + name + '.png', [project, name]);
  }
}
view('p3.1', 'P3.1-sample/Tidal lights', 'camera source preview timeline');
view('p3.3', 'P3.3-sample/Clockwork', 'curve loop');
view('p3.4', 'P3.4-sample/Stroll', 'group motion nested groupTimeline');
view('p3.5', 'P3.5-sample/Airtime', 'instance sound assets video reference');
view('p6', 'P6-sample/Kingfisher', 'pastel brush grain dynamics');
view('p6.1', 'P6-sample/Kingfisher', 'lasso rectangle ellipse polygon wand picker');
view('p6.2', 'P6.2-sample/Afterglow', 'blur depth shadow splitfx stroke turbulence');
view('p6.3', 'P6.3-sample/Ink and water', 'blender study wet dual ribbon');
view('p6.3.1', 'P6.3-sample/Ink and water', 'newbrush sketchtip');
view('p6.4', 'P6.4-sample/Shaping ink', 'scatter size opacity flow shape');
view('p6.6', 'P6.6-sample/Foxglove', 'library favorites abr pack');
view('p6.7', 'P6.7-sample/Orbit', 'shape-circle shape-ellipse shape-result shape-line shape-freehand shape-polygon');
view('p6.8', 'P6.8-sample/Moon tide', 'psd-import psd-export psd-merged');
view('p6.9', 'P6.9-sample/Firefly', 'gif mov-alpha image-sequence drawings');
view('p6.10', 'P6.10-sample/Alpine crossing', 'camera-view canvas-size stage');
view('p6.11', 'P6.11-sample/Skyward', 'measure ruler-settings');
view('p7', 'P6.2-sample/Afterglow', 'blur splitfx shadow library-fx perspective-fx stroke turbulence compact-fx');
view('p7.1', 'P6-sample/Kingfisher', 'colors classic compact');
view('p7.1', 'P4.1-sample/Bloom', 'gradient compact-gradient');
view('p7.1', 'P6.11-sample/Skyward', 'fisheye guides grid isometric symmetry one-point three-point compact-guides background');

let generated = 0, skipped = 0, upgraded = 0;
async function run(src) {
  const staged = current.has(src) && path.join(stage, current.get(src));
  const useStage = staged && fs.existsSync(staged);
  const input = useStage ? staged : path.join(root, src);
  const output = path.join(ui, src.replace(/\.[^./]+$/, '.webp'));
  const render = capture && views.has(src);
  if (!fs.existsSync(input) && !render) {
    if (fs.existsSync(output) && !force) { skipped++; return; }
    throw Error('Provide a source screenshot or Pluto capture for ' + src);
  }
  if (!force && fs.existsSync(output) && fs.statSync(output).mtimeMs >= fs.statSync(render ? capture : input).mtimeMs) {
    skipped++;
    return;
  }
  fs.mkdirSync(path.dirname(output), { recursive: true });
  let image = input;
  if (render) {
    const [project, mode] = views.get(src);
    const sample = path.resolve(root, 'dist', project + '.celproj');
    const png = output + '.' + process.pid + '.png';
    try {
      execFileSync(capture, ['--check-project', sample, png, mode], {
        env: { ...process.env, QT_QPA_PLATFORM:'offscreen' }, stdio:'pipe', timeout:20000
      });
      image = fs.readFileSync(png);
    } finally {
      fs.rmSync(png, {force:true});
    }
  }
  const result = await sharp(image).rotate()
    .resize({width:1700, withoutEnlargement:true, kernel:'lanczos3'})
    .webp({quality:94, smartSubsample:true, effort:5}).toBuffer({resolveWithObject:true});
  if (result.info.format !== 'webp' || !result.info.width || result.info.width > 1700) {
    throw Error('Invalid thumbnail for ' + src);
  }
  fs.writeFileSync(output, result.data);
  generated++;
  if (render || useStage) upgraded++;
}
async function main() {
  const todo = Array.from(refs);
  const errors = [];
  async function processQueue() {
    while (todo.length) {
      const ref = todo.shift();
      try { await run(ref); }
      catch (error) { errors.push(ref + ' — ' + error.message); }
    }
  }
  await Promise.all(Array.from({length:4}, processQueue));
  console.log(refs.size, 'screenshots referenced,', generated, 'created,', upgraded, 'upgraded,', skipped, 'unchanged.');
  if (errors.length) throw Error(errors.join('\n'));
}
main().catch(error => {console.error(error.message); process.exitCode = 1;});
