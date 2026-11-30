/* The engine for a panel without a browser: a screen on a microcontroller. The Workshop serves this file; the
 * panel's firmware pulls it and runs it, so the panel changes without a new firmware. It does what the engine page
 * does on a tablet, with the firmware's own drawing in place of a web page.
 *
 * The firmware gives one object, P: things on the screen (make, set, on, del, clear), Home Assistant's websocket
 * through the Workshop (send, onha), timers, and the panel's design (ondesign). See esp32/main/js.c. */
'use strict';
var S = {waiting: {}, states: {}, asked: {}, subs: {}, clockId: 0, design: null, tiles: [], pages: [], page: 0, id: 10, clock: ''};
// The icons are the tablet's own: one outline each, by the names Home Assistant uses. The Workshop puts them in front of this file.
var ICONS = (typeof window !== 'undefined' && window.HP_ICONS) || {};
var DOMAIN_ICON = {light: 'lightbulb', switch: 'power', fan: 'power', input_boolean: 'power', cover: 'garage', lock: 'lock', alarm_control_panel: 'shield', vacuum: 'robot-vacuum', lawn_mower: 'robot-vacuum',
  media_player: 'play', camera: 'video', scene: 'star', script: 'star', button: 'gesture-tap', input_button: 'gesture-tap', climate: 'thermometer', person: 'account-multiple', weather: 'weather-cloudy'};
var WHITE = 0xffffff, ON_TOP = 0xffde8c, ON_FOOT = 0xff8e42, ON_TEXT = 0x2b1400;

// ---------- Home Assistant ----------
var call = function (domain, service, entity, data) {
  P.send(JSON.stringify({id: S.id++, type: 'call_service', domain: domain, service: service, target: entity ? {entity_id: entity} : undefined, service_data: data || {}}));
};
/** The entities the design shows; a whole house is megabytes, a panel is a few dozen. */
function wanted() {
  var seen = {};
  S.design.pages.forEach(function (p) { p.tiles.forEach(function (t) {
    [t.entity].concat(t.entities || []).forEach(function (e) { if (e && e.indexOf('.') > 0) seen[e] = 1; });
  }); });
  if (((S.theme || {}).night || {}).mode) seen['sun.sun'] = 1;   // a theme with a night backdrop follows the sun
  return Object.keys(seen);
}
/** Home Assistant numbers every request; the answers to these carry the states. */
function watch(list) { var id = S.id++; S.subs[id] = 1; P.send(JSON.stringify({id: id, type: 'subscribe_entities', entity_ids: list})); }
function subscribe() {
  var list = wanted();
  S.subs = {}; S.asked = {};
  if (list.length) watch(list);
  // the time and the date are Home Assistant's, in its time zone and language; it sends a new line each minute
  S.clockId = S.id++;
  P.send(JSON.stringify({id: S.clockId, type: 'render_template', template: "{{ now().strftime('%-I:%M') }}|{{ now().strftime('%A, %B %-d') }}"}));
}
/** Asks Home Assistant something and calls back with its answer, or with nothing and its error. */
function ask(msg, then) { msg.id = S.id++; S.waiting[msg.id] = then; P.send(JSON.stringify(msg)); }
P.onha = function (text) {
  var m = JSON.parse(text), ev = m.event, k;
  if (m.type === 'result' && S.waiting[m.id]) { var then = S.waiting[m.id]; delete S.waiting[m.id]; return then(m.success ? m.result : null, m.error); }
  if (m.type === 'auth_ok') return S.design && subscribe();
  if (m.type !== 'event' || !ev) return;
  if (m.id === S.clockId) { S.clock = ev.result || ''; return S.tiles.forEach(function (t) { if (t.t.type === 'clock') show(t); }); }
  if (!S.subs[m.id]) return;
  var touched = {};
  for (k in ev.a || {}) { S.states[k] = {state: ev.a[k].s, attributes: ev.a[k].a || {}}; touched[k] = 1; }
  for (k in ev.c || {}) {
    var s = S.states[k] || (S.states[k] = {state: 'unavailable', attributes: {}}), plus = ev.c[k]['+'] || {}, minus = ev.c[k]['-'] || {}, a;
    if (plus.s !== undefined) s.state = plus.s;
    for (a in plus.a || {}) s.attributes[a] = plus.a[a];
    (minus.a || []).forEach(function (x) { delete s.attributes[x]; });
    touched[k] = 1;
  }
  (ev.r || []).forEach(function (x) { if (S.states[x]) { S.states[x].state = 'unavailable'; touched[x] = 1; } });
  S.tiles.forEach(function (t) { if (touched[t.t.entity]) show(t); });
  if (touched['sun.sun']) paintBack();
  members();
  if (pop && pop.redraw) pop.redraw();
};
/** A group of lights names its members. They are asked for too, so the group's popup can show each one. */
function members() {
  var more = [], k;
  for (k in S.states) (S.states[k].attributes.entity_id || []).forEach(function (m) { if (typeof m === 'string' && !S.states[m] && !S.asked[m]) { S.asked[m] = 1; more.push(m); } });
  if (more.length) watch(more);
}

// ---------- what a tile shows ----------
var ACTIVE = ['on', 'open', 'opening', 'playing', 'unlocked', 'home', 'heat', 'cool', 'heat_cool', 'auto', 'dry', 'fan_only', 'cleaning', 'mowing', 'active', 'triggered',
  'armed_home', 'armed_away', 'armed_night', 'armed_vacation', 'armed_custom_bypass'];
var words = function (s) { s = String(s).replace(/_/g, ' '); return s.charAt(0).toUpperCase() + s.slice(1); };
var domain = function (e) { return e ? e.split('.')[0] : ''; };
function show(x) {
  var t = x.t, s = t.entity ? S.states[t.entity] : null, name = t.name || t.text || '', line = '', lit = false, dom = domain(t.entity);
  var known = s && s.state !== 'unavailable' && s.state !== 'unknown';
  if (t.type === 'clock') { var p = S.clock.split('|'); name = p[0] || ''; line = p[1] || ''; }
  else if (s) {
    var a = s.attributes;
    if (!name) name = a.friendly_name || t.entity;
    line = words(s.state);
    if (dom === 'light' && s.state === 'on' && a.brightness) line = Math.round(a.brightness / 2.55) + '%';
    if (dom === 'sensor' || t.type === 'value') line = s.state + ' ' + (a.unit_of_measurement || '');
    if (dom === 'weather' && a.temperature != null) line = words(s.state) + '  ' + Math.round(a.temperature) + (a.temperature_unit || '');
    if (t.type === 'media' && a.media_title) { name = a.media_title; line = a.media_artist || ''; }
    lit = known && ACTIVE.indexOf(s.state) >= 0 && dom !== 'sensor' && dom !== 'weather';
  } else { if (!name) name = t.entity || t.label || ''; else line = t.label || ''; }
  P.set(x.n, {text: name});
  P.set(x.l, {text: line});
  if (!x.flat) {
    var face = lit ? x.on : x.off;
    // a button design may ask for a lit light's own colour and level in place of its lit look
    if (lit && x.lightState && dom === 'light') { var rgb = s.attributes.rgb_color || [255, 214, 170], br = (s.attributes.brightness || 255) / 255;
      face = {bg: (rgb[0] << 16) | (rgb[1] << 8) | rgb[2], bgOpa: Math.round(90 + 150 * br)}; }
    P.set(x.box, face);
    P.set(x.box, {color: lit ? x.textOn : x.text});
  }
  if (x.icon) P.set(x.icon, {tint: lit && !x.flat ? x.textOn : x.text});
  if (x.art) {
    var pic = (s && s.attributes.entity_picture) || '';
    if (pic !== x.pic) { x.pic = pic; P.set(x.art, {w: x.artW, h: x.artH, src: sized(pic, x.artW, x.artH), hidden: !pic}); P.set(x.sign, {hidden: !!pic}); }
  }
  P.set(x.box, {opa: s && !known ? Math.round(x.opa * .55) : x.opa});
  if (x.play) P.set(x.play, {text: s && s.state === 'playing' ? '' : ''});
}

