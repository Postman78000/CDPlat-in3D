// Pictogrammes des touches, communs aux pages 2D (CD, USB). Dessinés dans un carré de
// 24 unités centré en 0 ; la couleur est celle du texte (currentColor)
"use strict";

(() => {
  const SVG = "http://www.w3.org/2000/svg";
  // fill : formes pleines ; stroke : traits
  const GLYPHS = {
    previous: { fill: "M-10-8h2.5v16h-2.5zM-7 0L1-8v16zM1 0L9-8v16z" },
    next: { fill: "M10-8H7.5v16H10zM7 0L-1-8v16zM-1 0L-9-8v16z" },
    playpause: { fill: "M-11-9L1 0-11 9zM4-9h3v18H4zM9-9h3v18H9z" },
    stop: { fill: "M-8-8h16v16H-8z" },
    power: { stroke: "M-5-7a9 9 0 1 0 10 0M0-11V0" },
    speaker: { fill: "M-10-4h4l6-6v20l-6-6h-4z", stroke: "M3-5q4 5 0 10M6-8q7 8 0 16" },
    speaker_off: { fill: "M-10-4h4l6-6v20l-6-6h-4z", stroke: "M4-4l8 8M12-4l-8 8" },
    disc: { stroke: "M0-10a10 10 0 1 0 .01 0M0-3a3 3 0 1 0 .01 0" },
    tuner: { fill: "M-2.2-4a2.2 2.2 0 1 0 4.4 0a2.2 2.2 0 1 0-4.4 0",
             stroke: "M0-2L-4 10M0-2L4 10M-5.5-7a6 6 0 0 0 0 6M5.5-7a6 6 0 0 1 0 6M-9-9.5a10 10 0 0 0 0 11M9-9.5a10 10 0 0 1 0 11" },
    bluetooth: { stroke: "M0-10V10M0-10L5-5L-5 4M0 10L5 5L-5-4" },
    source: { fill: "M5-11h6v5H5z", stroke: "M-11 9V-7h7l2 3h11V9z" },
    usb: { fill: "M0-11.5L-2.6-6.8H2.6zM-2.2 9a2.2 2.2 0 1 0 4.4 0a2.2 2.2 0 1 0-4.4 0M3.2-6.5h4v3.4h-4z",
           stroke: "M0 9V-6.5M0 3.5L-6 0V-3.5M0 0.5L5.2-2.5V-3.5M-6-3.5m-1.8 0a1.8 1.8 0 1 0 3.6 0a1.8 1.8 0 1 0-3.6 0" }
  };

  // Crée un <svg> carré de `size` pixels dans `parent`, centré en (cx, cy)
  function glyph(parent, name, cx, cy, size) {
    const root = document.createElementNS(SVG, "svg");
    root.setAttribute("width", size);
    root.setAttribute("height", size);
    root.setAttribute("viewBox", "-12 -12 24 24");
    root.style.position = "absolute";
    root.style.left = (cx - size / 2) + "px";
    root.style.top = (cy - size / 2) + "px";
    root.style.overflow = "visible";
    root.style.pointerEvents = "none";
    parent.appendChild(root);
    const set = (name) => {
      const g = GLYPHS[name] || {};
      root.textContent = "";
      if (g.fill) {
        const path = document.createElementNS(SVG, "path");
        path.setAttribute("d", g.fill);
        path.setAttribute("fill", "currentColor");
        root.appendChild(path);
      }
      if (g.stroke) {
        const path = document.createElementNS(SVG, "path");
        path.setAttribute("d", g.stroke);
        path.setAttribute("fill", "none");
        path.setAttribute("stroke", "currentColor");
        path.setAttribute("stroke-width", "2");
        path.setAttribute("stroke-linecap", "round");
        path.setAttribute("stroke-linejoin", "round");
        root.appendChild(path);
      }
    };
    set(name);
    root.setGlyph = set;
    return root;
  }

  window.CDP_GLYPHS = { glyph };
})();
