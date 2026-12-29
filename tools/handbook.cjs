#!/usr/bin/env node
// Run with Node 18+ to refresh the public Markdown or pass --check for a read-only check.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
process.chdir(path.resolve(__dirname, '..'));
const {dirname, relative, join} = path.posix;
const site = 'https://complex1.github.io/Pluto-animation-app/';
const index = 'docs/README.md';
const output = new Map();
const routes = new Set([site]);

// The website stores plain JSON arrays in browser globals. Read them without evaluating JS.
function data(name, route) {
  const text = fs.readFileSync('website/data/' + name + '.js', 'utf8');
  const records = JSON.parse(text.split('window.PLUTO_' + name.toUpperCase() + ' = ')[1].trim().replace(/;$/, ''));
  routes.add(site + '#/' + route);
  for (const item of records) {
    assert.match(item.id, /^[a-z0-9-]+$/);
    item.url = site + '#/' + route + '/' + item.id;
    assert(!routes.has(item.url), 'Duplicate route ' + item.url);
    routes.add(item.url);
  }
  return records;
}

const tools = data('docs', 'docs');
const lessons = data('lessons', 'university');
const projects = data('projects', 'projects');
const samples = new Map(projects.map(p => [p.title, p]));
const guides = new Map(tools.map(t => [t.id, t]));
const courses = new Map(lessons.map(l => [l.id, l]));

// Artists can move between a focused how-to and the exercises that use those controls.
const reading = {
  'first-animation': ['getting-started', 'layers', 'timeline'],
  'shape-assist': ['shape-assist', 'brush'],
  'wet-paint': ['wet-mix', 'brush-studio', 'color-studio'],
  'select-and-paint': ['color-picker', 'selection', 'brush-dynamics'],
  'reference-board': ['references', 'navigator', 'color-picker'],
  'perspective-guides': ['guides', 'fisheye', 'rulers'],
  'timing-spacing': ['timing-spacing', 'timeline'],
  'inbetween-assist': ['onion-skin', 'shift-trace', 'inbetween-assist'],
  'exposure-sheet': ['exposure-sheet', 'retiming'],
  'motion-keyframes': ['keyframes', 'easing', 'parenting'],
  'camera-pan': ['canvas', 'camera'],
  'draw-bones': ['bones', 'animate-bones'],
  'bind-artwork': ['bones', 'binding'],
  'inverse-kinematics': ['ik', 'animate-bones'],
  'mesh-deformation': ['mesh', 'keyframes'],
  'reusable-symbols': ['symbols', 'motion-paths'],
  'nested-symbols': ['symbols', 'poses', 'group-playback'],
  'add-audio': ['audio', 'recording'],
  'mix-dialogue': ['audio', 'symbols'],
  'animate-effects': ['effects', 'effect-keys', 'focus-color'],
  'morph-paths': ['paths', 'morph', 'easing'],
  'export-animation': ['export', 'transparent-video', 'gif', 'image-sequences']
};

// GitHub strips punctuation and replaces each space with a hyphen in heading links.
const anchor = title => title.toLowerCase().replace(/[^\p{L}\p{N} _-]/gu, '').replaceAll(' ', '-');
const link = (label, url) => '[' + label + '](' + url + ')';
const local = (from, file) => relative(dirname(from), file);
const ref = (from, item) => link(item.title, (from === item.file ? '' : local(from, item.file)) + '#' + anchor(item.title));
const zip = p => link('Project ZIP', site + p.download);
const screen = (title, image) => image && '!' + link(
  'Pluto editor · ' + title, '../../website/media/ui/' + image.replace(/\.[^./]+$/, '.webp'));
const table = (headers, rows) => [headers, headers.map(() => '---'), ...rows]
  .map(row => '| ' + row.join(' | ') + ' |').join('\n');

function chapters(records, folder) {
  const groups = new Map();
  for (const item of records) {
    const name = item.category;
    const file = 'docs/' + folder + '/' + anchor(name).replace(/-+/g, '-') + '.md';
    if (!groups.has(name)) groups.set(name, {file, name, items: []});
    item.file = file;
    groups.get(name).items.push(item);
  }
  return [...groups.values()];
}
const handbook = chapters(tools, 'handbook');
const university = chapters(lessons, 'university');