// ---------- the popup: one box over the panel, closed by its cross, a touch beside it, or 30 quiet seconds ----------
var pop = null, signOf = {}, DARK = 0x1c1e2c, SYM = {power: '', close: '', left: '', ok: '', del: ''};
function popClose() { if (!pop) return; P.cancel(pop.timer); P.del(pop.back); pop = null; signOf = {}; }
function popTouch() { if (!pop) return; P.cancel(pop.timer); pop.timer = P.timer(popClose, 30000, false); }
/** A button with words on it; lit(true) gives it the look of something that is on. */
function mb(parent, text, fn, small) {
  var b = P.make('box', parent), l = P.make('label', b);
  P.set(b, {w: -1, h: -1, radius: 14, bg: WHITE, bgOpa: 36, pressOpa: 90, pad: small ? 10 : 14});
  P.set(l, {text: text, font: small ? 16 : 24, center: true});
  if (fn) P.on(b, function (what) { if (what === 'tap') { popTouch(); fn(); } });
  return b;
}
var lit = function (b, on) { P.set(b, on ? {bg: 0xffbe64, bgOpa: 235, color: ON_TEXT} : {bg: WHITE, bgOpa: 36, color: WHITE}); };
/** A round button with a sign on it, at the head of the popup. Buttons added later go left of the cross, in the order they are made. */
function rb(sign, fn, parent, size) {
  var b = P.make('box', parent || pop.tools), l = P.make('label', b);
  P.set(b, {w: size || 56, h: size || 56, radius: -1, bg: WHITE, bgOpa: 36, pressOpa: 90});
  P.set(l, {text: sign, font: size && size < 50 ? 20 : 24, center: true});
  signOf[b] = l;
  P.on(b, function (what) { if (what === 'tap') { popTouch(); fn(); } });
  return b;
}
/** Opens the box with a name at its head. flow is how what goes in it is laid out: 'row' or 'col'. */
function popOpen(title, flow) {
  popClose();
  var back = P.make('box', -1), box = P.make('box', back), head = P.make('box', box), names = P.make('box', head), name = P.make('label', names), sub = P.make('label', names);
  P.set(back, {x: 0, y: 0, w: P.w, h: P.h, bg: 0, bgOpa: 110, touch: true});
  P.on(back, function (what) { if (what === 'tap') popClose(); });
  P.set(box, {w: -1, h: -1, minW: 360, maxW: P.w - 32, center: true, bg: DARK, bgOpa: 250, radius: 24, pad: 26, gap: 20, flow: 'col', color: WHITE, font: 24, touch: true});
  P.on(box, function () { popTouch(); });   // a touch inside is not a touch beside, and it keeps the box open
  P.set(head, {w: -100, h: -1, flow: 'row', gap: 12});
  P.set(names, {w: -1, h: -1, flow: 'col', grow: 1});
  P.set(name, {text: title});
  P.set(sub, {text: '', font: 16, textOpa: 190});
  var tools = P.make('box', head);   // what a popup adds at its head sits here, so the cross stays last, in the corner
  P.set(tools, {w: -1, h: -1, flow: 'row', gap: 12});
  pop = {back: back, box: box, head: head, tools: tools, sub: sub, timer: P.timer(popClose, 30000, false), redraw: null};
  rb(SYM.close, popClose, head);
  var body = P.make('box', box);
  P.set(body, {w: -1, h: -1, flow: flow || 'row', gap: 24, middle: true});
  pop.body = body;
  return body;
}

// ---------- a question, and a code: their own box, over everything, as on a tablet ----------
var modal = 0;
function modalClose() { if (modal) P.del(modal); modal = 0; }
function modalOpen() {
  modalClose();
  modal = P.make('box', -1);
  var box = P.make('box', modal);
  P.set(modal, {x: 0, y: 0, w: P.w, h: P.h, bg: 0, bgOpa: 140, touch: true});
  P.on(modal, function (what) { if (what === 'tap') modalClose(); });
  P.set(box, {w: Math.min(460, P.w - 32), h: -1, center: true, bg: DARK, bgOpa: 250, radius: 24, pad: 28, gap: 22, flow: 'col', color: WHITE, font: 24, touch: true});
  return box;
}
/** The two buttons at the foot of a question, at its right: no, then yes. */
function answers(box, no, yes, run) {
  var row = P.make('box', box), gap = P.make('box', row);
  P.set(row, {w: -100, h: -1, flow: 'row', gap: 12});
  P.set(gap, {w: 1, h: 1, grow: 1});
  P.on(mb(row, no), function (what) { if (what === 'tap') modalClose(); });
  var y = mb(row, yes);
  lit(y, true);
  P.on(y, function (what) { if (what === 'tap') run(); });
}
function confirmBox(text, yes, no) {
  var box = modalOpen(), q = P.make('label', box);
  P.set(q, {text: text, w: Math.min(460, P.w - 32) - 56, h: -1, dots: false});
  answers(box, no || 'Cancel', 'Yes', function () { modalClose(); yes(); });
}
/** Asks for the code of a lock or an alarm. Home Assistant checks it: a wrong one comes back as its own message. */
function pinBox(name, ok) {
  var box = modalOpen(), inner = Math.min(460, P.w - 32) - 56, pin = '';
  var q = P.make('label', box), sub = P.make('label', box), line = P.make('box', box), dots = P.make('label', line), keys = P.make('box', box), kw = Math.floor((inner - 20) / 3);
  P.set(q, {text: 'Enter PIN'});
  P.set(sub, {text: name, font: 20, textOpa: 190});
  P.set(line, {w: -100, h: 40});
  P.set(dots, {text: '', font: 32, center: true});
  P.set(keys, {w: inner, h: -1, flow: 'wrap', gap: 10});
  ['1', '2', '3', '4', '5', '6', '7', '8', '9', '', '0', SYM.del].forEach(function (k) {
    var b = P.make('box', keys);
    P.set(b, {w: kw, h: 58, radius: 14});
    if (k === '') return;
    var l = P.make('label', b);
    P.set(b, {bg: WHITE, bgOpa: 36, pressOpa: 90});
    P.set(l, {text: k, font: 24, center: true});
    P.on(b, function (what) {
      if (what !== 'tap') return;
      pin = k === SYM.del ? pin.slice(0, -1) : (pin + k).slice(0, 12);
      P.set(dots, {text: pin.replace(/./g, '\u2022'), center: true});
    });
  });
  answers(box, 'Cancel', 'OK', function () { if (!pin) return; modalClose(); ok(pin); });
}
/** Locks, doors and alarms ask before they act: for the code where Home Assistant wants one, else yes or no (when
 *  there is a question to ask). A panel can switch the asking off (design.guard === false). */
function guard(name, question, needsCode, run) {
  if (S.design.guard === false) return run();
  if (needsCode) return pinBox(name, run);
  if (question) return confirmBox(question, run, 'No');
  run();
}
var withCode = function (code) { return code ? {code: code} : {}; };
var stateLabel = function (e) { var x = S.states[e]; return x ? words(x.state) : ''; };

// ---------- an alarm panel: one button for each mode it offers. Disarming asks first; arming asks only for a
// code, and only where Home Assistant wants one to arm. ----------
var ARM = [[2, 'arm_away', 'Arm away', 'armed_away'], [1, 'arm_home', 'Arm home', 'armed_home'], [4, 'arm_night', 'Arm night', 'armed_night'],
  [32, 'arm_vacation', 'Arm vacation', 'armed_vacation'], [16, 'arm_custom_bypass', 'Custom bypass', 'armed_custom_bypass'], [0, 'disarm', 'Disarm', 'disarmed']];
/** A column of buttons, each as wide as the column. */
function column(parent, width) { var c = P.make('box', parent); P.set(c, {w: width, h: -1, flow: 'col', gap: 10}); return c; }
function wide(col, text, fn) { var b = mb(col, text, fn); P.set(b, {w: -100}); return b; }
function alarmPop(e, name) {
  var body = popOpen(name, 'row'), modes = ARM.filter(function (m) { return !m[0] || ((S.states[e].attributes.supported_features || 0) & m[0]); }), col = column(body, 280);
  var btns = modes.map(function (m) { return wide(col, m[2], function () {
    var a = S.states[e].attributes, dis = m[1] === 'disarm';
    guard(name, dis ? 'This will disarm ' + name + '. Are you sure?' : null, !!a.code_format && (dis || a.code_arm_required !== false),
      function (code) { call('alarm_control_panel', 'alarm_' + m[1], e, withCode(code)); });
  }); });
  pop.redraw = function () { var x = S.states[e]; if (!x) return; modes.forEach(function (m, k) { lit(btns[k], x.state === m[3]); }); P.set(pop.sub, {text: stateLabel(e)}); };
  pop.redraw();
}

