'use strict';
// The screen's light. A panel left alone is dimmed after a time, and its light put out after a time, as its design
// says ("screen": {dim: minutes, level: percent, off: minutes, camera: true}). A touch or a key brings the light back;
// one that meets the screen dark only wakes it and presses nothing. With "camera", movement in front of the tablet
// wakes it too: its camera is open only while the screen is dimmed or dark, and no picture leaves the page.
(() => {
  const cover = document.createElement('div');
  cover.style.cssText = 'position:fixed;left:0;top:0;right:0;bottom:0;z-index:2147483647;background:#000;display:none';
  document.body.appendChild(cover);
  let last = Date.now(), lit = 100, want = 100, busy = false, own = null, hide = 0;

  /** The device's own light where the app can set it (iPad, Android tablet); a black sheet over the page where not. */
  async function light() {
    if (busy) return; busy = true;
    while (lit !== want) {
      const pct = want; let real = false;
      try {
        if (lit === 100) own = (await native('brightness')).brightness;  // what to go back to
        const v = pct === 100 ? own : own >= 0 ? Math.min(own, pct / 100) : pct / 100;  // -1: Android's "as the system has it"
        real = Math.abs((await native('brightness', {value: v})).brightness - v) < 0.02;
      } catch (e) {}
      clearTimeout(hide);
      if (pct === 100) hide = setTimeout(() => { cover.style.display = 'none'; }, lit ? 0 : 600);  // dark: the waking touch ends on the sheet
      else { cover.style.display = 'block'; cover.style.pointerEvents = pct ? 'none' : 'auto'; }
      cover.style.opacity = pct === 100 || (real && pct) ? 0 : 1 - pct / 100;
      lit = pct; eye();
    }
    busy = false;
  }
  const wake = ev => {
    last = Date.now();
    if (want === 100) return;
    if (!want && ev && ev.type === 'keydown') { ev.preventDefault(); ev.stopImmediatePropagation(); }
    want = 100; light();
  };
  for (const k of ['pointerdown', 'touchstart', 'keydown']) window.addEventListener(k, wake, true);

  setInterval(() => {
    const s = (!HP.preview && HP.design && HP.design.screen) || {}, idle = (Date.now() - last) / 60000;
    const level = s.level >= 1 && s.level <= 100 ? Math.round(s.level) : 20;
    want = s.off > 0 && idle >= s.off ? 0 : s.dim > 0 && idle >= s.dim ? level : 100;
    cam.on = !!s.camera;
    light();
  }, 500);

  // ---------- wake on movement ----------
  const cam = {on: false, stream: null, video: null, timer: 0, starting: false, told: false};
  const W = 64, H = 48, g = Object.assign(document.createElement('canvas'), {width: W, height: H}).getContext('2d', {willReadFrequently: true});
  function eye() {
    const need = cam.on && lit < 100;
    if (!need) {
      clearInterval(cam.timer); cam.timer = 0;
      if (cam.stream) { cam.stream.getTracks().forEach(t => t.stop()); cam.stream = null; cam.video.remove(); cam.video = null; }
      return;
    }
    if (cam.stream) { cam.skip = 3; return; }  // the light changed: what the camera sees changes with it
    if (cam.starting) return;
    cam.starting = true;
    (async () => {
      if (!(navigator.mediaDevices && navigator.mediaDevices.getUserMedia)) throw new Error('none here');
      const stream = await navigator.mediaDevices.getUserMedia({video: {facingMode: 'user', width: 320, height: 240, frameRate: 5}});
      const v = cam.video = document.createElement('video');
      v.muted = true; v.playsInline = true; v.setAttribute('playsinline', ''); v.style.cssText = 'position:fixed;left:0;top:0;width:1px;height:1px;opacity:0;pointer-events:none';
      document.body.appendChild(v); v.srcObject = cam.stream = stream; await v.play();
      let prev = null; cam.skip = 3;
      cam.timer = setInterval(() => {
        g.drawImage(v, 0, 0, W, H);
        const px = g.getImageData(0, 0, W, H).data, now = new Uint8Array(W * H);
        let moved = 0;
        for (let i = 0; i < now.length; i++) { now[i] = (px[4 * i] + 2 * px[4 * i + 1] + px[4 * i + 2]) >> 2; if (prev && Math.abs(now[i] - prev[i]) > 24) moved++; }
        prev = now;
        if (cam.skip > 0) cam.skip--; else if (moved > W * H * 0.03) wake();
      }, 400);
      cam.starting = false; eye();  // woken while it was starting: close it again
    })().catch(e => { cam.starting = false; if (!cam.told) { cam.told = true; HP.report('camera: ' + e.message); } });
  }
})();
