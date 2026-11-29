// The engine script for panels without a browser (web/mcu.js), run against a stand-in for the firmware's P object.
// Invented entities; nothing is sent anywhere.   node tests/mcu-test.js
'use strict';
const fs = require('fs'), vm = require('vm');
const things = {}, sent = [], logs = [], handlers = {};
let next = 1, fontAsked = null;
const P = {w: 1024, h: 600, firmware: 'test',
  make(kind, parent) { const n = next++; things[n] = {kind, parent, props: {}}; return n; },
  set(n, props) { Object.assign(things[n].props, props); },
  on(n, fn) { handlers[n] = fn; },
  del(n) { const gone = k => { for (const c in things) if (things[c].parent === +k) gone(c); delete things[k]; delete handlers[k]; }; gone(n); }, clear() { for (const k in things) delete things[k]; },
  send(text) { sent.push(JSON.parse(text)); }, log(text) { logs.push(text); },
  font(p) { fontAsked = p; return false; }, timer() { return 0; }, cancel() {}, now() { return Date.now(); }};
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
const nothingYet = sent.length === 0;
P.onha(JSON.stringify({type: 'auth_ok'}));
// which box belongs to which entity: boxes are made in design order, one per tile
const tileEntity = {}; { const order = design.pages.flatMap(p => p.tiles), boxes = Object.keys(things).filter(n => things[n].kind === 'box' && handlers[n] && labels(n).length === 2); boxes.forEach((n, i) => { tileEntity[n] = order[i].entity || order[i].type; }); }
ok('the font file of the theme is asked for: the first of the five when the theme names none', fontAsked === '/renderer/fonts/static/Inter-600.ttf', fontAsked);
ok('the design is drawn and reported', /drew 6 buttons, 1024x600/.test(logs[0] || ''), logs);
ok('nothing is sent before Home Assistant has let the panel in', nothingYet, sent);
ok('only the entities the design shows are asked for, and the clock', sent[0].type === 'subscribe_entities' && sent[0].entity_ids.length === 4 && sent[1].type === 'render_template', sent);
const SUB = sent[0].id, CLK = sent[1].id;
P.onha(JSON.stringify({id: SUB, type: 'event', event: {a: {'light.fake_lamp': {s: 'on', a: {brightness: 128, friendly_name: 'Fake Lamp'}}, 'media_player.fake_hifi': {s: 'playing', a: {media_title: 'Night Drive', media_artist: 'The Made Ups'}}, 'lock.fake_door': {s: 'locked', a: {}}}}}));
const lamp = boxOf('light.fake_lamp'), hifi = boxOf('media_player.fake_hifi');
ok('a light that is on is lit and shows its level', things[lamp].props.bgOpa === 232 && text(labels(lamp)[1]) === '50%' && text(labels(lamp)[0]) === 'Lamp', things[lamp].props);
ok('a player shows what it plays', text(labels(hifi)[0]) === 'Night Drive' && text(labels(hifi)[1]) === 'The Made Ups', labels(hifi).map(text));
P.onha(JSON.stringify({id: SUB, type: 'event', event: {c: {'light.fake_lamp': {'+': {s: 'off'}, '-': {a: ['brightness']}}}}}));
ok('a change is followed: off, not lit', things[lamp].props.bgOpa === 38 && text(labels(lamp)[1]) === 'Off', things[lamp].props);
P.onha(JSON.stringify({id: CLK, type: 'event', event: {result: '6:40|Saturday, November 28'}}));
const clock = boxOf('clock');
ok('the clock, which has no face, has its words in the text colour', things[clock].props.color === 0xffffff, things[clock].props);
ok('the clock shows Home Assistant\'s time and date', text(labels(clock)[0]) === '6:40' && text(labels(clock)[1]) === 'Saturday, November 28', labels(clock).map(text));
sent.length = 0; handlers[lamp]('tap');
ok('a tap on a light toggles it', sent.length === 1 && sent[0].domain === 'light' && sent[0].service === 'toggle' && sent[0].target.entity_id === 'light.fake_lamp', sent);
sent.length = 0; handlers[boxOf('lock.fake_door')]('tap');
const top = () => Object.keys(things).filter(n => things[n].parent === -1), within = (n, kind) => Object.keys(things).filter(k => { let p = things[k].parent; while (p > 0 && p !== +n) p = things[p].parent; return p === +n && things[k].kind === kind; });
// the signs on a popup's round buttons, left to right: children of a row in the order they were made, rows walked depth first
const headOrder = root => { const out = [], walk = n => Object.keys(things).filter(k => things[k].parent === +n).forEach(k => { if (things[k].kind === 'label' && /^[-]$/.test(things[k].props.text || '')) out.push(things[k].props.text); walk(k); }); walk(root); return out; };
// A touch on some words goes to what they sit on. On the screen a box takes a touch unless told not to (touch: false), and one lying over another hides it:
// so every later-made box under the same parent that takes touches and has no handler is in the way.
const press = (root, word) => { const l = within(root, 'label').find(k => things[k].props.text === word), target = things[l].parent;
  const cover = Object.keys(things).find(k => things[k].parent === +target && things[k].kind === 'box' && things[k].props.touch !== false && !handlers[k] && things[k].props.w >= 100 && things[k].props.x === 0 && things[k].props.y === 0);
  if (cover) throw new Error('a box lies over "' + word + '" and takes its touch'); handlers[target]('tap'); };