// ---------- other things with settings: the same popup, the same controls ----------
var LVL = [0xe9edf7, 0x2b2a33], TMP = [0xff8a66, 0xfff3c4, 0x8ec5ff];
var attr = function (e, k) { return S.states[e] ? S.states[e].attributes[k] : null; };
var cap = function (x) { return words(String(x)); };
/** A tall bar for one number from lo to hi. get() reads it from the house; set(v) sends it when the finger lets go
 *  (a thermostat or a blind is not sent every value on the way). Returns a function that redraws it and gives its value. */
function slider(parent, stops, lo, hi, step, get, set) {
  var n = P.make('slider', parent), k = step < 1 ? Math.round(1 / step) : 1, v = null, hold = 0;   // the bar counts in whole steps
  P.set(n, {w: 92, h: P.h < 520 ? 220 : 280, min: Math.round(lo * k), max: Math.round(hi * k), bar: true, stops: stops});
  P.on(n, function (what, x, y, val) {
    if (what !== 'value' && what !== 'release') return;
    v = Math.round(val / k / step) * step; v = +v.toFixed(2); hold = P.now() + 5000; popTouch();   // slow things take a few seconds to say they have arrived
    if (pop && pop.redraw) pop.redraw();
    if (what === 'release') set(v);
  });
  return function () {
    if (P.now() > hold) { var g = get(); v = g == null || isNaN(g) ? null : clamp(+g, lo, hi); P.set(n, {value: v == null ? Math.round(lo * k) : Math.round(v * k), mark: v != null}); }
    return v;
  };
}
/** A list in a well; label() is what the well says. */
function dropdown(parent, options, pick) {
  var n = P.make('drop', parent), list = options();
  P.set(n, {options: list.map(cap).join('\n')});
  P.on(n, function (what, x, y, val) { if (what === 'value') { popTouch(); pick(options()[val]); } });
  return {say: function (text) { P.set(n, {title: String(text).slice(0, 22)}); }};
}
function sideBox(body) { var c = P.make('box', body); P.set(c, {w: 220, h: -1, flow: 'col', gap: 14}); return c; }
function finish(redraw) { pop.redraw = function () { var line = redraw(); P.set(pop.sub, {text: line || ''}); }; pop.redraw(); }

