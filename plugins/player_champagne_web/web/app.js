// Rendu de l'interface. Toute la logique est en C++ (UiController) :
// ce script affiche le modèle de vue reçu et remonte les entrées.
"use strict";

(() => {
  const M = window.LcdMatrix;
  const stage = document.getElementById("stage");
  const TICK_MS = 1000 / 60;                 // cadence de défilement historique
  const LOADING_TEXT = "Veuillez patienter - Recherche des peripheriques Bluetooth";

  const widgets = {};                        // nom -> élément
  const popups = {};
  let layout = null;
  let assets = "assets/";
  let vm = null;
  let spectrum = [];
  let coverUri = null;

  const log = (message) => { if (window.cdp_log) window.cdp_log(String(message)); };
  window.addEventListener("error", (e) => log("JS: " + e.message + " (" + e.filename + ":" + e.lineno + ")"));
  window.addEventListener("unhandledrejection", (e) => log("JS: " + e.reason));

  function element(tag, className, parent) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (parent) parent.appendChild(node);
    return node;
  }

  function place(node, x, y, w, h) {
    node.style.left = x + "px";
    node.style.top = y + "px";
    node.style.width = w + "px";
    node.style.height = h + "px";
  }

  function image(parent, file, className) {
    const img = element("img", className, parent);
    img.draggable = false;
    img.alt = "";
    img.src = assets + file;
    return img;
  }

  // Canvas à la résolution réelle de l'écran, en coordonnées de la scène
  function canvas(parent, x, y, w, h) {
    const node = element("canvas", "passthrough", parent);
    place(node, x, y, w, h);
    return { node, ctx: node.getContext("2d"), width: w, height: h, scale: 0 };
  }

  let pixelScale = 1;

  function prepare(surface) {
    if (surface.scale !== pixelScale) {
      surface.scale = pixelScale;
      surface.node.width = Math.round(surface.width * pixelScale);
      surface.node.height = Math.round(surface.height * pixelScale);
    }
    surface.ctx.setTransform(1, 0, 0, 1, 0, 0);
    surface.ctx.clearRect(0, 0, surface.node.width, surface.node.height);
    surface.ctx.setTransform(pixelScale, 0, 0, pixelScale, 0, 0);
    return surface.ctx;
  }

  function resize() {
    const width = layout ? layout.fond_ecran.width : 1024;
    const height = layout ? layout.fond_ecran.height : 600;
    const fit = Math.min(window.innerWidth / width, window.innerHeight / height);
    stage.style.width = width + "px";
    stage.style.height = height + "px";
    stage.style.transform =
      "translate(" + (window.innerWidth - width * fit) / 2 + "px," +
      (window.innerHeight - height * fit) / 2 + "px) scale(" + fit + ")";
    pixelScale = Math.max(1, fit * (window.devicePixelRatio || 1));
    dirty = true;
  }

  // ---------------------------------------------------------------- widgets
  function widget(spec, className) {
    const node = element("div", "layer " + className, stage);
    const at = spec.top_left || [0, 0];
    place(node, at[0], at[1], spec.display_width, spec.display_height);
    node.style.zIndex = spec.layer === undefined ? 1 : spec.layer;
    node.dataset.widget = spec.name;
    widgets[spec.name] = node;
    return node;
  }

  const enabled = (spec) => !spec.disabled;
  const lcd = {};                            // textes de lcd_top
  let equalizer = null;

  // Touche à pictogramme : le dessin remplace les images, comme sur la façade 3D
  const INK_OFF = "rgb(62,50,32)";
  const INK_ON = "rgb(30,185,255)";

  function buildGlyphButton(spec, node) {
    const w = spec.display_width, h = spec.display_height;
    const caption = !!spec.caption;
    const size = caption ? Math.min(h * 0.70, w * 0.30) : Math.min(h * 0.82, w * 0.82);
    node.glyph = window.CDP_GLYPHS.glyph(node, spec.icon, caption ? w * 0.30 : w / 2, h / 2, size);
    node.glyphs = { off: spec.icon, on: spec.icon_on || spec.icon };
    node.style.color = INK_OFF;
    if (caption) {
      const label = element("div", "caption", node);
      label.textContent = spec.caption;
      place(label, w * 0.48, 0, w * 0.46, h);
      label.style.lineHeight = h + "px";
    }
  }

  function buildButton(spec) {
    const node = widget(spec, "button");
    image(node, spec.base_image || "bouton.png", "fill");
    if (spec.icon) {
      buildGlyphButton(spec, node);
      return;
    }
    const base = spec.name.replace(/-/g, "_");
    const files = { off: spec.image_off || base + "_off.png", on: spec.image_on || base + "_on.png" };
    const scale = spec.icon_scale === undefined ? 0.5 : spec.icon_scale;
    node.icons = {};
    for (const state of ["off", "on"]) {
      const icon = image(node, files[state], "icon hidden");
      icon.addEventListener("load", () => {
        const factor = Math.min(spec.display_width * scale / icon.naturalWidth,
                                spec.display_height * scale / icon.naturalHeight);
        const w = Math.max(1, Math.round(icon.naturalWidth * factor));
        const h = Math.max(1, Math.round(icon.naturalHeight * factor));
        place(icon, Math.trunc((spec.display_width - w) / 2),
              Math.trunc((spec.display_height - h) / 2), w, h);
      });
      node.icons[state] = icon;
    }
    node.icons.off.classList.remove("hidden");
  }

  // Curseur de volume : rainure, partie éclairée et poignée ; le geste est calculé en C++
  let slider = null;

  function buildSlider(spec) {
    const node = widget(spec, "slider");
    delete node.dataset.widget;            // ses gestes passent par cdp_slider
    const at = spec.top_left;
    const g = spec.groove_top_left;
    const groove = element("div", "groove", node);
    place(groove, g[0] - at[0], g[1] - at[1], spec.groove_width, spec.groove_height);
    const fill = element("div", "fill-level", groove);
    const knob = element("div", "knob", node);
    place(knob, g[0] + spec.groove_width / 2 - at[0] - spec.knob_width / 2, 0, spec.knob_width,
          spec.knob_height);
    slider = { node, spec, groove, fill, knob, at, g };
    const scene = (e) => {
      const box = stage.getBoundingClientRect();
      return { x: (e.clientX - box.left) * stage.offsetWidth / box.width,
               y: (e.clientY - box.top) * stage.offsetHeight / box.height };
    };
    let active = null;
    node.addEventListener("pointerdown", (e) => {
      if (e.button !== 0 || active !== null) return;
      active = e.pointerId;
      node.setPointerCapture(e.pointerId);
      window.cdp_slider(Object.assign({ phase: "down" }, scene(e)));
      knob.classList.add("held");
    });
    node.addEventListener("pointermove", (e) => {
      if (e.pointerId === active) window.cdp_slider(Object.assign({ phase: "move" }, scene(e)));
    });
    for (const [type, phase] of [["pointerup", "up"], ["pointercancel", "cancel"]]) {
      node.addEventListener(type, (e) => {
        if (e.pointerId !== active) return;
        active = null;
        knob.classList.remove("held");
        window.cdp_slider(Object.assign({ phase }, scene(e)));
      });
    }
    slider.scene = scene;
  }

  function renderSlider() {
    if (!slider || !vm.volume) return;
    const { spec, groove, fill, knob, at, g } = slider;
    const level = Math.min(Math.max(vm.volume.value, 0), 100) / 100;
    const centre = g[1] + spec.groove_height * (1 - level);
    knob.style.top = (centre - spec.knob_height / 2 - at[1]) + "px";
    fill.style.top = (centre - g[1]) + "px";
    fill.style.height = (spec.groove_height - (centre - g[1])) + "px";
    fill.style.opacity = !vm.volume.enabled ? 0 : vm.volume.muted ? 0.35 : 0.9;
  }

  function buildDisplay(spec) {
    if (spec.widget_kind === "slider") {
      buildSlider(spec);
      return;
    }
    const node = widget(spec, spec.name);
    if (spec.name === "cover_art") {
      if (spec.image) image(node, spec.image, "fill");
      node.art = element("img", "cover-art hidden", node);
      node.art.alt = "";
      return;
    }
    if (spec.image) image(node, spec.image, "fill");
    const at = spec.top_left;
    if (spec.name === "lcd_top") {
      const one = spec.msg1_top_left || [at[0], at[1]];
      const two = spec.msg2_top_left || [at[0], at[1] + spec.display_height / 2];
      const width = Math.trunc(spec.display_width * 0.9);
      const apart = two[1] > one[1];
      const half = Math.trunc(spec.display_height / 2);
      const heightOne = apart ? two[1] - one[1] : half;
      const heightTwo = apart ? at[1] + spec.display_height - two[1] : half;
      lcd.one = canvas(node, one[0] - at[0], one[1] - at[1], width, heightOne);
      lcd.two = canvas(node, two[0] - at[0], two[1] - at[1], width, heightTwo);
    } else if (spec.name === "lcd_bottom") {
      const eqAt = spec.eq_top_left || at;
      equalizer = canvas(node, eqAt[0] - at[0], eqAt[1] - at[1],
                         spec.eq_display_width || spec.display_width,
                         spec.eq_display_height || spec.display_height);
    }
  }

  function buildImage(spec, className) {
    const node = widget(spec, className);
    image(node, spec.image, "fill");
  }

  // ---------------------------------------------------------------- popups
  function popupRect(name, fallback) {
    const spec = (layout.popups || []).find((p) => p.name === name);
    if (!spec) return Object.assign({ spec: {} }, fallback);
    const at = spec.top_left || [fallback.x, fallback.y];
    return {
      spec, x: at[0], y: at[1],
      w: spec.display_width || fallback.w, h: spec.display_height || fallback.h,
      layer: spec.layer === undefined ? fallback.layer : spec.layer
    };
  }

  function popup(rect, layer, className, dimmed) {
    const root = element("div", "hidden", stage);
    root.style.position = "absolute";
    root.style.zIndex = layer;
    if (dimmed) place(element("div", "dim", root), rect.x, rect.y, rect.w, rect.h);
    const body = element("div", "popup " + className, root);
    place(body, rect.x, rect.y, rect.w, rect.h);
    return { root, body };
  }

  function buildBluetoothPopup() {
    const rect = popupRect("bluetooth_popup", { x: 200, y: 100, w: 624, h: 400, layer: 10 });
    const p = popup(rect, rect.layer, "bt", true);
    image(p.body, rect.spec.image || "bluetooth_popup.png", "fill").style.cssText =
      "position:absolute;width:100%;height:100%";

    const points = [];
    for (let i = 1; rect.spec["msg" + i + "_top_left"]; ++i) points.push(rect.spec["msg" + i + "_top_left"]);
    if (!points.length) {
      for (let i = 0; i < 5; ++i) points.push([rect.x + 10, rect.y + 10 + i * Math.trunc((rect.h - 20) / 5)]);
    }
    let lineHeight = 0;
    for (let i = 1; i < points.length; ++i) {
      const delta = points[i][1] - points[i - 1][1];
      if (delta > 0 && (!lineHeight || delta < lineHeight)) lineHeight = delta;
    }
    lineHeight = lineHeight || Math.max(1, Math.trunc((rect.h - 20) / points.length));
    p.lines = points.map(([x, y]) =>
      canvas(p.body, x - rect.x, y - rect.y, Math.max(0, rect.x + rect.w - 10 - x), lineHeight));
    p.lineHeight = lineHeight;

    const zoom = rect.spec.msg_zoom || 1;
    p.matrix = {
      dotSize: Math.max(1, Math.round(2 * zoom)), dotGap: Math.max(0, Math.round(1 * zoom)),
      charGap: Math.max(0, Math.round(2 * zoom)),
      scrollSpeedPx: Math.max(1, Math.round(2 * zoom)), drawSeparators: false
    };
    bindListGestures(p);
    popups.bt = p;
  }

  // Index du premier élément affiché : la sélection reste au centre
  function firstVisible(bt, lineCount) {
    const center = Math.trunc(lineCount / 2);
    const max = Math.max(0, bt.items.length - 1 - center);
    return Math.min(Math.max(bt.selected - center, -center), max);
  }

  function bindListGestures(p) {
    let drag = null;
    p.body.addEventListener("pointerdown", (e) => {
      drag = { y: e.clientY, remainder: 0, moved: false };
      p.body.setPointerCapture(e.pointerId);
    });
    p.body.addEventListener("pointermove", (e) => {
      if (!drag) return;
      const fit = p.body.getBoundingClientRect().height / p.body.offsetHeight || 1;
      drag.remainder += (e.clientY - drag.y) / fit;
      drag.y = e.clientY;
      const steps = Math.trunc(drag.remainder / p.lineHeight);
      if (steps) {
        drag.remainder -= steps * p.lineHeight;
        drag.moved = true;
        window.cdp_popup({ popup: "bt", action: "scroll", delta: -steps });
      }
    });
    p.body.addEventListener("pointerup", (e) => {
      const tap = drag && !drag.moved;
      drag = null;
      if (!tap || !vm || vm.popups.bt.mode !== "list") return;
      const line = p.lines.findIndex((surface) => {
        const box = surface.node.getBoundingClientRect();
        return e.clientX >= box.left && e.clientX < box.right && e.clientY >= box.top && e.clientY < box.bottom;
      });
      if (line < 0) return;
      const index = firstVisible(vm.popups.bt, p.lines.length) + line;
      if (index >= 0 && index < vm.popups.bt.items.length) {
        window.cdp_popup({ popup: "bt", action: "select", index });
      }
    });
    p.body.addEventListener("pointercancel", () => { drag = null; });
    p.body.addEventListener("wheel", (e) => {
      e.preventDefault();
      if (e.deltaY) window.cdp_popup({ popup: "bt", action: "scroll", delta: e.deltaY > 0 ? 1 : -1 });
    }, { passive: false });
  }

  function buildPinPopup() {
    const rect = popupRect("bluetooth_popup", { x: 200, y: 100, w: 624, h: 400, layer: 10 });
    const p = popup(rect, rect.layer + 1, "pin", true);
    const text = (className, value, x, y, w, h) => {
      const node = element("div", className, p.body);
      node.textContent = value;
      place(node, x - 2, y - 2, w, h);         // -2 : bordure du panneau
      return node;
    };
    text("title", "Code Bluetooth (6 chiffres)", 20, 12, rect.w - 40, 20);
    p.digits = text("digits", "______", 20, 44, rect.w - 40, 28);
    const gap = 10;
    const keyWidth = Math.max(24, Math.trunc((rect.w - 40 - gap * 2) / 3));
    const keyHeight = Math.max(24, Math.trunc((rect.h - 84 - 16 - gap * 3) / 4));
    ["1", "2", "3", "4", "5", "6", "7", "8", "9", "EFF", "0", "OK"].forEach((key, i) => {
      const button = element("button", "", p.body);
      button.textContent = key;
      place(button, 18 + (i % 3) * (keyWidth + gap), 82 + Math.trunc(i / 3) * (keyHeight + gap),
            keyWidth, keyHeight);
      button.addEventListener("click", () => window.cdp_popup({ popup: "pin", action: "key", key }));
    });
    popups.pin = p;
  }

  function buildIrPopup() {
    const rect = popupRect("ir_learning_popup", { x: 192, y: 90, w: 640, h: 420, layer: 12 });
    const p = popup(rect, rect.layer, "ir", true);
    const width = rect.w - 20;
    const lineHeight = Math.max(16, Math.trunc((rect.h - 20 - 64 - 6) / 4));
    // coordonnées relatives à l'intérieur de la bordure de 5 px
    p.rows = [0, 1, 2].map((row) =>
      canvas(p.body, 5, 5 + row * (lineHeight + 2), width, lineHeight));
    const boxWidth = Math.max(160, Math.trunc((rect.w - 60) / 2));
    const startX = Math.trunc((rect.w - (boxWidth * 2 + 20)) / 2);
    const choice = (label, index, action) => {
      const button = element("button", "", p.body);
      button.textContent = label;
      place(button, startX + index * (boxWidth + 20) - 5, rect.h - 80 - 5, boxWidth, 70);
      button.addEventListener("click", () => window.cdp_popup({ popup: "ir", action }));
      return button;
    };
    p.validate = choice("VALIDER", 0, "validate");
    choice("ANNULER", 1, "cancel");
    popups.ir = p;
  }

  function build() {
    const background = layout.fond_ecran;
    const base = element("div", "layer passthrough", stage);
    place(base, 0, 0, background.display_width || background.width,
          background.display_height || background.height);
    base.style.zIndex = -1;
    image(base, background.image, "fill");

    (layout.images || []).filter(enabled).forEach((spec) => buildImage(spec, "image"));
    (layout.displays || []).filter(enabled).forEach(buildDisplay);
    (layout.buttons || []).filter(enabled).forEach(buildButton);
    (layout.reflet || []).filter(enabled).forEach((spec) => {
      buildImage(Object.assign({ layer: 2 }, spec), "passthrough");
    });
    buildBluetoothPopup();
    buildPinPopup();
    buildIrPopup();
  }

  // ---------------------------------------------------------------- rendu
  let dirty = true;
  const scrollStart = {};

  function ticksSince(key, text) {
    const entry = scrollStart[key];
    if (!entry || entry.text !== text) {
      scrollStart[key] = { text, at: performance.now() };
      return 0;
    }
    return Math.floor((performance.now() - entry.at) / TICK_MS);
  }

  function renderState() {
    for (const [name, state] of Object.entries(vm.buttons)) {
      const node = widgets[name];
      if (node && node.glyph) {
        node.style.color = state.on ? INK_ON : INK_OFF;
        node.glyph.setGlyph(node.glyphs[state.on ? "on" : "off"]);
        continue;
      }
      if (!node || !node.icons) continue;
      node.icons.on.classList.toggle("hidden", !state.on);
      node.icons.off.classList.toggle("hidden", state.on);
    }
    // Pendant une popup, les LCD et le reflet disparaissent
    for (const name of ["lcd_top", "lcd_bottom", "reflet_lcd"]) {
      if (widgets[name]) widgets[name].classList.toggle("hidden", vm.lcd.hidden);
    }
    renderCover();
    renderSlider();
    popups.bt.root.classList.toggle("hidden", !vm.popups.bt.visible);
    popups.pin.root.classList.toggle("hidden", !vm.popups.pin.visible);
    popups.ir.root.classList.toggle("hidden", !vm.popups.ir.visible);
    popups.pin.digits.textContent = (vm.popups.pin.digits + "______").slice(0, 6);
    popups.ir.validate.disabled = !vm.popups.ir.decision;
    if (!vm.popups.bt.visible) delete scrollStart.loading;
    if (!vm.popups.ir.visible) delete scrollStart.ir;
    renderEqualizer();
  }

  function renderCover() {
    const node = widgets.cover_art;
    if (!node || !node.art) return;
    if (coverUri && node.art.src !== coverUri) node.art.src = coverUri;
    node.art.classList.toggle("hidden", !coverUri || !vm || !vm.cover.visible);
  }

  function renderEqualizer() {
    if (!equalizer || !vm) return;
    const ctx = prepare(equalizer);
    if (!vm.eq.enabled) return;
    const columns = Math.max(1, vm.eq.columns);
    const rows = Math.max(1, vm.eq.rows);
    const columnGap = 6;
    const barGap = 2;
    const baseWidth = Math.trunc((equalizer.width - columnGap * (columns - 1)) / columns);
    const width = Math.max(1, Math.trunc(baseWidth * 0.95));
    const height = Math.max(1, Math.trunc(Math.trunc((equalizer.height - barGap * (rows - 1)) / rows) * 1.02));
    for (let c = 0; c < columns; ++c) {
      const level = Math.min(Math.max(spectrum[c] || 0, 0), rows);
      for (let r = 0; r < rows; ++r) {
        if (r >= level) ctx.fillStyle = "rgb(20,10,8)";
        else if (r < 6) ctx.fillStyle = "rgb(60,120,255)";
        else if (r < 10) ctx.fillStyle = "rgb(255,165,0)";
        else ctx.fillStyle = "rgb(255,0,0)";
        ctx.fillRect(c * (width + columnGap),
                     equalizer.height - (r + 1) * (height + barGap) + barGap, width, height);
      }
    }
  }

  function renderLcd() {
    if (!lcd.one) return;
    const cfg = M.config();
    const top = prepare(lcd.one);
    const bottom = prepare(lcd.two);
    if (!vm.lcd.enabled) return;
    M.renderScroll(top, vm.lcd.top, lcd.one.width, lcd.one.height, 0, false, cfg);
    // Un message temporaire reste fixe s'il tient dans la ligne : en défilant,
    // il disparaîtrait avant d'avoir été lu
    const fixed = vm.lcd.message && M.textWidth(vm.lcd.bottom, cfg) <= lcd.two.width + 4;
    M.renderScroll(bottom, vm.lcd.bottom, lcd.two.width, lcd.two.height,
                   ticksSince("lcd", vm.lcd.bottom), !fixed, cfg);
  }

  function renderBluetoothList() {
    const bt = vm.popups.bt;
    if (!bt.visible) return;
    const p = popups.bt;
    const contexts = p.lines.map(prepare);
    if (bt.mode === "loading") {
      const center = Math.trunc(p.lines.length / 2);
      const surface = p.lines[center];
      M.renderScroll(contexts[center], LOADING_TEXT, surface.width, surface.height,
                     ticksSince("loading", LOADING_TEXT), true, M.config(p.matrix));
      return;
    }
    const first = firstVisible(bt, p.lines.length);
    p.lines.forEach((surface, line) => {
      const item = bt.items[first + line];
      if (!item) return;
      const active = first + line === bt.selected;
      if (active) {
        contexts[line].fillStyle = "rgba(255,130,80," + 140 / 255 + ")";
        contexts[line].fillRect(0, 0, surface.width, surface.height);
      }
      const cfg = M.config(Object.assign({}, p.matrix, active ? { color: "#fff" } : {}));
      M.renderLine(contexts[line], item.label, surface.width, surface.height, item.connected, cfg);
    });
  }

  function renderIr() {
    const ir = vm.popups.ir;
    if (!ir.visible) return;
    const rows = [
      { text: "LEARN RC", color: "#fff", back: "rgba(20,20,20,0.86)", scroll: false },
      { text: ir.question, color: "#fff", back: "rgba(220,90,25,0.86)", scroll: true },
      { text: ir.status, color: "rgb(210,255,210)", back: null, scroll: false }
    ];
    const ticks = ticksSince("ir", ir.question);
    rows.forEach((row, i) => {
      const surface = popups.ir.rows[i];
      const ctx = prepare(surface);
      if (row.back) {
        ctx.fillStyle = row.back;
        ctx.fillRect(0, 0, surface.width, surface.height);
      }
      M.renderScroll(ctx, row.text, surface.width, surface.height, ticks, row.scroll,
                     M.config({ color: row.color, scrollSpeedPx: 8, drawSeparators: false }));
    });
  }

  // Le défilement est animé ici, indépendamment des mises à jour du C++
  let lastTick = -1;
  function frame() {
    if (vm) {
      const tick = Math.floor(performance.now() / TICK_MS);
      if (tick !== lastTick || dirty) {
        lastTick = tick;
        if (dirty) renderState();
        dirty = false;
        renderLcd();
        renderBluetoothList();
        renderIr();
      }
    }
    window.requestAnimationFrame(frame);
  }

  // ---------------------------------------------------------------- entrées
  function sendPointer(phase, target) {
    window.cdp_pointer({ phase, target });
  }

  function bindInputs() {
    stage.addEventListener("pointerdown", (e) => {
      if (e.button !== 0) return;
      const target = e.target.closest("[data-widget]");
      if (!target) return;
      target.setPointerCapture(e.pointerId);
      sendPointer("down", target.dataset.widget);
    });
    const release = (phase) => (e) => {
      const target = e.target.closest("[data-widget]");
      if (target) sendPointer(phase, target.dataset.widget);
    };
    stage.addEventListener("pointerup", release("up"));
    stage.addEventListener("pointercancel", release("cancel"));
    // Molette sur le curseur ou la touche muet : le volume monte ou baisse
    stage.addEventListener("wheel", (e) => {
      if (!e.deltaY || !slider) return;
      window.cdp_slider(Object.assign({ phase: "wheel", direction: e.deltaY > 0 ? 1 : -1 },
                                      slider.scene(e)));
      e.preventDefault();
    }, { passive: false });
    document.addEventListener("contextmenu", (e) => e.preventDefault());
    document.addEventListener("keydown", (e) => {
      if (e.repeat) return;
      if (e.key === " " || e.key.startsWith("Media") || (e.ctrlKey && e.key.toLowerCase() === "q")) {
        e.preventDefault();
      }
      window.cdp_key({ key: e.key, ctrl: e.ctrlKey, shift: e.shiftKey });
    });
    window.addEventListener("resize", resize);
  }

  window.cdp = {
    onState(state) { vm = state; dirty = true; },
    onSpectrum(levels) { spectrum = levels; renderEqualizer(); },
    onCover(uri) { coverUri = uri; renderCover(); }
  };

  async function start() {
    const info = await window.cdp_getLayout();
    layout = info.layout;
    assets = info.assetsBase;
    build();
    bindInputs();
    resize();
    window.requestAnimationFrame(frame);
    await window.cdp_ready();
  }

  start().catch((error) => log("JS: " + error));
})();
