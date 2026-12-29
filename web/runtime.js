// Everything the game asks the browser to do. The C side is web/platform_web.c.
const MR = (() => {
  const $ = id => document.getElementById(id), KEY = 'merrow-railway:';
  const top3 = $('gl'), cv = [$('top'), $('bottom')], cx = cv.map(c => c.getContext('2d')), W = [400, 320];
  const FONTS = [['Cabin MR', 10.667, .965, .25], ['Cabin MR', 14.667, .965, .25], ['Limelight MR', 20, .94, .22]];
  const NAMES = ['map', 'title', 'cab_front', 'cab_side'];
  let g, gl, prog, buf, uM, scale = 1, imgs = [], ac, bufs = [], loops = [null, null], gains = [], tune;
  const css = c => `rgba(${c & 255},${c >> 8 & 255},${c >> 16 & 255},${(c >>> 24) / 255})`;

  function size() {
    const dpr = Math.min(window.devicePixelRatio || 1, 3);
    scale = Math.max(1, Math.min(4, Math.round(cv[0].clientWidth / 400 * dpr * 4) / 4));
    for (const c of [...cv, top3]) { const w = c === cv[1] ? 320 : 400; c.width = w * scale; c.height = 240 * scale; }
  }
  function setupGL() {
    gl = top3.getContext('webgl', { alpha: false, antialias: true }); if (!gl) return;
    const sh = (t, s) => { const o = gl.createShader(t); gl.shaderSource(o, s); gl.compileShader(o); return o; };
    prog = gl.createProgram();
    gl.attachShader(prog, sh(gl.VERTEX_SHADER, 'attribute vec3 p;attribute vec4 c;uniform mat4 m;varying vec4 v;void main(){gl_Position=m*vec4(p,1.);v=c;}'));
    gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, 'precision mediump float;varying vec4 v;void main(){gl_FragColor=v;}'));
    gl.bindAttribLocation(prog, 0, 'p'); gl.bindAttribLocation(prog, 1, 'c'); gl.linkProgram(prog); uM = gl.getUniformLocation(prog, 'm'); buf = gl.createBuffer();
  }
  top3.addEventListener('webglcontextlost', e => e.preventDefault()); top3.addEventListener('webglcontextrestored', setupGL);

  // --- input: buttons, keyboard and the touch screen
  const B = { A: 1, B: 2, SELECT: 4, START: 8, RIGHT: 16, LEFT: 32, UP: 64, DOWN: 128, R: 256, L: 512, X: 1024, Y: 2048, BACK: 768 };
  const KEYS = { KeyA: 'A', KeyB: 'B', KeyX: 'X', KeyY: 'Y', KeyL: 'L', KeyR: 'R', KeyQ: 'L', KeyE: 'R', KeyW: 'BACK', Space: 'A', Enter: 'START', Backspace: 'SELECT', ArrowUp: 'UP', ArrowDown: 'DOWN', ArrowLeft: 'LEFT', ArrowRight: 'RIGHT' };
  const held = new Map(), seen = new Set(), tch = { on: false, x: 0, y: 0, fresh: false, id: null, off: false }; let snap = 0, st = [0, 0, 0], stick = { k: 0 };
  const press = (id, n) => { held.set(id, n); seen.add(n); wake(); mark(); }, release = id => { held.delete(id); mark(); };
  const mark = () => document.querySelectorAll('[data-b]').forEach(e => e.classList.toggle('on', [...held.values()].some(n => n === e.dataset.b || n === 'BACK' && 'LR'.includes(e.dataset.b))));
  function bind() {
    document.querySelectorAll('[data-b]').forEach(e => {
      e.addEventListener('pointerdown', v => { v.preventDefault(); e.setPointerCapture(v.pointerId); press('p' + v.pointerId, e.dataset.b); });
      for (const t of ['pointerup', 'pointercancel', 'lostpointercapture']) e.addEventListener(t, v => release('p' + v.pointerId));
    });
    addEventListener('keydown', e => {
      if (e.ctrlKey || e.metaKey || e.altKey) return;
      if (e.code === 'Comma') stick.k = -1; else if (e.code === 'Period') stick.k = 1; else if (KEYS[e.code]) { if (!e.repeat) press(e.code, KEYS[e.code]); } else return;
      e.preventDefault();
    });
    addEventListener('keyup', e => { if (e.code === 'Comma' || e.code === 'Period') stick.k = 0; release(e.code); });
    addEventListener('blur', () => { held.clear(); stick.k = 0; tch.off = true; mark(); });
    const c = cv[1], at = v => { const r = c.getBoundingClientRect(); tch.x = Math.max(0, Math.min(319, (v.clientX - r.left) / r.width * 320 | 0)); tch.y = Math.max(0, Math.min(239, (v.clientY - r.top) / r.height * 240 | 0)); };
    c.addEventListener('pointerdown', v => { if (tch.on) return; v.preventDefault(); wake(); c.setPointerCapture(v.pointerId); tch.id = v.pointerId; tch.on = tch.fresh = true; tch.off = false; at(v); });
    c.addEventListener('pointermove', v => { if (tch.on && v.pointerId === tch.id) at(v); });
    for (const t of ['pointerup', 'pointercancel']) c.addEventListener(t, v => { if (v.pointerId === tch.id) tch.off = true; });
    document.addEventListener('contextmenu', e => { if (e.target.closest('.console')) e.preventDefault(); });
  }
  function wake() { if (ac && ac.state !== 'running') ac.resume().catch(() => {}); }

  const b64 = { to: u => { let s = ''; for (const x of u) s += String.fromCharCode(x); return btoa(s); }, from: s => Uint8Array.from(atob(s), c => c.charCodeAt(0)) };
  return {
    get stick() { return stick.k; },
    init() { setupGL(); size(); addEventListener('resize', size); bind(); },
    // Called once per frame with 0 to freeze this frame's input. A quick tap always lasts one full frame.
    input(k) {
      if (k === 0) {
        snap = 0; for (const n of held.values()) snap |= B[n]; for (const n of seen) snap |= B[n]; seen.clear();
        st = [tch.on ? 1 : 0, tch.x, tch.y]; if (tch.on && tch.off && !tch.fresh) { tch.on = tch.off = false; st[0] = 0; } tch.fresh = false;
      }
      return k === 1 ? snap : k >= 2 ? st[k - 2] : 0;
    },
    target(t, c) { g = cx[t]; g.setTransform(scale, 0, 0, scale, 0, 0); g.globalAlpha = 1; g.fillStyle = css(c); g.fillRect(0, 0, W[t], 240); },
    clearTop() { cx[0].clearRect(0, 0, 400, 240); },
    scene(data, n, sky, m, c) {
      if (!gl || gl.isContextLost()) return;
      gl.viewport(0, 0, top3.width, top3.height); gl.clearColor((c & 255) / 255, (c >> 8 & 255) / 255, (c >> 16 & 255) / 255, 1); gl.depthMask(true); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      gl.useProgram(prog); gl.uniformMatrix4fv(uM, false, m); gl.bindBuffer(gl.ARRAY_BUFFER, buf); gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
      gl.enableVertexAttribArray(0); gl.enableVertexAttribArray(1); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 16, 0); gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 16, 12);
      gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA); gl.disable(gl.DEPTH_TEST); gl.drawArrays(gl.TRIANGLES, 0, sky); gl.enable(gl.DEPTH_TEST); gl.drawArrays(gl.TRIANGLES, sky, n - sky);
    },
    rect(x, y, w, h, c) { g.fillStyle = css(c); g.fillRect(x, y, w, h); },
    rrect(x, y, w, h, r, c) { g.fillStyle = css(c); r = Math.max(0, Math.min(r, w / 2, h / 2)); g.beginPath(); g.moveTo(x + r, y); g.arcTo(x + w, y, x + w, y + h, r); g.arcTo(x + w, y + h, x, y + h, r); g.arcTo(x, y + h, x, y, r); g.arcTo(x, y, x + w, y, r); g.fill(); },
    circle(x, y, r, c) { g.fillStyle = css(c); g.beginPath(); g.arc(x, y, Math.max(0, r), 0, 7); g.fill(); },
    line(a, b, c, d, w, k) { g.strokeStyle = css(k); g.lineWidth = w; g.beginPath(); g.moveTo(a, b); g.lineTo(c, d); g.stroke(); },
    // The hairline stroke hides seams between neighbouring triangles.
    tri(a, b, c, d, e, f, k) { g.fillStyle = g.strokeStyle = css(k); g.lineWidth = .4; g.beginPath(); g.moveTo(a, b); g.lineTo(c, d); g.lineTo(e, f); g.closePath(); g.fill(); g.stroke(); },
    image(id, x, y, sx, al) { const i = imgs[id]; g.globalAlpha = al; if (sx < 0) { g.save(); g.translate(x + i.width, y); g.scale(-1, 1); g.drawImage(i, 0, 0); g.restore(); } else g.drawImage(i, x, y); g.globalAlpha = 1; },
    width(f, s) { const F = FONTS[f]; g.font = `${F[1]}px "${F[0]}"`; return g.measureText(s).width; },
    text(f, x, y, c, s) { const F = FONTS[f]; g.font = `${F[1]}px "${F[0]}"`; g.fillStyle = css(c); g.textBaseline = 'alphabetic'; g.fillText(s, x, y + Math.ceil(F[1] * F[2])); },
    // --- saves live in this browser's local storage
    load(FS) { try { for (let i = 0; i < localStorage.length; i++) { const k = localStorage.key(i); if (k.startsWith(KEY)) FS.writeFile('/save/' + k.slice(KEY.length), b64.from(localStorage.getItem(k))); } } catch (e) { $('note').hidden = false; } },
    save(FS) {
      const names = FS.readdir('/save').filter(n => n.endsWith('.bin'));
      try { for (const n of names) localStorage.setItem(KEY + n, b64.to(FS.readFile('/save/' + n))); for (const n of ['save1.bin', 'save2.bin', 'save3.bin']) if (!names.includes(n)) localStorage.removeItem(KEY + n); } catch (e) { $('note').hidden = false; }
    },
    sndInit(rate) { try { ac = new (window.AudioContext || window.webkitAudioContext)(); this.rate = rate; if (tune) this.sndAdd(100, tune, 16000); return 1; } catch (e) { return 1; } },
    sndAdd(i, pcm, rate) { if (!ac) return; const b = ac.createBuffer(1, pcm.length, rate || this.rate), d = b.getChannelData(0); for (let k = 0; k < pcm.length; k++) d[k] = pcm[k] / 32768; bufs[i] = b; },
    sndPlay(i, v, r) { if (!ac || ac.state !== 'running') return; const s = ac.createBufferSource(), a = ac.createGain(); s.buffer = bufs[i]; s.playbackRate.value = r; a.gain.value = v; s.connect(a).connect(ac.destination); s.start(); },
    sndLoop(w, on, v) {
      if (!ac) return; if (on === 2) { if (gains[w]) gains[w].gain.value = v; return; }
      if (loops[w]) { loops[w].stop(); loops[w] = null; } if (!on) return;
      const s = ac.createBufferSource(), a = ac.createGain(); s.buffer = bufs[w ? 100 : 1]; if (!s.buffer) return; s.loop = true; a.gain.value = v; s.connect(a).connect(ac.destination); s.start(); loops[w] = s; gains[w] = a;
    },
    async assets() {
      const im = n => new Promise((ok, no) => { const i = new Image(); i.onload = () => ok(i); i.onerror = () => no(new Error(n)); i.src = n + '.png'; });
      const [a, b, t] = await Promise.all([Promise.all(NAMES.map(im)), Promise.all(['10px "Cabin MR"', '10px "Limelight MR"'].map(f => document.fonts.load(f))), fetch('tune.wav').then(r => r.ok ? r.arrayBuffer() : null).catch(() => null)]);
      imgs = a; if (t) tune = new Int16Array(t.slice(44));
    },
  };
})();