/** A thermostat: the temperature it aims for (two bars where it keeps a room between two), and its modes. */
function climatePop(e, name) {
  var svc = function (x, data) { call('climate', x, e, data); }, body = popOpen(name, 'row');
  var a = S.states[e].attributes, lo = a.min_temp == null ? 7 : a.min_temp, hi = a.max_temp == null ? 35 : a.max_temp, step = a.target_temp_step || 1;
  var both = a.temperature == null && a.target_temp_low != null;
  var bars = both
    ? [slider(body, TMP, lo, hi, step, function () { return attr(e, 'target_temp_low'); }, function (v) { svc('set_temperature', {target_temp_low: v, target_temp_high: attr(e, 'target_temp_high')}); }),
      slider(body, TMP, lo, hi, step, function () { return attr(e, 'target_temp_high'); }, function (v) { svc('set_temperature', {target_temp_low: attr(e, 'target_temp_low'), target_temp_high: v}); })]
    : [slider(body, TMP, lo, hi, step, function () { return attr(e, 'temperature'); }, function (v) { svc('set_temperature', {temperature: v}); })];
  var lists = [], side = 0;
  var list = function (label, key, now, service, field) {
    if (!(a[key] || []).length) return;
    side = side || sideBox(body);
    lists.push([label, now, dropdown(side, function () { return attr(e, key) || []; }, function (x) { var d = {}; d[field] = x; svc(service, d); })]);
  };
  list('Mode', 'hvac_modes', function () { return S.states[e] && S.states[e].state; }, 'set_hvac_mode', 'hvac_mode');
  list('Fan', 'fan_modes', function () { return attr(e, 'fan_mode'); }, 'set_fan_mode', 'fan_mode');
  list('Preset', 'preset_modes', function () { return attr(e, 'preset_mode'); }, 'set_preset_mode', 'preset_mode');
  finish(function () {
    var x = S.states[e]; if (!x) return 'Not found';
    var set = bars.map(function (b) { return b(); }).filter(function (v) { return v != null; }).map(function (v) { return v + '\u00b0'; }).join(' \u2013 '), is = x.attributes.current_temperature;
    lists.forEach(function (l) { l[2].say(l[1]() ? l[0] + ': ' + cap(l[1]()) : l[0]); });
    return [cap(x.state), is != null ? 'Now ' + is + '\u00b0' : '', set ? 'Set ' + set : ''].filter(Boolean).join(' \u00b7 ');
  });
}
/** A blind, shade or awning: how far open (and how far tilted) where it can be set, and open, stop, close. */
function coverPop(e, name, dom) {
  dom = dom || 'cover';
  var svc = function (x, data) { call(dom, x, e, data); }, body = popOpen(name, 'row'), f = S.states[e].attributes.supported_features || 0, bars = [];
  if (f & 4) bars.push(slider(body, LVL, 0, 100, 1, function () { return attr(e, 'current_position'); }, function (v) { svc('set_' + dom + '_position', {position: v}); }));
  if (f & 128) bars.push(slider(body, LVL, 0, 100, 1, function () { return attr(e, 'current_tilt_position'); }, function (v) { svc('set_cover_tilt_position', {tilt_position: v}); }));
  var col = column(body, 170);
  [[1, 'open_' + dom, 'Open'], [8, 'stop_' + dom, 'Stop'], [2, 'close_' + dom, 'Close']].forEach(function (b) { if (f & b[0]) wide(col, b[2], function () { svc(b[1]); }); });
  finish(function () { if (!S.states[e]) return 'Not found'; var v = bars.map(function (b) { return b(); }); return [stateLabel(e), v[0] != null ? v[0] + '%' : ''].filter(Boolean).join(' \u00b7 '); });
}
/** A fan: its speed, and what else it has of presets, turning from side to side and direction. */
function fanPop(e, name) {
  var svc = function (x, data) { call('fan', x, e, data); }, body = popOpen(name, 'row'), a = S.states[e].attributes, f = a.supported_features || 0;
  var power = rb(SYM.power, function () { svc('toggle'); });
  var speed = f & 1 ? slider(body, LVL, 0, 100, a.percentage_step || 1, function () { return S.states[e] && S.states[e].state === 'on' ? attr(e, 'percentage') : 0; },
    function (v) { if (v > 0) svc('set_percentage', {percentage: v}); else svc('turn_off'); }) : null;
  var side = f & 14 ? sideBox(body) : 0;
  var preset = f & 8 && (a.preset_modes || []).length ? dropdown(side, function () { return attr(e, 'preset_modes') || []; }, function (x) { svc('set_preset_mode', {preset_mode: x}); }) : null;
  var osc = f & 2 ? wide(side, 'Oscillate', function () { svc('oscillate', {oscillating: !attr(e, 'oscillating')}); }) : 0, dirLabel = 0;
  if (f & 4) { var dir = P.make('box', side); dirLabel = P.make('label', dir);
    P.set(dir, {w: -100, h: -1, radius: 14, bg: WHITE, bgOpa: 36, pressOpa: 90, pad: 14}); P.set(dirLabel, {text: '', center: true});
    P.on(dir, function (what) { if (what === 'tap') { popTouch(); svc('set_direction', {direction: attr(e, 'direction') === 'reverse' ? 'forward' : 'reverse'}); } }); }
  finish(function () {
    var x = S.states[e]; if (!x) return 'Not found';
    var v = speed ? speed() : null, on = x.state === 'on';
    lit(power, on);
    if (preset) preset.say(x.attributes.preset_mode ? cap(x.attributes.preset_mode) : 'Preset');
    if (osc) lit(osc, !!x.attributes.oscillating);
    if (dirLabel) P.set(dirLabel, {text: x.attributes.direction === 'reverse' ? 'Reverse' : 'Forward', center: true});
    return on && v != null ? Math.round(v) + '%' : stateLabel(e);
  });
}
/** A player: what it plays, its volume, back, play or pause, on, mute, and where it plays from. Only what it has. */
function mediaPop(e, name) {
  var svc = function (x, data) { call('media_player', x, e, data); }, body = popOpen(name, 'row'), a = S.states[e].attributes, f = a.supported_features || 0;
  var power = f & 384 ? rb(SYM.power, function () { svc('toggle'); }) : 0;
  var vol = f & 4 ? slider(body, LVL, 0, 100, 1, function () { var v = attr(e, 'volume_level'); return v == null ? null : Math.round(v * 100); }, function (v) { svc('volume_set', {volume_level: v / 100}); }) : null;
  var side = sideBox(body), artBox = P.make('box', side), art = P.make('image', artBox), shown = null, row = P.make('box', side), play = 0, mute = 0;
  P.set(artBox, {w: 220, h: -1});
  P.set(art, {w: 220, h: 220, hidden: true});
  P.on(artBox, function (what) { if (what === 'tap' && f & 131072) browse(e, name); });
  // up to four buttons share the column's 220: sized so that all of them fit
  var count = (f & 16 ? 1 : 0) + (f & 16385 ? 1 : 0) + (f & 32 ? 1 : 0) + (f & 8 ? 1 : 0), bs = Math.min(56, Math.floor((220 - (count - 1) * 10) / (count || 1)));
  P.set(row, {w: -100, h: -1, flow: 'row', gap: 10, middle: true});
  if (f & 16) rb('\uF048', function () { svc('media_previous_track'); }, row, bs);
  if (f & 16385) play = rb('\uF04B', function () { svc('media_play_pause'); }, row, bs);
  if (f & 32) rb('\uF051', function () { svc('media_next_track'); }, row, bs);
  if (f & 8) mute = rb('\uF026', function () { svc('volume_mute', {is_volume_muted: !attr(e, 'is_volume_muted')}); }, row, bs);
  var src = f & 2048 && (a.source_list || []).length ? dropdown(side, function () { return attr(e, 'source_list') || []; }, function (x) { svc('select_source', {source: x}); }) : null;
  var mode = f & 65536 && (a.sound_mode_list || []).length ? dropdown(side, function () { return attr(e, 'sound_mode_list') || []; }, function (x) { svc('select_sound_mode', {sound_mode: x}); }) : null;
  var playSign = play ? signOf[play] : 0;
  finish(function () {
    var x = S.states[e]; if (!x) return 'Not found';
    var t = x.attributes, pic = t.entity_picture || '';
    if (pic !== shown) { shown = pic; P.set(art, {w: 220, h: 220, src: sized(pic, 220, 220), hidden: !pic}); }
    if (vol) vol();
    if (power) lit(power, x.state !== 'off' && x.state !== 'standby');
    if (playSign) P.set(playSign, {text: x.state === 'playing' ? '\uF04C' : '\uF04B', center: true});
    if (mute) lit(mute, !!t.is_volume_muted);
    if (src) src.say(t.source || 'Source');
    if (mode) mode.say(t.sound_mode || 'Sound mode');
    return [t.media_title, t.media_artist].filter(Boolean).join(' \u00b7 ') || cap(x.state);
  });
}
/** A number that can be set: one bar over its range. */
function numberPop(e, name, dom) {
  var body = popOpen(name, 'row'), a = S.states[e].attributes, lo = a.min == null ? 0 : a.min, hi = a.max == null ? 100 : a.max;
  var bar = slider(body, LVL, lo, hi, a.step || 1, function () { return S.states[e] ? parseFloat(S.states[e].state) : null; }, function (v) { call(dom, 'set_value', e, {value: v}); });
  finish(function () { if (!S.states[e]) return 'Not found'; var v = bar(), u = S.states[e].attributes.unit_of_measurement; return v == null ? stateLabel(e) : v + (u ? (u.length > 2 ? ' ' : '') + u : ''); });
}
/** Something whose controls are a few plain actions: a robot vacuum, a mower, a timer, a counter. more(body) may add to it. */
function listPop(e, name, dom, acts, more) {
  var body = popOpen(name, 'row'), col = column(body, 280);
  acts.forEach(function (a) { wide(col, a[1], function () { call(dom, a[0], e); }); });
  var extra = more ? more(body) : null;
  finish(function () { if (!S.states[e]) return 'Not found'; if (extra) extra(); return stateLabel(e); });
}
/** One level and a list of modes, with or without a power button: a humidifier, a water heater. */
function levelPop(e, name, dom, key, loKey, hiKey, lo0, hi0, setSvc, unit, listKey, modeKey, modeSvc, modeField, withPower) {
  var svc = function (x, data) { call(dom, x, e, data); }, body = popOpen(name, 'row'), a = S.states[e].attributes;
  var btn = withPower ? rb(SYM.power, function () { svc('toggle'); }) : 0;
  var bar = slider(body, key === 'temperature' ? TMP : LVL, a[loKey] == null ? lo0 : a[loKey], a[hiKey] == null ? hi0 : a[hiKey], a.target_temp_step || 1, function () { return attr(e, key); },
    function (v) { var d = {}; d[key] = v; svc(setSvc, d); });
  var modes = (a[listKey] || []).length ? dropdown(sideBox(body), function () { return attr(e, listKey) || []; }, function (x) { var d = {}; d[modeField] = x; svc(modeSvc, d); }) : null;
  finish(function () {
    var x = S.states[e]; if (!x) return 'Not found'; var v = bar();
    if (btn) lit(btn, x.state === 'on');
    if (modes) modes.say(x.attributes[modeKey] ? cap(x.attributes[modeKey]) : 'Mode');
    return [cap(x.state), v != null ? v + unit : ''].filter(Boolean).join(' \u00b7 ');
  });
}
/** A choice: its options, the one in use lit. */
function choicePop(e, name, dom) {
  var body = popOpen(name, 'row'), col = column(body, 280), opts = S.states[e].attributes.options || [];
  var btns = opts.map(function (o) { return wide(col, o, function () { call(dom, 'select_option', e, {option: o}); }); });
  finish(function () { var x = S.states[e]; if (!x) return 'Not found'; opts.forEach(function (o, k) { lit(btns[k], x.state === o); }); return ''; });
}

