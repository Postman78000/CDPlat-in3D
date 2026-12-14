// Page 2D du lecteur USB : affiche l'état calculé en C++ (modèle de vue et contenu de
// l'afficheur) et transmet les gestes. Aucune règle ici : positions, molette et touches
// partent telles quelles
"use strict";

(() => {
  const FONT = window.CDP_FONT5X7;
  const stage = document.getElementById("stage");
  let layout = null;
  let state = null;
  let cover = null;          // { width, height, canvas } ; null : aucune
  let coverSince = 0;
  let scale = 1;
  const views = [];
  const scrolls = {};

  const SCROLL_PAUSE = 1500, SCROLL_SPEED = 40;     // ms ; unités par seconde
  const SPECTRUM_FALL = 40;                          // segments par seconde
  const BLINK_MS = 250;
  const COVER_FADE = 300;
  // Valeurs de usbsurf::Bottom
  const SPECTRUM = 1, SPECTRUM_OFF = 2, PROGRESS = 3, INDETERMINATE = 4, BAR = 5;
  const LED_BLINK = 1, LED_STEADY = 2, LED_ERROR = 3;

  const log = (message) => { if (window.cdp_log) window.cdp_log(String(message)); };
  window.addEventListener("error", (e) => log("JS: " + e.message + " (" + e.filename + ":" + e.lineno + ")"));
  window.addEventListener("unhandledrejection", (e) => log("JS: " + e.reason));

  function el(tag, className, parent) {
    const node = document.createElement(tag);
    if (className) node.className = className;
    (parent || stage).appendChild(node);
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
    return { canvas, ctx: canvas.getContext("2d"), width, height, scale: 0 };
  }

  // Efface la surface et la prépare en unités de la scène
  function begin(s) {
    if (s.scale !== scale) {
      s.scale = scale;
      s.canvas.width = Math.round(s.width * scale);
      s.canvas.height = Math.round(s.height * scale);
    }
    s.ctx.setTransform(1, 0, 0, 1, 0, 0);
    s.ctx.clearRect(0, 0, s.canvas.width, s.canvas.height);
    s.ctx.setTransform(scale, 0, 0, scale, 0, 0);
    return s.ctx;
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
    const travel = overflow / SCROLL_SPEED * 1000;
    const phase = (now - scrolls[id].since) % (2 * SCROLL_PAUSE + travel);
    return phase < SCROLL_PAUSE ? 0 : Math.min(phase - SCROLL_PAUSE, travel) / 1000 * SCROLL_SPEED;
  }

  function line(ctx, id, text, x, width, centerY, pitch, color, align, now, scrolling, alpha) {
    if (!text) return;
    const full = matrixWidth(text, pitch);
    let left = x, offset = 0;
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
    ctx.globalAlpha = alpha === undefined ? 1 : alpha;
    ctx.shadowColor = color;
    ctx.shadowBlur = 3;
    matrix(ctx, text, left - offset, centerY - 3.5 * pitch, pitch, color);
    ctx.restore();
  }

  const litInk = () => layout.finish === "noir" ? "#cfe0ff" : layout.lcdColor;
  const button = (command) => (state && state.buttons[command]) || {};

  // ---------------------------------------------------------- éléments
  function engraving(e) {
    const node = place(el("div", "engraving"), e.rect);
    node.style.fontSize = e.size + "px";
    node.style.letterSpacing = e.spacing + "px";
    node.textContent = e.text;
    return null;
  }

  function buildPort(e) {
    const [x, y, w, h] = e.rect;
    const lip = place(el("div", ""), [x - 3, y - 3, w + 6, h + 6]);
    lip.style.background = "linear-gradient(#e6e6ea, #8e8e96)";
    lip.style.borderRadius = "5px";
    lip.style.boxShadow = "0 2px 5px rgba(0,0,0,.5)";
    const cavity = place(el("div", ""), [x, y, w, h]);
    cavity.style.background = "#050507";
    cavity.style.borderRadius = "3px";
    cavity.style.boxShadow = "0 0 0 1px #3c3c42, inset 0 3px 6px #000";
    const tongue = place(el("div", ""), [x + 8, y + h / 2 - 3.5, w - 16, 9.5]);
    tongue.style.background = "#78787f";
    const step = (w - 16) / 4;
    for (let i = 0; i < 4; ++i) {
      const pin = place(el("div", ""), [x + 8 + step * i + step * 0.18, y + h / 2 - 1.9, step * 0.64, 4.2]);
      pin.style.background = "#d6b254";
    }
    return null;
  }

  function buildLed(e) {
    const lamp = place(el("div", "dot"), e.rect);
    return (s, now) => {
      let on = false, color = "#33e661";
      if (s.power) {
        if (s.led === LED_STEADY) on = true;
        else if (s.led === LED_BLINK) on = now % (2 * BLINK_MS) < BLINK_MS;
        else if (s.led === LED_ERROR) { on = true; color = layout.errorColor; }
      }
      lamp.style.color = color;
      lamp.classList.toggle("lit", on);
    };
  }

  function buildKeyName(e) {
    const box = place(el("div", "window"), e.rect);
    const screen = surface(box, e.rect[2], e.rect[3]);
    let last = null;
    return (s) => {
      let value = s.keyLabel || "";
      const pitch = 2.1;
      while (value.length > 4 && matrixWidth(value, pitch) > e.rect[2]) value = value.slice(0, -1);
      const key = value + "|" + scale;
      if (key === last) return;
      last = key;
      const ctx = begin(screen);
      matrix(ctx, value, 0, (e.rect[3] - 7 * pitch) / 2, pitch, layout.lcdColor);
    };
  }

  function buildKey(e) {
    const mode = e.kind === "modekey";
    const node = place(el("div", "key" + (mode ? " mode" : "")), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const caption = !!e.text && !mode;
    const wide = w > h * 1.6 && h < 52;
    let lamp = null, label = null, glyph = null;
    if (e.icon) {
      let cx = w / 2, size = Math.min(h * 0.62, w * 0.62);
      if (caption && wide) { cx = w * 0.30; size = Math.min(h * 0.70, w * 0.30); }
      glyph = window.CDP_GLYPHS.glyph(node, e.icon, cx, h / 2, size);
    }
    if (caption && wide) {
      label = el("div", "label", node);
      place(label, [w * 0.48, 0, w * 0.46, h]);
      label.textContent = e.text;
    }
    if (mode) {
      lamp = el("div", "dot", node);
      place(lamp, [9, h / 2 - 3, 6, 6]);
      label = el("div", "label", node);
      place(label, [20, 0, w - 24, h]);
      label.textContent = e.text;
    }
    return (s) => {
      const b = button(e.command);
      node.classList.toggle("pressed", !!b.pressed);
      node.classList.toggle("disabled", b.enabled === false);
      const isPower = e.command === "power";
      const muted = e.command === "mute" && s.muted && s.power;
      if (glyph && e.command === "mute") glyph.setGlyph(muted ? "speaker_off" : e.icon);
      const lit = e.command === "mute" ? muted : s.power && !isPower && e.command !== "bluetooth";
      const bluetooth = e.command === "bluetooth" && s.power && s.bluetooth;
      const color = lit || bluetooth || (isPower && s.power) ? litInk() : "var(--key-ink)";
      node.style.color = mode ? "var(--key-ink)" : color;
      if (lamp) {
        lamp.style.color = litInk();
        lamp.classList.toggle("lit", s.power && !!b.on);
      }
    };
  }

  function buildSlider() {
    const sl = layout.slider;
    if (!sl.present) return null;
    const zone = place(el("div", "slider"), sl.zone);
    const [zx, zy] = sl.zone, [gx, gy, gw, gh] = sl.groove;
    const groove = place(el("div", "groove", zone), [gx - zx, gy - zy, gw, gh]);
    const fill = el("div", "fill-level", groove);
    const knob = place(el("div", "knob", zone), [gx + gw / 2 - zx - sl.knob[0] / 2, 0, sl.knob[0], sl.knob[1]]);
    // Touche muet sous le curseur ; absente (largeur nulle) quand elle est dans les commandes
    const hasMute = sl.mute[2] > 0;
    const mute = hasMute ? place(el("div", "key"), sl.mute) : null;
    if (mute) mute.style.borderRadius = "6px";
    const glyph = mute ? window.CDP_GLYPHS.glyph(mute, "speaker", sl.mute[2] / 2, sl.mute[3] / 2, sl.mute[3] * 0.8) : null;
    return (s) => {
      const level = Math.min(Math.max(s.volume, 0), 100) / 100;
      const centre = gy + gh * (1 - level);
      knob.style.top = (centre - sl.knob[1] / 2 - zy) + "px";
      knob.classList.toggle("held", !!s.sliderHeld);
      fill.style.top = (centre - gy) + "px";
      fill.style.height = (gh - (centre - gy)) + "px";
      fill.style.background = litInk();
      fill.style.opacity = !s.power ? 0 : s.muted ? 0.35 : 0.9;
      if (!mute) return;
      mute.classList.toggle("pressed", !!button("mute").pressed);
      glyph.setGlyph(s.muted && s.power ? "speaker_off" : "speaker");
      mute.style.color = s.muted && s.power ? litInk() : "var(--key-ink)";
    };
  }

  // ---------------------------------------------------------- pochette
  function buildCover(e) {
    const box = place(el("div", "window"), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const screen = surface(box, w, h);
    return (s, now) => {
      const ctx = begin(screen);
      ctx.fillStyle = s.power ? "#0e0e11" : "#080808";
      ctx.fillRect(0, 0, w, h);
      if (!s.power) return;
      const fade = Math.min(Math.max((now - coverSince) / COVER_FADE, 0), 1);
      if (cover) {
        const k = Math.min(w / cover.width, h / cover.height);
        ctx.globalAlpha = fade;
        ctx.drawImage(cover.canvas, (w - cover.width * k) / 2, (h - cover.height * k) / 2,
                      cover.width * k, cover.height * k);
        ctx.globalAlpha = 1;
        return;
      }
      drawUsbLogo(ctx, w, h);
      if (s.album && s.hasKey) {
        ctx.fillStyle = "rgba(210,210,210,.9)";
        ctx.font = "19px 'DejaVu Sans Mono', Consolas, monospace";
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(s.album, w / 2, h - 35, w - 28);
      }
    };
  }

  // Logo USB gravé, à défaut de pochette
  function drawUsbLogo(ctx, w, h) {
    ctx.save();
    ctx.translate(w / 2, h * 0.46);
    const u = Math.min(w, h) * 0.30;
    ctx.strokeStyle = ctx.fillStyle = layout.lcdColor;
    ctx.globalAlpha = 0.55;
    ctx.lineWidth = u * 0.07;
    ctx.lineCap = "round";
    ctx.beginPath(); ctx.moveTo(0, 0.62 * u); ctx.lineTo(0, -0.62 * u); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(0, -0.86 * u); ctx.lineTo(0.17 * u, -0.58 * u); ctx.lineTo(-0.17 * u, -0.58 * u); ctx.fill();
    ctx.beginPath(); ctx.arc(0, 0.62 * u, 0.13 * u, 0, 6.2832); ctx.fill();
    ctx.beginPath(); ctx.moveTo(0, 0.2 * u); ctx.lineTo(-0.36 * u, 0); ctx.lineTo(-0.36 * u, -0.26 * u); ctx.stroke();
    ctx.beginPath(); ctx.arc(-0.36 * u, -0.36 * u, 0.10 * u, 0, 6.2832); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(0, -0.1 * u); ctx.lineTo(0.34 * u, -0.3 * u); ctx.lineTo(0.34 * u, -0.38 * u); ctx.stroke();
    ctx.fillRect(0.245 * u, -0.535 * u, 0.19 * u, 0.19 * u);
    ctx.restore();
  }

  // ---------------------------------------------------------- afficheur
  function buildLcd(e) {
    const box = place(el("div", "window"), e.rect);
    const w = e.rect[2], h = e.rect[3];
    const screen = surface(box, w, h);
    const l = layout.lcd;
    const levels = [];
    let levelsAt = 0;

    function drawBottom(ctx, s, f, color, now) {
      const [zx, zy, zw, zh] = l.bottomZone;
      if (f.bottom === SPECTRUM) {
        const dt = Math.min(Math.max(now - levelsAt, 0), 200) / 1000;
        levelsAt = now;
        const columns = l.columns, rows = l.rows;
        const span = s.spectrum.length;
        const gap = 6;
        const width = Math.max(1, (zw - gap * (columns - 1)) / columns);
        const cell = Math.max(1, (zh - 2 * (rows - 1)) / rows);
        for (let c = 0; c < columns; ++c) {
          const target = span ? s.spectrum[Math.floor(c * span / columns)] : 0;
          levels[c] = Math.max(target, (levels[c] || 0) - SPECTRUM_FALL * dt);
          ctx.fillStyle = color;
          for (let r = 0; r < rows; ++r) {
            ctx.globalAlpha = r < Math.round(levels[c]) ? 0.55 + 0.45 * r / rows : 0.06;
            ctx.fillRect(zx + c * (width + gap), zy + zh - (r + 1) * (cell + 2) + 2, width, cell);
          }
        }
        ctx.globalAlpha = 1;
      } else if (f.bottom === SPECTRUM_OFF) {
        levelsAt = now;
        levels.length = 0;
      } else if (f.bottom === PROGRESS || f.bottom === BAR || f.bottom === INDETERMINATE) {
        const ty = zy + zh / 2 - 5;
        ctx.fillStyle = color;
        ctx.globalAlpha = 0.16;
        ctx.fillRect(zx, ty, zw, 10);
        ctx.globalAlpha = 0.82;
        if (f.bottom === INDETERMINATE) {
          const block = zw * 0.22;
          const phase = (now % 1400) / 1400;
          ctx.fillRect(zx + (zw - block) * (0.5 - 0.5 * Math.cos(phase * 6.2832)), ty, block, 10);
        } else {
          const filled = zw * Math.min(Math.max(f.fraction, 0), 1);
          if (filled >= 1) ctx.fillRect(zx, ty, filled, 10);
        }
        ctx.globalAlpha = 1;
      }
      let listY = zy + 12;
      f.list.forEach((entry, i) => {
        line(ctx, "liste" + i, entry, l.margin, w - 2 * l.margin, listY, 2.2, color, "left", now, false, 0.55);
        listY += 22;
      });
      const width = w - 2 * l.margin;
      line(ctx, "bg", f.bottomLeft, l.margin, width * 0.7, l.bottom.y, l.bottom.dot, color, "left", now, false, 0.8);
      line(ctx, "bd", f.bottomRight, l.margin + width * 0.7, width * 0.3, l.bottom.y, l.bottom.dot, color,
           "right", now, false, 0.8);
    }

    return (s, now) => {
      const ctx = begin(screen);
      const f = s.lcd;
      ctx.fillStyle = "#030304";
      ctx.fillRect(0, 0, w, h);
      if (!f.lit) { levelsAt = now; levels.length = 0; return; }
      const color = f.error ? layout.errorColor : layout.lcdColor;
      ctx.fillStyle = color;
      ctx.globalAlpha = 0.028;
      ctx.fillRect(0, 0, w, h);
      ctx.globalAlpha = 1;
      const inner = w - 2 * l.margin;
      const hideState = f.blinkState && now % 1000 >= 500;
      const rightWidth = f.stateRight ? inner * 0.38 : 0;
      line(ctx, "etat", hideState ? "" : f.stateLeft, l.margin, inner - rightWidth, l.state.y,
           l.state.dot, color, "left", now, false, 0.9);
      if (rightWidth > 0)
        line(ctx, "droite", f.stateRight, l.margin + inner - rightWidth, rightWidth, l.state.y,
             l.state.dot, color, "right", now, false, 0.8);
      if (f.bottom === BAR && f.text) {
        line(ctx, "valeur", f.text, l.margin, inner, l.text.y, l.text.dot, color, "left", now, false, 1);
      } else {
        if (f.framed) {
          ctx.fillStyle = color;
          ctx.globalAlpha = 0.16;
          ctx.fillRect(l.margin - 6, l.text.y - 3.5 * l.text.dot - 5, inner + 12, 7 * l.text.dot + 10);
          ctx.globalAlpha = 1;
        }
        line(ctx, "texte", f.text, l.margin, inner, l.text.y, l.text.dot, color, "left", now,
             f.scrolls, 0.95);
      }
      drawBottom(ctx, s, f, color, now);
    };
  }

  function buildElement(e) {
    switch (e.kind) {
      case "plate": place(el("div", "plaque"), e.rect); return null;
      case "screw": place(el("div", "screw"), e.rect); return null;
      case "engraving": return engraving(e);
      case "port": return buildPort(e);
      case "led": return buildLed(e);
      case "keyname": return buildKeyName(e);
      case "key":
      case "modekey": return buildKey(e);
      case "cover": return buildCover(e);
      case "lcd": return buildLcd(e);
      default: return null;
    }
  }

  // ---------------------------------------------------------- carrousel (issues #25 et #28)
  // Par-dessus la façade, sur toute la fenêtre : pochettes en perspective (tranches verticales),
  // reflets, flèches. Une pochette pas encore connue est le CD vierge commun, avec l'artiste et
  // l'album écrits dessus. Paramètres : ceux du C++ (usb_carousel.h), reçus avec la mise en page ;
  // la géométrie est recalculée sur la zone visible, avec les mêmes formules que le C++
  // (carouselGeometry), pour que les contacts coïncident avec le dessin
  function fitCarousel(c, area) {
    const [x, y, w, h] = area;
    c.panel = area;
    c.side = Math.min(h * c.sideByHeight, w * c.sideByWidth);
    c.center = [x + w / 2, y + h * c.centerY];
    c.floorY = c.center[1] + c.side / 2;
    const b = Math.max(c.buttonMin, Math.min(w, h) * c.buttonShare), margin = w * c.buttonMargin;
    c.previous = [x + margin, c.center[1] - b / 2, b, b];
    c.next = [x + w - margin - b, c.center[1] - b / 2, b, b];
  }

  function buildCarousel() {
    const c = layout.carousel;
    if (!c) return null;
    fitCarousel(c, visibleArea());
    const box = place(el("div", "carousel"), c.panel);
    const screen = surface(box, c.panel[2], c.panel[3]);
    const arts = new Map();      // clé d'album -> { revision, canvas, since, pending }
    const labels = new Map();    // clé d'album -> { key, canvas } : CD vierge annoté
    let blank = null, blankAsked = false;
    let open = false, target = 0, from = 0, shown = 0, at = -1e9;
    const DEPTH = c.cameraDistance;   // distance de la caméra virtuelle
    const STRIPS = 28;

    function imageCanvas(value) {
      const canvas = document.createElement("canvas");
      canvas.width = value.width;
      canvas.height = value.height;
      const bytes = Uint8ClampedArray.from(atob(value.rgba), (ch) => ch.charCodeAt(0));
      canvas.getContext("2d").putImageData(new ImageData(bytes, value.width, value.height), 0, 0);
      return canvas;
    }

    function wrap(text, maxChars) {
      const lines = [];
      let rest = String(text || "").trim();
      while (rest && lines.length < 2) {
        if ([...rest].length <= maxChars) { lines.push(rest); break; }
        if (lines.length === 1) {
          let cut = [...rest].slice(0, maxChars - 1).join("");
          const space = cut.lastIndexOf(" ");
          if (space >= maxChars / 2) cut = cut.slice(0, space);
          lines.push(cut.trim() + "\u2026");
          break;
        }
        const head = [...rest].slice(0, maxChars + 1).join("");
        const space = head.lastIndexOf(" ");
        if (space <= 0) {
          const cut = [...rest].slice(0, maxChars).join("");
          lines.push(cut);
          rest = rest.slice(cut.length).trim();
        } else {
          lines.push(rest.slice(0, space).trim());
          rest = rest.slice(space + 1).trim();
        }
      }
      return lines;
    }

    function labelled(item) {
      const key = item.artist + "\n" + item.album;
      const known = labels.get(item.albumKey);
      if (known && known.key === key) return known.canvas;
      const size = 512;
      const canvas = document.createElement("canvas");
      canvas.width = canvas.height = size;
      const ctx = canvas.getContext("2d");
      ctx.drawImage(blank, 0, 0, size, size);
      const fontSize = size * 0.062;
      const width = size * c.textWidth;
      const maxChars = Math.max(6, Math.floor(width / (fontSize * 0.58)));
      ctx.fillStyle = c.ink;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      const block = (text, centerY, factor) => {
        const lines = wrap(text, maxChars);
        const lineSize = fontSize * factor;
        const step = lineSize * 1.35;
        let y = centerY - step * (lines.length - 1) / 2;
        for (const line of lines) {
          ctx.font = "bold " + lineSize + "px 'Segoe Print', 'Comic Sans MS', 'Bradley Hand', cursive";
          ctx.fillText(line, size / 2, y, width);
          y += step;
        }
      };
      block(item.artist, size * c.artistY, 1);
      block(item.album, size * c.albumY, 0.9);
      labels.set(item.albumKey, { key, canvas });
      return canvas;
    }

    function pose(offset) {
      const distance = Math.abs(offset), sign = offset < 0 ? -1 : 1;
      const near = Math.min(distance, 1), beyond = Math.max(distance - 1, 0);
      const side = c.side * Math.pow(c.shrink, distance);
      return {
        x: c.center[0] + sign * c.side * (c.firstGap * near + c.nextGap * beyond),
        y: c.center[1] + (c.side - side) * 0.12,
        side,
        angle: -sign * c.sideAngle * near * Math.PI / 180,
        shade: Math.max(0.25, 1 - c.darken * distance)
      };
    }

    // Image posée en perspective : tranches verticales, chacune à sa profondeur. Elles sont
    // assemblées et assombries sur une surface de travail, puis posées d'un seul coup : les
    // recouvrements entre tranches ne laissent ni joint ni rayure. Le reflet retourne chaque
    // tranche sous son propre bord bas
    const work = document.createElement("canvas");
    const workCtx = work.getContext("2d");
    function drawTurned(ctx, image, p, alpha, mirrored) {
      const cos = Math.cos(p.angle), sin = Math.sin(p.angle);
      const iw = image.width, ih = image.height;
      const strips = [];
      let minX = Infinity, maxX = -Infinity, minH = Infinity, maxH = 0;
      for (let i = 0; i < STRIPS; i++) {
        const u0 = i / STRIPS - 0.5, u1 = (i + 1) / STRIPS - 0.5;
        const project = (u) => {
          const k = DEPTH / (DEPTH - u * p.side * sin);   // bord intérieur plus proche
          return { x: p.x + u * p.side * cos * k, h: p.side * k };
        };
        const a = project(u0), b = project(u1);
        const left = Math.min(a.x, b.x), right = Math.max(a.x, b.x);
        if (right - left < 0.2) continue;
        const h = (a.h + b.h) / 2;
        strips.push({ sx: (u0 + 0.5) * iw, left, width: right - left, h });
        minX = Math.min(minX, left); maxX = Math.max(maxX, right);
        minH = Math.min(minH, h); maxH = Math.max(maxH, h);
      }
      if (!strips.length) return;
      const pad = 2;
      const top = mirrored ? p.y + minH / 2 - pad : p.y - maxH / 2 - pad;
      const bw = maxX - minX + 2 * pad;
      const bh = (mirrored ? 1.5 * maxH - 0.5 * minH : maxH) + 2 * pad;
      const pw = Math.ceil(bw * scale), ph = Math.ceil(bh * scale);
      if (work.width < pw) work.width = pw;
      if (work.height < ph) work.height = ph;
      workCtx.setTransform(1, 0, 0, 1, 0, 0);
      workCtx.clearRect(0, 0, pw, ph);
      workCtx.setTransform(scale, 0, 0, scale, 0, 0);
      const sw = iw / STRIPS;
      for (const t of strips) {
        // Un demi-pixel de chaque côté : les tranches se recouvrent
        const x = t.left - minX + pad - 0.5, w = t.width + 1;
        if (mirrored) {
          workCtx.save();
          workCtx.translate(0, p.y + t.h / 2 - top + t.h);
          workCtx.scale(1, -1);
          workCtx.drawImage(image, t.sx, 0, sw, ih, x, 0, w, t.h);
          workCtx.restore();
        } else {
          workCtx.drawImage(image, t.sx, 0, sw, ih, x, p.y - t.h / 2 - top, w, t.h);
        }
      }
      if (p.shade < 1) {
        workCtx.globalCompositeOperation = "source-atop";
        workCtx.fillStyle = "rgba(0,0,0," + (1 - p.shade) + ")";
        workCtx.fillRect(0, 0, bw, bh);
        workCtx.globalCompositeOperation = "source-over";
      }
      ctx.globalAlpha = alpha;
      ctx.drawImage(work, 0, 0, pw, ph, minX - pad, top, pw / scale, ph / scale);
      ctx.globalAlpha = 1;
    }

    function button(ctx, r, left, enabled) {
      const [x, y, w, h] = r;
      ctx.globalAlpha = c.buttonOpacity;
      ctx.fillStyle = c.button;
      ctx.beginPath(); ctx.arc(x + w / 2, y + h / 2, w / 2, 0, 6.2832); ctx.fill();
      ctx.globalAlpha = 1;
      ctx.strokeStyle = enabled ? c.arrow : c.arrowOff;
      ctx.lineWidth = w * 0.07;
      ctx.lineCap = "round";
      const cx = x + w / 2, cy = y + h / 2, d = w * 0.14;
      const tip = left ? cx - d : cx + d, back = left ? cx + d * 0.7 : cx - d * 0.7;
      ctx.beginPath(); ctx.moveTo(back, cy - d * 1.5); ctx.lineTo(tip, cy); ctx.lineTo(back, cy + d * 1.5); ctx.stroke();
    }

    function fetchArt(item) {
      let entry = arts.get(item.albumKey);
      if (entry && (entry.revision === item.artRevision || entry.pending)) return entry;
      entry = entry || { revision: -1, canvas: null, since: 0, pending: false };
      entry.pending = true;
      arts.set(item.albumKey, entry);
      window.cdp_usb_getArt(item.albumKey).then((value) => {
        entry.pending = false;
        if (!value) return;
        entry.canvas = imageCanvas(value);
        entry.revision = item.artRevision;
        entry.since = null;          // le fondu part de la première image dessinée
      }, () => { entry.pending = false; });
      return entry;
    }

    const update = (s, now) => {
      const visible = s.power && s.screen === c.screen && s.carousel && s.carousel.open;
      box.style.display = visible ? "block" : "none";
      if (!visible) { open = false; return; }
      if (!blank && !blankAsked) {
        blankAsked = true;
        window.cdp_usb_getBlankCd().then((value) => { blank = imageCanvas(value); });
      }
      const car = s.carousel;
      if (!open) { open = true; target = from = shown = car.position; at = -1e9; }
      if (car.position !== target) { from = shown; target = car.position; at = now; }
      const t = Math.min(Math.max((now - at) / c.slideMs, 0), 1);
      shown = from + (target - from) * t * t * (3 - 2 * t);
      const ctx = begin(screen);
      const [px, py, w, h] = c.panel;
      ctx.translate(-px, -py);       // le dessin est en coordonnées de la scène
      const gradient = ctx.createLinearGradient(0, py, 0, py + h);
      gradient.addColorStop(0, c.backTop);
      gradient.addColorStop(1, c.backBottom);
      ctx.fillStyle = gradient;
      ctx.fillRect(px, py, w, h);
      const keys = new Set();
      const placed = [];
      for (const item of car.items) {
        keys.add(item.albumKey);
        const offset = car.position + item.offset - shown;
        if (Math.abs(offset) <= c.visible + 0.5) placed.push({ item, offset });
      }
      placed.sort((a, b) => Math.abs(b.offset) - Math.abs(a.offset));
      for (const { item, offset } of placed) {
        const p = pose(offset);
        const art = item.art ? fetchArt(item) : null;
        if (art && art.canvas && art.since === null) art.since = now;
        const fade = art && art.canvas ? Math.min(Math.max((now - art.since) / COVER_FADE, 0), 1) : 0;
        if (fade < 1 && blank) {
          const image = labelled(item);
          drawTurned(ctx, image, p, c.reflection, true);
          drawTurned(ctx, image, p, 1, false);
        }
        if (fade > 0) {
          drawTurned(ctx, art.canvas, p, c.reflection * fade, true);
          drawTurned(ctx, art.canvas, p, fade, false);
        }
        // Sur la pochette centrale, en bas à droite : l'icône de lecture
        const shown = Math.min(Math.max(1 - Math.abs(offset) * 3, 0), 1);
        if (shown > 0) {
          const size = p.side * 0.15, r = size / 2;
          const cx = p.x + p.side / 2 - size * 1.35 + r, cy = p.y + p.side / 2 - size * 1.35 + r;
          ctx.globalAlpha = shown * c.playBackOpacity;
          ctx.fillStyle = c.playBack;
          ctx.beginPath(); ctx.arc(cx, cy, r, 0, 6.2832); ctx.fill();
          ctx.globalAlpha = shown;
          ctx.fillStyle = c.play;
          ctx.beginPath();
          ctx.moveTo(cx - size * 0.12, cy - size * 0.2); ctx.lineTo(cx + size * 0.22, cy);
          ctx.lineTo(cx - size * 0.12, cy + size * 0.2); ctx.closePath(); ctx.fill();
          ctx.globalAlpha = 1;
        }
      }
      for (const key of [...arts.keys()]) if (!keys.has(key)) arts.delete(key);
      for (const key of [...labels.keys()]) if (!keys.has(key)) labels.delete(key);
      button(ctx, c.previous, true, car.position > 0);
      button(ctx, c.next, false, car.position + 1 < car.count);
      const centre = car.items.find((item) => item.offset === 0);
      if (centre) {
        const y = c.floorY + c.side * 0.16;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillStyle = c.caption;
        ctx.font = "20px 'DejaVu Sans Mono', Consolas, monospace";
        ctx.fillText(centre.artist + " - " + centre.album, px + w / 2, y + 15, w * 0.7);
        ctx.fillStyle = c.place;
        ctx.font = "14px 'DejaVu Sans Mono', Consolas, monospace";
        ctx.fillText((car.position + 1) + " / " + car.count, px + w / 2, y + 41);
      }
    };
    // La fenêtre change de taille : le carrousel suit
    update.refit = () => {
      fitCarousel(c, visibleArea());
      place(box, c.panel);
      screen.width = c.panel[2];
      screen.height = c.panel[3];
      screen.canvas.style.width = screen.width + "px";
      screen.canvas.style.height = screen.height + "px";
      screen.scale = 0;              // la surface est refaite à la prochaine image
    };
    return update;
  }

  // ---------------------------------------------------------- page
  function build() {
    stage.textContent = "";
    views.length = 0;
    stage.className = layout.finish;
    const plate = el("div", "plate-bg");
    plate.style.backgroundImage = "url('" + layout.texture + "')";
    const order = { plate: 0, screw: 1, port: 2, engraving: 2, keyname: 2, led: 2, cover: 2, lcd: 2 };
    const sorted = layout.elements.slice().sort((a, b) =>
      (order[a.kind] === undefined ? 4 : order[a.kind]) - (order[b.kind] === undefined ? 4 : order[b.kind]));
    for (const element of sorted) {
      const update = buildElement(element);
      if (update) views.push(update);
    }
    const slider = buildSlider();
    if (slider) views.push(slider);
    const carousel = buildCarousel();      // par-dessus tout le reste
    if (carousel) views.push(carousel);
  }

  // La scène 1024x600 est centrée dans la fenêtre et mise à l'échelle ; zone visible de la fenêtre
  // en coordonnées de la scène (elle déborde de la scène quand les proportions diffèrent)
  function visibleArea() {
    const fit = Math.min(window.innerWidth / 1024, window.innerHeight / 600);
    const offsetX = (window.innerWidth - 1024 * fit) / 2, offsetY = (window.innerHeight - 600 * fit) / 2;
    return [-offsetX / fit, -offsetY / fit, window.innerWidth / fit, window.innerHeight / fit];
  }

  function resize() {
    const fit = Math.min(window.innerWidth / 1024, window.innerHeight / 600);
    stage.style.transform = "translate(" + (window.innerWidth - 1024 * fit) / 2 + "px," +
      (window.innerHeight - 600 * fit) / 2 + "px) scale(" + fit + ")";
    scale = Math.max(1, fit * (window.devicePixelRatio || 1));
    for (const view of views) if (view.refit) view.refit();
    const [x, y, w, h] = visibleArea();
    if (window.cdp_usb_setArea) window.cdp_usb_setArea({ x, y, w, h });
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
      window.cdp_usb_pointer({ phase, x: p.x, y: p.y });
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
      window.cdp_usb_wheel({ x: p.x, y: p.y, direction: e.deltaY > 0 ? 1 : -1 });
      e.preventDefault();
    }, { passive: false });
    window.addEventListener("keydown", (e) => {
      if (e.repeat) return;
      window.cdp_key({ key: e.key, ctrl: e.ctrlKey, shift: e.shiftKey });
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
    onCover(value) {
      coverSince = performance.now();
      if (!value) { cover = null; return; }
      const canvas = document.createElement("canvas");
      canvas.width = value.width;
      canvas.height = value.height;
      const bytes = Uint8ClampedArray.from(atob(value.rgba), (c) => c.charCodeAt(0));
      canvas.getContext("2d").putImageData(new ImageData(bytes, value.width, value.height), 0, 0);
      cover = { width: value.width, height: value.height, canvas };
    }
  };

  window.addEventListener("load", async () => {
    layout = await window.cdp_usb_getLayout();
    build();
    resize();
    bindInput();
    window.requestAnimationFrame(frame);
    await window.cdp_ready();
  });
})();