ok('a lock asks first and sends nothing', sent.length === 0 && top().length === 1 && within(top()[0], 'label').some(k => things[k].props.text === 'This will unlock Door. Are you sure?'), within(top()[0] || 0, 'label').map(text));
press(top()[0], 'Yes');
ok('yes unlocks a lock without a code', sent.length === 1 && sent[0].service === 'unlock' && sent[0].target.entity_id === 'lock.fake_door' && top().length === 0, sent);
P.onha(JSON.stringify({id: SUB, type: 'event', event: {c: {'lock.fake_door': {'+': {a: {code_format: 'number'}}}}}}));
sent.length = 0; handlers[boxOf('lock.fake_door')]('tap');
ok('a lock with a code asks for the code, not yes or no', within(top()[0], 'label').some(k => things[k].props.text === 'Enter PIN') && within(top()[0], 'label').some(k => things[k].props.text === 'Door'), within(top()[0], 'label').map(text));
press(top()[0], 'OK');
ok('OK without a code does nothing', sent.length === 0 && top().length === 1, sent);
['4', '2', 'OK'].forEach(k => press(top()[0], k));
ok('the code typed is sent with the unlock', sent.length === 1 && sent[0].service === 'unlock' && sent[0].service_data.code === '42' && top().length === 0, sent);
P.onha(JSON.stringify({id: SUB, type: 'event', event: {c: {'lock.fake_door': {'+': {s: 'unlocked'}, '-': {a: ['code_format']}}}}}));
sent.length = 0; handlers[boxOf('lock.fake_door')]('tap');
ok('locking a door that has no code asks nothing', sent.length === 1 && sent[0].service === 'lock' && top().length === 0, sent);
// a light with level, white and colour, in a group with one member
P.onha(JSON.stringify({id: SUB, type: 'event', event: {c: {'light.fake_lamp': {'+': {s: 'on', a: {brightness: 128, supported_color_modes: ['color_temp', 'hs'], color_mode: 'hs', hs_color: [120, 50], rgb_color: [128, 255, 128],
  min_color_temp_kelvin: 2000, max_color_temp_kelvin: 6500, effect_list: ['None', 'Rainbow'], effect: 'Rainbow', entity_id: ['light.fake_member']}}}}}}));
const asked = sent.filter(m => m.type === 'subscribe_entities').pop();
ok('the members of a group are asked for', asked && asked.entity_ids.join() === 'light.fake_member' && asked.id !== SUB, sent);
P.onha(JSON.stringify({id: asked.id, type: 'event', event: {a: {'light.fake_member': {s: 'on', a: {friendly_name: 'Lamp One', supported_color_modes: ['brightness'], brightness: 255}}}}}));
sent.length = 0; handlers[lamp]('tap');
const lp = top()[0], bars = within(lp, 'slider'), wheel = within(lp, 'wheel')[0], drop = within(lp, 'drop')[0];
ok('a light with colour opens its popup: two bars, the wheel, its effects, its member', sent.length === 0 && bars.length === 2 && wheel && drop && within(lp, 'label').some(k => things[k].props.text === 'One')
  && things[bars[0]].props.value === 50 && things[wheel].props.hue === 120 && things[wheel].props.sat === 50 && things[wheel].props.mark === true && things[bars[1]].props.mark === false
  && within(lp, 'label').some(k => things[k].props.text === '50%  #80FF80'), {bars: bars.map(b => things[b].props), wheel: things[wheel] && things[wheel].props, labels: within(lp, 'label').map(text)});
