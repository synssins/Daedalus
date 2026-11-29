// The engine script for panels without a browser (web/mcu.js), run against a stand-in for the firmware's P object.
// Invented entities; nothing is sent anywhere.   node tests/mcu-test.js
'use strict';
const fs = require('fs'), vm = require('vm');
const things = {}, sent = [], logs = [], handlers = {};
let next = 1;
const P = {w: 1024, h: 600, firmware: 'test',
  make(kind, parent) { const n = next++; things[n] = {kind, parent, props: {}}; return n; },
  set(n, props) { Object.assign(things[n].props, props); },
  on(n, fn) { handlers[n] = fn; },
  del(n) { delete things[n]; }, clear() { for (const k in things) delete things[k]; },
  send(text) { sent.push(JSON.parse(text)); }, log(text) { logs.push(text); },
  timer() { return 0; }, cancel() {}, now() { return Date.now(); }};
vm.runInNewContext(fs.readFileSync(__dirname + '/../web/mcu.js', 'utf8'), {P});
let bad = 0;
const ok = (name, pass, got) => { console.log((pass ? 'ok   ' : 'FAIL ') + name + (pass ? '' : ' ' + JSON.stringify(got))); if (!pass) bad++; };
const text = n => things[n].props.text, boxOf = entity => Object.keys(things).find(n => handlers[n] && things[n].kind === 'box' && labels(n).length === 2 && tileEntity[n] === entity);
const labels = n => Object.keys(things).filter(k => things[k].parent === +n && things[k].kind === 'label');
const design = {grid: {cols: 64, rows: 48}, start: 'home', theme: {background: {color: '#141a3c'}, tile: {fill: 'rgba(255,255,255,.15)', radius: 22, gap: 5}}, pages: [
  {id: 'home', tiles: [{type: 'clock', x: 2, y: 1, w: 18, h: 9, flat: true}, {type: 'entity', x: 2, y: 12, w: 14, h: 11, entity: 'light.fake_lamp', name: 'Lamp'},
    {type: 'media', x: 2, y: 25, w: 30, h: 15, entity: 'media_player.fake_hifi', name: 'Hifi'}, {type: 'nav', x: 40, y: 12, w: 10, h: 8, page: 'two', name: 'More'},
    {type: 'entity', x: 52, y: 12, w: 10, h: 8, entity: 'lock.fake_door', name: 'Door'}]},
  {id: 'two', tiles: [{type: 'action', x: 2, y: 2, w: 10, h: 8, service: 'scene.turn_on', entity: 'scene.fake_movie', name: 'Movie'}]}]};
P.ondesign(JSON.stringify(design));
// which box belongs to which entity: boxes are made in design order, one per tile
const tileEntity = {}; { const order = design.pages.flatMap(p => p.tiles), boxes = Object.keys(things).filter(n => things[n].kind === 'box' && handlers[n] && labels(n).length === 2); boxes.forEach((n, i) => { tileEntity[n] = order[i].entity || order[i].type; }); }
ok('the design is drawn and reported', /drew 6 buttons, 1024x600/.test(logs[0] || ''), logs);
ok('only the entities the design shows are asked for, and the clock', sent[0].type === 'subscribe_entities' && sent[0].entity_ids.length === 4 && sent[1].type === 'render_template', sent);
P.onha(JSON.stringify({id: 1, type: 'event', event: {a: {'light.fake_lamp': {s: 'on', a: {brightness: 128, friendly_name: 'Fake Lamp'}}, 'media_player.fake_hifi': {s: 'playing', a: {media_title: 'Night Drive', media_artist: 'The Made Ups'}}, 'lock.fake_door': {s: 'locked', a: {}}}}}));
const lamp = boxOf('light.fake_lamp'), hifi = boxOf('media_player.fake_hifi');
ok('a light that is on is lit and shows its level', things[lamp].props.bgOpa === 232 && text(labels(lamp)[1]) === '50%' && text(labels(lamp)[0]) === 'Lamp', things[lamp].props);
ok('a player shows what it plays', text(labels(hifi)[0]) === 'Night Drive' && text(labels(hifi)[1]) === 'The Made Ups', labels(hifi).map(text));
P.onha(JSON.stringify({id: 1, type: 'event', event: {c: {'light.fake_lamp': {'+': {s: 'off'}, '-': {a: ['brightness']}}}}}));
ok('a change is followed: off, not lit', things[lamp].props.bgOpa === 38 && text(labels(lamp)[1]) === 'Off', things[lamp].props);
P.onha(JSON.stringify({id: 2, type: 'event', event: {result: '6:40|Saturday, November 28'}}));
const clock = boxOf('clock');
ok('the clock shows Home Assistant\'s time and date', text(labels(clock)[0]) === '6:40' && text(labels(clock)[1]) === 'Saturday, November 28', labels(clock).map(text));
sent.length = 0; handlers[lamp]('tap');
ok('a tap on a light toggles it', sent.length === 1 && sent[0].domain === 'homeassistant' && sent[0].service === 'toggle' && sent[0].target.entity_id === 'light.fake_lamp', sent);
sent.length = 0; handlers[boxOf('lock.fake_door')]('tap');
ok('a tap on a lock sends nothing', sent.length === 0, sent);
const buttons = Object.keys(things).filter(n => things[n].parent === +hifi && things[n].kind === 'box');
sent.length = 0; handlers[buttons[2]]('tap');
ok('a player\'s third button is next', buttons.length === 3 && sent[0].service === 'media_next_track' && sent[0].target.entity_id === 'media_player.fake_hifi', sent);
console.log(bad ? bad + ' failed' : 'all passed'); process.exit(bad ? 1 : 0);