function page(file, blocks) {
  assert(!output.has(file), 'Duplicate page ' + file);
  const notice = '<!-- Generated from website/data by node tools/handbook.cjs -->';
  output.set(file, [notice, ...blocks.filter(Boolean)].join('\n\n') + '\n');
}

function contents() {
  const guide = id => ref(index, guides.get(id));
  const lesson = id => ref(index, courses.get(id));
  const byName = [...projects].sort((a,b) => a.title.localeCompare(b.title, 'en'));
  page(index, [
    '# Pluto artist handbook',
    '[Pluto website](' + site + ') · [Set up Pluto](SETUP.md) · [Tool reference](#tool-reference) · [Pluto University](#pluto-university) · [Sample projects](#sample-projects)',
    '**New in Pluto 1.38.1** · [Import a folder of projects](Project-Library.md#bring-in-existing-work) or use ' + guide('transform') + ' with onion skin to line up poses.',
    '## Start here',
    '- **[Set up your library](Project-Library.md).** In **Home → Settings**, choose one storage folder. See ' + guide('projects') + ' to organize shots inside Pluto and move a library to another drive.\n' +
    '- **Use a drawing tablet.** [Drawing with a pen](P10.7-P10.11.md) covers compact sliders, selection shortcuts and animation controls.\n' +
    '- **Try the Shapes tool.** Press Shift+S and draw a three-point arc with the ' + guide('shapes') + ' guide and its editable Sunset study.',
    '- **Draw your first shot.** Make two poses in ' + guide('getting-started') + ', then add a flash of light to a moving scene in ' + lesson('first-animation') + '.\n' +
    '- **Plan a flight.** ' + lesson('timing-spacing') + ', then ' + lesson('inbetween-assist') + '. Use the ' + guide('exposure-sheet') + ' to adjust the holds.\n' +
    '- **Build a character.** ' + lesson('draw-bones') + ', then ' + lesson('bind-artwork') + '. Try ' + lesson('inverse-kinematics') + ' to keep a foot planted.\n' +
    '- **Finish a scene.** ' + lesson('add-audio') + ', check the ' + guide('camera') + ' guide and choose a format in ' + guide('export') + '.',
    '## Tool reference',
    'Browse ' + tools.length + ' guides or ' + link('search online', site + '#/docs') + '. Shortcuts use the default layout. On macOS, ⌘ means Command and ⌥ means Option. On Windows and Linux, use Ctrl and Alt. Some older screenshots show Pluto’s former name, Cel Studio.',
    table(['Chapter', 'Guides'], handbook.map(c => [link(c.name, local(index, c.file)), c.items.map(t => ref(index, t)).join(' · ')])),
    '## Pluto University',
    'Follow ' + lessons.length + ' hands-on lessons here or ' + link('track your progress online', site + '#/university') + '. Extract each ZIP, then use **Home → Projects → Import copy…** to select the whole `.celproj` folder and choose a destination for your practice copy.',
    ...university.flatMap(c => [
      '### ' + c.name,
      table(['Lesson', 'Level', 'Time', 'Practice ZIP'], c.items.map(l =>
        [ref(index, l), l.level, l.minutes + ' min', link(l.project, site + samples.get(l.project).download)]))
    ]),
    '## Sample projects',
    'Select a title to preview the artwork in the ' + link('online gallery', site + '#/projects') + '. The ZIP column links to the ' + projects.length + ' editable archives in this repository. On GitHub, choose **Download raw file** on the archive page.',
    table(['Preview', 'What to try', 'ZIP'], byName.map(p =>
      [link(p.title, p.url), p.description, link((p.bytes / 1e6).toFixed(1) + ' MB', '../website/' + p.download)])),
    '[Back to the top](#pluto-artist-handbook) · [Setup and troubleshooting](SETUP.md#troubleshooting)'
  ]);
}