ok('at the head: power, then the cross last', headOrder(lp).join() === ',', headOrder(lp));
handlers[bars[0]]('release', 0, 0, 80);
ok('the level bar sends its value with a fade', sent[0].service === 'turn_on' && sent[0].service_data.brightness_pct === 80 && sent[0].service_data.transition === 0.3, sent);
sent.length = 0; handlers[wheel]('release', 220, 110);
ok('the wheel sends hue by angle and stops a running effect', sent[0].service_data.hs_color.join() === '90,100' && sent[0].service_data.effect === 'None', sent);
sent.length = 0; press(lp, 'One');
ok('a member opens by itself, with a way back', top().length === 1 && within(top()[0], 'label').some(k => things[k].props.text === 'Lamp One') && within(top()[0], 'label').some(k => things[k].props.text === ''), within(top()[0], 'label').map(text));
ok('a member: back, power, then the cross last', headOrder(top()[0]).join() === ',,', headOrder(top()[0]));
press(top()[0], '');
ok('back returns to the group', within(top()[0], 'wheel').length === 1, within(top()[0], 'label').map(text));
press(top()[0], '');
ok('the cross closes the popup', top().length === 0, top());
const buttons = Object.keys(things).filter(n => things[n].parent === +hifi && things[n].kind === 'box' && things[n].props.radius === -1);   // its three round buttons
sent.length = 0; handlers[buttons[2]]('tap');
ok('a player\'s third button is next', buttons.length === 3 && sent[0].service === 'media_next_track' && sent[0].target.entity_id === 'media_player.fake_hifi', sent);
// the other popups, each from an invented entity put on the lamp's tile
const open = (entity, state, attrs) => { P.onha(JSON.stringify({id: SUB, type: 'event', event: {a: {[entity]: {s: state, a: attrs}}}})); design.pages[0].tiles[1].entity = entity; design.pages[0].tiles[1].name = 'Thing'; };
const reopen = (entity, state, attrs) => {
  const d = JSON.parse(JSON.stringify(design)); d.pages[0].tiles[1] = {type: 'entity', x: 2, y: 12, w: 14, h: 11, entity, name: 'Thing'};
  P.ondesign(JSON.stringify(d)); P.onha(JSON.stringify({type: 'auth_ok'}));
  const sub = sent.filter(m => m.type === 'subscribe_entities').pop().id;
  P.onha(JSON.stringify({id: sub, type: 'event', event: {a: {[entity]: {s: state, a: attrs}}}}));
  const box = Object.keys(things).find(n => things[n].kind === 'box' && handlers[n] && within(n, 'label').some(k => things[k].props.text === 'Thing'));
  sent.length = 0; handlers[box]('tap');
  return top()[0];
};
let p = reopen('climate.fake_room', 'heat', {temperature: 21, current_temperature: 19.5, min_temp: 7, max_temp: 35, target_temp_step: 0.5, hvac_modes: ['off', 'heat', 'cool']});
ok('thermostat: one bar in half steps, its modes, and what it is at', within(p, 'slider').length === 1 && things[within(p, 'slider')[0]].props.value === 42 && within(p, 'drop').length === 1
  && within(p, 'label').some(k => things[k].props.text === 'Heat \u00b7 Now 19.5\u00b0 \u00b7 Set 21\u00b0') && things[within(p, 'drop')[0]].props.title === 'Mode: Heat', {labels: within(p, 'label').map(text), drop: things[within(p, 'drop')[0]].props});