// ---------- a light, as on a tablet. Left to right: level, warm to cool white, the colour wheel with the light's
// effects under it; the lights of a group under those. Only what the light has. A value follows the finger and is
// sent on the way, and setting one switches an off light on at that value. ----------
var COLOUR = ['hs', 'xy', 'rgb', 'rgbw', 'rgbww'], NONE = /^(off|none)$/i;
function lightCan(e) {
  var a = (S.states[e] || {attributes: {}}).attributes, m = a.supported_color_modes || [];
  return {dim: m.some(function (x) { return x !== 'onoff'; }), ct: m.indexOf('color_temp') >= 0 || m.indexOf('rgbww') >= 0,
    colour: m.some(function (x) { return COLOUR.indexOf(x) >= 0; }), fx: (a.effect_list || []).length > 0};
}
var clamp = function (v, lo, hi) { return Math.max(lo, Math.min(hi, v)); };
function lightPop(e, name, up) {
  var can = lightCan(e), a0 = S.states[e].attributes, lo = a0.min_color_temp_kelvin || 2000, hi = a0.max_color_temp_kelvin || 6500;
  var v = {on: false, bri: 0, k: lo, h: 0, s: 0, white: true}, hold = 0, last = 0, later = -1;   // what the controls show
  var body = popOpen(name, 'row'), barH = P.h < 520 ? 220 : 280;
  // Each step fades into the next, so a drag reads as one smooth change. A step is sent at most every 300 ms on
  // the way, and always when the finger lets go.
  var send = function (data, now) {
    var go = function () { last = P.now(); data.transition = 0.3; call('light', 'turn_on', e, data); };
    hold = P.now() + 2000; popTouch(); P.cancel(later); later = -1;
    if (now || P.now() - last > 300) go(); else later = P.timer(go, 300, false);
  };
  // a new white or colour would not show under a running effect: the light's own "no effect" goes with it
  var tune = function (data, now) {
    var a = S.states[e].attributes, none = (a.effect_list || []).filter(function (x) { return NONE.test(x); })[0];
    if (a.effect && none && !NONE.test(a.effect)) data.effect = none;
    send(data, now);
  };
  if (up) rb(SYM.left, up);   // opened from a group's popup: a way back to the group, left of power
  var power = rb(SYM.power, function () { call('light', 'toggle', e); });
  var bri = P.make('slider', body), ct = can.ct ? P.make('slider', body) : 0;
  P.set(bri, {w: 92, h: barH, min: 0, max: 100, bar: true, stops: [0xfff3c4, 0x2b2a33]});
  if (ct) P.set(ct, {w: 92, h: barH, min: lo, max: hi, bar: true, stops: [0xbcd8ff, 0xffffff, 0xffb060]});
  var side = can.colour || can.fx ? P.make('box', body) : 0, wheel = 0, fx = 0;
  if (side) P.set(side, {w: 220, h: -1, flow: 'col', gap: 14});
  if (can.colour) wheel = P.make('wheel', side);
  if (can.fx) { fx = P.make('drop', side); P.set(fx, {options: (a0.effect_list || []).join('\n')}); }
  var place = function () {
    P.set(bri, {value: v.on ? v.bri : 0});
    // the mark sits on whichever of the two the light is using: the white bar or the colour wheel
    if (ct) P.set(ct, {value: v.k, mark: v.white});
    if (wheel) P.set(wheel, {hue: v.h, sat: v.s, mark: !(v.white && ct)});
  };
  P.on(bri, function (what, x, y, val) { if (what !== 'value' && what !== 'release') return; v.bri = Math.max(1, val); v.on = true; send({brightness_pct: v.bri}, what === 'release'); });
  if (ct) P.on(ct, function (what, x, y, val) { if (what !== 'value' && what !== 'release') return; v.k = Math.round(val / 50) * 50; v.white = v.on = true; if (wheel) P.set(wheel, {mark: false}); P.set(ct, {mark: true}); tune({color_temp_kelvin: v.k}, what === 'release'); });
  if (wheel) P.on(wheel, function (what, x, y) {
    if (what !== 'press' && what !== 'drag' && what !== 'release') return;
    var px = x / 220, py = y / 220;
    v.h = Math.round((Math.atan2(px - 0.5, 0.5 - py) * 180 / Math.PI + 360) % 360);
    v.s = Math.round(Math.min(1, Math.sqrt((px - 0.5) * (px - 0.5) + (py - 0.5) * (py - 0.5)) * 2) * 100);
    v.white = false; v.on = true; place();
    tune({hs_color: [v.h, v.s]}, what === 'release');
  });
  if (fx) P.on(fx, function (what, x, y, val) { if (what === 'value') { popTouch(); call('light', 'turn_on', e, {effect: (S.states[e].attributes.effect_list || [])[val]}); } });
  // A group Home Assistant knows the members of: each one under the controls, to open by itself.
  var mem = (Array.isArray(a0.entity_id) ? a0.entity_id : []).filter(function (m) { return S.states[m]; }), chips = [];
  if (mem.length) {
    var row = P.make('box', pop.box);
    P.set(row, {w: -100, h: -1, flow: 'wrap', gap: 10});
    mem.forEach(function (m) {
      var full = S.states[m].attributes.friendly_name || m, short = full.indexOf(name) === 0 && full.length > name.length ? full.slice(name.length).replace(/^ /, '') : full;
      chips.push(mb(row, short, function () {
        var ms = S.states[m];
        if (!ms || ms.state === 'unavailable') return;
        // one of the group's lights by itself, with a way back here; a light that only switches, switches
        if (domain(m) === 'light' && lightCan(m).dim) lightPop(m, full, function () { lightPop(e, name, up); }); else call('homeassistant', 'toggle', m);
      }, true));
    });
  }
  pop.redraw = function () {
    var s = S.states[e]; if (!s) return;
    var a = s.attributes, on = s.state === 'on', white = a.color_mode === 'color_temp' || !can.colour, more = '';
    if (P.now() > hold) {
      v.on = on; v.bri = a.brightness ? Math.round(a.brightness / 2.55) : 0; v.white = white;
      if (a.color_temp_kelvin) v.k = clamp(a.color_temp_kelvin, lo, hi);
      if (a.hs_color) { v.h = Math.round(a.hs_color[0]); v.s = Math.round(a.hs_color[1]); }
      place();
    }
    lit(power, on);
    if (fx) { var at = (a.effect_list || []).indexOf(a.effect); if (on && a.effect && !NONE.test(a.effect) && at >= 0) P.set(fx, {title: null, selected: at}); else P.set(fx, {title: 'Effect'}); }
    chips.forEach(function (c, k) { var ms = S.states[mem[k]]; lit(c, !!ms && ACTIVE.indexOf(ms.state) >= 0); P.set(c, {opa: !ms || ms.state === 'unavailable' ? 128 : 255}); });
    // beside the level: the white a tunable light is at, or its colour as a hex code
    if (on && white && a.color_temp_kelvin) more = a.color_temp_kelvin + 'K';
    else if (on && can.colour && a.rgb_color) more = '#' + a.rgb_color.map(function (n) { return ('0' + n.toString(16)).slice(-2); }).join('').toUpperCase();
    P.set(pop.sub, {text: [on ? (a.brightness ? Math.round(a.brightness / 2.55) + '%' : 'On') : words(s.state), more].filter(Boolean).join('  ')});
  };
  pop.redraw();
}

// ---------- what a player can play, as Home Assistant lists it for that player: folders that open, and things that
// play. A folder that can also be played whole (an album, a playlist) carries a play button of its own. Playing
// closes it. Search is Home Assistant's: the line to type in shows only where Home Assistant says this folder can be
// searched, or that this player can search at all. ----------
/** A picture at the size it is shown: the Workshop fetches it, makes it that small and keeps it, so a cover of
 *  half a megabyte is not pulled for every square of a list. A firmware from before that takes it as it is. */
