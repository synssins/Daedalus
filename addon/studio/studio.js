'use strict';
// Daedalus Workshop: devices, panels, themes, and (in editor.js) the grid editor. No framework.
// Words used on screen: a Panel is a finished set of dashboards; a Dashboard is one screen of buttons; a Device is
// a tablet running a panel; a Theme is a set of backgrounds and tile designs that panels can follow.
// Everything placed on a dashboard is a Tile; a Button is one kind of tile (others: Camera, Clock, ...).
// In the code and on disk a panel is still a "design" and a dashboard a "page".

// ---------- small helpers ----------
const ICON = Object.assign({}, window.HP_ICONS, {
  plus: 'M19,13H13V19H11V13H5V11H11V5H13V11H19V13Z',
  trash: 'M19,4H15.5L14.5,3H9.5L8.5,4H5V6H19M6,19A2,2 0 0,0 8,21H16A2,2 0 0,0 18,19V7H6V19Z',
  copy: 'M19,21H8V7H19M19,5H8A2,2 0 0,0 6,7V21A2,2 0 0,0 8,23H19A2,2 0 0,0 21,21V7A2,2 0 0,0 19,5M16,1H4A2,2 0 0,0 2,3V17H4V3H16V1Z',
  undo: 'M12.5,8C9.85,8 7.45,9 5.6,10.6L2,7V16H11L7.38,12.38C8.77,11.22 10.54,10.5 12.5,10.5C16.04,10.5 19.05,12.81 20.1,16L22.47,15.22C21.08,11.03 17.15,8 12.5,8Z',
  redo: 'M18.4,10.6C16.55,9 14.15,8 11.5,8C6.85,8 2.92,11.03 1.54,15.22L3.9,16C4.95,12.81 7.95,10.5 11.5,10.5C13.45,10.5 15.23,11.22 16.62,12.38L13,16H22V7L18.4,10.6Z',
  tablet: 'M19,18H5V6H19M21,4H3C1.89,4 1,4.89 1,6V18A2,2 0 0,0 3,20H21A2,2 0 0,0 23,18V6C23,4.89 22.1,4 21,4Z',
  sheet: 'M13,3V9H21V3M13,21H21V11H13M3,21H11V15H3M3,13H11V3H3V13Z',
  pencil: 'M20.71,7.04C21.1,6.65 21.1,6 20.71,5.63L18.37,3.29C18,2.9 17.35,2.9 16.96,3.29L15.12,5.12L18.87,8.87M3,17.25V21H6.75L17.81,9.93L14.06,6.18L3,17.25Z',
  palette: 'M17.5,12A1.5,1.5 0 0,1 16,10.5A1.5,1.5 0 0,1 17.5,9A1.5,1.5 0 0,1 19,10.5A1.5,1.5 0 0,1 17.5,12M14.5,8A1.5,1.5 0 0,1 13,6.5A1.5,1.5 0 0,1 14.5,5A1.5,1.5 0 0,1 16,6.5A1.5,1.5 0 0,1 14.5,8M9.5,8A1.5,1.5 0 0,1 8,6.5A1.5,1.5 0 0,1 9.5,5A1.5,1.5 0 0,1 11,6.5A1.5,1.5 0 0,1 9.5,8M6.5,12A1.5,1.5 0 0,1 5,10.5A1.5,1.5 0 0,1 6.5,9A1.5,1.5 0 0,1 8,10.5A1.5,1.5 0 0,1 6.5,12M12,3A9,9 0 0,0 3,12A9,9 0 0,0 12,21A1.5,1.5 0 0,0 13.5,19.5C13.5,19.11 13.35,18.76 13.11,18.5C12.88,18.23 12.73,17.88 12.73,17.5A1.5,1.5 0 0,1 14.23,16H16A5,5 0 0,0 21,11C21,6.58 16.97,3 12,3Z',
  cog: 'M12,15.5A3.5,3.5 0 0,1 8.5,12A3.5,3.5 0 0,1 12,8.5A3.5,3.5 0 0,1 15.5,12A3.5,3.5 0 0,1 12,15.5M19.43,12.97C19.47,12.65 19.5,12.33 19.5,12C19.5,11.67 19.47,11.34 19.43,11L21.54,9.37C21.73,9.22 21.78,8.95 21.66,8.73L19.66,5.27C19.54,5.05 19.27,4.96 19.05,5.05L16.56,6.05C16.04,5.66 15.5,5.32 14.87,5.07L14.5,2.42C14.46,2.18 14.25,2 14,2H10C9.75,2 9.54,2.18 9.5,2.42L9.13,5.07C8.5,5.32 7.96,5.66 7.44,6.05L4.95,5.05C4.73,4.96 4.46,5.05 4.34,5.27L2.34,8.73C2.21,8.95 2.27,9.22 2.46,9.37L4.57,11C4.53,11.34 4.5,11.67 4.5,12C4.5,12.33 4.53,12.65 4.57,12.97L2.46,14.63C2.27,14.78 2.21,15.05 2.34,15.27L4.34,18.73C4.46,18.95 4.73,19.03 4.95,18.95L7.44,17.94C7.96,18.34 8.5,18.68 9.13,18.93L9.5,21.58C9.54,21.82 9.75,22 10,22H14C14.25,22 14.46,21.82 14.5,21.58L14.87,18.93C15.5,18.67 16.04,18.34 16.56,17.94L19.05,18.95C19.27,19.03 19.54,18.95 19.66,18.73L21.66,15.27C21.78,15.05 21.73,14.78 21.54,14.63L19.43,12.97Z',
  upload: 'M9,16V10H5L12,3L19,10H15V16H9M5,20V18H19V20H5Z',
  download: 'M5,20H19V18H5M19,9H15V3H9V9H5L12,16L19,9Z',
  clock: 'M12,20A8,8 0 0,0 20,12A8,8 0 0,0 12,4A8,8 0 0,0 4,12A8,8 0 0,0 12,20M12,2A10,10 0 0,1 22,12A10,10 0 0,1 12,22C6.47,22 2,17.5 2,12A10,10 0 0,1 12,2M12.5,7V12.25L17,14.92L16.25,16.15L11,13V7H12.5Z',
  image: 'M8.5,13.5L11,16.5L14.5,12L19,18H5M21,19V5C21,3.89 20.1,3 19,3H5A2,2 0 0,0 3,5V19A2,2 0 0,0 5,21H19A2,2 0 0,0 21,19Z',
  text: 'M18.5,4L19.66,8.35L18.7,8.61C18.25,7.74 17.79,6.87 17.26,6.43C16.73,6 16.11,6 15.5,6H13V16.5C13,17 13,17.5 13.33,17.75C13.67,18 14.33,18 15,18V19H9V18C9.67,18 10.33,18 10.67,17.75C11,17.5 11,17 11,16.5V6H8.5C7.89,6 7.27,6 6.74,6.43C6.21,6.87 5.75,7.74 5.3,8.61L4.34,8.35L5.5,4H18.5Z',
  'chevron-right': 'M8.59,16.58L13.17,12L8.59,7.41L10,6L16,12L10,18L8.59,16.58Z',
  'chevron-down': 'M7.41,8.58L12,13.17L16.59,8.58L18,10L12,16L6,10L7.41,8.58Z',
  check: 'M21,7L9,19L3.5,13.5L4.91,12.09L9,16.17L19.59,5.59L21,7Z',
  close: 'M19,6.41L17.59,5L12,10.59L6.41,5L5,6.41L10.59,12L5,17.59L6.41,19L12,13.41L17.59,19L19,17.59L13.41,12L19,6.41Z',
  drag: 'M9,3H11V5H9V3M13,3H15V5H13V3M9,7H11V9H9V7M13,7H15V9H13V7M9,11H11V13H9V11M13,11H15V13H13V11M9,15H11V17H9V15M13,15H15V17H13V15M9,19H11V21H9V19M13,19H15V21H13V19Z',
});
const icon = n => `<svg class="i" viewBox="0 0 24 24" aria-hidden="true"><path d="${ICON[n] || ''}"/></svg>`;
const $ = s => document.querySelector(s);
const esc = s => String(s == null ? '' : s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));
const uid = () => Math.random().toString(16).slice(2, 10);
const clone = o => JSON.parse(JSON.stringify(o));
/** h('div', {class: 'x', onclick: fn}, child, 'text') */
function h(tag, attrs, ...kids) {
  const el = document.createElement(tag);
  for (const k in attrs || {}) {
    const v = attrs[k];
    if (v == null || v === false) continue;
    if (k === 'html') el.innerHTML = v; else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else if (k in el && k !== 'list') el[k] = v; else el.setAttribute(k, v);
  }
  for (const c of kids.flat()) if (c != null && c !== false) el.append(c.nodeType ? c : document.createTextNode(c));
  return el;
}
const btn = (label, ic, onclick, cls) => h('button', {class: 'btn ' + (cls || ''), onclick, html: (ic ? icon(ic) : '') + (label ? `<span>${esc(label)}</span>` : ''), type: 'button'});
function toast(text, bad) { const t = $('#toast'); t.textContent = text; t.className = 'show' + (bad ? ' bad' : ''); clearTimeout(toast.t); toast.t = setTimeout(() => { t.className = ''; }, 2800); }
const api = (path, opt) => fetch('admin/api/' + path, opt).then(async r => { if (!r.ok) throw new Error((await r.text()) || r.statusText); return r.json(); });
const send = (method, path, body) => api(path, {method, headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body || {})});
const fail = e => toast(e.message, true);
const saveFile = (name, text, type) => { const a = h('a', {href: URL.createObjectURL(new Blob([text], {type: type || 'application/json'})), download: name}); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); };
const pickFile = (accept, fn) => { const i = h('input', {type: 'file', accept, onchange: () => { if (i.files[0]) fn(i.files[0]); }}); i.click(); };
const row = (label, ...ctl) => h('div', {class: 'f'}, h('label', null, label), h('div', {class: 'w'}, ...ctl));
const rgba = s => { const m = /rgba?\(([\d.\s]+),([\d.\s]+),([\d.\s]+)(?:,([\d.\s]+))?\)/.exec(s || ''); const x = v => (+v).toString(16).padStart(2, '0');
  return m ? {hex: '#' + x(m[1]) + x(m[2]) + x(m[3]), a: m[4] == null ? 1 : +m[4]} : /^#[0-9a-f]{6}$/i.test(s || '') ? {hex: s, a: 1} : null; };
const toRgba = (hex, a) => `rgba(${parseInt(hex.slice(1, 3), 16)},${parseInt(hex.slice(3, 5), 16)},${parseInt(hex.slice(5, 7), 16)},${a})`;

/** Right-click menu. items: [label, fn] | [label, [sub items]] | null for a divider. */
function menu(ev, items) {
  ev.preventDefault();
  closeMenu();
  const build = list => h('div', {class: 'menu', role: 'menu'}, ...list.map(it => !it ? h('hr') : Array.isArray(it[1])
    ? h('div', {class: 'has', role: 'menuitem', tabIndex: 0, html: `<span>${esc(it[0])}</span>` + icon('chevron-right')}, build(it[1]))
    : h('button', {type: 'button', role: 'menuitem', class: it[2] || '', onclick: () => { closeMenu(); it[1](); }}, it[0])));
  const m = build(items); m.id = 'menu';
  document.body.append(m);
  const r = m.getBoundingClientRect();
  m.style.left = Math.min(ev.clientX, innerWidth - r.width - 6) + 'px'; m.style.top = Math.min(ev.clientY, innerHeight - r.height - 6) + 'px';
  if (ev.clientX > innerWidth - r.width - 190) m.classList.add('flip');  // submenus open leftwards near the right edge
}
function closeMenu() { const m = $('#menu'); if (m) m.remove(); }
window.addEventListener('pointerdown', e => { if (!e.target.closest('#menu')) closeMenu(); });
window.addEventListener('keydown', e => { if (e.key === 'Escape') closeMenu(); });
window.addEventListener('blur', closeMenu);

// ---------- Home Assistant's look ----------
// The Studio has no look of its own: inside Home Assistant it reads the active theme's variables from the page
// around it (same origin through ingress) and uses those, and follows when the theme or dark mode changes.
const HA_VARS = ['primary-background-color', 'secondary-background-color', 'card-background-color', 'sidebar-background-color', 'sidebar-text-color',
  'sidebar-icon-color', 'sidebar-selected-text-color', 'sidebar-selected-icon-color', 'divider-color', 'primary-text-color', 'secondary-text-color',
  'disabled-text-color', 'primary-color', 'text-primary-color', 'accent-color', 'success-color', 'warning-color', 'error-color', 'ha-card-border-radius',
  'ha-card-border-color', 'ha-card-border-width', 'ha-card-box-shadow', 'ha-font-family-body', 'paper-font-body1_-_font-family', 'input-fill-color',
  'input-ink-color', 'input-idle-line-color', 'app-header-background-color', 'app-header-text-color', 'mdc-theme-primary', 'ha-border-radius-pill'];
function haTheme() {
  let host = null;
  try { if (window.parent !== window) host = window.parent.document; } catch (e) {}  // not inside Home Assistant
  if (!host) return;
  const read = () => {
    const from = getComputedStyle(host.documentElement), body = getComputedStyle(host.body), to = document.documentElement.style;
    for (const k of HA_VARS) { const v = from.getPropertyValue('--' + k).trim() || body.getPropertyValue('--' + k).trim(); if (v) to.setProperty('--' + k, v); else to.removeProperty('--' + k); }
    const bg = getComputedStyle(document.body).backgroundColor.match(/[\d.]+/g) || [255, 255, 255];
    to.colorScheme = (0.299 * bg[0] + 0.587 * bg[1] + 0.114 * bg[2]) < 128 ? 'dark' : 'light';
  };
  read();
  new MutationObserver(read).observe(host.documentElement, {attributes: true, attributeFilter: ['style', 'class']});
  matchMedia('(prefers-color-scheme: dark)').addEventListener('change', read);
  setInterval(read, 5000);  // themes applied by other means than the root style attribute
}

// ---------- state and navigation ----------
const A = {state: {tablets: [], designs: [], assets: [], library: {themes: []}}, view: 'gallery', ed: null, th: null, ents: [], devs: [], areas: [],
  open: {panels: true, themes: true}, panel: null, screen: null};
const themes = () => A.state.library.themes || [];
const themeBy = id => themes().find(t => t.id === id) || null;
const usedBy = id => A.state.tablets.filter(t => (t.panels || []).includes(id)).map(t => t.name);
const setPanels = (t, ids) => send('PATCH', 'tablets/' + t.id, {panels: ids}).then(setState, fail);
const VIEWS = {gallery: viewGallery, devices: viewDevices, events: viewEvents, panel: viewPanel, backgrounds: viewTheme, buttons: viewTheme, settings: viewSettings};
function redraw() { rail(); if (A.view !== 'editor' && VIEWS[A.view]) VIEWS[A.view](); }
const setState = s => { A.state = s; redraw(); };
function unsaved() {
  if (A.ed && A.ed.dirty && !confirm('Leave without saving? Changes to "' + A.ed.name + '" will be lost.')) return true;
  if (A.th && A.th.dirty && !confirm('Leave without saving? Changes to the theme "' + A.th.draft.name + '" will be lost.')) return true;
  return false;
}
function go(view, arg) {
  if (unsaved()) return;
  A.ed = null;
  if (view !== 'backgrounds' && view !== 'buttons') A.th = null;
  A.view = view;
  if (view === 'panel') A.panel = arg;
  if (view === 'events') { A.evDev = arg; A.evKinds = null; }
  history.replaceState(null, '', '#' + (view === 'panel' ? 'panel=' + arg : view === 'gallery' ? 'editor' : view));
  redraw();
}

function rail() {
  const pending = A.state.tablets.some(t => t.status === 'pending');
  const item = (label, ic, cur, onclick, extra, cls) => h('button', {type: 'button', title: label, class: cls || '', 'aria-current': cur ? 'page' : null, onclick, html: (ic ? icon(ic) : '') + `<span>${esc(label)}</span>` + (extra || '')});
  const group = (key, label, ic, kids) => [
    h('button', {type: 'button', title: label, 'aria-expanded': A.open[key], onclick: () => { A.open[key] = !A.open[key]; rail(); }, html: icon(ic) + `<span>${esc(label)}</span>` + `<span class="tw">${icon(A.open[key] ? 'chevron-down' : 'chevron-right')}</span>`}),
    ...(A.open[key] ? kids : [])];
  $('#rail').replaceChildren(
    item('Editor', 'pencil', A.view === 'gallery' || A.view === 'editor', () => go('gallery')),
    item('Devices', 'tablet', A.view === 'devices', () => go('devices'), pending ? '<span class="dot" title="A device is waiting for approval"></span>' : ''),
    ...group('panels', 'Panels', 'sheet', A.state.designs.length
      ? A.state.designs.map(d => item(d.name, null, A.view === 'panel' && A.panel === d.id, () => go('panel', d.id), '', 'sub'))
      : [h('div', {class: 'none'}, 'None yet')]),
    ...group('themes', 'Themes', 'palette', [
      item('Backgrounds', null, A.view === 'backgrounds', () => go('backgrounds'), '', 'sub'),
      item('Tiles', null, A.view === 'buttons', () => go('buttons'), '', 'sub')]),
    h('span', {class: 'sp'}),
    item('Settings', 'cog', A.view === 'settings', () => go('settings')));
}

/** A live, scaled-down copy of a panel as the tablet draws it. */
function thumb(designId, w, hh, width, live) {
  const s = width / w;
  return h('div', {class: 'thumb' + (live ? ' live' : ''), style: `width:${width}px;height:${Math.round(hh * s)}px`},
    h('iframe', {title: 'Panel preview', loading: designId ? 'lazy' : null, width: w, height: hh, style: `transform:scale(${s})`, tabIndex: live ? 0 : -1,
      src: 'renderer/engine.html?preview=1&key=studio-preview&design=' + encodeURIComponent(designId || '')}));
}
const BLANK = () => ({format: 1, grid: {cols: 64, rows: 48}, start: 'home', rooms: {},
  theme: {background: {image: 'assets/dusk.svg', color: '#141a5c', dim: 0.04}, tile: {fill: 'rgba(255,255,255,.15)', radius: 22, gap: 5, glass: true}},
  pages: [{id: 'home', name: 'Home', tiles: []}]});
const newPanel = () => send('POST', 'designs', {name: 'New panel', design: BLANK()}).then(rec => openDesign(rec.id), fail);
const importPanel = () => pickFile('.json,application/json', async f => {
  try { const d = JSON.parse(await f.text()); const rec = await send('POST', 'designs', {name: f.name.replace(/\.json$/i, ''), design: d.design || d}); openDesign(rec.id); }
  catch (err) { toast('That file is not a Daedalus panel: ' + err.message, true); }
});
const exportPanel = id => api('designs/' + id).then(rec => saveFile(rec.name + '.json', JSON.stringify(rec.design, null, 1)), fail);
const deletePanel = d => { const on = usedBy(d.id); if (confirm('Delete "' + d.name + '"?' + (on.length ? ' ' + on.join(', ') + ' will show no panel.' : ''))) api('designs/' + d.id, {method: 'DELETE'}).then(s => { if (A.view === 'panel' && A.panel === d.id) { A.state = s; go('gallery'); } else setState(s); }, fail); };
const panelMenu = (ev, d) => menu(ev, [['Edit', () => openDesign(d.id)], ['Open', () => go('panel', d.id)], null,
  ['Duplicate', () => send('POST', 'designs/' + d.id + '/duplicate').then(setState, fail)], ['Export', () => exportPanel(d.id)], null, ['Delete', () => deletePanel(d), 'stop']]);

// ---------- Editor: choose a panel ----------
function viewGallery() {
  const cards = A.state.designs.map(d => {
    const on = usedBy(d.id);
    return h('div', {class: 'card pick', tabIndex: 0, role: 'button', 'aria-label': 'Edit ' + d.name, onclick: () => openDesign(d.id), oncontextmenu: ev => panelMenu(ev, d),
      onkeydown: ev => { if (ev.key === 'Enter') openDesign(d.id); }},
      thumb(d.id, 1024, 768, 300),
      h('div', {class: 'cap'}, h('b', null, d.name), h('span', null, on.length ? on.join(', ') : 'Unassigned')));
  });
  $('#main').replaceChildren(
    h('div', {class: 'head'}, h('h1', null, 'Editor'), h('span', {class: 'sp'}), btn('Import', 'upload', importPanel), btn('New panel', 'plus', newPanel, 'go')),
    h('div', {class: 'body'}, cards.length ? h('div', {class: 'cards'}, ...cards)
      : h('div', {class: 'empty', html: '<b>No panels</b>'})));
}

// ---------- Devices ----------
function viewDevices() {
  const ts = [...A.state.tablets].sort((a, b) => (a.status === 'approved') - (b.status === 'approved') || a.name.localeCompare(b.name));
  const rows = ts.map(t => {
    const pending = t.status === 'pending';
    // The device's panels in swipe order. One is the default, where the device starts. Drag a row to reorder
    // (or Alt+Up / Alt+Down on a focused row).
    const mine = (t.panels || []).map(id => A.state.designs.find(d => d.id === id)).filter(Boolean), ids = mine.map(d => d.id);
    const rest = A.state.designs.filter(d => !ids.includes(d.id));
    const move = (from, to) => { if (to < 0 || to >= ids.length || to === from) return; const next = [...ids]; next.splice(to, 0, next.splice(from, 1)[0]); setPanels(t, next); };
    const panel = h('div', {class: 'plist'},
      ...mine.map((d, k) => h('div', {class: 'pl', draggable: true, tabIndex: 0, 'data-k': k,
        ondragstart: ev => { ev.dataTransfer.setData('text/plain', t.id + ':' + k); ev.dataTransfer.effectAllowed = 'move'; },
        ondragover: ev => { ev.preventDefault(); ev.currentTarget.classList.add('over'); },
        ondragleave: ev => ev.currentTarget.classList.remove('over'),
        ondrop: ev => { ev.preventDefault(); ev.currentTarget.classList.remove('over'); const [tid, from] = ev.dataTransfer.getData('text/plain').split(':'); if (tid === t.id) move(+from, k); },
        onkeydown: ev => { if (ev.altKey && (ev.key === 'ArrowUp' || ev.key === 'ArrowDown')) { ev.preventDefault(); move(k, k + (ev.key === 'ArrowUp' ? -1 : 1)); } }},
        h('input', {type: 'radio', name: 'def-' + t.id, checked: d.id === t.design, title: 'Default', 'aria-label': 'Default panel: ' + d.name, onchange: () => send('PATCH', 'tablets/' + t.id, {default: d.id}).then(setState, fail)}),
        h('span', {class: 'nm'}, d.name),
        h('span', {class: 'grip', title: 'Drag to reorder', html: icon('drag')}),
        h('button', {type: 'button', class: 'btn icon mini', title: 'Remove', 'aria-label': 'Remove ' + d.name, html: icon('close'), onclick: () => setPanels(t, ids.filter(x => x !== d.id))}))),
      pending || !rest.length ? null : h('select', {'aria-label': 'Add a panel to ' + t.name, onchange: e => { if (e.target.value) setPanels(t, [...ids, e.target.value]); }},
        h('option', {value: ''}, mine.length ? 'Add panel' : 'Choose panel'), ...rest.map(d => h('option', {value: d.id}, d.name))),
      mine.length > 1 ? h('label', {class: 'opt'}, h('input', {type: 'checkbox', checked: !!t.bar, onchange: e => send('PATCH', 'tablets/' + t.id, {bar: e.target.checked}).then(setState, fail)}), 'Panel bar') : null);
    return h('tr', null,
      h('td', null, h('input', {type: 'text', value: t.name, 'aria-label': 'Device name', onchange: e => send('PATCH', 'tablets/' + t.id, {name: e.target.value.trim() || t.name}).then(setState, fail)})),
      h('td', null, t.model || 'Unknown', h('div', {class: 'sub'}, t.width ? `${t.width} × ${t.height}, ${t.orientation}` : 'Size not reported')),
      h('td', null, h('span', {class: 'chip ' + (pending ? 'wait' : t.online ? 'live' : '')}, pending ? 'Waiting for approval' : t.online ? 'Connected' : 'Not connected')),
      h('td', null, panel),
      h('td', null, t.design ? h('button', {type: 'button', class: 'bare', title: 'Open this panel', onclick: () => go('panel', t.design)}, thumb(t.design, t.width || 1024, t.height || 768, 132)) : h('span', {class: 'sub'}, 'No panel')),
      h('td', {class: 'act'},
        pending ? btn('Approve', null, () => send('POST', 'tablets/' + t.id + '/approve').then(setState, fail), 'go') : btn('Events', null, () => go('events', t.id)),
        btn('Remove', 'trash', () => { if (confirm('Remove "' + t.name + '"? It will have to be approved again.')) api('tablets/' + t.id, {method: 'DELETE'}).then(setState, fail); }, 'stop')));
  });
  $('#main').replaceChildren(
    h('div', {class: 'head'}, h('h1', null, 'Devices')),
    h('div', {class: 'body'}, ts.length
      ? h('div', {class: 'card fit'}, h('table', null, h('thead', null, h('tr', null, ...['Name', 'Model', 'Status', 'Panels', 'Preview', ''].map(x => h('th', null, x)))), h('tbody', null, ...rows)))
      : h('div', {class: 'empty', html: '<b>No devices</b>Open the Daedalus Panel app on a tablet on this network.'})));
}

// ---------- Events: set off an overlay's events on one device ----------
function viewEvents() {
  const t = A.state.tablets.find(x => x.id === A.evDev), kinds = (window.HP && HP.fx && HP.fx.kinds) || {};
  if (!t) return go('devices');
  // the overlays on the device's panels (each panel's own, and its overlay list); until they are read, none
  if (!A.evKinds) {
    A.evKinds = [];
    Promise.all((t.panels || []).map(id => api('designs/' + id).catch(() => null))).then(recs => {
      const lists = (A.state.library && A.state.library.playlists) || [], seen = [];
      for (const r of recs) { const d = r && (r.design || r); if (!d) continue; const pl = lists.find(p => p.id === d.fxList);
        for (const c of [...(d.fx || []), ...((pl && (pl.fx || pl.items)) || [])]) if (c && c.kind && !seen.includes(c.kind)) seen.push(c.kind); }
      A.evKinds = seen.filter(k => kinds[k] && kinds[k].events); if (A.view === 'events') viewEvents();
    });
  }
  const fire = (kind, id) => send('POST', 'tablets/' + t.id + '/fx', {kind, event: id}).then(r => { if (!r.sent) toast('Not connected'); }, fail);
  $('#main').replaceChildren(
    h('div', {class: 'head'}, h('h1', null, 'Events: ' + t.name), btn('Devices', null, () => go('devices'))),
    h('div', {class: 'body'}, A.evKinds.length
      ? h('div', null, ...A.evKinds.map(k => h('div', {class: 'card'}, h('h2', null, kinds[k].label || k),
          h('div', {style: 'display:flex;flex-wrap:wrap;gap:8px'}, ...Object.keys(kinds[k].events).map(id => btn(kinds[k].events[id].label, null, () => fire(k, id)))))))
      : h('div', {class: 'empty', html: '<b>No events</b>'})));
}

// ---------- Panels: one finished panel, live, at any device's size ----------
const SCREENS = [[1024, 768, 'iPad landscape'], [768, 1024, 'iPad portrait'], [1280, 800, 'Tablet 1280 × 800'], [800, 480, 'Small panel 800 × 480']];
function screens() {
  const out = SCREENS.map(s => ({w: s[0], h: s[1], name: s[2]}));
  [...A.state.tablets].reverse().forEach(t => { if (t.width) out.unshift({w: t.width, h: t.height, name: t.name, device: true}); });
  return out;
}
const screenPick = (cur, set) => h('select', {'aria-label': 'Device', title: 'Device to fit', onchange: ev => { const [w, hh] = ev.target.value.split('x').map(Number); set({w, h: hh}); }},
  ...screens().map((s, i, all) => h('option', {value: s.w + 'x' + s.h, selected: s.w === cur.w && s.h === cur.h || !all.some(x => x.w === cur.w && x.h === cur.h) && s.w === cur.h && s.h === cur.w},   // a turned sheet still names its device
`${s.name} (${s.w} × ${s.h})`)));
function viewPanel() {
  const d = A.state.designs.find(x => x.id === A.panel);
  if (!d) return go('gallery');
  const t0 = A.state.tablets.find(x => x.design === d.id && x.width), sc = A.screen || (t0 ? {w: t0.width, h: t0.height} : {w: 1024, h: 768});
  const assign = h('div', {class: 'checks'}, ...A.state.tablets.filter(t => t.status === 'approved').map(t => h('label', null,
    h('input', {type: 'checkbox', checked: (t.panels || []).includes(d.id), onchange: e => setPanels(t, e.target.checked ? [...(t.panels || []), d.id] : t.panels.filter(x => x !== d.id))}), t.name)));
  const stage = h('div', {class: 'livewrap'});
  $('#main').replaceChildren(
    h('div', {class: 'head'},
      h('input', {type: 'text', class: 'title', value: d.name, 'aria-label': 'Panel name', onchange: async e => { try { const rec = await api('designs/' + d.id); await send('PUT', 'designs/' + d.id, {name: e.target.value.trim() || d.name, design: rec.design}); setState(await api('state')); } catch (err) { fail(err); } }}),
      h('span', {class: 'sp'}), screenPick(sc, s => { A.screen = s; viewPanel(); }),
      btn('Screenshot', null, () => snap(stage.querySelector('iframe'), fileName(d.name))),
      btn('Edit', 'pencil', () => openDesign(d.id), 'go'), btn('', 'chevron-down', ev => { ev.stopPropagation(); const r = ev.currentTarget.getBoundingClientRect(); panelMenu({preventDefault() {}, clientX: r.left, clientY: r.bottom + 4}, d); }, 'icon more')),
    h('div', {class: 'body panelview'},
      h('div', {class: 'side'}, h('h2', null, 'Devices'), assign.children.length ? assign : h('p', {class: 'note'}, 'No approved devices yet.')),
      stage));
  $('.more').title = 'More'; $('.more').setAttribute('aria-label', 'More');
  const fitLive = () => { const k = Math.min((stage.clientWidth - 8) / sc.w, (stage.clientHeight - 8) / sc.h, 1); stage.replaceChildren(thumb(d.id, sc.w, sc.h, Math.max(200, Math.floor(sc.w * k)), true)); };
  requestAnimationFrame(fitLive);
}

// ---------- Themes: backgrounds and button designs ----------
const STARTER = () => { const b = uid(), g = uid(); return {id: uid(), name: 'My theme', background: b, button: g,
  backgrounds: [{id: b, name: 'Dusk', image: 'assets/dusk.svg', color: '#141a5c', dim: 0.04}],
  buttons: [{id: g, name: 'Glass', style: {fill: 'rgba(255,255,255,.15)', radius: 22, border: 'rgba(255,255,255,.4)', borderWidth: 1, rim: true, glass: true, depth: 1}}]}; };
// The five fonts that come with Daedalus, then any font file among the Workshop's pictures and files.
const FONTS = [['', 'Inter'], ['Nunito', 'Nunito'], ['Jost', 'Jost'], ['Gelasio', 'Gelasio'], ['JetBrainsMono', 'JetBrains Mono']];
const FONT_FILE = /\.(ttf|otf|woff2?)$/i;
const fonts = () => [...FONTS, ...((A.state && A.state.assets) || []).filter(n => FONT_FILE.test(n)).map(n => [n, n.replace(FONT_FILE, '')])];
/** The value of the list for a look's font: a panel saved with a device's own font shows the one of the five it is given. */
const fontValue = v => !v || v === 'Inter' ? '' : fonts().some(f => f[0] === v) ? v : /Rounded/.test(v) ? 'Nunito' : /Futura/.test(v) ? 'Jost' : /Georgia/.test(v) ? 'Gelasio' : /Menlo/.test(v) ? 'JetBrainsMono' : '';
const SHADOWS = [['', 'Drop'], ['soft', 'Soft'], ['clay', 'Clay'], ['hard', 'Hard'], ['glow', 'Glow'], ['none', 'None']];
// Ready-made button designs, after styles in common use: frosted and liquid glass, the iOS control look,
// Material tonal surfaces, soft (neumorphic), clay, neon, outline and hard-shadow (neo-brutal) buttons.
const PRESET_BUTTONS = [
  ['Glass', {fill: 'rgba(255,255,255,.15)', radius: 22, border: 'rgba(255,255,255,.4)', borderWidth: 1, rim: true, glass: true, depth: 1}],
  ['Liquid glass', {fill: 'rgba(255,255,255,.08)', radius: 30, border: 'rgba(255,255,255,.6)', borderWidth: 1, rim: true, glass: true, depth: 1.3}],
  ['Frosted dark', {fill: 'rgba(22,22,30,.55)', fillOn: 'rgba(255,255,255,.95)', textOn: '#111111', radius: 24, border: 'rgba(255,255,255,.08)', borderWidth: 1, rim: false, glass: true, shadow: 'none'}],
  ['Tonal', {fill: 'rgba(74,68,88,1)', fillOn: 'rgba(208,188,255,1)', text: '#e8def8', textOn: '#381e72', radius: 20, border: 'rgba(0,0,0,0)', borderWidth: 0, rim: false, glass: false, depth: 0.4}],
  ['Soft', {fill: 'rgba(38,42,54,1)', fillOn: 'rgba(38,42,54,1)', text: '#c9d1e6', textOn: '#7fd4ff', radius: 22, border: 'rgba(0,0,0,0)', borderWidth: 0, rim: false, glass: false, shadow: 'soft', gap: 9}],
  ['Clay', {fill: 'rgba(165,180,252,1)', fillOn: 'rgba(253,186,116,1)', text: '#1e1b4b', textOn: '#431407', radius: 34, border: 'rgba(0,0,0,0)', borderWidth: 0, glass: false, shadow: 'clay', gap: 8}],
  ['Neon', {fill: 'rgba(10,12,28,.72)', fillOn: 'rgba(0,229,255,.22)', text: '#9ff3ff', textOn: '#ffffff', radius: 10, border: 'rgba(0,229,255,.9)', borderWidth: 2, glow: 'rgba(0,229,255,.55)', rim: false, glass: false, shadow: 'glow', gap: 8}],
  ['Outline', {fill: 'rgba(255,255,255,0)', fillOn: 'rgba(255,255,255,.92)', textOn: '#111111', radius: 14, border: 'rgba(255,255,255,.75)', borderWidth: 2, rim: false, glass: false, shadow: 'none'}],
  ['Hard shadow', {fill: 'rgba(255,221,87,1)', fillOn: 'rgba(255,107,107,1)', text: '#111111', textOn: '#111111', radius: 6, border: 'rgba(17,17,17,1)', borderWidth: 3, rim: false, glass: false, shadow: 'hard', gap: 9}],
  ['Sunset gradient', {fill: 'rgba(255,94,98,.92)', fillTo: 'rgba(255,153,102,.82)', fadeLen: 180, radius: 22, border: 'rgba(255,255,255,.35)', borderWidth: 1, rim: true, glass: false}],
];
const preset = name => clone(PRESET_BUTTONS.find(p => p[0] === name)[1]);
/** A whole theme from a preset: its background, its buttons, and a tab-shaped copy of the main button for the panel bar. */
const PRESET_THEMES = [
  ['Glass', {image: 'assets/dusk.svg', color: '#141a5c', dim: 0.04}, ['Glass', 'Liquid glass']],
  ['Control', {image: 'assets/dusk.svg', color: '#0b0e22', dim: 0.3}, ['Frosted dark', 'Outline']],
  ['Tonal', {color: '#141218'}, ['Tonal', 'Outline']],
  ['Soft', {color: '#262a36'}, ['Soft']],
  ['Clay', {color: '#e9e4ff'}, ['Clay']],
  ['Neon', {color: '#05060f'}, ['Neon', 'Outline']],
  ['Hard shadow', {color: '#f4f0e6'}, ['Hard shadow']],
];
function themeFrom(name) {
  const [, bg, names] = PRESET_THEMES.find(p => p[0] === name), b = uid(), ids = names.map(uid), tab = uid();
  return {id: uid(), name, background: b, button: ids[0], bar: tab, backgrounds: [Object.assign({id: b, name}, bg)],
    buttons: [...names.map((n, k) => ({id: ids[k], name: n, style: preset(n)})), {id: tab, name: 'Tab', style: Object.assign(preset(names[0]), {shape: 'tab', gap: 3})}]};
}
const MOTION = [['none', 'None'], ['drift', 'Drift'], ['breathe', 'Zoom'], ['pan', 'Pan']];

function openTheme(id) {
  const t = themeBy(id) || themes()[0];
  A.th = t ? {id: t.id, draft: clone(t), dirty: false, sel: {}} : null;
}
async function saveTheme() {
  const th = A.th, list = themes().some(t => t.id === th.id) ? themes().map(t => t.id === th.id ? th.draft : t) : [...themes(), th.draft];
  try { A.state = await send('PUT', 'library', {themes: list}); th.dirty = false; toast('Saved.'); redraw(); }
  catch (e) { toast('Not saved: ' + e.message, true); }
}
async function uploadAsset(file) {
  const fd = new FormData(); fd.append('file', file);
  const before = new Set(A.state.assets); A.state = await api('assets', {method: 'POST', body: fd});
  return 'assets/' + (A.state.assets.find(a => !before.has(a)) || file.name.replace(/[^A-Za-z0-9._-]+/g, '-'));
}
/** A theme pack is one file: the theme plus every picture it uses, so it can go to another house. */
async function exportTheme(t) {
  const names = new Set();
  t.backgrounds.forEach(b => [b.image, b.video].forEach(p => p && names.add(p)));
  t.buttons.forEach(b => b.style && b.style.image && names.add(b.style.image));
  const assets = {};
  for (const p of names) {
    try { const blob = await (await fetch(p)).blob(); assets[p] = await new Promise(res => { const r = new FileReader(); r.onload = () => res(r.result); r.readAsDataURL(blob); }); } catch (e) {}
  }
  saveFile(t.name + '.hptheme', JSON.stringify({format: 'hptheme', version: 1, theme: t, assets}));
}
const importTheme = () => pickFile('.hptheme,application/json', async f => {
  try {
    const pack = JSON.parse(await f.text());
    if (pack.format !== 'hptheme' || !pack.theme) throw new Error('not a theme pack');
    for (const p in pack.assets || {}) { const blob = await (await fetch(pack.assets[p])).blob(); await uploadAsset(new File([blob], p.replace(/^assets\//, ''), {type: blob.type})); }
    const t = Object.assign(pack.theme, {id: uid()});
    if (themes().some(x => x.name === t.name)) t.name += ' (imported)';
    A.state = await send('PUT', 'library', {themes: [...themes(), t]});
    openTheme(t.id); redraw(); toast('Theme "' + t.name + '" added.');
  } catch (e) { toast('That file is not a Daedalus theme pack: ' + e.message, true); }
});

/** Colour plus see-through amount, stored as rgba(). */
function colourIn(val, set, fallback, clear) {
  const c = rgba(val) || rgba(fallback) || {hex: '#ffffff', a: 0.15};
  const col = h('input', {type: 'color', value: c.hex, 'aria-label': 'Colour', oninput: () => set(toRgba(col.value, +al.value))});
  const al = h('input', {type: 'range', min: 0, max: 1, step: 0.01, value: c.a, 'aria-label': 'Opacity', title: 'Opacity', oninput: () => set(toRgba(col.value, +al.value))});
  return [col, al, clear && val ? h('button', {type: 'button', class: 'btn icon mini', title: clear.title, 'aria-label': clear.title, html: icon('undo'), onclick: clear.fn}) : null];
}
/** Every slider shows its measurement: percent for 0-1 amounts, pixels for the rest. */
/** A picture of a preview frame as it is drawn right now, at the device's own size, saved as a file.
 *  A web page cannot photograph itself, so the page is copied into an SVG image and that is drawn: every picture,
 *  font and canvas it shows is first packed into the copy. */
async function snap(frame, name) {
  const doc = frame.contentDocument, W = +frame.width, H = +frame.height, memo = {};
  const scale = (A.state.tablets.find(t => t.width === W && t.height === H) || {}).scale || 1;
  const data = url => memo[url] || (memo[url] = fetch(url).then(r => r.blob()).then(b => new Promise(ok => { const f = new FileReader(); f.onload = () => ok(f.result); f.onerror = () => ok(''); f.readAsDataURL(b); })).catch(() => ''));
  const packCss = async (css, base) => {
    const urls = [...new Set([...css.matchAll(/url\((['"]?)([^'")]+)\1\)/g)].map(m => m[2]).filter(u => !u.startsWith('data:') && !u.startsWith('#')))];
    for (const u of urls) { const d = await data(new URL(u, base).href); if (d) css = css.split(u).join(d); }
    return css;
  };
  try {
    let css = '';
    for (const sh of doc.styleSheets) { let own = ''; try { for (const r of sh.cssRules) own += r.cssText + '\n'; } catch (e) {} css += await packCss(own, sh.href || doc.baseURI); }
    const root = doc.documentElement.cloneNode(true), live = sel => [[...doc.querySelectorAll(sel)], [...root.querySelectorAll(sel)]];
    // canvases and video frames become plain pictures of what they show now
    for (const sel of ['canvas', 'video']) { const [a, b] = live(sel); a.forEach((el, i) => {
      let src = ''; try { if (sel === 'canvas') src = el.toDataURL(); else { const c = document.createElement('canvas'); c.width = el.videoWidth; c.height = el.videoHeight; c.getContext('2d').drawImage(el, 0, 0); src = c.toDataURL(); } } catch (e) {}
      const r = el.getBoundingClientRect(), im = doc.createElement('img'); im.className = b[i].className; im.id = b[i].id; im.setAttribute('style', (b[i].getAttribute('style') || '') + `;width:${r.width}px;height:${r.height}px;object-fit:${sel === 'video' ? getComputedStyle(el).objectFit : 'fill'}`);
      if (src && src.length > 10) im.src = src; b[i].replaceWith(im); }); }
    for (const im of root.querySelectorAll('img')) if (im.getAttribute('src') && !im.getAttribute('src').startsWith('data:')) im.setAttribute('src', await data(new URL(im.getAttribute('src'), doc.baseURI).href));
    for (const el of root.querySelectorAll('[style*="url("]')) el.setAttribute('style', await packCss(el.getAttribute('style'), doc.baseURI));
    root.querySelectorAll('script, link, style, iframe').forEach(x => x.remove());
    const st = doc.createElement('style'); st.textContent = css; root.querySelector('head').append(st);
    const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}"><foreignObject x="0" y="0" width="${W}" height="${H}">${new XMLSerializer().serializeToString(root)}</foreignObject></svg>`;
    const img = new Image(); img.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg); await img.decode();
    const c = document.createElement('canvas'); c.width = Math.round(W * scale); c.height = Math.round(H * scale); c.getContext('2d').drawImage(img, 0, 0, c.width, c.height);
    c.toBlob(b => { const a = h('a', {href: URL.createObjectURL(b), download: name + '.png'}); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000); }, 'image/png');
  } catch (e) { toast('No screenshot: ' + e.message, true); }
}
const fileName = s => (s || 'panel').replace(/[^\w -]+/g, '').trim() || 'panel';

/** Sections of a long form fold away under their headings. Which are open is remembered per heading; a form
 *  seen for the first time opens its first section only. */
function fold(box, scope) {
  let mem = {}; try { mem = JSON.parse(localStorage.getItem('hp:fold')) || {}; } catch (e) {}
  [...box.children].filter(x => x.tagName === 'H2').forEach((hd, n) => {
    const key = scope + '/' + (hd.dataset.fold || hd.textContent), sec = h('div', {class: 'sec'});
    for (let x = hd.nextSibling; x && x.tagName !== 'H2';) { const nx = x.nextSibling; sec.append(x); x = nx; }
    hd.after(sec);
    const set = open => { sec.hidden = !open; hd.setAttribute('aria-expanded', open); };
    const flip = () => { const open = sec.hidden; set(open); mem[key] = open; try { localStorage.setItem('hp:fold', JSON.stringify(mem)); } catch (e) {} if (open) hd.dispatchEvent(new CustomEvent('unfold')); };
    hd.classList.add('fold'); hd.tabIndex = 0; hd.setAttribute('role', 'button');
    hd.addEventListener('click', flip); hd.addEventListener('keydown', ev => { if (ev.key === 'Enter' || ev.key === ' ') { ev.preventDefault(); flip(); } });
    set(key in mem ? mem[key] : n === 0);
  });
}
/** Mark a section to be open the next time its form is drawn (something was just added to it). */
function unfold(key) { try { const m = JSON.parse(localStorage.getItem('hp:fold')) || {}; m[key] = true; localStorage.setItem('hp:fold', JSON.stringify(m)); } catch (e) {} }

function sliderValues(box) {
  box.querySelectorAll('input[type=range]').forEach(r => {
    if (r.nextElementSibling && r.nextElementSibling.classList.contains('val')) return;
    const out = h('output', {class: 'val'}), show = () => { out.textContent = +r.max <= 1 ? Math.round(r.value * 100) + '%' : r.value + (r.dataset.unit == null ? ' px' : r.dataset.unit); };
    r.addEventListener('input', show); show(); r.after(out);
  });
}
/** Pictures to choose from: none, everything uploaded, and an upload button. */
function picture(val, set, accept) {
  const names = ['dusk.svg', ...A.state.assets.filter(a => a !== 'dusk.svg')].filter(a => accept === 'video' ? /\.(mp4|mov|m4v|webm)$/i.test(a) : !/\.(mp4|mov|m4v|webm)$/i.test(a));
  return h('div', {class: 'pics'},
    h('button', {type: 'button', 'aria-pressed': !val, onclick: () => set(null)}, 'None'),
    ...names.map(a => h('button', {type: 'button', title: a, 'aria-label': a, 'aria-pressed': val === 'assets/' + a, style: accept === 'video' ? '' : `background-image:url("assets/${encodeURIComponent(a)}")`, onclick: () => set('assets/' + a)}, accept === 'video' ? a : '')),
    h('button', {type: 'button', title: 'Upload', 'aria-label': 'Upload', html: icon('upload'), onclick: () => pickFile(accept === 'video' ? 'video/mp4,video/quicktime,.mp4,.mov,.m4v' : 'image/*', f => uploadAsset(f).then(set, e => toast('Upload failed: ' + e.message, true)))}));
}

/** The fields of one button design. Used by the Themes page and by the editor for a single button's own look. */
function lookFields(s, set, o) {
  o = o || {};
  const cl = k => o.clear && s[k] != null ? {title: 'Reset', fn: () => set(k, null, true)} : null;
  const num = (k, min, max, dflt, unit) => { const r = h('input', {type: 'range', min, max, step: max <= 1 ? 0.01 : 1, value: s[k] == null ? dflt : s[k], oninput: ev => set(k, +ev.target.value)}); if (unit != null) r.dataset.unit = unit; return r; };
  const fade = !!s.fillTo;
  return [
    row('Fill', h('select', {'aria-label': 'Fill kind', onchange: ev => { if (ev.target.value === 'fade') set('fillTo', s.fillTo || 'rgba(255,255,255,0)', true); else set('fillTo', null, true); }},
      h('option', {value: 'solid', selected: !fade}, 'Solid'), h('option', {value: 'fade', selected: fade}, 'Gradient'))),
    row(fade ? 'From' : 'Colour', ...colourIn(s.fill, v => set('fill', v), o.base && o.base.fill || 'rgba(255,255,255,.15)', cl('fill'))),
    fade ? row('To', ...colourIn(s.fillTo, v => set('fillTo', v))) : null,
    fade ? row('Direction', h('select', {'aria-label': 'Gradient direction', onchange: ev => set('fadeDir', ev.target.value === 'right' ? 'right' : null, true)}, h('option', {value: 'down', selected: s.fadeDir !== 'right'}, 'Top to bottom'), h('option', {value: 'right', selected: s.fadeDir === 'right'}, 'Left to right'))) : null,
    fade ? row('Gradient length', num('fadeLen', 20, 600, 160)) : null,
    row('On colour', ...colourIn(rgba(s.fillOn) ? s.fillOn : null, v => set('fillOn', v), 'rgba(255,170,80,.88)', s.fillOn ? {title: 'Reset', fn: () => set('fillOn', null, true)} : null)),
    row('Text colour', h('input', {type: 'color', value: (rgba(s.text) || {hex: '#ffffff'}).hex, 'aria-label': 'Text colour', oninput: ev => set('text', ev.target.value)})),
    row('On text colour', h('input', {type: 'color', value: (rgba(s.textOn) || {hex: '#2b1400'}).hex, 'aria-label': 'Text colour when on', oninput: ev => set('textOn', ev.target.value)})),
    // a lit light shows its own colour and level in place of the two "on" colours above
    row('Light status', h('input', {type: 'checkbox', checked: s.lightState === true, 'aria-label': 'Show brightness and colour', onchange: ev => set('lightState', ev.target.checked ? true : (o.clear && o.base && o.base.lightState ? false : null), true)})),
    row('Font', h('select', {'aria-label': 'Font', onchange: ev => set('font', ev.target.value || null, true)}, ...fonts().map(f => h('option', {value: f[0], selected: fontValue(s.font) === f[0]}, f[1]))),
      h('button', {type: 'button', title: 'Add font', 'aria-label': 'Add font', html: icon('upload'), onclick: () => pickFile('.ttf,.otf,.woff,.woff2', f => uploadAsset(f).then(p => set('font', p.slice('assets/'.length), true), e => toast('Upload failed: ' + e.message, true)))})),
    h('h2', null, 'Shape'),
    row('Shape', h('select', {'aria-label': 'Shape', onchange: ev => set('shape', ev.target.value || null, true)}, h('option', {value: '', selected: s.shape !== 'tab'}, 'Tile'), h('option', {value: 'tab', selected: s.shape === 'tab'}, 'Tab'))),
    row('Corner radius', num('radius', 0, 60, o.base && o.base.radius != null ? o.base.radius : 22)),
    row('Border', ...colourIn(s.border, v => set('border', v), 'rgba(255,255,255,.4)', cl('border'))),
    row('Border width', num('borderWidth', 0, 8, 1)),
    o.clear ? null : row('Spacing', num('gap', 0, 16, 5)),
    h('h2', null, 'Depth'),
    row('Lit edge', h('input', {type: 'checkbox', checked: s.rim !== false, 'aria-label': 'Lit edge', onchange: ev => set('rim', ev.target.checked ? (o.clear ? true : null) : false, true)})),
    row('Shadow', h('select', {'aria-label': 'Shadow', onchange: ev => set('shadow', ev.target.value || null, true)}, ...SHADOWS.map(x => h('option', {value: x[0], selected: (s.shadow || '') === x[0]}, x[1])))),
    s.shadow === 'none' ? null : row('Shadow size', num('depth', 0, 2, 1, '')),
    s.shadow === 'glow' ? row('Glow colour', ...colourIn(s.glow, v => set('glow', v), s.border || 'rgba(0,229,255,.55)')) : null,
    row('Frosted', h('input', {type: 'checkbox', checked: s.glass !== false, 'aria-label': 'Frosted glass', onchange: ev => set('glass', ev.target.checked ? null : false, true)})),
    row('Opacity', num('opacity', 0.1, 1, 1)),
    h('h2', null, 'Picture'), picture(s.image, v => set('image', v, true)),
  ];
}

/** What the theme pages show beside the form: the real tablet renderer, drawing sample buttons with the draft. */
function themeDemo() {
  const th = A.th, t = th.draft, btnName = (t.buttons.find(b => b.id === th.sel.buttons) || t.buttons[0] || {}).name;
  const tile = (x, y, w, hh, name, label, ic, on) => ({type: 'action', info: true, demoOn: on, x, y, w, h: hh, name, label, icon: ic, look: btnName});
  return {design: {format: 1, grid: {cols: 48, rows: 36}, start: 'p', themeId: t.id, bg: A.view === 'backgrounds' ? th.sel.backgrounds : null, theme: {},
    pages: [{id: 'p', tiles: [tile(3, 4, 13, 10, 'Lamp', 'Off', 'lightbulb'), tile(17, 4, 13, 10, 'Lamp', 'On', 'lightbulb', true), tile(31, 4, 14, 28, 'Tall', 'Same fade', 'star'),
      tile(3, 16, 27, 7, 'Wide', 'Scene', 'play'), tile(3, 25, 8, 7, 'Small', '', 'power'), tile(12, 25, 18, 7, 'Door', 'Closed', 'door')]}]},
    theme: Object.assign({}, t, A.view === 'buttons' && th.sel.buttons ? {button: th.sel.buttons} : {})};
}
function demoPush() { const f = $('.demo iframe'); if (f && A.th && f.dataset.ready) f.contentWindow.postMessage(Object.assign({type: 'hp-design', page: 'p', bar: A.view === 'buttons' ? ['Home', 'Upstairs', 'Garage'] : null}, themeDemo()), '*'); }

function viewTheme() {
  const kind = A.view;  // 'backgrounds' or 'buttons'
  if (!A.th || !themeBy(A.th.id) && !A.th.dirty) openTheme(A.th && A.th.id);
  const head = extra => h('div', {class: 'head'}, h('h1', null, kind === 'buttons' ? 'Tiles' : 'Backgrounds'), ...extra);
  if (!A.th) {
    return $('#main').replaceChildren(head([h('span', {class: 'sp'}), btn('Import theme', 'upload', importTheme)]),
      h('div', {class: 'body'}, h('div', {class: 'empty'}, h('b', null, 'No themes'),
        h('p', {style: 'margin-top:16px'}, btn('New theme', 'plus', ev => { ev.stopPropagation(); const r = ev.currentTarget.getBoundingClientRect(); menu({preventDefault() {}, clientX: r.left, clientY: r.bottom + 4},
          PRESET_THEMES.map(p => [p[0], () => { const t = themeFrom(p[0]); A.th = {id: t.id, draft: t, dirty: true, sel: {}}; saveTheme(); }])); }, 'go')))));
  }
  const th = A.th, t = th.draft, list = t[kind], touch = () => { th.dirty = true; mark(); demoPush(); };
  if (!list.some(x => x.id === th.sel[kind])) th.sel[kind] = (list.find(x => x.id === (kind === 'buttons' ? t.button : t.background)) || list[0] || {}).id;
  const cur = list.find(x => x.id === th.sel[kind]);
  const mark = () => { const s = $('.saved'); if (s) { s.textContent = th.dirty ? 'Unsaved changes' : 'Saved'; s.className = 'saved' + (th.dirty ? ' dirty' : ''); } const b = $('[data-k=savetheme]'); if (b) b.disabled = !th.dirty; };
  const defKey = kind === 'buttons' ? 'button' : 'background';
  const push = b => { list.push(b); th.sel[kind] = b.id; th.dirty = true; viewTheme(); };
  const free = n => { let name = n, k = 2; while (list.some(x => x.name === name)) name = n + ' ' + k++; return name; };
  const add = ev => {
    if (kind !== 'buttons') return push({id: uid(), name: free('Background'), color: '#141a5c', dim: 0});
    const r = ev.currentTarget.getBoundingClientRect();
    menu({preventDefault() {}, clientX: r.left, clientY: r.bottom + 4}, [
      ['Copy of ' + (cur ? cur.name : 'Glass'), () => push({id: uid(), name: free((cur ? cur.name : 'Glass') + ' copy'), style: clone((cur || STARTER().buttons[0]).style)})], null,
      ...PRESET_BUTTONS.map(p => [p[0], () => push({id: uid(), name: free(p[0]), style: preset(p[0])})])]);
  };
  const itemMenu = (ev, x) => menu(ev, [
    ['Duplicate', () => { const c = clone(x); c.id = uid(); c.name += ' copy'; list.push(c); th.sel[kind] = c.id; th.dirty = true; viewTheme(); }],
    ['Set as default', () => { t[defKey] = x.id; th.dirty = true; viewTheme(); }],
    kind === 'buttons' ? ['Use for the panel bar', () => { t.bar = x.id; th.dirty = true; viewTheme(); }] : null, null,
    ['Delete', () => { if (list.length < 2) return toast('A theme keeps at least one.', true); t[kind] = list.filter(y => y !== x); if (t[defKey] === x.id) t[defKey] = t[kind][0].id; th.dirty = true; viewTheme(); }, 'stop']].filter((it, k, arr) => it !== null || arr[k - 1] !== null));
  const chips = h('div', {class: 'chips'}, ...list.map(x => h('button', {type: 'button', 'aria-pressed': x.id === th.sel[kind], oncontextmenu: ev => itemMenu(ev, x), onclick: () => { th.sel[kind] = x.id; viewTheme(); },
    style: kind === 'backgrounds' ? `background:${x.image ? `url("${x.image}") center/cover, ` : ''}${x.color || '#141a5c'}` : ''},
    h('span', null, x.name), h('small', null, [t[defKey] === x.id ? 'Default' : '', kind === 'buttons' && (t.bar || t.button) === x.id ? 'Panel bar' : ''].filter(Boolean).join(', ')))), h('button', {type: 'button', class: 'add', title: 'Add', 'aria-label': 'Add', html: icon('plus'), onclick: ev => { ev.stopPropagation(); add(ev); }}));

  let form = [];
  if (cur && kind === 'buttons') {
    const set = (k, v, re) => { if (v == null || v === '') delete cur.style[k]; else cur.style[k] = v; touch(); if (re) viewTheme(); };
    form = [row('Name', h('input', {type: 'text', value: cur.name, 'aria-label': 'Tile design name', oninput: ev => { cur.name = ev.target.value; touch(); }, onchange: () => viewTheme()})), ...lookFields(cur.style, set)];
  } else if (cur) {
    const set = (k, v, re) => { if (v == null || v === '') delete cur[k]; else cur[k] = v; touch(); if (re) viewTheme(); };
    form = [row('Name', h('input', {type: 'text', value: cur.name, 'aria-label': 'Background name', oninput: ev => { cur.name = ev.target.value; touch(); }, onchange: () => viewTheme()})),
      h('h2', null, 'Picture'), picture(cur.image, v => set('image', v, true)),
      row('Colour', h('input', {type: 'color', value: (rgba(cur.color) || {hex: '#141a5c'}).hex, 'aria-label': 'Colour behind the picture', oninput: ev => set('color', ev.target.value)})),
      row('Darken', h('input', {type: 'range', min: 0, max: 0.8, step: 0.01, value: cur.dim || 0, oninput: ev => set('dim', +ev.target.value)})),
      row('Motion', h('select', {'aria-label': 'Motion', onchange: ev => set('motion', ev.target.value === 'none' ? null : ev.target.value)}, ...MOTION.map(m => h('option', {value: m[0], selected: (cur.motion || 'none') === m[0]}, m[1])))),
      h('h2', null, 'Video'), picture(cur.video, v => set('video', v, true), 'video'),
    ];
  }
  const pickTheme = h('select', {'aria-label': 'Theme', class: 'themepick', onchange: ev => { if (unsaved()) { ev.target.value = th.id; return; } openTheme(ev.target.value); viewTheme(); }},
    ...(themes().some(x => x.id === th.id) ? themes() : [...themes(), t]).map(x => h('option', {value: x.id, selected: x.id === th.id}, x.name)));
  const themeMenu = ev => { const r = ev.currentTarget.getBoundingClientRect(); menu({preventDefault() {}, clientX: r.left, clientY: r.bottom + 4}, [
    ['Rename', () => { const n = prompt('Theme name', t.name); if (n && n.trim()) { t.name = n.trim(); th.dirty = true; viewTheme(); } }],
    ['New theme', PRESET_THEMES.map(p => [p[0], () => { if (unsaved()) return; const n = themeFrom(p[0]); if (themes().some(x => x.name === n.name)) n.name += ' ' + (themes().length + 1); A.th = {id: n.id, draft: n, dirty: true, sel: {}}; viewTheme(); }])],
    ['Duplicate', () => { if (unsaved()) return; const n = clone(t); n.id = uid(); n.name += ' copy'; A.th = {id: n.id, draft: n, dirty: true, sel: {}}; viewTheme(); }], null,
    ['Export', () => exportTheme(t)], ['Import', importTheme], null,
    ['Delete theme', async () => { if (!confirm('Delete the theme "' + t.name + '"? Panels following it keep their last look.')) return; try { A.state = await send('PUT', 'library', {themes: themes().filter(x => x.id !== th.id)}); A.th = null; redraw(); } catch (e) { fail(e); } }, 'stop']]); };
  const more = btn('Theme', 'chevron-down', ev => { ev.stopPropagation(); themeMenu(ev); });
  const savebtn = btn('Save', null, saveTheme, 'go'); savebtn.dataset.k = 'savetheme';

  const top = head([pickTheme, more, h('span', {class: 'sp'}), h('span', {class: 'saved'}), savebtn]);
  if ($('.themeview .demo iframe')) {
    // Keep the preview frame where it is: taking an iframe out of the page and putting it back reloads it.
    $('.head').replaceWith(top); $('.chips').replaceWith(chips); $('.insp').replaceChildren(...form.filter(Boolean));
  } else $('#main').replaceChildren(top,
    h('div', {class: 'body themeview'}, h('div', {class: 'col'}, chips, h('div', {class: 'demo'}, thumb('', 1024, 768, 560))), h('aside', {class: 'insp wide', 'aria-label': 'Properties'}, ...form)));
  sliderValues($('.insp')); mark(); demoPush();
}

// ---------- Settings: backup, and the direct LLM for assistant buttons ----------
async function viewSettings() {
  const llm = (await api('settings').catch(() => ({llm: {}}))).llm || {};
  if (A.view !== 'settings') return;
  const f = {url: h('input', {type: 'text', value: llm.url || '', placeholder: 'http://192.168.1.10:8080/v1', 'aria-label': 'LLM address'}),
    model: h('input', {type: 'text', value: llm.model || '', placeholder: 'Model name', 'aria-label': 'Model'}),
    key: h('input', {type: 'password', value: '', placeholder: llm.key ? 'Stored' : 'Optional', 'aria-label': 'API key', autocomplete: 'off'}),
    system: h('textarea', {rows: 3, placeholder: '', 'aria-label': 'System prompt'}, llm.system || '')};
  const saveLlm = () => { const body = {url: f.url.value.trim(), model: f.model.value.trim(), system: f.system.value.trim()}; if (f.key.value) body.key = f.key.value; send('PUT', 'settings', {llm: body}).then(() => { toast('Saved.'); viewSettings(); }, fail); };
  const restore = () => pickFile('.dbackup,.hpbackup,application/json', async file => {
    if (!confirm('Restore from "' + file.name + '"? Panels, themes and devices in the file replace the ones here with the same identity.')) return;
    try { const r = await send('POST', 'restore', JSON.parse(await file.text())); A.state = r.state; const d = r.restored;
      toast(`Restored ${d.panels} panels, ${d.devices} devices, ${d.pictures} pictures` + (d.skipped ? `. ${d.skipped} damaged items skipped.` : '.')); redraw(); }
    catch (e) { toast('Not restored: ' + e.message, true); }
  });
  $('#main').replaceChildren(h('div', {class: 'head'}, h('h1', null, 'Settings')),
    h('div', {class: 'body narrow'},
      h('div', {class: 'card pad'}, h('h2', null, 'Backup'),
        h('div', {class: 'acts'}, h('a', {class: 'btn go', href: 'admin/api/backup', download: 'daedalus-' + new Date().toISOString().slice(0, 10) + '.dbackup', html: icon('download') + '<span>Download backup</span>'}), btn('Restore', 'upload', restore))),
      h('div', {class: 'card pad'}, h('h2', null, 'LLM'),
        row('Address', f.url), row('Model', f.model), row('API key', f.key), row('System prompt', f.system),
        h('div', {class: 'acts'}, btn('Save', null, saveLlm, 'go')))));
}

// ---------- house data for the pickers ----------
function loadHouse() {
  if (A.ents.length || loadHouse.busy) return;
  loadHouse.busy = true;
  api('entities').then(r => { A.ents = r.entities; A.devs = r.devices || []; A.areas = r.areas; A.floors = r.floors || []; if (A.view === 'editor') inspector(); }, fail).then(() => { loadHouse.busy = false; });
}

// ---------- start ----------
window.addEventListener('message', ev => {
  if (!ev.data || ev.data.type !== 'hp-ready') return;
  const f = [...document.querySelectorAll('iframe')].find(x => x.contentWindow === ev.source);
  if (!f) return;
  f.dataset.ready = '1';
  if (f.closest('.demo')) demoPush();
  else if (A.ed && f.closest('.stage')) { A.ed.ready = true; push(); }
});
window.addEventListener('beforeunload', ev => { if ((A.ed && A.ed.dirty) || (A.th && A.th.dirty)) { ev.preventDefault(); ev.returnValue = ''; } });
haTheme();
(function start() {
  api('state').then(s => {
    A.state = s;
    // #editor=<id>,page=<id>,tile=<number> so a link or a refresh lands on the same spot
    const q = new URLSearchParams(location.hash.slice(1).replace(/,/g, '&')), has = id => s.designs.some(d => d.id === id);
    if (has(q.get('editor'))) { rail(); openDesign(q.get('editor'), {page: q.get('page'), tile: q.has('tile') ? q.get('tile') - 1 : -1}); }
    else if (has(q.get('panel'))) { A.view = 'panel'; A.panel = q.get('panel'); redraw(); }
    else { const v = Object.keys(VIEWS).find(k => q.has(k) && k !== 'panel'); A.view = v || 'gallery'; redraw(); }
  }, err => {  // nothing loaded: say so on the page, with a way to try again, instead of a blank screen
    $('#main').replaceChildren(h('div', {class: 'body'}, h('div', {class: 'empty'}, h('b', null, 'Daedalus Workshop did not answer'),
      'The add-on may still be starting. ' + err.message, h('p', {style: 'margin-top:16px'}, btn('Try again', null, start, 'go')))));
  });
})();
(function live() {  // devices that say hello appear without a refresh
  const ws = new WebSocket(new URL('admin/api/live', location.href).href.replace(/^http/, 'ws'));
  ws.onmessage = ev => { const m = JSON.parse(ev.data); if (m.type !== 'state') return; A.state = m.state; rail(); if (['gallery', 'devices'].includes(A.view)) VIEWS[A.view](); };
  ws.onclose = () => setTimeout(live, 4000);
})();