handlers[within(p, 'slider')[0]]('release', 0, 0, 45);
ok('thermostat: its target is sent when the finger lets go', sent.length === 1 && sent[0].service === 'set_temperature' && sent[0].service_data.temperature === 22.5, sent);
sent.length = 0; handlers[within(p, 'drop')[0]]('value', 0, 0, 2);
ok('thermostat: a mode from its list', sent[0].service === 'set_hvac_mode' && sent[0].service_data.hvac_mode === 'cool', sent);
p = reopen('cover.fake_blind', 'open', {supported_features: 15, current_position: 60});
ok('blind: how far, and open, stop, close', within(p, 'slider').length === 1 && ['Open', 'Stop', 'Close'].every(w => within(p, 'label').some(k => things[k].props.text === w)) && within(p, 'label').some(k => things[k].props.text === 'Open \u00b7 60%'), within(p, 'label').map(text));
press(p, 'Stop');
ok('blind: stop', sent[0].service === 'stop_cover', sent);
p = reopen('cover.fake_garage', 'closed', {supported_features: 3, device_class: 'garage'});
ok('garage door: asks first', sent.length === 0 && within(p, 'label').some(k => things[k].props.text === 'This will open Thing. Are you sure?'), within(p, 'label').map(text));
press(p, 'No');
ok('garage door: no does nothing', sent.length === 0 && top().length === 0, sent);
p = reopen('fan.fake_fan', 'on', {supported_features: 15, percentage: 40, preset_modes: ['auto', 'sleep'], preset_mode: 'sleep', oscillating: true, direction: 'forward'});
ok('fan: speed, preset, oscillate, direction, power', within(p, 'slider').length === 1 && things[within(p, 'drop')[0]].props.title === 'Sleep' && ['Oscillate', 'Forward', '40%', '\uF011'].every(w => within(p, 'label').some(k => things[k].props.text === w)), within(p, 'label').map(text));
p = reopen('media_player.fake_tv', 'playing', {supported_features: 4 | 8 | 16 | 32 | 1 | 16384 | 2048 | 128 | 256, volume_level: 0.3, is_volume_muted: false, source_list: ['TV', 'Radio'], source: 'TV', media_title: 'Song', media_artist: 'Band'});
ok('player: what it plays, volume, pause shown while playing, its source', things[within(p, 'slider')[0]].props.value === 30 && within(p, 'label').some(k => things[k].props.text === 'Song \u00b7 Band')
  && within(p, 'label').some(k => things[k].props.text === '\uF04C') && things[within(p, 'drop')[0]].props.title === 'TV', within(p, 'label').map(text));