function article(item, lesson) {
  const {title, file, summary, shortcut, image, tip, id} = item;
  const blocks = ['## ' + title, summary];
  if (lesson) {
    const p = samples.get(item.project);
    blocks.push('**' + item.level + '** · ' + item.minutes + ' min · ' + link('Follow online', item.url),
      'Practice with ' + link(p.title, p.url) + ' · ' + zip(p) + ' · ' + link('Repository copy', '../../website/' + p.download));
  } else {
    blocks.push((shortcut ? 'Shortcut `' + shortcut + '` · ' : '') + link('Read online', item.url));
  }
  if (id === 'recording' || id === 'add-audio') {
    blocks.push('> Recording in Pluto is available on macOS. On Windows and Linux, record separately and choose **Sound → Import sound**. See [media setup](../SETUP.md#media-support).');
  }
  blocks.push(screen(title, image));
  if (item.practice) {
    assert.match(item.practice, /^downloads\/[A-Za-z0-9_-]+\.zip$/);
    blocks.push(link('Sunset practice ZIP', '../../website/' + item.practice) +
      ' · Unzip the project, choose **Home → Projects → Import copy…** and select `Sunset.celproj`. Open Paths to edit the shapes.');
  }
  if (lesson) {
    item.steps.forEach((s,i) => blocks.push('### ' + (i + 1) + '. ' + s.title, s.body,
      s.image !== image && screen(s.title, s.image)));
  } else {
    for (const s of item.sections) {
      blocks.push('### ' + s.heading, s.body, s.steps.map((step,i) => (i + 1) + '. ' + step).join('\n'));
    }
  }
  blocks.push(tip && '> [!TIP]\n> ' + tip);
  const related = lesson ? reading[id].map(key => guides.get(key)) : lessons.filter(l => reading[l.id].includes(id));
  if (related.length) blocks.push((lesson ? '**Tool guides**' : '**Practice**') + ' · ' + related.map(x => ref(file, x)).join(' · '));
  blocks.push('[Back to chapter contents](#in-this-chapter)');
  return blocks;
}

function chapter({name, file, items}, lesson) {
  page(file, [
    '# ' + name + (lesson ? ' lessons' : ''),
    '[Artist handbook](../README.md) · [Tool reference](../README.md#tool-reference) · [Pluto University](../README.md#pluto-university) · [Setup](../SETUP.md)',
    '## In this chapter',
    items.map(x => '- ' + ref(file,x) + (lesson ? ' · ' + x.level + ' · ' + x.minutes + ' min' : '')).join('\n'),
    lesson && 'Extract your practice ZIP. In Pluto, use **Home → Projects → Import copy…** to select the whole `.celproj` folder. Choose a name and destination for your practice copy.',
    ...items.flatMap(x => article(x, lesson))
  ]);
}

function checkLinks() {
  const targets = new Map();
  const manuals = ['docs/SETUP.md', 'docs/P10.7-P10.11.md', 'docs/Project-Library.md'];
  for (const [file, text] of [...output, ...manuals.map(path => [path, fs.readFileSync(path, 'utf8')])]) {
    const headings = [...text.matchAll(/^#{1,6} (.+)$/gm)].map(m => anchor(m[1]));
    targets.set(file, new Set(headings));
  }
  let count = 0;
  for (const [file, text] of output) {
    for (const [,url] of text.matchAll(/\]\(([^)]+)\)/g)) {
      count++;
      if (routes.has(url)) continue;
      const [href, fragment] = url.split('#');
      const dest = href ? join(dirname(file), href) : file;
      if (fragment) assert(targets.get(dest)?.has(fragment), file + ' has a broken anchor ' + url);
      if (targets.has(dest)) continue;
      assert.match(dest, /^website\/(media\/ui\/docs\/.+\.webp|media\/projects\/.+\.zip|downloads\/[A-Za-z0-9_-]+\.zip)$/);
      assert(fs.statSync(dest).isFile(), file + ' has a broken asset ' + url);
    }
  }
  return count;
}

const check = process.argv[2] === '--check';
assert(process.argv.length === (check ? 3 : 2), 'Usage: node tools/handbook.cjs [--check]');
for (const p of projects) {
  assert.match(p.download, /^media\/projects\/[a-z0-9-]+\.zip$/);
  assert.equal(fs.statSync('website/' + p.download).size, p.bytes, p.download);
  routes.add(site + p.download);
}
contents();
handbook.forEach(c => chapter(c, false));
university.forEach(c => chapter(c, true));
const links = checkLinks();
for (const [file, text] of output) {
  if (check) {
    assert(fs.readFileSync(file, 'utf8') === text, 'Refresh ' + file + ' with node tools/handbook.cjs');
  } else {
    fs.mkdirSync(dirname(file), {recursive: true});
    fs.writeFileSync(file, text);
  }
}
console.log((check ? 'Verified ' : 'Wrote ') + output.size + ' pages, ' + tools.length + ' guides, ' +
  lessons.length + ' lessons, ' + projects.length + ' projects and ' + links + ' links.');
