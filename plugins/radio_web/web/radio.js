// Page 2D du tuner : affiche l'état calculé en C++ et transmet les gestes. Aucune
// règle ici : positions, molette et touches partent telles quelles
"use strict";

(() => {
  const FONT = window.CDP_FONT5X7;
  const SVG = "http://www.w3.org/2000/svg";
  const stage = document.getElementById("stage");
  let layout = null;
  let state = null;
  let logo = null;
  let scale = 1;
  const views = [];        // fonctions de mise à jour, une par élément
  const scrolls = {};

  const log = (message) => { if (window.cdp_log) window.cdp_log(String(message)); };
  window.addEventListener("error", (e) => log("JS: " + e.message + " (" + e.filename + ":" + e.lineno + ")"));
  window.addEventListener("unhandledrejection", (e) => log("JS: " + e.reason));

  const ICONS = {
    globe: "M0-10a10 10 0 1 0 .01 0M-10 0h20M0-10c-6 5-6 15 0 20M0-10c6 5 6 15 0 20M-8.7-5h17.4M-8.7 5h17.4",
    disc: "M0-10a10 10 0 1 0 .01 0M0-3a3 3 0 1 0 .01 0",
    previous: "M-10-8h2.5v16h-2.5zM-7 0L1-8v16zM1 0L9-8v16z",
    next: "M10-8H7.5v16H10zM7 0L-1-8v16zM-1 0L-9-8v16z",
    playpause: "M-11-9L1 0-11 9zM4-9h3v18H4zM9-9h3v18H9z",
    play: "M-7-10L10 0-7 10z",
    stop: "M-8-8h16v16H-8z",
    speaker: "M-10-4h4l6-6v20l-6-6h-4zM3-5q4 5 0 10M6-8q7 8 0 16",
    speaker_off: "M-10-4h4l6-6v20l-6-6h-4zM4-4l8 8M12-4l-8 8",
    power: "M-5-7a9 9 0 1 0 10 0M0-11V0"
  };
  const STROKED = { globe: true, disc: true, speaker: true, speaker_off: true, power: true };

  function el(tag, className, parent) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    (parent || stage).appendChild(node);
    return node;
  }

  function svg(tag, attributes, parent) {
    const node = document.createElementNS(SVG, tag);
    for (const name in attributes) node.setAttribute(name, attributes[name]);
    if (parent) parent.appendChild(node);
    return node;
  }

  function place(node, r) {
    node.style.left = r[0] + "px";
    node.style.top = r[1] + "px";
    node.style.width = r[2] + "px";
    node.style.height = r[3] + "px";
    return node;
  }

  function surface(parent, width, height) {
    const canvas = el("canvas", "", parent);
    canvas.style.width = width + "px";
    canvas.style.height = height + "px";
    return { canvas, ctx: canvas.getContext("2d"), width, height, key: null, scale: 0 };
  }

  // true si le contenu doit être redessiné (surface vidée)
  function begin(s, key) {
    if (s.key === key && s.scale === scale) return false;
    s.key = key;
    if (s.scale !== scale) {
      s.scale = scale;
      s.canvas.width = Math.round(s.width * scale);
      s.canvas.height = Math.round(s.height * scale);
    }
    s.ctx.setTransform(1, 0, 0, 1, 0, 0);
    s.ctx.clearRect(0, 0, s.canvas.width, s.canvas.height);
    s.ctx.setTransform(scale, 0, 0, scale, 0, 0);
    return true;
  }

  // Matrice de points 5x7 à pas libre
  const matrixWidth = (text, pitch) => (text ? (text.length * 6 - 1) * pitch : 0);
  function matrix(ctx, text, x, y, pitch, color) {
    ctx.fillStyle = color;
    for (let i = 0; i < text.length; ++i) {
      const left = x + i * 6 * pitch;
      const rows = FONT[text.charCodeAt(i) - 32] || FONT[0];
      for (let row = 0; row < 7; ++row)
        for (let col = 0; col < 5; ++col)
          if (rows[row] & (1 << (4 - col)))
            ctx.fillRect(left + col * pitch, y + row * pitch, pitch * 0.82, pitch * 0.82);
    }
  }

  // Décalage d'un texte trop long : pause, défilement, pause, retour
  function scrollOffset(id, text, overflow, now) {
    if (!scrolls[id] || scrolls[id].text !== text) scrolls[id] = { text, since: now };
    if (overflow <= 0) return 0;
    const travel = overflow / 40 * 1000;
    const phase = (now - scrolls[id].since) % (3000 + travel);
    return phase < 1500 ? 0 : Math.min(phase - 1500, travel) / 1000 * 40;
  }

  function line(ctx, id, text, x, width, centerY, pitch, color, align, now, scrolling) {
    if (!text) return;
    const full = matrixWidth(text, pitch);
    let left = x;
    let offset = 0;
    if (full <= width) {
      if (align === "right") left = x + width - full;
      else if (align === "center") left = x + (width - full) / 2;
    } else if (scrolling) {
      offset = scrollOffset(id, text, full - width, now);
    }
    ctx.save();
    ctx.beginPath();
    ctx.rect(x, centerY - 4 * pitch - 2, width, 8 * pitch + 4);
    ctx.clip();
    ctx.shadowColor = color;
    ctx.shadowBlur = 3;
    matrix(ctx, text, left - offset, centerY - 3.5 * pitch, pitch, color);
    ctx.restore();
  }

  // ---------------------------------------------------------- éléments
  const litInk = () => layout.finish === "noir" ? "#cfe0ff" : layout.lcdColor;

  function engraving(e, parent, rect, text, size, spacing, align) {
    const node = place(el("div", "engraving " + align, parent), rect);
    node.style.fontSize = size + "px";
    node.style.letterSpacing = spacing + "px";
    node.textContent = text;
    return node;
  }

  function icon(parent, name, cx, cy, size) {
    const root = svg("svg", { width: size, height: size, viewBox: "-12 -12 24 24" }, parent);
    root.style.left = (cx - size / 2) + "px";
    root.style.top = (cy - size / 2) + "px";
    const path = svg("path", { d: ICONS[name] || "" }, root);
    return (color) => {
      if (STROKED[name]) {
        path.setAttribute("fill", name.startsWith("speaker") ? color : "none");
        path.setAttribute("stroke", color);
        path.setAttribute("stroke-width", "2");
      } else {
        path.setAttribute("fill", color);
      }
    };
  }

  function buildKey(e) {
    const memory = e.kind === "preset";
    const node = place(el("div", "key" + (memory ? " preset" : "")), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const caption = !!e.text, valued = e.value === "pays";
    const wide = w > h * 1.6 && h < 52;
    let paint = null;
    if (e.icon) {
      let cx = w / 2, cy = h / 2, size = Math.min(h, w) * 0.5;
      if (valued || (caption && wide)) { cx = w * 0.34; size = Math.min(h * 0.55, w * 0.32); }
      else if (caption) { cy = h * 0.40; size = Math.min(h, w) * 0.40; }
      paint = icon(node, e.icon, cx, cy, size);
    }
    const label = (text, x, y, width, size) => {
      const t = el("div", "label", node);
      t.style.left = x + "px"; t.style.top = (y - 9) + "px";
      t.style.width = width + "px"; t.style.fontSize = size + "px";
      t.textContent = text;
      return t;
    };
    let value = null, number = null, legend = null, lamp = null, bar = null, progress = null;
    if (valued) value = label("", w * 0.52, h / 2, w * 0.4, 15);
    const index = memory && e.command.startsWith("preset") ? Number(e.command.slice(6)) - 1 : -1;
    if (index >= 0) {
      const numberX = e.led === "left" ? w * 0.42 : 0;
      const numberW = e.led === "left" ? w * 0.24 : w;
      number = label(String(index + 1), numberX, e.led === "top" ? h * 0.36 : h / 2, numberW, 15);
      if (e.led === "left" || e.led === "top") {
        lamp = el("div", "dot", node);
        place(lamp, e.led === "left" ? [w * 0.34 - 3, h / 2 - 3, 6, 6] : [w / 2 - 14, h * 0.36 - 3, 6, 6]);
      }
      if (e.led === "bar") bar = place(el("div", "", node), [w * 0.16, h - 4, w * 0.68, 3]);
      if (e.legend) legend = label("", 0, h * 0.76, w, 10);
      progress = el("div", "", node);
      progress.style.background = layout.accent;
    } else if (caption) {
      if (memory) label(e.text, 0, h * 0.79, w, 12);
      else if (e.icon && wide) label(e.text, w * 0.50, h / 2, w * 0.44, 12);
      else label(e.text, 0, h * 0.79, w, 10.5);
    }
    return (s) => {
      const button = s.buttons[e.command] || {};
      node.classList.toggle("pressed", !!button.pressed);
      const muting = e.command === "mute" && s.muted && s.power;
      const backlit = !!e.color && s.power;
      if (paint) paint(muting ? litInk() : backlit ? e.color : "var(--key-ink)");
      node.style.color = muting || (backlit && e.command !== "power") ? litInk() : "var(--key-ink)";
      if (value) value.textContent = s.country;
      if (index >= 0) {
        const preset = s.presets[index];
        const color = e.led === "left" ? layout.lcdColor : layout.accent;
        if (lamp) { lamp.style.color = color; lamp.classList.toggle("lit", preset.active); }
        if (bar) {
          bar.style.background = preset.active ? color : "rgba(0,0,0,.18)";
          bar.style.boxShadow = preset.active ? "0 0 7px " + color : "none";
        }
        if (legend) legend.textContent = s.power ? s.presetLegends[index] : "";
        place(progress, [4, h + 1, (w - 8) * preset.longPress, 3]);
      }
    };
  }

  function buildKnob(e) {
    const node = place(el("div", "knob"), e.rect);
    const r = e.radius;
    const root = svg("svg", { width: 2 * r, height: 2 * r, viewBox: [-r, -r, 2 * r, 2 * r].join(" ") }, node);
    svg("circle", { r: r * 0.97, fill: "#6b6b70", stroke: "#2c2c30", "stroke-width": r * 0.06,
                    "stroke-dasharray": (r * 0.075) + " " + (r * 0.055) }, root);
    const dark = layout.finish === "noir";
    svg("circle", { r: r * 0.80, fill: dark ? "#34343a" : layout.finish === "argent" ? "#cfd0d4" : "#cdb98f",
                    stroke: "rgba(255,255,255,.5)", "stroke-width": 1.5 }, root);
    for (let ring = 0.2; ring < 0.78; ring += 0.12)
      svg("circle", { r: r * ring, fill: "none", stroke: "rgba(0,0,0,.08)" }, root);
    const turning = svg("g", {}, root);
    const color = e.color || "#e8e8e8";
    if (e.mark === "dot") svg("circle", { cy: -r * 0.58, r: Math.max(3.5, r * 0.065), fill: color }, turning);
    else svg("line", { y1: -r * 0.36, y2: -r * 0.69, stroke: color, "stroke-linecap": "round",
                       "stroke-width": Math.max(2.4, r * 0.07) }, turning);
    return (s) => turning.setAttribute("transform", "rotate(" + s.knobs[e.command] + ")");
  }

  function buildRound(e) {
    const node = place(el("div", "key round"), e.rect);
    node.style.borderRadius = "50%";
    const d = 2 * e.radius;
    const cap = place(el("div", "", node), [d * 0.12, d * 0.12, d * 0.76, d * 0.76]);
    cap.style.borderRadius = "50%";
    cap.style.background = "radial-gradient(circle at 40% 35%, " + (e.color || "#b3261e") + ", #5c100c)";
    const paint = icon(node, e.icon, e.radius, e.radius, d * 0.40);
    return (s) => {
      node.classList.toggle("pressed", !!(s.buttons[e.command] || {}).pressed);
      cap.style.filter = s.power ? "brightness(1.15)" : "brightness(.7)";
      paint(s.power ? "#fff4f0" : "#c9a8a4");
    };
  }

  function buildLcd(e) {
    const box = place(el("div", "window"), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const screen = surface(box, w, h);
    const l = layout.lcd;
    return (s, now) => {
      begin(screen, "image " + now);   // effacé à chaque image (défilement, analyseur)
      const ctx = screen.ctx;
      if (!s.power) return;
      const color = layout.lcdColor;
      const inner = w - 2 * l.margin;
      if (s.lcd.message) {
        line(ctx, "state", s.lcd.message, l.margin, inner, l.state, l.stateDot, color, "left", now);
      } else {
        ctx.globalAlpha = 0.85;
        line(ctx, "state", s.lcd.left, l.margin, inner * 0.6, l.state, l.stateDot, color, "left", now);
        line(ctx, "format", s.lcd.right, l.margin + inner * 0.6, inner * 0.4, l.state, l.stateDot,
             color, "right", now);
        line(ctx, "position", s.lcd.center, w / 2 - 90, 180, l.state, l.stateDot, color, "center", now);
        ctx.globalAlpha = 1;
      }
      line(ctx, "name", s.lcd.name, l.margin, inner, l.name, l.nameDot, color, "left", now, true);
      line(ctx, "title", s.lcd.title, l.margin, inner, l.title, l.titleDot, color, "left", now, true);
      if (l.buffer >= 0 && !s.splash) {
        const pitch = l.stateDot * 0.9;
        const labelWidth = matrixWidth("TAMPON", pitch);
        const percentWidth = matrixWidth("100 %", pitch);
        const left = l.margin + labelWidth + 12;
        const right = w - l.margin - percentWidth - 12;
        line(ctx, "tampon", "TAMPON", l.margin, labelWidth, l.buffer, pitch, color, "left", now);
        ctx.fillStyle = color;
        ctx.globalAlpha = 0.18;
        ctx.fillRect(left, l.buffer - 3, right - left, 6);
        ctx.globalAlpha = 0.85;
        ctx.fillRect(left, l.buffer - 3, (right - left) * s.bufferPercent / 100, 6);
        ctx.globalAlpha = 1;
        line(ctx, "percent", s.bufferPercent + " %", w - l.margin - percentWidth, percentWidth,
             l.buffer, pitch, color, "right", now);
      }
      if (l.details >= 0)
        line(ctx, "details", s.lcd.details, l.margin, inner * 0.8, l.details, l.detailsDot, color, "left", now);
      if (l.signal[2] > 1) {
        const lit = Math.round(5 * s.quality);
        const step = l.signal[2] / 5;
        for (let i = 0; i < 5; ++i) {
          const height = l.signal[3] * (0.32 + 0.17 * i);
          ctx.globalAlpha = i < lit ? 0.9 : 0.18;
          ctx.fillStyle = color;
          ctx.fillRect(l.signal[0] + step * i, l.signal[1] + l.signal[3] - height, step * 0.62, height);
        }
        ctx.globalAlpha = 1;
      }
      if (l.analyzer[2] > 1) {
        const [ax, ay, aw, ah] = l.analyzer;
        const width = Math.max(1, Math.floor(Math.floor((aw - 6 * (l.columns - 1)) / l.columns) * 0.95));
        const cell = Math.max(1, Math.floor(Math.floor((ah - 2 * (l.rows - 1)) / l.rows) * 1.02));
        ctx.fillStyle = color;
        for (let c = 0; c < l.columns; ++c)
          for (let r = 0; r < l.rows; ++r) {
            const on = r < (s.spectrum[c] || 0);
            ctx.globalAlpha = on ? 0.55 + 0.45 * r / l.rows : 0.06;
            ctx.fillRect(ax + c * (width + 6), ay + ah - (r + 1) * (cell + 2) + 2, width, cell);
          }
        ctx.globalAlpha = 1;
      }
    };
  }

  function buildLogo(e) {
    const box = place(el("div", "window"), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const picture = el("img", "", box);
    picture.alt = "";
    place(picture, [w * 0.09, h * 0.09, w * 0.82, h * 0.82]);
    picture.style.objectFit = "contain";
    const drawn = svg("svg", { width: w, height: h }, box);
    const cx = w / 2, cy = h * 0.43, r = Math.min(w, h) * 0.22;
    const accent = { fill: "none", stroke: layout.accent };
    svg("circle", Object.assign({ cx, cy, r, "stroke-width": 2.2 }, accent), drawn);
    const base = cy + r * 0.26;
    svg("circle", { cx, cy: base, r: r * 0.09, fill: layout.accent }, drawn);
    for (const k of [0.30, 0.52]) {
      const a = r * k, dx = a * 0.883, dy = a * 0.469;
      svg("path", Object.assign({ d: `M${cx - dx} ${base - dy}A${a} ${a} 0 0 1 ${cx + dx} ${base - dy}`,
                                  "stroke-width": 3.4 }, accent), drawn);
    }
    svg("line", Object.assign({ x1: cx - r * .65, x2: cx + r * .65, y1: base + r * .2, y2: base + r * .2,
                                "stroke-width": 1.4 }, accent), drawn);
    const text = (y, size, fill, spacing) => svg("text", { x: cx, y, fill, "text-anchor": "middle",
      "font-size": size, "letter-spacing": spacing }, drawn);
    const name = text(cy + r + 40, 20, "#f3e8d2", 3);
    const tags = text(cy + r + 62, 12, layout.accent, 1.5);
    return (s) => {
      const shown = s.power && !s.splash && !!s.stationUuid;
      const real = shown && !!logo;
      picture.style.display = real ? "" : "none";
      if (real && picture.getAttribute("src") !== logo) picture.setAttribute("src", logo);
      drawn.style.display = shown && !real ? "" : "none";
      const upper = s.station.toUpperCase();
      name.textContent = upper.length > 17 ? upper.slice(0, 16) + "…" : upper;
      tags.textContent = s.stationTags;
    };
  }

  function buildVu(e) {
    const box = place(el("div", "window"), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const root = svg("svg", { width: w, height: h }, box);
    const back = svg("rect", { width: w, height: h }, root);
    const px = w / 2, py = h * 1.04, radius = h * 0.74, length = h * 0.84;
    const at = (angle, r) => [px + r * Math.sin(angle * Math.PI / 180), py - r * Math.cos(angle * Math.PI / 180)];
    const arc = (from, to, color, width) => {
      const a = at(from, radius), b = at(to, radius);
      svg("path", { d: `M${a}A${radius} ${radius} 0 0 1 ${b}`, fill: "none", stroke: color,
                    "stroke-width": width }, root);
    };
    const marks = layout.vu.marks;
    const zero = marks.find((m) => m.label === "0").angle;
    arc(-layout.vu.sweep / 2, zero, "#221c14", 2.2);
    arc(zero, layout.vu.sweep / 2, "#c03020", 6);
    for (const mark of marks) {
      const a = at(mark.angle, radius - 12), b = at(mark.angle, radius + 1), t = at(mark.angle, radius + 15);
      svg("line", { x1: a[0], y1: a[1], x2: b[0], y2: b[1], stroke: "#221c14", "stroke-width": 2 }, root);
      svg("text", { x: t[0], y: t[1] + 4, "text-anchor": "middle", "font-size": 11,
                    fill: mark.red ? "#c03020" : "#221c14" }, root).textContent = mark.label;
    }
    svg("text", { x: px, y: h * 0.76, "text-anchor": "middle", "font-size": 18, fill: "#221c14" }, root)
      .textContent = "VU";
    const needle = svg("line", { x1: px, y1: py, x2: px, y2: py - length, stroke: "#14100c", "stroke-width": 2 }, root);
    svg("rect", { x: px - 13, y: h - 11, width: 26, height: 16, rx: 5, fill: "#121214" }, root);
    return (s) => {
      back.setAttribute("fill", s.power ? "#f1dfb6" : "#494640");
      const angle = s.vuAngles[e.role === "droite" ? 1 : 0];
      needle.setAttribute("transform", `rotate(${angle} ${px} ${py})`);
    };
  }

  function buildDial(e) {
    const [x0, y0, w, h] = e.rect;
    const node = place(el("div", ""), e.rect);
    const root = svg("svg", { width: w, height: h }, node);
    const band = svg("g", {}, root);
    const d = layout.dial;
    const needle = svg("rect", { y: d.needleTop, width: 3, height: d.needleBottom - d.needleTop,
                                 fill: "#e8362a" }, root);
    let key = null;
    return (s) => {
      const next = JSON.stringify([s.bandSize, s.genre, s.power, s.zones]);
      if (next !== key) {
        key = next;
        band.textContent = "";
        const n = s.bandSize;
        const ink = s.power ? "#cebc92" : "#504c42";
        const x = (i) => 8 + (w - 16) * (n > 1 ? i / (n - 1) : 0.5);
        const stroke = (x1, y1, x2, y2) => svg("line", { x1, y1, x2, y2, stroke: ink }, band);
        const text = (px, y, value, size, fill, spacing) => {
          svg("text", { x: px, y: y + size / 3, "text-anchor": "middle", "font-size": size, fill,
                        "letter-spacing": spacing || 0 }, band).textContent = value;
        };
        if (n < 1) return;
        stroke(x(0), d.tickTop, x(n - 1), d.tickTop);
        for (let i = 0; i < n; ++i) {
          const major = i % 8 === 7 || i === 0 || i === n - 1;
          stroke(x(i), d.tickTop, x(i), major ? d.tickBottom : d.tickTop + (d.tickBottom - d.tickTop) * 0.45);
        }
        let previous = 0;
        for (const v of [1, Math.floor(n / 4), Math.floor(n / 2), Math.floor(3 * n / 4), n]) {
          if (v <= previous) continue;
          previous = v;
          text(x(v - 1), d.numbers, String(v), 10, ink);
        }
        for (const zone of s.zones) {
          const centre = (x(zone.first) + x(zone.first + zone.count - 1)) / 2;
          text(Math.max(30, Math.min(w - 30, centre)), d.genres + 6, zone.genre, 11,
               s.power && zone.genre === s.genre ? "#fffae8" : ink, 2);
        }
      }
      needle.setAttribute("x", 8 + (w - 16) * s.dialPosition - 1.5);
      needle.style.opacity = s.power ? 1 : 0.4;
    };
  }

  function buildElement(e) {
    const r = e.rect;
    switch (e.kind) {
      case "key":
      case "preset": return buildKey(e);
      case "knob": return buildKnob(e);
      case "round": return buildRound(e);
      case "lcd": return buildLcd(e);
      case "logo": return buildLogo(e);
      case "vu": return buildVu(e);
      case "dial": return buildDial(e);
      case "engraving":
        engraving(e, stage, r, e.text, e.size, e.spacing, e.align).style.zIndex = e.layer + 1;
        return null;
      case "plate": place(el("div", "plaque"), r); return null;
      case "screw": place(el("div", "screw"), r); return null;
      case "led": {
        const lamp = place(el("div", "dot"), r);
        lamp.style.color = e.color;
        engraving(e, stage, [r[0] + r[2] + 5, r[1] + r[3] / 2 - 9, 80, 18], e.text, 11.5, 2, "left");
        return (s) => lamp.classList.toggle("lit", s.power && !!(e.role === "wifi" ? s.wifiLed
          : e.role === "flux" ? s.streamLed : e.role === "enreg" ? s.recordLed : false));
      }
      case "ledbar": {
        const width = (r[2] - 2 * (e.segments - 1)) / e.segments;
        const bars = [];
        for (let i = 0; i < e.segments; ++i)
          bars.push(place(el("div", ""), [r[0] + i * (width + 2), r[1], width, r[3]]));
        return (s) => bars.forEach((bar, i) => {
          const tint = i >= e.segments - 1 ? "#f23324" : i >= e.segments - 3 ? "#faad0d" : "#29bd4d";
          bar.style.background = s.power && i < Math.round(e.segments * s.quality) ? tint : "#7a7d84";
        });
      }
      case "network": {
        const holder = place(el("div", ""), [r[0], r[1], 30, r[3]]);
        const root = svg("svg", { width: 30, height: r[3] }, holder);
        const base = r[3] - 3;
        const parts = [svg("circle", { cx: 15, cy: base - 2, r: 2.4 }, root)];
        for (let a = 1; a <= 3; ++a) {
          const radius = 17 * (0.18 + 0.26 * a), dx = radius * 0.72, dy = radius * 0.69;
          parts.push(svg("path", { d: `M${15 - dx} ${base - 2 - dy}A${radius} ${radius} 0 0 1 ${15 + dx} ${base - 2 - dy}`,
                                   fill: "none", "stroke-width": 2.2 }, root));
        }
        const legend = engraving(e, stage, [r[0] + 36, r[1], r[2] - 36, r[3]], "", e.size, e.spacing, "left");
        legend.style.zIndex = 2;
        holder.style.zIndex = 2;
        return (s) => {
          legend.textContent = s.network;
          parts.forEach((part, i) => {
            const lit = s.power && s.networkBars >= i + 1;
            part.setAttribute(i ? "stroke" : "fill", lit ? litInk() : "rgba(90,80,60,.35)");
          });
        };
      }
      case "flags": {
        const split = r[2] * 0.62;
        const stereo = engraving(e, stage, [r[0], r[1], split - 6, r[3]], "STÉRÉO ·", e.size, e.spacing, "right");
        const hd = engraving(e, stage, [r[0] + split + 6, r[1], r[2] - split - 6, r[3]], "HD", e.size, e.spacing, "left");
        stereo.style.zIndex = hd.style.zIndex = 2;
        return (s) => {
          for (const [node, lit] of [[stereo, s.stereo], [hd, s.hd]]) {
            node.style.color = s.power && lit ? litInk() : "var(--ink)";
            node.style.opacity = s.power && lit ? 1 : 0.45;
          }
        };
      }
      case "volume": {
        const node = engraving(e, stage, r, "", e.size, e.spacing, "left");
        node.style.color = e.color || layout.accent;
        return (s) => { node.textContent = s.power ? (s.muted ? "-- " : "— ") + s.volume : ""; };
      }
      default: return null;
    }
  }

  // ---------------------------------------------------------- popups
  function buildPopups() {
    const p = layout.popup;
    const shade = el("div", "shade hidden");
    shade.style.zIndex = 10;
    const countries = place(el("div", "popup hidden"), p.countryPanel);
    const decoder = place(el("div", "popup hidden"), p.decoderPanel);
    countries.style.zIndex = decoder.style.zIndex = 11;
    countries.style.background = decoder.style.background = "#0a0c10";
    // Surfaces en coordonnées de la scène, calées sur le panneau
    const list = surface(stage, 1024, 600);
    list.canvas.style.position = "absolute";
    list.canvas.style.zIndex = 12;
    return (s, now) => {
      const showCountries = s.power && s.countries.visible;
      const showDecoder = s.power && s.decoder.visible;
      shade.classList.toggle("hidden", !showCountries && !showDecoder);
      countries.classList.toggle("hidden", !showCountries);
      decoder.classList.toggle("hidden", !showDecoder);
      list.canvas.classList.toggle("hidden", !showCountries && !showDecoder);
      list.key = null;
      begin(list, "popup");
      const ctx = list.ctx;
      const color = layout.lcdColor;
      if (showCountries) {
        const title = p.countryTitle;
        line(ctx, "pt", "PAYS", title[0], title[2], title[1] + title[3] / 2, 2.4, color, "center", now);
        if (s.countries.loading || !s.countries.items.length) {
          const r = p.countryLines[4];
          line(ctx, "pw", "CHARGEMENT...", r[0], r[2], r[1] + r[3] / 2, 2.4, color, "center", now);
          return;
        }
        for (let i = 0; i < p.countryLines.length; ++i) {
          const index = s.firstCountry + i;
          const item = s.countries.items[index];
          if (!item) break;
          const r = p.countryLines[i];
          const selected = index === s.countries.selected;
          if (selected) {
            ctx.fillStyle = color;
            ctx.globalAlpha = 0.26;
            ctx.fillRect(r[0], r[1], r[2], r[3]);
            ctx.globalAlpha = 1;
          }
          const tint = selected ? "#ffffff" : color;
          line(ctx, "pl" + i, s.countryLines[index], r[0] + 14, r[2] - 130, r[1] + r[3] / 2, 2.2, tint, "left", now);
          line(ctx, "pn" + i, item.count, r[0] + r[2] - 110, 96, r[1] + r[3] / 2, 2, tint, "right", now);
        }
      } else if (showDecoder) {
        const t = p.decoderText;
        const step = Math.min(34, t[3] / Math.max(1, s.decoder.lines.length));
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        s.decoder.lines.forEach((value, i) => {
          ctx.font = (i === 0 ? 20 : 17) + "px 'DejaVu Sans Mono', Consolas, monospace";
          ctx.fillStyle = i === 0 ? "#ffffff" : color;
          ctx.fillText(value, t[0] + t[2] / 2, t[1] + step * (i + 0.5), t[2]);
        });
        const ok = p.decoderOk;
        ctx.fillStyle = color;
        ctx.globalAlpha = 0.3;
        ctx.fillRect(ok[0], ok[1], ok[2], ok[3]);
        ctx.globalAlpha = 1;
        ctx.fillStyle = "#ffffff";
        ctx.font = "24px 'DejaVu Sans Mono', Consolas, monospace";
        ctx.fillText("OK", ok[0] + ok[2] / 2, ok[1] + ok[3] / 2);
      }
    };
  }

  // ---------------------------------------------------------- page
  function build() {
    stage.textContent = "";
    views.length = 0;
    stage.className = layout.finish;
    const plate = el("div", "plate-bg");
    plate.style.backgroundImage = "url('" + layout.texture + "')";
    // Le fond d'abord, puis les fenêtres et enfin les commandes
    const order = { plate: 0, screw: 1, lcd: 2, logo: 2, vu: 2, dial: 3 };
    const sorted = layout.elements.slice().sort((a, b) =>
      (order[a.kind] === undefined ? 4 : order[a.kind]) - (order[b.kind] === undefined ? 4 : order[b.kind]));
    for (const element of sorted) {
      const update = buildElement(element);
      if (update) views.push(update);
    }
    views.push(buildPopups());
  }

  function resize() {
    const fit = Math.min(window.innerWidth / 1024, window.innerHeight / 600);
    stage.style.transform = "translate(" + (window.innerWidth - 1024 * fit) / 2 + "px," +
      (window.innerHeight - 600 * fit) / 2 + "px) scale(" + fit + ")";
    scale = Math.max(1, fit * (window.devicePixelRatio || 1));
  }

  function scenePoint(event) {
    const box = stage.getBoundingClientRect();
    return { x: (event.clientX - box.left) * 1024 / box.width,
             y: (event.clientY - box.top) * 600 / box.height };
  }

  function bindInput() {
    let active = null;
    const send = (phase, event) => {
      const p = scenePoint(event);
      window.cdp_radio_pointer({ phase, x: p.x, y: p.y });
    };
    window.addEventListener("pointerdown", (e) => {
      if (active !== null || e.button !== 0) return;
      active = e.pointerId;
      if (e.target.setPointerCapture) e.target.setPointerCapture(e.pointerId);
      send("down", e);
    });
    window.addEventListener("pointermove", (e) => { if (e.pointerId === active) send("move", e); });
    for (const [type, phase] of [["pointerup", "up"], ["pointercancel", "cancel"]])
      window.addEventListener(type, (e) => {
        if (e.pointerId !== active) return;
        active = null;
        send(phase, e);
      });
    window.addEventListener("wheel", (e) => {
      if (!e.deltaY) return;
      const p = scenePoint(e);
      window.cdp_radio_wheel({ x: p.x, y: p.y, direction: e.deltaY > 0 ? 1 : -1 });
      e.preventDefault();
    }, { passive: false });
    window.addEventListener("keydown", (e) => {
      if (e.repeat) return;
      // Rangée des chiffres : sur AZERTY, elle donne des signes sans Maj
      const digit = /^Digit([1-9])$/.exec(e.code || "");
      window.cdp_key({ key: digit ? digit[1] : e.key, ctrl: e.ctrlKey, shift: e.shiftKey });
      e.preventDefault();
    });
    window.addEventListener("contextmenu", (e) => e.preventDefault());
    window.addEventListener("resize", resize);
  }

  function frame(now) {
    if (layout && state) for (const update of views) update(state, now);
    window.requestAnimationFrame(frame);
  }

  window.cdp = {
    onState(value) { state = value; },
    onSpectrum() {},
    onCover(value) { logo = value; }
  };

  window.addEventListener("load", async () => {
    layout = await window.cdp_radio_getLayout();
    build();
    resize();
    bindInput();
    window.requestAnimationFrame(frame);
    await window.cdp_ready();
  });
})();
