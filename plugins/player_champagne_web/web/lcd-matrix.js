// Afficheur à points 5x7 : mêmes calculs que matrix_display.h
"use strict";

window.LcdMatrix = (() => {
  const font = window.CDP_FONT5X7;

  const defaults = {
    dotSize: 2, dotGap: 1, charGap: 2,
    color: "rgb(60,120,255)", scrollSpeedPx: 2, drawSeparators: true
  };

  const config = (overrides) => Object.assign({}, defaults, overrides);
  const scaledDotSize = (cfg) => Math.max(1, Math.round(cfg.dotSize * 1.5));
  const scaledDotGap = (cfg) => Math.max(0, Math.round(cfg.dotGap * 1.5));
  const glyphWidth = (cfg) => 5 * scaledDotSize(cfg) + 4 * scaledDotGap(cfg);
  const glyphHeight = (cfg) => 7 * scaledDotSize(cfg) + 6 * scaledDotGap(cfg);

  function textWidth(text, cfg) {
    if (!text) return 0;
    const spacing = cfg.charGap + scaledDotSize(cfg);
    return text.length * (glyphWidth(cfg) + spacing) - spacing;
  }

  // rows : motif de `columns` bits par ligne
  function drawPattern(ctx, rows, columns, x, y, cfg, color) {
    const size = scaledDotSize(cfg);
    const step = size + scaledDotGap(cfg);
    ctx.fillStyle = color;
    for (let row = 0; row < 7; ++row) {
      for (let col = 0; col < columns; ++col) {
        if (rows[row] & (1 << (columns - 1 - col))) {
          ctx.fillRect(x + col * step, y + row * step, size, size);
        }
      }
    }
  }

  function drawText(ctx, text, x, y, cfg) {
    const size = scaledDotSize(cfg);
    const step = size + scaledDotGap(cfg);
    let cursor = x;
    for (let i = 0; i < text.length; ++i) {
      const code = text.charCodeAt(i);
      if (code >= 0x20 && code <= 0x7e && cursor + glyphWidth(cfg) >= 0 && cursor < ctx.canvas.width) {
        drawPattern(ctx, font[code - 0x20], 5, cursor, y, cfg, cfg.color);
      }
      cursor += glyphWidth(cfg) + cfg.charGap;
      if (cfg.drawSeparators) {
        ctx.fillStyle = "#000";
        for (let row = 0; row < 7; ++row) ctx.fillRect(cursor, y + row * step, size, size);
      }
      cursor += size;
    }
  }

  // Équivalent de renderMatrixScroll : zone de texte à 80 %, décalage de 8 px
  function renderScroll(ctx, text, width, height, tick, scrolling, cfg) {
    const total = textWidth(text, cfg);
    if (total <= 0) return;
    const areaWidth = Math.trunc(width * 0.8);
    const areaX = Math.trunc((width - areaWidth) / 2);
    const y = Math.trunc((height - glyphHeight(cfg)) / 2) + 8;
    let x;
    if (scrolling) {
      const offset = (tick * cfg.scrollSpeedPx) % (total + areaWidth);
      x = areaX + areaWidth - offset;
    } else {
      x = areaX + Math.trunc((areaWidth - total) / 2);
    }
    drawText(ctx, text, x, y, cfg);
  }

  const linkIcon = [0b0110110, 0b1001001, 0b1000001, 0b0111110, 0b1000001, 0b1001001, 0b0110110];

  // Ligne de la liste Bluetooth, avec icône de liaison si connecté
  function renderLine(ctx, text, width, height, connected, cfg) {
    const total = textWidth(text, cfg);
    if (total <= 0) return;
    const iconWidth = connected ? 7 * scaledDotSize(cfg) + 6 * scaledDotGap(cfg) + 10 : 0;
    const available = Math.max(0, width - iconWidth);
    const x = Math.trunc((available - total) / 2) + iconWidth;
    const y = Math.trunc((height - glyphHeight(cfg)) / 2) + 6;
    if (connected) drawPattern(ctx, linkIcon, 7, 6, y, cfg, "rgb(60,255,60)");
    drawText(ctx, text, x, y, cfg);
  }

  return { config, textWidth, renderScroll, renderLine };
})();