press(p, '\uF051');
ok('player: next', sent[0].service === 'media_next_track', sent);
p = reopen('alarm_control_panel.fake_alarm', 'armed_home', {supported_features: 3, code_format: 'number', code_arm_required: false});
ok('alarm: its modes, the one it is in lit', ['Arm away', 'Arm home', 'Disarm'].every(w => within(p, 'label').some(k => things[k].props.text === w)) && !within(p, 'label').some(k => things[k].props.text === 'Arm night'), within(p, 'label').map(text));
press(p, 'Arm away');
ok('alarm: arming where no code is wanted to arm sends at once', sent.length === 1 && sent[0].service === 'alarm_arm_away', sent);
sent.length = 0; press(p, 'Disarm');
ok('alarm: disarming asks for the code', sent.length === 0 && top().length === 2 && within(top()[1], 'label').some(k => things[k].props.text === 'Enter PIN'), top().map(n => within(n, 'label').map(text)));
['1', '2', 'OK'].forEach(k => press(top()[1], k));
ok('alarm: the code goes with the disarm', sent.length === 1 && sent[0].service === 'alarm_disarm' && sent[0].service_data.code === '12', sent);
p = reopen('vacuum.fake_robot', 'docked', {supported_features: 8192 | 16 | 32, fan_speed_list: ['low', 'high'], fan_speed: 'low'});
ok('vacuum: its actions and fan speed', ['Start', 'Dock'].every(w => within(p, 'label').some(k => things[k].props.text === w)) && !within(p, 'label').some(k => things[k].props.text === 'Pause') && things[within(p, 'drop')[0]].props.title === 'Low', within(p, 'label').map(text));
p = reopen('number.fake_level', '40', {min: 0, max: 200, step: 10, unit_of_measurement: 'ppm'});
handlers[within(p, 'slider')[0]]('release', 0, 0, 120);
ok('number: a bar over its range', sent[0].service === 'set_value' && sent[0].service_data.value === 120 && within(p, 'label').some(k => things[k].props.text === '120 ppm'), {sent, labels: within(p, 'label').map(text)});
// icons and pictures: the engine runs with the tablet's icon outlines in front of it
{ const things2 = {}, h2 = {}; let n2 = 1;
  const P2 = Object.assign({}, P, {make(kind, parent) { const n = n2++; things2[n] = {kind, parent, props: {}}; return n; }, set(n, props) { Object.assign(things2[n].props, props); }, on(n, fn) { h2[n] = fn; },
    del() {}, clear() { for (const k in things2) delete things2[k]; }, send(text) { sent.push(JSON.parse(text)); }});
  sent.length = 0;
  vm.runInNewContext(['var window = {};', fs.readFileSync(__dirname + '/../web/icons.js', 'utf8'), fs.readFileSync(__dirname + '/../web/mcu.js', 'utf8')].join(String.fromCharCode(10)), {P: P2});
  P2.ondesign(JSON.stringify(design)); P2.onha(JSON.stringify({type: 'auth_ok'}));
  const sub = sent.filter(m => m.type === 'subscribe_entities').pop().id, icons = Object.keys(things2).filter(n => things2[n].kind === 'icon' && things2[n].props.icon);
  ok('tiles carry their icons, in the colour of their words', icons.length >= 3 && icons.every(n => /^M/.test(things2[n].props.icon) && things2[n].props.size > 10), icons.map(n => things2[n].props.size));
  P2.onha(JSON.stringify({id: sub, type: 'event', event: {a: {'light.fake_lamp': {s: 'on', a: {}}, 'media_player.fake_hifi': {s: 'playing', a: {media_title: 'Song', entity_picture: '/api/media_player_proxy/media_player.fake_hifi?token=x'}}}}}));
  const lampIcon = Object.keys(things2).find(n => things2[n].kind === 'icon' && things2[things2[n].parent].props.bgOpa === 232), img = Object.keys(things2).find(n => things2[n].kind === 'image' && things2[n].props.src);   // the backdrop has a picture place of its own, empty here
  ok('a lit tile darkens its icon with its words', lampIcon && things2[lampIcon].props.tint === 0x2b1400, lampIcon && things2[lampIcon].props);
  ok('the tile of a player asks for the picture of what plays, at the size of its place', img && things2[img].props.src === '/api/media_player_proxy/media_player.fake_hifi?token=x' && things2[img].props.hidden === false && things2[img].props.w > 40 && things2[img].props.h > 40, img && things2[img].props);
}
// the media browser, from a player's picture
{ const d = JSON.parse(JSON.stringify(design)); P.ondesign(JSON.stringify(d)); P.onha(JSON.stringify({type: 'auth_ok'}));
  const sub = sent.filter(m => m.type === 'subscribe_entities').pop().id;
  P.onha(JSON.stringify({id: sub, type: 'event', event: {a: {'media_player.fake_hifi': {s: 'idle', a: {supported_features: 131072 | 4194304}}}}}));
  const art = Object.keys(things).find(n => things[n].kind === 'box' && handlers[n] && Object.keys(things).some(k => things[k].parent === +n && things[k].kind === 'image'));
  sent.length = 0; handlers[art]('tap');
  const asked = sent[0], pb = top()[0];
  ok('the picture of a player asks Home Assistant what it can play', asked && asked.type === 'media_player/browse_media' && asked.entity_id === 'media_player.fake_hifi', sent);
  P.onha(JSON.stringify({id: asked.id, type: 'result', success: true, result: {title: 'Media', children: [{title: 'Albums', can_expand: true, can_play: false, media_content_id: 'albums', media_content_type: 'albums'}, {title: 'Radio One', can_expand: false, can_play: true, media_content_id: 'r1', media_content_type: 'music', thumbnail: 'http://example.invalid/r1.jpg'}]}}));
  const titles = () => within(pb, 'label').map(text).filter(x => ['Albums', 'Radio One', 'Night Drive'].includes(x));
  ok('its folders and things are listed, with search where the player can search', titles().join() === 'Albums,Radio One' && within(pb, 'input').length === 1 && things[things[within(pb, 'input')[0]].parent].props.hidden === false
    && within(pb, 'image').some(n => things[n].props.src === 'http://example.invalid/r1.jpg'), {titles: titles(), images: within(pb, 'image').map(n => things[n].props.src)});
  sent.length = 0; press(pb, 'Albums');
  ok('a folder is opened by asking for it', sent[0].type === 'media_player/browse_media' && sent[0].media_content_id === 'albums', sent);
  P.onha(JSON.stringify({id: sent[0].id, type: 'result', success: true, result: {title: 'Albums', children: [{title: 'Night Drive', can_expand: true, can_play: true, media_content_id: 'al1', media_content_type: 'album'}]}}));
  ok('inside it: its things, the way back, and no search where it cannot be searched', titles().join() === 'Night Drive' && within(pb, 'label').some(k => things[k].props.text === '') && things[things[within(pb, 'input')[0]].parent].props.hidden === true
    && within(pb, 'label').some(k => things[k].props.text === 'Media › Albums'), within(pb, 'label').map(text));
  press(pb, '');
  sent.length = 0; press(pb, 'Radio One');
  ok('a thing that plays is played, and the browser closes', sent.length === 1 && sent[0].service === 'play_media' && sent[0].service_data.media_content_id === 'r1' && top().length === 0, sent);
  // more things than fit: whole rows, and two arrows to go through them
  handlers[art]('tap'); const pb2 = top()[0], many = Array.from({length: 40}, (_, i) => ({title: 'Thing ' + (i + 1), can_expand: false, can_play: true, media_content_id: 't' + i, media_content_type: 'music'}));
  P.onha(JSON.stringify({id: sent[sent.length - 1].id, type: 'result', success: true, result: {title: 'Media', children: many}}));
  const listed = () => within(pb2, 'label').map(text).filter(x => /^Thing \d+$/.test(x)), page1 = listed();
  press(pb2, '\uF078'); const page2 = listed();
  press(pb2, '\uF077'); const page3 = listed();
  ok('a long list is shown a page of whole rows at a time; the arrows go down and up', page1[0] === 'Thing 1' && page1.length < 40 && page1.length >= 10 && page2[0] === 'Thing ' + (page1.length + 1) && page3[0] === 'Thing 1', {page1: page1.length, page2: page2[0], page3: page3[0]});
  press(pb2, '\uF00D');
}
// a panel that follows a theme from the Workshop's library, with a saved button design on one tile and a backdrop picture
{ const d = JSON.parse(JSON.stringify(design));
  d.themeRec = {background: 'bg1', button: 'b1', backgrounds: [{id: 'bg1', color: '#102030', image: 'assets/hill.jpg', dim: 0.2}],
    buttons: [{id: 'b1', name: 'Plain', style: {fill: 'rgba(74,68,88,1)', fillTo: 'rgba(10,10,10,1)', fadeLen: 30, fillOn: 'rgba(208,188,255,1)', text: '#e8def8', textOn: '#381e72', radius: 20, border: 'rgba(0,0,0,0)', borderWidth: 0}},
      {id: 'b2', name: 'Neon', style: {fill: 'rgba(10,12,28,.72)', text: '#9ff3ff', radius: 10, border: 'rgba(0,229,255,.9)', borderWidth: 2, gap: 8}}]};
  d.pages[0].tiles[4].look = 'Neon';
  P.ondesign(JSON.stringify(d)); P.onha(JSON.stringify({type: 'auth_ok'}));
  const sub = sent.filter(m => m.type === 'subscribe_entities').pop().id;
  P.onha(JSON.stringify({id: sub, type: 'event', event: {a: {'light.fake_lamp': {s: 'off', a: {}}, 'lock.fake_door': {s: 'locked', a: {}}}}}));
  const tileOf = word => things[Object.keys(things).find(n => things[n].kind === 'box' && handlers[n] && labels(n).some(k => things[k].props.text === word))].props;
  const lampT = tileOf('Lamp'), doorT = tileOf('Door'), scr = Object.keys(things).map(n => things[n]).find(x => x.parent === 0), pics = Object.keys(things).map(n => things[n]).filter(x => x.kind === 'image' && x.props.src === '/assets/hill.jpg');
  ok('the button look of the theme: its colours, its fade over its own length, no border', lampT.bg === 0x4a4458 && lampT.grad === 0x0a0a0a && lampT.gradStop > 0 && lampT.gradStop < 255 && lampT.radius === 20 && lampT.borderW === 0 && lampT.color === 0xe8def8, lampT);
  ok('a saved button design by name on one tile: its own colours, border, corner and gap', doorT.bg === 0x0a0c1c && doorT.bgOpa === 184 && doorT.radius === 10 && doorT.borderW === 2 && doorT.border === 0x00e5ff && doorT.color === 0x9ff3ff && doorT.x === 840 && doorT.grad === undefined, doorT);
  ok('the backdrop: the colour of the theme, its picture, its dimming', scr.props.bg === 0x102030 && pics.length === 1 && pics[0].props.w === 1024 && Object.keys(things).some(n => things[n].props.bgOpa === 51 && things[n].props.touch === false), {bg: scr.props.bg, pics: pics.length});
  P.onha(JSON.stringify({id: sub, type: 'event', event: {c: {'light.fake_lamp': {'+': {s: 'on'}}}}}));
  ok('lit, it takes the lit colour and text of its look', tileOf('Lamp').bg === 0xd0bcff && tileOf('Lamp').color === 0x381e72, tileOf('Lamp'));
}
console.log(bad ? bad + ' failed' : 'all passed'); process.exit(bad ? 1 : 0);
