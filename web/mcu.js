/* The engine for a panel without a browser: a screen on a microcontroller. The Workshop serves this file; the
 * panel's firmware pulls it and runs it, so the panel changes without a new firmware. It does what the engine page
 * does on a tablet, with the firmware's own drawing in place of a web page.
 *
 * The firmware gives one object, P: things on the screen (make, set, on, del, clear), Home Assistant's websocket
 * through the Workshop (send, onha), timers, and the panel's design (ondesign). See esp32/main/js.c. */
'use strict';
var S = {states: {}, design: null, tiles: [], pages: [], page: 0, id: 10, clock: ''};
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
  return Object.keys(seen);
}
function subscribe() {
  var list = wanted();
  if (list.length) P.send(JSON.stringify({id: 1, type: 'subscribe_entities', entity_ids: list}));
  // the time and the date are Home Assistant's, in its time zone and language; it sends a new line each minute
  P.send(JSON.stringify({id: 2, type: 'render_template', template: "{{ now().strftime('%-I:%M') }}|{{ now().strftime('%A, %B %-d') }}"}));
}
P.onha = function (text) {
  var m = JSON.parse(text), ev = m.event, k;
  if (m.type === 'auth_ok') return S.design && subscribe();
  if (m.type !== 'event' || !ev) return;
  if (m.id === 2) { S.clock = ev.result || ''; return S.tiles.forEach(function (t) { if (t.t.type === 'clock') show(t); }); }
  if (m.id !== 1) return;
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
};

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
  if (!x.flat) P.set(x.box, lit ? {bg: ON_TOP, grad: ON_FOOT, bgOpa: 232, color: ON_TEXT} : {bg: S.fill, bgOpa: S.fillOpa, color: WHITE});
  P.set(x.box, {opa: s && !known ? 140 : 255});
  if (x.play) P.set(x.play, {text: s && s.state === 'playing' ? '' : ''});
}

// ---------- a touch ----------
function tap(x) {
  var t = x.t, dom = domain(t.entity), s = S.states[t.entity];
  if (t.type === 'nav') return S.design.pages.forEach(function (p, k) { if (p.id === t.page) page(k); });
  if (t.type === 'action' && t.service) { var p = t.service.split('.'); return call(p[0], p[1], t.entity); }
  if (t.type === 'media' || !s || s.state === 'unavailable') return;
  if (dom === 'scene' || dom === 'script') return call(dom, 'turn_on', t.entity);
  if (dom === 'button' || dom === 'input_button') return call(dom, 'press', t.entity);
  if (['light', 'switch', 'fan', 'input_boolean', 'automation', 'media_player', 'humidifier'].indexOf(dom) >= 0) call('homeassistant', 'toggle', t.entity);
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
function build() {
  var d = S.design, th = d.theme || {}, tt = th.tile || {}, cols = (d.grid || {}).cols || 64, rows = (d.grid || {}).rows || 48;
  var cw = P.w / cols, ch = P.h / rows, gap = tt.gap == null ? 5 : tt.gap, radius = tt.radius == null ? 22 : tt.radius;
  var fill = colour(tt.fill, [WHITE, 38]), back = colour((th.background || {}).color, [0x141a5c, 255]);
  S.fill = fill[0]; S.fillOpa = fill[1]; S.tiles = []; S.pages = []; S.page = 0;
  P.clear();
  var scr = P.make('box', 0);
  P.set(scr, {x: 0, y: 0, w: P.w, h: P.h, bg: back[0], bgOpa: 255});
  d.pages.forEach(function (pg, k) {
    var pn = P.make('box', scr);
    P.set(pn, {x: 0, y: 0, w: P.w, h: P.h, hidden: true});
    S.pages.push(pn);
    if (pg.id === d.start) S.page = k;
    pg.tiles.forEach(function (t) {
      var x = Math.floor(t.x * cw) + gap, y = Math.floor(t.y * ch) + gap, w = Math.floor(t.w * cw) - 2 * gap, h = Math.floor(t.h * ch) - 2 * gap;
      var clock = t.type === 'clock', media = t.type === 'media', flat = !!t.flat || t.type === 'label';
      // the size of the words follows the tile, as on a tablet
      var u = Math.max(14, Math.min(64, Math.floor(Math.min(h * .2, w * .11))));
      if (clock) u = Math.floor(Math.min(h * .5, w * .22));
      var pad = Math.max(8, Math.min(18, Math.floor(u / 2))), small = clock ? Math.floor(u * .4) : Math.floor(u * .75);
      var box = P.make('box', pn), n = P.make('label', box), l = P.make('label', box), rec = {t: t, box: box, n: n, l: l, flat: flat};
      P.set(box, {x: x, y: y, w: w, h: h, radius: radius, clip: true, sink: 2});
      if (!flat) P.set(box, {border: WHITE, borderW: 1, borderOpa: 80});
      var lineH = function (px) { return Math.round((px >= 48 ? 48 : px >= 40 ? 40 : px >= 32 ? 32 : px >= 28 ? 28 : px >= 24 ? 24 : px >= 20 ? 20 : px >= 16 ? 16 : 14) * 1.2); };
      var both = lineH(u) + lineH(small), top = media ? pad : clock ? Math.floor((h - both) / 2) : h - pad - both;   // name and state sit at the foot of a button
      if (top < 2) top = 2;
      P.set(n, {x: pad, y: top, w: w - 2 * pad, h: lineH(u), font: u, dots: true});
      P.set(l, {x: pad, y: top + lineH(u), w: w - 2 * pad, h: lineH(small), font: small, textOpa: 214, dots: true});
      if (media) {
        // a player's back, play or pause, forward: three round buttons at the foot of its tile
        var bs = Math.max(36, Math.min(84, h - top - both - 2 * pad));
        ['media_previous_track', 'media_play_pause', 'media_next_track'].forEach(function (svc, i) {
          var b = P.make('box', box), sym = P.make('label', b);
          P.set(b, {x: pad + i * (bs + pad), y: h - pad - bs, w: bs, h: bs, radius: -1, bg: 0, bgOpa: 56, pressOpa: 110});
          P.set(sym, {text: ['', '', ''][i], font: Math.floor(bs * .4), center: true});
          P.on(b, function (what) { if (what === 'tap') call('media_player', svc, t.entity); });
          if (i === 1) rec.play = sym;
        });
      }
      P.on(box, function (what) { if (what === 'tap') tap(rec); });
      S.tiles.push(rec);
      show(rec);
    });
  });
  page(S.page);
  P.log('engine script ' + VERSION + ' on firmware ' + P.firmware + ', drew ' + S.tiles.length + ' buttons, ' + P.w + 'x' + P.h);
}
var VERSION = '0.1';
P.ondesign = function (text) { S.design = JSON.parse(text); S.states = {}; build(); subscribe(); };