function sized(p, w, h) {
  return p && P.kept && /^(https?:|\/api\/)/.test(p) ? '/api/picture?w=' + w + '&h=' + h + '&src=' + encodeURIComponent(p) : p;
}
/** Where a picture is: a whole address is used as it is; a path of Home Assistant's is signed by Home Assistant first. */
function picture(p, w, h, use) {
  if (!p) return;
  if (P.kept) return use(sized(p, w, h));
  if (/^https?:/.test(p) || /^\/api\/(media_player_proxy|brands|camera_proxy)\//.test(p)) return use(p);
  ask({type: 'auth/sign_path', path: p, expires: 3600}, function (r) { if (r && r.path) use(r.path); });
}
function browse(e, name) {
  var W = Math.min(900, P.w - 32), inner = W - 52, body = popOpen(name, 'col'), trail = [], alive = pop, first = 0;
  // The list is shown in whole rows, as many as fit; two arrows at its right go up and down through them. A screen
  // like this one is slow to follow a finger, so nothing here is dragged.
  // Two rows where the screen is high enough for them: the pictures are sized by the height left under the head and the search line.
  var gw = inner - 72, room = P.h - 262, most = gw > 700 ? 142 : 132, tile = Math.max(88, Math.min(most, Math.floor(room / 2) - 58));
  var cols = Math.max(2, Math.floor((gw + 16) / (tile + 16))), rowH = tile + 58, rows = Math.max(1, Math.floor(room / rowH)), per = cols * rows;
  P.set(pop.box, {w: W, minW: 0});
  P.set(body, {w: -100, gap: 14});
  var bar = P.make('box', body), field = P.make('input', bar), go = mb(bar, 'Search'), area = P.make('box', body), grid = 0, back = 0, up = 0, down = 0;
  P.set(bar, {w: -100, h: -1, flow: 'row', gap: 12, hidden: true});
  P.set(field, {w: inner - 150, h: 52, hint: 'Search'});
  P.set(area, {w: inner, h: rows * rowH});
  var arrow = function (sign, y, step) {
    var n = P.make('box', area), l = P.make('label', n);
    P.set(n, {x: inner - 56, y: y, w: 56, h: 56, radius: -1, bg: WHITE, bgOpa: 36, pressOpa: 90});
    P.set(l, {text: sign, font: 24, center: true});
    P.on(n, function (what) { if (what !== 'tap') return; popTouch(); var at = trail[trail.length - 1], count = (at.children || []).length, to = first + step * per; if (to >= 0 && to < count) { first = to; page(); } });
    return n;
  };
  up = arrow('\uF077', 0, -1); down = arrow('\uF078', rows * rowH - 56 - (rowH - tile - 46), 1);
  var find = function () {
    var q = P.text(field).trim(), at = trail[trail.length - 1];
    if (!q || !at) return;
    var msg = {type: 'media_player/search_media', entity_id: e, search_query: q};
    if (at.can_search && at.media_content_id) { msg.media_content_id = at.media_content_id; msg.media_content_type = at.media_content_type; if (at.search_media_classes) msg.media_filter_classes = at.search_media_classes; }
    ask(msg, function (r) { if (pop !== alive) return; trail.push({title: q, children: (r && r.result) || [], found: true}); P.set(field, {text: ''}); show(); });
  };
  P.on(go, function (what) { if (what === 'tap') { popTouch(); find(); } });
  P.on(field, function (what) { if (what === 'value') find(); });
  /** The rows in view: the things from "first" on, each in its place. */
  var page = function () {
    var at = trail[trail.length - 1], kids = at.children || [];
    if (grid) P.del(grid);
    grid = P.make('box', area);
    P.set(grid, {x: 0, y: 0, w: gw, h: rows * rowH});
    P.set(up, {opa: first > 0 ? 255 : 70}); P.set(down, {opa: first + per < kids.length ? 255 : 70});
    P.set(up, {hidden: kids.length <= per}); P.set(down, {hidden: kids.length <= per});
    kids.slice(first, first + per).forEach(function (c, k) {
      var it = P.make('box', grid), th = P.make('box', it), sign = P.make('icon', th), img = P.make('image', th), nm = P.make('label', it);
      P.set(it, {x: (k % cols) * (tile + 16), y: Math.floor(k / cols) * rowH, w: tile, h: tile + 46});
      P.set(th, {x: 0, y: 0, w: tile, h: tile, radius: 16, clip: true, bg: WHITE, bgOpa: 26, border: WHITE, borderW: 1, borderOpa: 70, touch: false});   // lets the touch through to the thing it lies on
      var icon = c.can_expand ? 'M3 5h7l2 2.5h9V19H3z' : ICONS.play;   // a folder, as the tablet draws one
      if (icon) P.set(sign, {size: Math.floor(tile * .38), icon: icon, tint: WHITE, opa: 140, center: true});
      P.set(img, {x: 0, y: 0, w: tile, h: tile, hidden: true});
      P.set(nm, {x: 0, y: tile + 8, w: tile, h: 38, text: c.title || '', font: 16, dots: true, scroll: true});
      var shown = grid;
      picture(c.thumbnail, tile, tile, function (url) { if (pop === alive && grid === shown) P.set(img, {w: tile, h: tile, src: url, hidden: false}); });
      var play = function () { call('media_player', 'play_media', e, {media_content_id: c.media_content_id, media_content_type: c.media_content_type}); popClose(); };
      P.on(it, function (what) { if (what !== 'tap') return; popTouch(); if (c.can_expand) open(c); else if (c.can_play) play(); });
      if (c.can_expand && c.can_play) {
        var pb = P.make('box', it), ps = P.make('label', pb);
        P.set(pb, {x: tile - 50, y: 8, w: 42, h: 42, radius: -1, bg: DARK, bgOpa: 225, pressOpa: 255});
        P.set(ps, {text: '\uF04B', font: 16, center: true});
        P.on(pb, function (what) { if (what === 'tap') play(); });
      }
    });
  };
  var show = function () {
    var at = trail[trail.length - 1];
    if (back) { P.del(back); back = 0; }
    if (trail.length > 1) back = rb(SYM.left, function () { if (trail.length > 1) { trail.pop(); show(); } });
    P.set(bar, {hidden: !!at.found || !(at.can_search || (trail.length === 1 && (attr(e, 'supported_features') || 0) & 4194304))});
    P.set(pop.sub, {text: trail.map(function (n) { return n.title; }).filter(Boolean).join(' \u203a ')});
    first = 0;
    page();
  };
  var open = function (c) {
    var msg = {type: 'media_player/browse_media', entity_id: e};
    if (c) { msg.media_content_id = c.media_content_id; msg.media_content_type = c.media_content_type; }
    // a folder seen before is shown at once from the panel's card, and set right when Home Assistant has answered
    var name = 'browse ' + e + ' ' + (c ? c.media_content_type + ' ' + c.media_content_id : ''), had = P.kept ? P.kept(name) : '', old = null;
    if (had) { try { old = JSON.parse(had); } catch (x) { old = null; } }
    if (old) { trail.push(old); show(); }
    ask(msg, function (node, err) {
      if (pop !== alive) return;
      if (!node) { if (!trail.length) popClose(); return; }
      var text = JSON.stringify(node), k = trail.indexOf(old);
      if (!old) { trail.push(node); show(); }
      else if (text !== had && k >= 0) {
        trail[k] = node;
        if (k === trail.length - 1) { var at = first; show(); if (at && at < (node.children || []).length) { first = at; page(); } }
      }
      if (P.keep && text !== had) P.keep(name, text);
    });
  };
  open();
}

// ---------- what a touch does, by what the thing is ----------
var DOORS = ['garage', 'door', 'gate'];
function act(e, name) {
  var dom = domain(e), s = S.states[e];
  if (!s || s.state === 'unavailable') return;
  var a = s.attributes, nm = name || a.friendly_name || e, f = a.supported_features || 0;
  var has = function (list) { return list.filter(function (x) { return f & x[0]; }).map(function (x) { return x.slice(1); }); };
  if (dom === 'light') return lightCan(e).dim ? lightPop(e, nm) : call('light', 'toggle', e);   // nothing to set on an on/off light: it switches
  if (dom === 'lock') {
    var unlock = s.state === 'locked';   // locking a door that has no code needs no question
    return guard(nm, unlock ? 'This will unlock ' + nm + '. Are you sure?' : null, !!a.code_format, function (code) { call('lock', unlock ? 'unlock' : 'lock', e, withCode(code)); });
  }
  if (dom === 'cover' && DOORS.indexOf(a.device_class) >= 0) {
    var open = s.state !== 'open' && s.state !== 'opening';
    return guard(nm, 'This will ' + (open ? 'open' : 'close') + ' ' + nm + '. Are you sure?', false, function () { call('cover', open ? 'open_cover' : 'close_cover', e); });
  }
  if (dom === 'alarm_control_panel') return alarmPop(e, nm);
  if (dom === 'climate') return climatePop(e, nm);
  if (dom === 'media_player') return mediaPop(e, nm);
  // a blind or a fan with something to set opens its controls; one that only opens and closes, or switches, does that
  if (dom === 'cover') return f & 140 ? coverPop(e, nm) : call('cover', s.state === 'open' || s.state === 'opening' ? 'close_cover' : 'open_cover', e);
  if (dom === 'fan' && f & 15) return fanPop(e, nm);
  if (dom === 'valve') return f & 12 ? coverPop(e, nm, 'valve') : call('valve', s.state === 'open' || s.state === 'opening' ? 'close_valve' : 'open_valve', e);
  if (dom === 'number' || dom === 'input_number') return numberPop(e, nm, dom);
  if (dom === 'select' || dom === 'input_select') return choicePop(e, nm, dom);
  if (dom === 'counter') return listPop(e, nm, dom, [['increment', 'Increment'], ['decrement', 'Decrement'], ['reset', 'Reset']]);
  if (dom === 'timer') return listPop(e, nm, dom, [['start', 'Start'], ['pause', 'Pause'], ['cancel', 'Cancel'], ['finish', 'Finish']]);
  if (dom === 'lawn_mower') return listPop(e, nm, dom, has([[1, 'start_mowing', 'Start'], [2, 'pause', 'Pause'], [4, 'dock', 'Dock']]));
  if (dom === 'vacuum') return listPop(e, nm, dom, has([[8192, 'start', 'Start'], [4, 'pause', 'Pause'], [8, 'stop', 'Stop'], [16, 'return_to_base', 'Dock'], [512, 'locate', 'Locate']]),
    f & 32 && (a.fan_speed_list || []).length ? function (body) {
      var d = dropdown(sideBox(body), function () { return attr(e, 'fan_speed_list') || []; }, function (x) { call('vacuum', 'set_fan_speed', e, {fan_speed: x}); });
      return function () { d.say(attr(e, 'fan_speed') ? cap(attr(e, 'fan_speed')) : 'Fan speed'); };
    } : null);
  if (dom === 'humidifier') return levelPop(e, nm, dom, 'humidity', 'min_humidity', 'max_humidity', 0, 100, 'set_humidity', '%', 'available_modes', 'mode', 'set_mode', 'mode', true);
  if (dom === 'water_heater') return levelPop(e, nm, dom, 'temperature', 'min_temp', 'max_temp', 30, 60, 'set_temperature', '\u00b0', 'operation_list', 'operation_mode', 'set_operation_mode', 'operation_mode', false);
  // loud, or not undone with a second touch: these ask whatever the panel's lock setting says
  if (dom === 'siren' && s.state !== 'on') return confirmBox('This will sound ' + nm + '. Are you sure?', function () { call('siren', 'turn_on', e); }, 'No');
  if (dom === 'update') return s.state === 'on' ? confirmBox('This will install the update for ' + nm + '. Are you sure?', function () { call('update', 'install', e); }, 'No') : null;
  // typed values and remote controls are not on this kind of panel yet: text, time, date, remote
  if (['text', 'input_text', 'time', 'date', 'datetime', 'input_datetime', 'remote'].indexOf(dom) >= 0) return;
  if (dom === 'scene' || dom === 'script') return call(dom, 'turn_on', e);
  if (dom === 'button' || dom === 'input_button') return call(dom, 'press', e);
  if (['sensor', 'binary_sensor', 'weather', 'person', 'sun', 'camera', 'calendar', 'todo', 'device_tracker', 'zone'].indexOf(dom) >= 0) return;   // nothing to operate
  call('homeassistant', 'toggle', e);
}
function tap(x) {
  var t = x.t;
  if (t.type === 'nav') return S.design.pages.forEach(function (p, k) { if (p.id === t.page) page(k); });
  if (t.type === 'action' && t.service) { var p = t.service.split('.'); return call(p[0], p[1], t.entity); }
  if (t.entity) act(t.entity, t.name);
}
function page(k) {
  if (k < 0 || k >= S.pages.length) return;
  S.pages.forEach(function (n, i) { P.set(n, {hidden: i !== k}); });
  S.page = k;
}

// ---------- building ----------
/** "#rrggbb" or "rgba(r,g,b,a)", as the editor writes a colour: [0xRRGGBB, 0 to 255]. */
function colour(s, fallback) {
  var m;
  if (!s) return fallback;
  if (s.charAt(0) === '#') return [parseInt(s.slice(1, 7), 16), 255];
  if ((m = /rgba?\(([\d.]+),\s*([\d.]+),\s*([\d.]+)(?:,\s*([\d.]+))?\)/.exec(s))) return [(+m[1] << 16) | (+m[2] << 8) | +m[3], m[4] === undefined ? 255 : Math.round(+m[4] * 255)];
  return fallback;
}
// ---------- the look ----------
/** A panel either carries its own look, or follows a theme from the Workshop's library. The theme arrives beside
 *  the design and is folded in here, so changing a theme changes every panel that follows it. */
function resolveTheme(d, rec) {
  var own = d.theme || {}, k;
  if (!rec) { var plain = {looks: {}}; for (k in own) plain[k] = own[k]; return plain; }
  var bgs = rec.backgrounds || [], btns = rec.buttons || [], bg = function (id) { return bgs.filter(function (b) { return b.id === id; })[0]; };
  var byId = function (id) { return btns.filter(function (b) { return b.id === id; })[0]; };
  var looks = {}; btns.forEach(function (b) { looks[b.name] = b.style || {}; looks[b.id] = b.style || {}; });
  var night = {}; for (k in own.night || {}) night[k] = own.night[k];
  if (night.bg && bg(night.bg)) night.background = bg(night.bg);
  return {background: bg(d.bg) || bg(rec.background) || bgs[0] || own.background || {}, tile: (byId(rec.button) || btns[0] || {}).style || own.tile || {}, looks: looks, night: night, text: own.text, font: own.font};
}
var merge = function () { var out = {}, k; for (var i = 0; i < arguments.length; i++) for (k in arguments[i] || {}) if (arguments[i][k] != null) out[k] = arguments[i][k]; return out; };
/** A button's face when off: one colour, or a fade that runs a fixed length and then holds its end colour. */
function faceOff(L, w, h) {
  var c = colour(L.fill, [WHITE, 38]), p = {bg: c[0], bgOpa: c[1]};
  if (L.fillTo) { var across = L.fadeDir === 'right'; p.grad = colour(L.fillTo, c)[0]; p.gradH = across; p.gradStop = Math.round(Math.min(1, (L.fadeLen || 160) / (across ? w : h)) * 255); }
  return p;
}
/** Its face when lit: the look's own "on" colour or fade, or the warm one every theme starts with. */
function faceOn(L) {
  var m = String(L.fillOn || '').match(/rgba?\([^)]*\)|#[0-9a-fA-F]{6}/g) || [];
  if (!m.length) return {bg: ON_TOP, bgOpa: 232, grad: ON_FOOT, gradH: false, gradStop: 255};
  var a = colour(m[0], [ON_TOP, 232]), p = {bg: a[0], bgOpa: a[1]};
  if (m[1]) { p.grad = colour(m[1], a)[0]; p.gradH = false; p.gradStop = 255; }
  return p;
}
/** The backdrop: the theme's colour, its picture over that, and how far it is dimmed. A theme may have another for the night. */
function paintBack() {
  var th = S.theme, n = th.night || {}, sun = S.states['sun.sun'];
  var bg = n.mode === 'switch' && n.background && sun && sun.state === 'below_horizon' ? n.background : th.background || {};
  if (bg === S.bgShown) return;
  S.bgShown = bg;
  var pic = bg.image && /\.jpe?g$/i.test(bg.image) ? '/' + String(bg.image).replace(/^\//, '') : '';   // this kind of panel reads JPEG pictures
  P.set(S.scr, {bg: colour(bg.color, [0x141a5c, 255])[0], bgOpa: 255});
  P.set(S.bgPic, {x: 0, y: 0, w: P.w, h: P.h, src: pic, hidden: !pic});
  P.set(S.bgDim, {bg: 0, bgOpa: Math.round(clamp(bg.dim || 0, 0, 1) * 255)});
}
function build() {
  var d = S.design, th = S.theme = resolveTheme(d, d.themeRec), tt = th.tile || {}, cols = (d.grid || {}).cols || 64, rows = (d.grid || {}).rows || 48;
  var cw = P.w / cols, ch = P.h / rows, base = merge({text: th.text}, tt);
  S.looks = th.looks || {}; S.bgShown = null;
  S.tiles = []; S.pages = []; S.page = 0;
  P.clear();
  // Fonts come with Daedalus, never from the device: the theme names one of the five, or a font file put in through
  // the Workshop. A panel saved when fonts were the device's own is given the nearest of the five.
  var fv = th.font || tt.font || '', FILE = /\.(ttf|otf)$/i;
  var fn = !fv ? 'Inter' : ['Inter', 'Nunito', 'Jost', 'Gelasio', 'JetBrainsMono'].indexOf(fv) >= 0 || FILE.test(fv) ? fv : /Rounded/.test(fv) ? 'Nunito' : /Futura/.test(fv) ? 'Jost' : /Georgia/.test(fv) ? 'Gelasio' : /Menlo/.test(fv) ? 'JetBrainsMono' : 'Inter';
  var path = FILE.test(fn) ? '/assets/' + fn : '/renderer/fonts/static/' + fn + '-600.ttf';
  if (P.font && (path !== S.fontPath || !S.ttf)) { S.fontPath = path; S.ttf = P.font(path); }   // asked for again while it has not come
  var scr = S.scr = P.make('box', 0);
  S.bgPic = P.make('image', scr); S.bgDim = P.make('box', scr);
  P.set(scr, {x: 0, y: 0, w: P.w, h: P.h});
  P.set(S.bgDim, {x: 0, y: 0, w: P.w, h: P.h, touch: false});
  paintBack();
  d.pages.forEach(function (pg, k) {
    var pn = P.make('box', scr);
    P.set(pn, {x: 0, y: 0, w: P.w, h: P.h, hidden: true});
    S.pages.push(pn);
    if (pg.id === d.start) S.page = k;
    pg.tiles.forEach(function (t) {
      // The tile's look: the theme's button, then a saved button design by name, then this tile's own overrides.
      var own = merge(S.looks[t.look], t.style), L = merge(base, own), gap = L.gap == null ? 5 : L.gap, radius = L.radius == null ? 22 : L.radius;
      if (own.fill && !own.fillTo) delete L.fillTo;   // a look with a plain colour of its own does not take the theme's fade
      var x = Math.floor(t.x * cw) + gap, y = Math.floor(t.y * ch) + gap, w = Math.floor(t.w * cw) - 2 * gap, h = Math.floor(t.h * ch) - 2 * gap;
      var clock = t.type === 'clock', media = t.type === 'media', flat = !!t.flat || t.type === 'label';
      // the size of the words follows the tile, as on a tablet
      var u = Math.max(11, Math.min(h * .2, w * .11, 64));
      var box = P.make('box', pn), edge = colour(L.border, [WHITE, 102]);
      var rec = {t: t, box: box, flat: flat, off: faceOff(L, w, h), on: faceOn(L), text: colour(L.text, [WHITE, 255])[0], textOn: colour(L.textOn, [ON_TEXT, 255])[0],
        opa: L.opacity == null ? 255 : Math.round(clamp(L.opacity, 0, 1) * 255), lightState: L.lightState === true};
      P.set(box, {x: x, y: y, w: w, h: h, radius: radius, clip: true, sink: 2});
      if (!flat) P.set(box, {border: edge[0], borderW: L.borderWidth == null ? 1 : L.borderWidth, borderOpa: edge[1]}); else P.set(box, {color: rec.text});
      if (L.image && /\.jpe?g$/i.test(L.image) && !flat) { var pic = P.make('image', box); P.set(pic, {x: 0, y: 0, w: w, h: h, src: '/' + String(L.image).replace(/^\//, '')}); }   // a button design's own picture
      // the height of a line of type: any size from the panel's font file; one of seven from the built-in font
      var lineH = function (px) { return S.ttf ? Math.round(Math.floor(px) * 1.22) : Math.round((px >= 48 ? 48 : px >= 40 ? 40 : px >= 32 ? 32 : px >= 28 ? 28 : px >= 24 ? 24 : px >= 20 ? 20 : px >= 16 ? 16 : 14) * 1.2); };
      var words2 = function (parent, left, top, width, big, small) {   // a name and a line under it
        rec.n = P.make('label', parent); rec.l = P.make('label', parent);
        P.set(rec.n, {x: left, y: top, w: width, h: lineH(big), font: Math.floor(big), dots: true, scroll: true});   // words too long for their place move through it
        P.set(rec.l, {x: left, y: top + lineH(big), w: width, h: lineH(small), font: Math.floor(small), textOpa: 214, dots: true, scroll: true});
        return lineH(big) + lineH(small);
      };
      if (clock) {
        // the tablet's own sizes: the time three and a half times the tile's unit, the date about three quarters of it,
        // half a line under the time; both in the middle of the tile's height. Neither is cut short.
        // On a narrow tile the time is made as small as it takes to show all of "12:00".
        var side = Math.floor(u * .4), tpx = Math.min(u * 3.5, (w - 2 * side) / 2.9), dpx = u * .78, th2 = Math.round(tpx * (S.ttf ? .95 : 1.2)), gapd = Math.round(dpx * .5), dh = lineH(dpx);
        var topc = Math.max(0, Math.floor((h - th2 - gapd - dh) / 2));
        rec.n = P.make('label', box); rec.l = P.make('label', box);
        P.set(rec.n, {x: side, y: topc, w: w - 2 * side, h: th2 + 4, font: Math.floor(tpx), dots: false});
        P.set(rec.l, {x: side, y: topc + th2 + gapd, w: w - 2 * side, h: dh * 2, font: Math.floor(dpx), textOpa: 235, dots: false});
      } else if (media) {
        // a player: the picture of what plays, its title, and back, play or pause, forward. The picture sits beside
        // the words only on a tile wide enough to leave them room; otherwise it goes on top.
        var mp = Math.floor(u * .5), tall = w < h * 1.8, bs = Math.floor(Math.min(u * 2.1, 84)), textH = lineH(u) + lineH(u * .76);
        var side = tall ? Math.max(24, h - 3 * mp - textH - bs - mp) : h - 2 * mp, artW = tall ? w - 2 * mp : side;
        var art = P.make('box', box), sign = P.make('icon', art), img = P.make('image', art);
        P.set(art, {x: mp, y: mp, w: artW, h: side, radius: Math.floor(radius * .6), clip: true, bg: 0, bgOpa: 64, border: WHITE, borderW: 1, borderOpa: 76});
        if (ICONS.play) P.set(sign, {size: Math.floor(Math.min(artW, side) * .4), icon: ICONS.play, tint: WHITE, opa: 150, center: true});
        P.set(img, {x: 0, y: 0, w: artW, h: side, hidden: true});
        rec.art = img; rec.artW = artW; rec.artH = side; rec.sign = sign; rec.pic = null;
        P.on(art, function (what) {
          if (what !== 'tap') return;
          var st = S.states[t.entity];
          if (!st || st.state === 'unavailable') return;
          var nm = t.name || st.attributes.friendly_name || t.entity;
          if ((st.attributes.supported_features || 0) & 131072) browse(t.entity, nm); else mediaPop(t.entity, nm);
        });
        var left = tall ? mp : mp + artW + Math.floor(u * .6), top = tall ? mp + side + mp : mp, width = w - left - mp;
        words2(box, left, top, width, u, u * .76);
        ['media_previous_track', 'media_play_pause', 'media_next_track'].forEach(function (svc, i) {
          var bt = P.make('box', box), sym = P.make('label', bt);
          P.set(bt, {x: left + i * (bs + Math.floor(u * .4)), y: h - mp - bs, w: bs, h: bs, radius: -1, bg: WHITE, bgOpa: 46, pressOpa: 110});
          P.set(sym, {text: ['\uF048', '\uF04B', '\uF051'][i], font: Math.floor(bs * .4), center: true});
          P.on(bt, function (what) { if (what === 'tap') call('media_player', svc, t.entity); });
          if (i === 1) rec.play = sym;
        });
      } else {
        // a button: its icon at the head, its name and state at the foot
        var pad = Math.floor(u * .55), small = u * .76, foot = lineH(u) + lineH(small), dom = domain(t.entity);
        var name = flat ? null : t.icon || DOMAIN_ICON[dom] || (t.type === 'nav' ? 'chevron-right' : t.type === 'action' ? 'star' : 'lightbulb');
        if (name && ICONS[name] && h > foot + u * 1.55 + pad) { rec.icon = P.make('icon', box); P.set(rec.icon, {x: pad, y: pad, size: Math.round(u * 1.55), icon: ICONS[name], tint: WHITE}); }
        words2(box, pad, Math.max(2, h - pad - foot), w - 2 * pad, u, small);
      }
      P.on(box, function (what) { if (what === 'tap') tap(rec); });
      S.tiles.push(rec);
      show(rec);
    });
  });
  page(S.page);
  P.log('engine script ' + VERSION + ' on firmware ' + P.firmware + ', drew ' + S.tiles.length + ' buttons, ' + P.w + 'x' + P.h + ', type from ' + (S.ttf ? fn : 'the built-in font'));
}
var VERSION = '0.19';
P.ondesign = function (text) { S.design = JSON.parse(text); S.states = {}; S.asked = {}; pop = null; modal = 0; signOf = {}; build(); };   // the states are asked for when Home Assistant lets the panel in (auth_ok), which follows every new design
