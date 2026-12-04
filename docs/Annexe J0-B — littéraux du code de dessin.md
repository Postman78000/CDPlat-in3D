# Annexe J0-B — Littéraux numériques du code de dessin (relevé ligne par ligne)

Généré le 4 décembre 2026 à partir du commit `349e457`, pour le jalon J0 du cahier des charges « Interface définie en JSON et pack binaire » (EF-SCN-02).

**Méthode.** Chaque ligne de code des fichiers de dessin et de géométrie qui contient au moins un littéral numérique décimal non trivial (tout sauf 0, 0,5, 1, 2 et -1) est listée avec sa catégorie probable. La catégorie est **déduite automatiquement** de mots du code (couleur, durée, typographie, lumière, forme, caméra) ; « autre » = à classer à la main au jalon qui traite le fichier. Les entiers sans point décimal (tailles de police, décalages en pixels) ne sont **pas** détectés par ce relevé : ils sont relevés à la main au jalon qui traite le fichier (voir §9 du rapport J0).

| Catégorie probable | Lignes |
|---|---:|
| autre | 251 |
| couleur | 152 |
| forme/placement | 76 |
| lumière/ombre | 35 |
| caméra/angle | 19 |
| typographie | 14 |
| durée/vitesse | 8 |


## `plugins/player_champagne_gles/render/scene.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 20 | durée/vitesse | `constexpr float kTickMs = 1000.0f / 60;   // cadence de défilement de la v2` | 1000.0f |
| 21 | autre | `constexpr float kBrushTile = 512.0f;      // unités couvertes par la texture` | 512.0f |
| 98 | autre | `p[3] = static_cast<uint8_t>(std::min(1.0f, t * 2.2f) * 255);` | 2.2f |
| 208 | couleur | `return glm::vec3(tone / 0.93f);` | 0.93f |
| 389 | lumière/ombre | `halo.set("uTexel", glm::vec2(2.2f / r.w, 2.2f / r.h));` | 2.2f, 2.2f |
| 402 | couleur | `metalMesh(face, identity, surfaceColor(0.93f), m.brushStrength, m.roughness, 0.9f, 1.0f,` | 0.93f, 0.9f |
| 404 | couleur | `metalMesh(floors, identity, surfaceColor(0.38f), m.brushStrength * 0.5f, 0.7f, 0.8f,` | 0.38f, 0.7f, 0.8f |
| 405 | autre | `0.4f, true);` | 0.4f |
| 406 | couleur | `metalMesh(lips, identity, glm::vec3(0.86f, 0.84f, 0.78f), 0.15f, 0.12f, 0.0f, 0.8f);` | 0.86f, 0.84f, 0.78f, 0.15f, 0.12f, 0.8f |
| 408 | couleur | `metalMesh(screws, identity, surfaceColor(0.72f), 0.2f, 0.2f, 0.0f, 0.3f, true);` | 0.72f, 0.2f, 0.2f, 0.3f |
| 413 | couleur | `surfaceColor(0.82f), m.brushStrength, m.roughness, 0.0f, 0.8f, true);` | 0.82f, 0.8f |
| 421 | couleur | `metalMesh(playerBody, glm::mat4(1), vec(config.sequence.bodyColor), 0.04f,` | 0.04f |
| 446 | couleur | `trayFace.set("uColor", surfaceColor(0.93f));` | 0.93f |
| 452 | autre | `trayFace.set("uOcclusionStrength", 0.9f);` | 0.9f |
| 456 | couleur | `trayFace.set("uColor", surfaceColor(0.93f) * finishColors.edgeTone);` | 0.93f |
| 462 | couleur | `matte.set("uColor", glm::vec3(0.022f));` | 0.022f |
| 469 | forme/placement | `solid(glm::mat4(1), config.facadeShape.drawer, -kDrawerDepth + 0.1f, rgba(6, 6, 6), 1,` | 0.1f |
| 473 | couleur | `matte.set("uColor", glm::vec3(0.070f));` | 0.070f |
| 475 | couleur | `matte.set("uColor", glm::vec3(0.045f));` | 0.045f |
| 504 | autre | `const auto byte = [](float v) { return static_cast<uint8_t>(v * 255.0f + 0.5f); };` | 255.0f |
| 511 | typographie | `centred("COMPACT", 14, 15, 1.5f);` | 1.5f |
| 519 | lumière/ombre | `label(follow, area, 0.2f, drawerLabel, 1, dim);` | 0.2f |
| 521 | lumière/ombre | `label(glm::mat4(1), area, -1.8f, drawerLabel, 1, dim);` | -1.8f |
| 546 | autre | `const Rect area{body.x + body.w * 0.48f, body.y, body.w * 0.46f, body.h};` | 0.48f, 0.46f |
| 550 | autre | `const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };` | 255.0f |
| 555 | couleur | `font.draw(slot->surface, caption, 0, area.h / 2, 12.5f, ink, 2.0f);` | 12.5f |
| 558 | couleur | `label(glm::mat4(1), area, shape.height - sink + 0.4f, *slot, visual.enabled > 0 ? 1.0f : 0.8f,` | 0.4f, 0.8f |
| 573 | couleur | `button.set("uColor", tint * (0.92f * finishColors.buttonTone));` | 0.92f |
| 578 | lumière/ombre | `button.set("uSheen", 0.45f * sheenScale());` | 0.45f |
| 590 | autre | `const float cell = captioned ? std::min(body.h * 0.70f, body.w * 0.30f)` | 0.70f, 0.30f |
| 591 | autre | `: std::min(body.h, body.w) * (config.format.width == kStandardFormat.width ? 0.82f : 0.62f);` | 0.82f, 0.62f |
| 597 | couleur | `button.set("uIconBox", glm::vec4(captioned ? 0.30f : 0.5f, 0.5f,` | 0.30f |
| 598 | autre | `icon < 0 ? 0.0001f : cell / 2 / body.w,` | 0.0001f |
| 599 | autre | `icon < 0 ? 0.0001f : cell / 2 / body.h));` | 0.0001f |
| 626 | lumière/ombre | `const float opacity = 0.35f + 0.65f * visual.led;` | 0.35f, 0.65f |
| 627 | lumière/ombre | `texturedMesh(unitQuad, glow, place(glm::mat4(1), body.inset(-body.w * 0.34f), 0.2f),` | 0.34f, 0.2f |
| 637 | autre | `const float size = standard ? 12.0f : 10.0f;` | 12.0f, 10.0f |
| 638 | typographie | `const float spacing = standard ? 3.0f : 1.5f;` | 3.0f, 1.5f |
| 639 | autre | `const Rect area{s.groove.cx() - 36, s.groove.y - (standard ? 30.0f : 34.0f), 72, 14};` | 30.0f, 34.0f |
| 641 | autre | `const auto byte = [](float v) { return static_cast<uint8_t>(v * 255.0f + 0.5f); };` | 255.0f |
| 649 | lumière/ombre | `label(glm::mat4(1), area, 0.3f, volumeLabel, 1, dim);` | 0.3f |
| 665 | couleur | `solid(identity, s.groove.inset(-1.5f), 0.25f, glm::vec4(0.047f, 0.047f, 0.059f, 1), 1, dim);` | -1.5f, 0.25f, 0.047f, 0.047f, 0.059f |
| 667 | couleur | `solid(identity, s.groove, 0.35f, glm::vec4(0.118f, 0.118f, 0.137f, 1), 1, dim);` | 0.35f, 0.118f, 0.118f, 0.137f |
| 670 | autre | `const glm::vec3 lit = vec(config.style("mute").ledOn) * (view.muted ? 0.35f : 0.9f);` | 0.35f, 0.9f |
| 672 | couleur | `0.45f, glm::vec4(lit, 1), 1, dim);` | 0.45f |
| 678 | couleur | `texturedMesh(unitQuad, shadow, place(identity, knob.inset(-6), 0.15f), glm::vec4(1), 0.40f,` | 0.15f, 0.40f |
| 682 | forme/placement | `const Mesh& mesh = plate(knob.w, knob.h, 5, 2, 9.0f - 1.5f * grip, -2);` | 9.0f, 1.5f |
| 686 | couleur | `(0.98f * finishColors.buttonTone),` | 0.98f |
| 687 | autre | `0.28f, 0.5f, 0.0f, 0.5f);` | 0.28f |
| 689 | autre | `solid(identity, {knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f,` | 0.8f, 1.6f, 9.4f |
| 690 | couleur | `glm::vec4(vec(finishColors.ink), 1), 0.8f, dim);` | 0.8f |
| 703 | autre | `r.x += drop * 0.4f;` | 0.4f |
| 707 | lumière/ombre | `texturedMesh(unitQuad, glow, place(glm::mat4(1), item.rect.inset(-8), 0.15f),` | 0.15f |
| 708 | couleur | `glm::vec4(0, 0, 0, 1), 0.5f - 0.15f * press, dim);` | 0.15f |
| 711 | couleur | `texturedMesh(unitQuad, shadow, place(glm::mat4(1), r, 0.15f), glm::vec4(1),` | 0.15f |
| 712 | lumière/ombre | `0.46f - 0.10f * press, dim);` | 0.46f, 0.10f |
| 721 | lumière/ombre | `const glm::vec3 lit = background * (0.62f + 0.55f * light);` | 0.62f, 0.55f |
| 725 | forme/placement | `const float contentZ = -kLcdDepth + 0.6f;` | 0.6f |
| 731 | autre | `const float lineWidth = std::floor(layout.lcdTop.w * 0.9f);` | 0.9f |
| 750 | lumière/ombre | `const float textOpacity = opacity * std::max(light, view.lcdMessage ? 1.0f : 0.25f);` | 0.25f |
| 770 | autre | `glass.set("uModel", place(identity, layout.lcdFrame, 0.4f));` | 0.4f |
| 771 | caméra/angle | `glass.set("uShift", glm::vec2((camera.eye().x - config.format.width / 2) * 0.0012f,` | 0.0012f |
| 772 | forme/placement | `(camera.eye().y - config.format.height / 2) * 0.0012f));` | 0.0012f |
| 794 | forme/placement | `const Rect art = frameRect.inset(frameRect.w * 0.075f);` | 0.075f |
| 797 | forme/placement | `const float z = -kCoverDepth + 0.8f + std::abs(std::sin(angle)) * art.w / 2;` | 0.8f |
| 807 | autre | `const float s = 0.92f + 0.08f * open;` | 0.92f, 0.08f |
| 816 | autre | `metalMesh(body, glm::translate(base, worldCenter(panel, kPopupZ - 0.2f)),` | 0.2f |
| 817 | couleur | `surfaceColor(0.80f), 0.4f, 0.25f, 0.0f, 0.5f, true);` | 0.80f, 0.4f, 0.25f |
| 825 | autre | `const float tone = 1.0f - 0.18f * std::clamp(press, 0.0f, 1.0f);` | 0.18f |
| 827 | couleur | `glm::vec3(0.30f, 0.29f, 0.28f) * tone, 0.3f, 0.3f, 0.0f, 0.0f);` | 0.30f, 0.29f, 0.28f, 0.3f, 0.3f |
| 839 | lumière/ombre | `label(base, key.rect, z + 0.2f, *slot, opacity, 0);` | 0.2f |
| 867 | autre | `label(base, r, kPopupZ + 0.6f, text, open, 0, true);` | 0.6f |
| 879 | lumière/ombre | `solid(base, highlight, kPopupZ + 0.3f, rgba(255, 130, 80, 140.0f / 255), open, 0);` | 0.3f, 140.0f |
| 900 | autre | `label(base, r, kPopupZ + 0.6f, text, open, 0);` | 0.6f |
| 909 | autre | `solid(base, pin.digits, kPopupZ + 0.2f, rgba(130, 130, 130), open, 0);` | 0.2f |
| 910 | forme/placement | `solid(base, pin.digits.inset(1), kPopupZ + 0.4f, rgba(20, 20, 20), open, 0);` | 0.4f |
| 922 | autre | `label(base, area, kPopupZ + 0.7f, pinText, open, 0);` | 0.7f |
| 934 | forme/placement | `solid(base, ir.panel.inset(5), kPopupZ + 0.2f, rgba(28, 28, 28), open, 0);` | 0.2f |
| 944 | autre | `{"LEARN RC", {255, 255, 255, 255}, true, rgba(20, 20, 20, 0.86f), false},` | 0.86f |
| 945 | autre | `{irView.irQuestion, {255, 255, 255, 255}, true, rgba(220, 90, 25, 0.86f), true},` | 0.86f |
| 951 | autre | `solid(base, r, kPopupZ + 0.4f, rows[i].fill, open, 0);` | 0.4f |
| 963 | autre | `label(base, r, kPopupZ + 0.7f, irRows[i], open, 0);` | 0.7f |
| 1091 | autre | `const float lineWidth = std::floor(s.layout.lcdTop.w * 0.9f);` | 0.9f |
| 1173 | autre | `if (open > 0.001f) {` | 0.001f |
| 1210 | autre | `s.solid(glm::mat4(1), {8, 0, s.config.format.width - 16, 3}, 0.6f, rgba(0, 0, 0), 0.55f, 0);` | 0.6f, 0.55f |
| 1211 | autre | `s.solid(glm::mat4(1), {8, 3, s.config.format.width - 16, 5}, 0.6f, rgba(0, 0, 0), 0.22f, 0);` | 0.6f, 0.22f |

## `plugins/radio_gles/render/radio_scene.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 49 | autre | `constexpr float kThickness = 18.0f;` | 18.0f |
| 50 | autre | `constexpr float kCorner = 14.0f;` | 14.0f |
| 51 | forme/placement | `constexpr float kLcdDepth = 8.0f;` | 8.0f |
| 52 | forme/placement | `constexpr float kLogoDepth = 10.0f;` | 10.0f |
| 53 | forme/placement | `constexpr float kVuDepth = 6.0f;` | 6.0f |
| 54 | forme/placement | `constexpr float kKeyHeight = 12.0f;` | 12.0f |
| 55 | forme/placement | `constexpr float kMemoryHeight = 7.0f;` | 7.0f |
| 56 | forme/placement | `constexpr float kPlaqueHeight = 6.0f;` | 6.0f |
| 57 | forme/placement | `constexpr float kTravel = 6.0f;` | 6.0f |
| 60 | autre | `constexpr float kScrollSpeed = 40.0f;     // unités par seconde` | 40.0f |
| 61 | autre | `constexpr float kEqualizerFall = 40.0f;   // segments par seconde` | 40.0f |
| 67 | autre | `return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);` | 255.0f |
| 73 | autre | `return {r / 255.0f, g / 255.0f, b / 255.0f, a};` | 255.0f, 255.0f, 255.0f |
| 81 | forme/placement | `const double travel = overflow / kScrollSpeed * 1000.0;` | 1000.0 |
| 87 | durée/vitesse | `std::min(phase - kScrollPauseMs, travel) / 1000.0 * kScrollSpeed);` | 1000.0 |
| 114 | autre | `return {{0.82f, 0.82f, 0.85f}, {0.86f, 0.86f, 0.89f}, 1.25f};` | 0.82f, 0.82f, 0.85f, 0.86f, 0.86f, 0.89f, 1.25f |
| 116 | autre | `return {{0.14f, 0.14f, 0.16f}, {0.14f, 0.14f, 0.16f}, 1.0f};` | 0.14f, 0.14f, 0.16f, 0.14f, 0.14f, 0.16f |
| 119 | autre | `return {{0.27f, 0.20f, 0.10f}, {0.22f, 0.17f, 0.09f}, 1.0f};` | 0.27f, 0.20f, 0.10f, 0.22f, 0.17f, 0.09f |
| 184 | autre | `fit = std::max(6.0f, fit * r.w / width);` | 6.0f |
| 286 | autre | `tween.to(down ? 1.0f : 0.0f, now, down ? 70.0f : 160.0f,` | 70.0f, 160.0f |
| 287 | lumière/ombre | `down ? cdp3d::Curve::CubicOut : cdp3d::Curve::Spring, down ? 0 : 0.08f);` | 0.08f |
| 295 | couleur | `painter.metal(face, glm::mat4(1), painter.surfaceColor(0.93f), true, 0.35f, 0.6f, 0.9f,` | 0.93f, 0.35f, 0.6f, 0.9f |
| 297 | couleur | `painter.metal(lips, glm::mat4(1), painter.surfaceColor(1.06f), true, 0.2f, 0.3f, 0, 0.8f);` | 1.06f, 0.2f, 0.3f, 0.8f |
| 299 | couleur | `painter.metal(screws, glm::mat4(1), painter.surfaceColor(0.72f), true, 0.2f, 0.2f, 0,` | 0.72f, 0.2f, 0.2f |
| 300 | autre | `0.3f);` | 0.3f |
| 306 | lumière/ombre | `painter.shadow(e.rect.inset(-9), 0.15f, 0.34f);` | 0.15f, 0.34f |
| 310 | couleur | `painter.surfaceColor(0.97f), true, 0.35f, 0.6f, 0, 0.9f);` | 0.97f, 0.35f, 0.6f, 0.9f |
| 314 | forme/placement | `float layerZ(const Element& e) const { return e.layer > 0 ? kPlaqueHeight + 0.4f : 0.3f; }` | 0.4f, 0.3f |
| 320 | couleur | `text(e.id, e.rect, z, e.text, e.size, e.spacing, look.ink, e.align, 0.92f);` | 0.92f |
| 326 | autre | `const float split = e.rect.w * 0.62f;` | 0.62f |
| 333 | autre | `lit[i] ? 1.0f : 0.45f);` | 0.45f |
| 336 | couleur | `"\xC2\xB7", e.size, 0, look.ink, Align::Center, 0.7f);` | 0.7f |
| 351 | couleur | `return style.finish == cdp3d::Finish::Black ? glm::mix(accent, glm::vec3(1), 0.35f)` | 0.35f |
| 352 | autre | `: accent * 0.72f;` | 0.72f |
| 361 | couleur | `rgba(look.ink, 0.28f));` | 0.28f |
| 366 | couleur | `networkLegend(view, bars), e.size, e.spacing, look.ink, Align::Left, 0.92f);` | 0.92f |
| 384 | caméra/angle | `const Rect area{window.x + left, window.y + centerY - 3.5f * pitch - 1, width,` | 3.5f |
| 407 | couleur | `const glm::vec3 background = colour * 0.028f + glm::vec3(0.012f, 0.013f, 0.016f);` | 0.028f, 0.012f, 0.013f, 0.016f |
| 410 | couleur | `glm::vec4(view.power ? background : glm::vec3(0.012f), 1));` | 0.012f |
| 411 | autre | `const float z = floor + 0.6f;` | 0.6f |
| 419 | autre | `line("lcd-etat", window, lcd.state, lcd.stateDot, lcd.margin, inner * 0.6f,` | 0.6f |
| 420 | couleur | `content.stateLeft, colour, z, Align::Left, nullptr, 0.85f);` | 0.85f |
| 421 | autre | `line("lcd-format", window, lcd.state, lcd.stateDot, lcd.margin + inner * 0.6f,` | 0.6f |
| 422 | couleur | `inner * 0.4f, content.stateRight, colour, z, Align::Right, nullptr, 0.85f);` | 0.4f, 0.85f |
| 424 | couleur | `content.stateCenter, colour, z, Align::Center, nullptr, 0.7f);` | 0.7f |
| 429 | couleur | `colour, z, Align::Left, &titleScroll, 0.92f);` | 0.92f |
| 435 | couleur | `inner * 0.8f, view.details, colour, z, Align::Left, nullptr, 0.7f);` | 0.8f, 0.7f |
| 441 | forme/placement | `const float height = lcd.signal.h * (0.32f + 0.17f * i);` | 0.32f, 0.17f |
| 444 | forme/placement | `step * 0.62f, height},` | 0.62f |
| 445 | couleur | `z, glm::vec4(colour * (i < lit ? 0.9f : 0.18f), 1));` | 0.9f, 0.18f |
| 458 | caméra/angle | `const float pitch = lcd.stateDot * 0.9f;` | 0.9f |
| 462 | autre | `z, Align::Left, nullptr, 0.65f);` | 0.65f |
| 466 | couleur | `painter.solid(track, z, glm::vec4(colour * 0.16f, 1));` | 0.16f |
| 467 | autre | `const float filled = track.w * std::clamp(view.bufferPercent, 0, 100) / 100.0f;` | 100.0f |
| 469 | autre | `painter.solid({track.x, track.y, filled, track.h}, z + 0.1f,` | 0.1f |
| 470 | couleur | `glm::vec4(colour * 0.82f, 1));` | 0.82f |
| 474 | autre | `nullptr, 0.65f);` | 0.65f |
| 522 | forme/placement | `const Rect room = window.inset(window.w * 0.09f);` | 0.09f |
| 526 | autre | `painter.image({room.cx() - w / 2, room.cy() - h / 2, w, h}, floor + 0.8f,` | 0.8f |
| 536 | autre | `painter.image(window, floor + 0.8f, out.texture, fade);` | 0.8f |
| 541 | autre | `animating = animating \|\| std::abs(view.vuLeftDb - needleLeft) > 0.02 \|\|` | 0.02 |
| 542 | autre | `std::abs(view.vuRightDb - needleRight) > 0.02;` | 0.02 |
| 562 | autre | `{window.x + geometry.pivotX, window.y + geometry.pivotY}, floor + 2.2f);` | 2.2f |
| 574 | couleur | `needle({4.0f, -4.0f, -1.2f}, 2.6f, color4(0, 0, 0), 0.22f);` | 4.0f, -4.0f, -1.2f, 2.6f, 0.22f |
| 578 | forme/placement | `painter.metal(painter.plate(cap.w, cap.h, 5, 2, 1.5f, -1),` | 1.5f |
| 580 | autre | `worldPoint({cap.cx(), cap.cy()}, floor + 2.6f)),` | 2.6f |
| 581 | couleur | `glm::vec3(0.07f), false, 0.4f, 0.1f, 0, 0);` | 0.07f, 0.4f, 0.1f |
| 610 | couleur | `painter.solid({x + 3, top + 3, 2.5f, height}, z + 0.2f, color4(0, 0, 0), 0.4f);` | 2.5f, 0.2f, 0.4f |
| 612 | couleur | `painter.solid({x - 4, top, 8, height}, z + 1.0f, color4(255, 60, 44), 0.14f);` | 0.14f |
| 614 | forme/placement | `painter.metal(painter.plate(3.4f, height, 1.5f, 1.2f, 1.5f, 0),` | 3.4f, 1.5f, 1.2f, 1.5f |
| 616 | forme/placement | `worldPoint({x, top + height / 2}, z + 1.2f)),` | 1.2f |
| 617 | couleur | `view.power ? glm::vec3(1.0f, 0.22f, 0.16f) : glm::vec3(0.42f, 0.10f, 0.08f),` | 0.22f, 0.16f, 0.42f, 0.10f, 0.08f |
| 618 | autre | `false, 0.25f, 0.05f, 0, 0);` | 0.25f, 0.05f |
| 629 | typographie | `text(e.id, {e.rect.x + 2 * e.radius + 5, e.rect.cy() - 9, 70, 18}, 0.3f, e.text,` | 0.3f |
| 630 | couleur | `11.5f, 2.2f, look.ink, Align::Left, 0.9f);` | 11.5f, 2.2f, 0.9f |
| 638 | couleur | `const glm::vec3 tint = i >= count - 1   ? glm::vec3(0.95f, 0.20f, 0.14f)` | 0.95f, 0.20f, 0.14f |
| 639 | couleur | `: i >= count - 3 ? glm::vec3(0.98f, 0.68f, 0.05f)` | 0.98f, 0.68f, 0.05f |
| 640 | couleur | `: glm::vec3(0.16f, 0.74f, 0.30f);` | 0.16f, 0.74f, 0.30f |
| 642 | couleur | `painter.solid(r.inset(-1), 0.3f, color4(20, 20, 22), 0.45f);` | 0.3f, 0.45f |
| 643 | autre | `painter.solid(r, 0.6f,` | 0.6f |
| 644 | couleur | `glm::vec4(i < lit ? tint : glm::vec3(0.48f, 0.49f, 0.52f), 1));` | 0.48f, 0.49f, 0.52f |
| 651 | couleur | `glm::vec3 keyTint() const { return painter.finishTint(0.95f * look.keyTone); }` | 0.95f |
| 657 | forme/placement | `const float travel = memory ? kTravel * 0.6f : kTravel;` | 0.6f |
| 658 | couleur | `const float sink = std::clamp(amount, -0.2f, 1.0f) * travel;` | -0.2f |
| 661 | couleur | `painter.halo(e.center(), 0.15f, e.radius + 8.0f, glm::vec3(0),` | 0.15f, 8.0f |
| 662 | autre | `0.5f - 0.15f * std::clamp(amount, 0.0f, 1.0f));` | 0.15f |
| 664 | lumière/ombre | `painter.shadow(e.rect.inset(-9).inset(4 * std::max(amount, 0.0f)), 0.12f,` | 0.12f |
| 665 | autre | `0.40f - 0.12f * std::clamp(amount, 0.0f, 1.0f));` | 0.40f, 0.12f |
| 670 | autre | `const bool wide = e.rect.w > e.rect.h * 1.6f && e.rect.h < 52;` | 1.6f |
| 675 | autre | `paint.iconSize = std::min(e.rect.h * 0.62f, e.rect.w * 0.62f);` | 0.62f, 0.62f |
| 677 | autre | `paint.iconCenter = {0.34f, 0.5f};` | 0.34f |
| 678 | autre | `paint.iconSize = std::min(e.rect.h * 0.70f, e.rect.w * 0.40f);` | 0.70f, 0.40f |
| 680 | autre | `paint.iconCenter = {0.5f, 0.40f};` | 0.40f |
| 681 | autre | `paint.iconSize = std::min(e.rect.h * 0.52f, e.rect.w * 0.52f);` | 0.52f, 0.52f |
| 686 | lumière/ombre | `paint.sheen = memory ? 0.2f : 0.45f;` | 0.2f, 0.45f |
| 698 | couleur | `paint.ledOff = glm::mix(look.keyInk, paint.ledOn, 0.35f);` | 0.35f |
| 704 | couleur | `painter.halo(e.center(), 0.2f, e.radius * 1.68f, litInk(),` | 0.2f, 1.68f |
| 705 | autre | `0.35f + 0.65f * (e.command == "bluetooth" && view.bluetooth && view.power ? 1.0f : 0.0f));` | 0.35f, 0.65f |
| 707 | forme/placement | `painter.key(painter.plate(r.w, r.h, e.round() ? e.radius : (memory ? 5.0f : 9.0f),` | 5.0f, 9.0f |
| 708 | forme/placement | `memory ? 1.5f : 2.5f, height, -3),` | 1.5f, 2.5f |
| 714 | autre | `const float textZ = topZ + 0.4f;` | 0.4f |
| 716 | typographie | `text(e.id + "-valeur", {r.x + r.w * 0.52f, r.y, r.w * 0.40f, r.h}, textZ,` | 0.52f, 0.40f |
| 717 | couleur | `view.country, 15, 1.5f, ink, Align::Left);` | 1.5f |
| 721 | typographie | `text(e.id + "-texte", {r.x + r.w * 0.50f, r.y, r.w * 0.44f, r.h}, textZ, e.text,` | 0.50f, 0.44f |
| 722 | couleur | `12.5f, 2, ink, Align::Left);` | 12.5f |
| 724 | typographie | `text(e.id + "-texte", {r.x + 2, r.y + r.h * 0.68f, r.w - 4, r.h * 0.22f}, textZ,` | 0.68f, 0.22f |
| 725 | couleur | `e.text, 10.5f, 2.2f, ink);` | 10.5f, 2.2f |
| 738 | typographie | `text(e.id + "-texte", {r.x, r.y + r.h * 0.66f, r.w, r.h * 0.26f}, z, e.text, 12, 2,` | 0.66f, 0.26f |
| 745 | autre | `if (e.rect.w < e.rect.h * 1.2f) {` | 1.2f |
| 753 | lumière/ombre | `painter.led({r.x + r.w * 0.34f, r.cy()}, z - 0.2f, 3.2f, lamp, lit);` | 0.34f, 0.2f, 3.2f |
| 754 | couleur | `text(e.id + "-n", {r.x + r.w * 0.42f, r.y, r.w * 0.24f, r.h}, z, number, 15, 0, ink);` | 0.42f, 0.24f |
| 756 | lumière/ombre | `painter.led({r.cx() - 11, r.y + r.h * 0.36f}, z - 0.2f, 3.0f, lamp, lit);` | 0.36f, 0.2f, 3.0f |
| 757 | typographie | `text(e.id + "-n", {r.cx() - 5, r.y + r.h * 0.14f, 20, r.h * 0.44f}, z, number, 16, 0,` | 0.14f, 0.44f |
| 763 | typographie | `text(e.id + "-genre", {r.x + 4, r.y + r.h * 0.62f, r.w - 8, r.h * 0.30f}, z,` | 0.62f, 0.30f |
| 764 | couleur | `presetLegend(preset.genre), 10.5f, 2, ink, Align::Center, 0.85f);` | 10.5f, 0.85f |
| 767 | autre | `const Rect bar{r.x + r.w * 0.16f, r.y + r.h - 3.5f, r.w * 0.68f, 3};` | 0.16f, 3.5f, 0.68f |
| 769 | autre | `preset.active ? 1.0f : 0.25f);` | 0.25f |
| 771 | couleur | `painter.solid(bar.inset(-2.5f), z + 0.05f, glm::vec4(lamp, 1), 0.22f);` | -2.5f, 0.05f, 0.22f |
| 776 | forme/placement | `painter.solid({r.x + 4, r.y + r.h + 1.5f - kTravel * 0.2f * pressed,` | 1.5f, 0.2f |
| 777 | autre | `(r.w - 8) * static_cast<float>(preset.longPress), 3.5f},` | 3.5f |
| 778 | couleur | `z + 0.2f, glm::vec4(accent, 1));` | 0.2f |
| 793 | autre | `const Rect display{r.x + r.w * 0.14f, r.y + r.h * 0.10f, r.w * 0.72f, r.w * 0.72f};` | 0.14f, 0.10f, 0.72f, 0.72f |
| 794 | couleur | `painter.solid(display.inset(-1.2f), z - 0.1f, color4(20, 20, 22));` | -1.2f, 0.1f |
| 822 | forme/placement | `const Rect room = display.inset(display.w * 0.04f);` | 0.04f |
| 826 | autre | `painter.image({room.cx() - w / 2, room.cy() - h / 2, w, h}, z + 0.1f,` | 0.1f |
| 836 | autre | `painter.image(display, z + 0.1f, out.texture);` | 0.1f |
| 839 | couleur | `text(e.id + "-n", {r.x, r.y + r.h * 0.82f - 6, r.w, r.h * 0.16f}, z, number, 13, 0, ink);` | 0.82f, 0.16f |
| 841 | autre | `const Rect bar{r.x + r.w * 0.20f, r.y + r.h - 5.0f, r.w * 0.60f, 3};` | 0.20f, 5.0f, 0.60f |
| 843 | autre | `preset.active ? 1.0f : 0.25f);` | 0.25f |
| 845 | couleur | `painter.solid(bar.inset(-2.5f), z + 0.05f, glm::vec4(lamp, 1), 0.22f);` | -2.5f, 0.05f, 0.22f |
| 851 | couleur | `const float sink = std::clamp(amount, -0.2f, 1.0f) * 4;` | -0.2f |
| 853 | lumière/ombre | `painter.shadow(e.rect.inset(-8), 0.12f, 0.40f);` | 0.12f, 0.40f |
| 856 | couleur | `painter.metal(painter.plate(d, d, e.radius, 4, 7, -2), at, painter.surfaceColor(1.12f),` | 1.12f |
| 857 | autre | `true, 0.18f, 0.2f, 0, 0.6f);` | 0.18f, 0.2f, 0.6f |
| 859 | autre | `const float cap = d * 0.76f;` | 0.76f |
| 862 | autre | `paint.iconSize = cap * 0.74f;` | 0.74f |
| 863 | couleur | `paint.color = vec(e.color) * (view.power ? 1.1f : 0.75f);` | 1.1f, 0.75f |
| 864 | autre | `paint.ledOff = {0.94f, 0.86f, 0.84f};` | 0.94f, 0.86f, 0.84f |
| 865 | autre | `paint.ledOn = {1.0f, 0.96f, 0.92f};` | 0.96f, 0.92f |
| 868 | autre | `paint.roughness = 0.22f;` | 0.22f |
| 876 | autre | `return e.command == "volume" ? -135.0f + 2.7f * view.volume` | -135.0f, 2.7f |
| 884 | caméra/angle | `knobAngle(e, view) + (draggedKnob == e.id ? dragDegrees * 0.7f : 0.0f);` | 0.7f |
| 886 | lumière/ombre | `painter.shadow(e.rect.inset(-14).inset(-1), 0.10f, 0.50f);` | 0.10f, 0.50f |
| 887 | autre | `const glm::mat4 at = glm::translate(glm::mat4(1), worldPoint(e.center(), 0.2f));` | 0.2f |
| 890 | couleur | `painter.metal(*knobSkirts[e.id], turned, painter.surfaceColor(0.78f * look.keyTone),` | 0.78f |
| 891 | autre | `true, 0.28f, 0.3f, 0, 0.2f);` | 0.28f, 0.3f, 0.2f |
| 894 | autre | `0.24f, 0.8f, 0, 0.35f, true);` | 0.24f, 0.8f, 0.35f |
| 897 | autre | `const float z = knob.capTop + 0.6f;` | 0.6f |
| 901 | forme/placement | `const Point p{e.rect.cx() + direction.x * knob.capRadius * 0.72f,` | 0.72f |
| 902 | forme/placement | `e.rect.cy() + direction.y * knob.capRadius * 0.72f};` | 0.72f |
| 903 | couleur | `painter.led(p, z, std::max(3.5f, e.radius * 0.065f), tint,` | 3.5f, 0.065f |
| 904 | autre | `e.emissive ? lit : 0.8f);` | 0.8f |
| 907 | forme/placement | `const float from = knob.capRadius * 0.45f;` | 0.45f |
| 908 | forme/placement | `const float to = knob.capRadius * 0.86f;` | 0.86f |
| 909 | forme/placement | `const float width = std::max(2.4f, e.radius * 0.07f);` | 2.4f, 0.07f |
| 916 | couleur | `glm::vec4(e.emissive && !view.power ? tint * 0.35f : tint, 1));` | 0.35f |
| 918 | autre | `painter.quadMesh(glm::scale(m, {width * 2.8f, to - from + 4, 1.0f}),` | 2.8f |
| 919 | couleur | `glm::vec4(tint, 1), 0.18f);` | 0.18f |
| 940 | lumière/ombre | `painter.shadow(groove.inset(-6), 0.10f, 0.35f);` | 0.10f, 0.35f |
| 941 | couleur | `painter.solid(groove.inset(-1.5f), 0.25f, color4(12, 12, 15));` | -1.5f, 0.25f |
| 942 | couleur | `painter.solid(groove, 0.35f, color4(30, 30, 35));` | 0.35f |
| 943 | autre | `const float level = static_cast<float>(std::clamp(view.volume, 0, 100)) / 100.0f;` | 100.0f |
| 946 | autre | `painter.solid({groove.x + 1, knobY, groove.w - 2, groove.y + groove.h - knobY}, 0.45f,` | 0.45f |
| 947 | couleur | `glm::vec4(vec(layout.lcdColor) * (view.muted ? 0.35f : 0.9f), 1));` | 0.35f, 0.9f |
| 951 | lumière/ombre | `painter.shadow(knob.inset(-6), 0.12f, 0.45f);` | 0.12f, 0.45f |
| 952 | forme/placement | `painter.metal(painter.plate(knob.w, knob.h, 5, 2, 9.0f - 1.5f * grip, -2),` | 9.0f, 1.5f |
| 954 | couleur | `painter.finishTint(0.98f * look.keyTone), false, 0.28f, 0.5f, 0, 0.5f, false);` | 0.98f, 0.28f |
| 955 | autre | `painter.solid({knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f,` | 0.8f, 1.6f, 9.4f |
| 956 | couleur | `glm::vec4(look.ink, 1), 0.8f);` | 0.8f |
| 964 | autre | `worldPoint({panel.cx(), panel.cy()}, kPopupZ - 0.4f)),` | 0.4f |
| 965 | couleur | `painter.surfaceColor(0.82f), true, 0.3f, 0.4f, 0, 0.4f);` | 0.82f, 0.3f, 0.4f, 0.4f |
| 967 | couleur | `glm::vec4(vec(layout.lcdColor) * 0.03f + glm::vec3(0.02f), 1));` | 0.03f, 0.02f |
| 975 | autre | `const float z = kPopupZ + 0.6f;` | 0.6f |
| 976 | autre | `line("pays-titre", popups.countryTitle, popups.countryTitle.h / 2, 2.4f, 0,` | 2.4f |
| 981 | couleur | `line("pays-attente", r, r.h / 2, 2.4f, 0, r.w, "CHARGEMENT...", colour, z,` | 2.4f |
| 992 | couleur | `painter.solid(r.inset(1), kPopupZ + 0.2f, glm::vec4(colour, 1), 0.26f);` | 0.2f, 0.26f |
| 997 | autre | `line(id, r, r.h / 2, 2.2f, 14, r.w - (station ? 130 : 28),` | 2.2f |
| 1003 | couleur | `webradio::formatCount(item.stationCount), tint, z, Align::Right, nullptr, 0.8f);` | 0.8f |
| 1013 | autre | `const float z = kPopupZ + 0.6f;` | 0.6f |
| 1021 | autre | `const float step = std::min(34.0f, decoderText.h / std::max<size_t>(1, lines.size()));` | 34.0f |
| 1024 | autre | `float size = i == 0 ? 20.0f : 17.0f;` | 20.0f, 17.0f |
| 1037 | couleur | `painter.solid(popups.decoderOk, kPopupZ + 0.3f, glm::vec4(colour, 1), 0.30f);` | 0.3f, 0.30f |
| 1043 | autre | `const double elapsed = std::clamp(now - levelsAt, 0.0, 200.0);` | 200.0 |
| 1050 | autre | `levels[i] - kEqualizerFall * static_cast<float>(elapsed / 1000.0);` | 1000.0 |
| 1065 | caméra/angle | `painter.glass(layout.first(Kind::Lcd)->rect, 0.4f, eye);` | 0.4f |
| 1068 | caméra/angle | `painter.glass(logo->rect, 0.4f, eye);` | 0.4f |
| 1073 | caméra/angle | `painter.glass(e.rect, 0.4f, eye);` | 0.4f |
| 1151 | couleur | `impl_->painter.metal(impl_->body, glm::mat4(1), vec(color), false, roughness, 0.04f, 0, 0);` | 0.04f |

## `plugins/usb_gles/render/usb_scene.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 35 | autre | `constexpr float kThickness = 18.0f;` | 18.0f |
| 36 | autre | `constexpr float kCorner = 14.0f;` | 14.0f |
| 37 | forme/placement | `constexpr float kLcdDepth = 8.0f;` | 8.0f |
| 38 | forme/placement | `constexpr float kCoverDepth = 6.0f;` | 6.0f |
| 39 | forme/placement | `constexpr float kKeyHeight = 12.0f;` | 12.0f |
| 40 | forme/placement | `constexpr float kModeHeight = 5.0f;` | 5.0f |
| 41 | forme/placement | `constexpr float kTravel = 6.0f;` | 6.0f |
| 42 | forme/placement | `constexpr float kPlateHeight = 6.0f;` | 6.0f |
| 44 | autre | `constexpr float kScrollSpeed = 40.0f;      // unités par seconde` | 40.0f |
| 45 | autre | `constexpr float kSpectrumFall = 40.0f;     // segments par seconde` | 40.0f |
| 53 | autre | `return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);` | 255.0f |
| 58 | couleur | `glm::vec4 color4(int r, int g, int b, float a = 1) { return {r / 255.0f, g / 255.0f, b / 255.0f, a}; }` | 255.0f, 255.0f, 255.0f |
| 64 | forme/placement | `const double travel = overflow / kScrollSpeed * 1000.0;` | 1000.0 |
| 69 | durée/vitesse | `return static_cast<float>(std::min(phase - kScrollPauseMs, travel) / 1000.0 * kScrollSpeed);` | 1000.0 |
| 96 | autre | `return {{0.82f, 0.82f, 0.85f}, {0.86f, 0.86f, 0.89f}, 1.25f};` | 0.82f, 0.82f, 0.85f, 0.86f, 0.86f, 0.89f, 1.25f |
| 98 | autre | `return {{0.14f, 0.14f, 0.16f}, {0.14f, 0.14f, 0.16f}, 1.0f};` | 0.14f, 0.14f, 0.16f, 0.14f, 0.14f, 0.16f |
| 101 | autre | `return {{0.27f, 0.20f, 0.10f}, {0.22f, 0.17f, 0.09f}, 1.0f};` | 0.27f, 0.20f, 0.10f, 0.22f, 0.17f, 0.09f |
| 107 | autre | `const float u = std::min(w, h) * 0.40f;` | 0.40f |
| 109 | autre | `const float cy = h / 2 - u * 0.10f;` | 0.10f |
| 110 | autre | `const float t = std::max(2.5f, u * 0.045f);` | 2.5f, 0.045f |
| 117 | autre | `line(0.0f, 0.55f, 0.0f, -0.78f);             // tige` | 0.55f, -0.78f |
| 119 | autre | `line(0.0f, 0.18f, -0.34f, -0.04f);` | 0.18f, -0.34f, -0.04f |
| 120 | autre | `line(-0.34f, -0.04f, -0.34f, -0.30f);` | -0.34f, -0.04f, -0.34f, -0.30f |
| 122 | autre | `const auto c = at(-0.34f, -0.40f);` | -0.34f, -0.40f |
| 123 | couleur | `s.arc(c.first, c.second, 0.10f * u, t, 0, 360, ink);` | 0.10f |
| 126 | autre | `line(0.0f, -0.06f, 0.34f, -0.30f);` | -0.06f, 0.34f, -0.30f |
| 127 | autre | `line(0.34f, -0.30f, 0.34f, -0.40f);` | 0.34f, -0.30f, 0.34f, -0.40f |
| 129 | autre | `const auto c = at(0.34f, -0.46f);` | 0.34f, -0.46f |
| 130 | couleur | `s.fillRect(c.first - 0.09f * u, c.second - 0.09f * u, 0.18f * u, 0.18f * u, ink);` | 0.09f, 0.09f, 0.18f, 0.18f |
| 134 | autre | `const auto tip = at(0.0f, -0.98f);` | -0.98f |
| 136 | autre | `const float k = i / 11.0f;` | 11.0f |
| 137 | autre | `const float half = 0.13f * u * k;` | 0.13f |
| 138 | couleur | `s.fillRect(tip.first - half, tip.second + k * 0.22f * u, 2 * half, 0.22f * u / 11.0f + 1.0f, ink);` | 0.22f, 0.22f, 11.0f |
| 143 | autre | `const auto c = at(0.0f, 0.55f);` | 0.55f |
| 144 | couleur | `s.arc(c.first, c.second, 0.07f * u, 0.14f * u, 0, 360, ink);` | 0.07f, 0.14f |
| 209 | autre | `fit = std::max(6.0f, fit * r.w / width);` | 6.0f |
| 233 | autre | `3.0f, 1.5f, cl, 0, segments));` | 3.0f, 1.5f |
| 234 | forme/placement | `keyBody.upload(cdp3d::extrudedPlate(bw, bt, std::min(bw, bt) * 0.28f, 5.0f,` | 0.28f, 5.0f |
| 257 | caméra/angle | `const glm::mat4 flat = glm::rotate(glm::mat4(1), -1.5707963f, {1, 0, 0});   // face vers +y` | -1.5707963f |
| 259 | autre | `painter.matte(keyBody, model, {0.055f, 0.055f, 0.062f}, alpha);` | 0.055f, 0.055f, 0.062f |
| 260 | autre | `painter.metal(keyConnector, model, {0.80f, 0.81f, 0.84f}, false, 0.22f, 0.25f, 0.0f, 0.7f,` | 0.80f, 0.81f, 0.84f, 0.22f, 0.25f, 0.7f |
| 264 | autre | `painter.quadMesh(glm::scale(glm::translate(model, {side * cw * 0.22f, ct / 2 + 0.3f, cl * 0.45f}) * flat,` | 0.22f, 0.3f, 0.45f |
| 265 | autre | `{cw * 0.28f, cl * 0.42f, 1.0f}),` | 0.28f, 0.42f |
| 266 | autre | `{0.03f, 0.03f, 0.035f, 1}, alpha);` | 0.03f, 0.03f, 0.035f |
| 271 | autre | `const float h = std::min(bt * 0.5f, 34.0f);` | 34.0f |
| 273 | couleur | `const Rgba ink = rgba({0.80f, 0.80f, 0.83f});` | 0.80f, 0.80f, 0.83f |
| 276 | autre | `float fit = h * 0.62f;` | 0.62f |
| 279 | autre | `fit = std::max(5.0f, fit * w / width);` | 5.0f |
| 286 | autre | `glm::translate(model, {0.0f, bt / 2 + 0.4f, cl + bl / 2 + 10.0f}) * flat *` | 0.4f, 10.0f |
| 287 | caméra/angle | `glm::rotate(glm::mat4(1), 1.5707963f, {0, 0, 1});` | 1.5707963f |
| 291 | autre | `const glm::mat4 ledBase = glm::translate(model, {0.0f, bt / 2 + 0.2f, cl + bl - 34.0f}) * flat;` | 0.2f, 34.0f |
| 292 | lumière/ombre | `painter.led({0.0f, layout.format.height}, 0.0f, keyUnit(k.ledDiameterMm) / 2, {0.20f, 0.90f, 0.38f},` | 0.20f, 0.90f, 0.38f |
| 312 | autre | `port->rect.h, 2.5f, 10, 0};` | 2.5f |
| 329 | forme/placement | `hole.depth = 0.01f;` | 0.01f |
| 394 | autre | `tween.to(down ? 1.0f : 0.0f, now, down ? 70.0f : 160.0f,` | 70.0f, 160.0f |
| 395 | lumière/ombre | `down ? cdp3d::Curve::CubicOut : cdp3d::Curve::Spring, down ? 0 : 0.08f);` | 0.08f |
| 403 | couleur | `painter.metal(face, glm::mat4(1), painter.surfaceColor(0.93f), true, 0.35f, 0.6f, 0.9f, 1.0f);` | 0.93f, 0.35f, 0.6f, 0.9f |
| 404 | couleur | `painter.metal(lips, glm::mat4(1), painter.surfaceColor(1.06f), true, 0.2f, 0.3f, 0, 0.8f);` | 1.06f, 0.2f, 0.3f, 0.8f |
| 406 | couleur | `painter.metal(screws, glm::mat4(1), painter.surfaceColor(0.72f), true, 0.2f, 0.2f, 0,` | 0.72f, 0.2f, 0.2f |
| 407 | autre | `0.3f);` | 0.3f |
| 413 | lumière/ombre | `painter.shadow(e.rect.inset(-9), 0.15f, 0.34f);` | 0.15f, 0.34f |
| 417 | couleur | `painter.surfaceColor(0.97f), true, 0.35f, 0.6f, 0, 0.9f);` | 0.97f, 0.35f, 0.6f, 0.9f |
| 423 | couleur | `return style.finish == cdp3d::Finish::Black ? glm::mix(accent, glm::vec3(1), 0.35f)` | 0.35f |
| 424 | autre | `: accent * 0.72f;` | 0.72f |
| 430 | forme/placement | `const float z = kPlateHeight + 0.15f;` | 0.15f |
| 433 | lumière/ombre | `painter.shadow(r.inset(-8), z - 0.05f, 0.30f);` | 0.05f, 0.30f |
| 435 | autre | `painter.solid({r.x - 3, r.y - 3, r.w + 6, 3}, z, lip, 0.55f);           // lèvre métallique` | 0.55f |
| 436 | autre | `painter.solid({r.x - 3, r.y + r.h, r.w + 6, 3}, z, lip, 0.55f);` | 0.55f |
| 437 | autre | `painter.solid({r.x - 3, r.y, 3, r.h}, z, lip, 0.55f);` | 0.55f |
| 438 | autre | `painter.solid({r.x + r.w, r.y, 3, r.h}, z, lip, 0.55f);` | 0.55f |
| 439 | autre | `painter.matte(portWalls, glm::mat4(1), {0.085f, 0.085f, 0.095f});` | 0.085f, 0.085f, 0.095f |
| 442 | forme/placement | `const float visible = layout.format.width == cdp3d::kStandardFormat.width ? depth : std::min(depth, 5.0f);` | 5.0f |
| 443 | autre | `const float floor = -visible + 0.3f;` | 0.3f |
| 445 | forme/placement | `const Rect inner = r.inset(3.0f);` | 3.0f |
| 447 | autre | `const Rect tongue{inner.x + 5, inner.cy() - 3.5f, inner.w - 10, 9.5f};` | 3.5f, 9.5f |
| 448 | couleur | `painter.solid(tongue, floor + 0.2f, color4(120, 120, 128));` | 0.2f |
| 449 | couleur | `painter.solid({tongue.x, tongue.y + tongue.h - 1.4f, tongue.w, 1.4f}, floor + 0.25f, color4(40, 40, 46));` | 1.4f, 1.4f, 0.25f |
| 452 | autre | `painter.solid({tongue.x + step * i + step * 0.18f, tongue.y + 1.6f, step * 0.64f, 4.2f},` | 0.18f, 1.6f, 0.64f, 4.2f |
| 453 | couleur | `floor + 0.3f, color4(214, 178, 84));` | 0.3f |
| 458 | couleur | `glm::vec3 color(0.20f, 0.90f, 0.38f);` | 0.20f, 0.90f, 0.38f |
| 476 | couleur | `painter.led(e.center(), kPlateHeight + 0.6f, e.radius, color, view.power ? intensity : 0.0f);` | 0.6f |
| 489 | caméra/angle | `const float pitch = 2.1f;` | 2.1f |
| 501 | couleur | `painter.solid(back, kPlateHeight + 0.2f, color4(6, 6, 9), 1);` | 0.2f |
| 502 | forme/placement | `painter.image(e.rect, kPlateHeight + 0.6f, out.texture, 1, true);` | 0.6f |
| 507 | forme/placement | `const float z = kPlateHeight + 0.4f;` | 0.4f |
| 509 | couleur | `text(e.id, e.rect, z, e.text, e.size, e.spacing, look.ink, Align::Center, 0.92f);` | 0.92f |
| 534 | caméra/angle | `const Rect area{window.x + left, window.y + centerY - 3.5f * pitch - 1, width, 7 * pitch + 2};` | 3.5f |
| 551 | autre | `const double elapsed = std::clamp(now - levelsAt, 0.0, 200.0);` | 200.0 |
| 560 | durée/vitesse | `const float falling = levels[i] - kSpectrumFall * static_cast<float>(elapsed / 1000.0);` | 1000.0 |
| 571 | couleur | `const glm::vec3 background = colour * 0.028f + glm::vec3(0.012f, 0.013f, 0.016f);` | 0.028f, 0.012f, 0.013f, 0.016f |
| 573 | couleur | `painter.solid(window.inset(-1), floor, glm::vec4(frame.lit ? background : glm::vec3(0.012f), 1));` | 0.012f |
| 577 | autre | `const float z = floor + 0.6f;` | 0.6f |
| 579 | couleur | `const bool hideState = frame.blinkState && std::fmod(now, 1000.0) >= 500.0;` | 1000.0, 500.0 |
| 581 | autre | `const float rightWidth = frame.stateRight.empty() ? 0 : inner * 0.38f;` | 0.38f |
| 583 | couleur | `hideState ? std::string() : frame.stateLeft, colour, z, Align::Left, nullptr, 0.9f);` | 0.9f |
| 586 | couleur | `rightWidth, frame.stateRight, colour, z, Align::Right, nullptr, 0.8f);` | 0.8f |
| 593 | autre | `painter.solid({window.x + lcd.margin - 6, window.y + lcd.text.y - 3.5f * lcd.text.dot - 5,` | 3.5f |
| 595 | couleur | `z - 0.1f, glm::vec4(colour, 1), 0.16f);` | 0.1f, 0.16f |
| 598 | autre | `z, Align::Left, frame.scrolls ? &textScroll : nullptr, 0.95f);` | 0.95f |
| 626 | couleur | `painter.solid(track, z, glm::vec4(colour * 0.16f, 1));` | 0.16f |
| 629 | autre | `painter.solid({track.x, track.y, filled, track.h}, z + 0.1f,` | 0.1f |
| 630 | couleur | `glm::vec4(colour * 0.82f, 1));` | 0.82f |
| 636 | couleur | `painter.solid(track, z, glm::vec4(colour * 0.16f, 1));` | 0.16f |
| 637 | autre | `const float block = track.w * 0.22f;` | 0.22f |
| 638 | autre | `const float phase = static_cast<float>(std::fmod(now, 1400.0) / 1400.0);` | 1400.0, 1400.0 |
| 639 | autre | `const float x = track.x + (track.w - block) * (0.5f - 0.5f * std::cos(phase * 6.2832f));` | 6.2832f |
| 640 | couleur | `painter.solid({x, track.y, block, track.h}, z + 0.1f, glm::vec4(colour * 0.82f, 1));` | 0.1f, 0.82f |
| 651 | couleur | `2.2f, lcd.margin, window.w - 2 * lcd.margin, entry, colour, z, Align::Left, nullptr,` | 2.2f |
| 652 | autre | `0.55f);` | 0.55f |
| 658 | autre | `line("lcd-bas-gauche", window, baseY, lcd.bottom.dot, lcd.margin, width * 0.7f,` | 0.7f |
| 659 | couleur | `frame.bottomLeft, colour, z, Align::Left, nullptr, 0.8f);` | 0.8f |
| 662 | autre | `line("lcd-bas-droite", window, baseY, lcd.bottom.dot, lcd.margin + width * 0.7f,` | 0.7f |
| 663 | couleur | `width * 0.3f, frame.bottomRight, colour, z, Align::Right, nullptr, 0.8f);` | 0.3f, 0.8f |
| 694 | autre | `painter.image({window.cx() - w / 2, window.cy() - h / 2, w, h}, floor + 0.8f,` | 0.8f |
| 702 | couleur | `drawUsbLogo(logo.surface, window.w, window.h, rgba(colour, 0.55f));` | 0.55f |
| 705 | autre | `painter.image(window, floor + 0.8f, logo.texture, 1);` | 0.8f |
| 708 | couleur | `floor + 1.0f, view.album, 19, 1.5f, glm::vec3(0.82f), Align::Center, 0.9f);` | 1.5f, 0.82f, 0.9f |
| 713 | couleur | `glm::vec3 keyTint() const { return painter.finishTint(0.95f * look.keyTone); }` | 0.95f |
| 722 | couleur | `const float sink = std::clamp(amount, -0.2f, 1.0f) * travel;` | -0.2f |
| 725 | couleur | `painter.halo(e.center(), base + 0.15f, e.radius + 8.0f, glm::vec3(0),` | 0.15f, 8.0f |
| 726 | autre | `0.5f - 0.15f * std::clamp(amount, 0.0f, 1.0f));` | 0.15f |
| 728 | lumière/ombre | `painter.shadow(e.rect.inset(-9).inset(4 * std::max(amount, 0.0f)), base + 0.12f,` | 0.12f |
| 729 | autre | `0.40f - 0.12f * std::clamp(amount, 0.0f, 1.0f));` | 0.40f, 0.12f |
| 732 | autre | `const bool wide = e.rect.w > e.rect.h * 1.6f && e.rect.h < 52;` | 1.6f |
| 738 | autre | `paint.iconSize = std::min(e.rect.h * 0.62f, e.rect.w * 0.62f);` | 0.62f, 0.62f |
| 740 | autre | `paint.iconCenter = {0.30f, 0.5f};` | 0.30f |
| 741 | autre | `paint.iconSize = std::min(e.rect.h * 0.70f, e.rect.w * 0.30f);` | 0.70f, 0.30f |
| 746 | lumière/ombre | `paint.sheen = mode ? 0.2f : 0.45f;` | 0.2f, 0.45f |
| 760 | couleur | `paint.ledOff = glm::mix(look.keyInk, paint.ledOn, 0.35f);   // seul voyant en veille` | 0.35f |
| 766 | couleur | `painter.halo(e.center(), base + 0.2f, e.radius * 1.68f, litInk(),` | 0.2f, 1.68f |
| 767 | autre | `0.35f + 0.65f * (e.command == "bluetooth" && lit ? 1.0f : 0.0f));` | 0.35f, 0.65f |
| 769 | forme/placement | `painter.key(painter.plate(r.w, r.h, e.radius > 0 ? e.radius : (mode ? 5.0f : 9.0f),` | 5.0f, 9.0f |
| 770 | forme/placement | `mode ? 1.5f : 2.5f, height, -3),` | 1.5f, 2.5f |
| 774 | autre | `const float textZ = topZ + 0.4f;` | 0.4f |
| 776 | typographie | `text(e.id + "-texte", {r.x + r.w * 0.48f, r.y, r.w * 0.46f, r.h}, textZ, e.text, 12.5f, 2,` | 0.48f, 0.46f, 12.5f |
| 781 | couleur | `painter.led({r.x + 12, r.cy()}, textZ - 0.2f, 3.0f, litInk() * 1.2f, on ? 1.0f : 0.0f);` | 0.2f, 3.0f, 1.2f |
| 782 | couleur | `text(e.id + "-texte", {r.x + 20, r.y, r.w - 24, r.h}, textZ, e.text, 12, 1.4f, ink,` | 1.4f |
| 794 | lumière/ombre | `painter.shadow(s.groove.inset(-6), 0.10f, 0.35f);` | 0.10f, 0.35f |
| 795 | couleur | `painter.solid(s.groove.inset(-1.5f), 0.25f, color4(12, 12, 15));` | -1.5f, 0.25f |
| 796 | couleur | `painter.solid(s.groove, 0.35f, color4(30, 30, 35));` | 0.35f |
| 801 | autre | `painter.solid({s.groove.x + 1, knobY, s.groove.w - 2, filled}, 0.45f,` | 0.45f |
| 802 | couleur | `glm::vec4(litInk() * (view.muted ? 0.35f : 0.9f), 1));` | 0.35f, 0.9f |
| 809 | lumière/ombre | `painter.shadow(knob.inset(-6), 0.12f, 0.45f);` | 0.12f, 0.45f |
| 810 | forme/placement | `painter.metal(painter.plate(knob.w, knob.h, 5, 2, 9.0f - 1.5f * grip, -2),` | 9.0f, 1.5f |
| 812 | couleur | `painter.finishTint(0.98f * look.keyTone), false, 0.28f, 0.5f, 0, 0.5f, false);` | 0.98f, 0.28f |
| 813 | couleur | `painter.solid({knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f, vecColor(look.ink), 0.8f);` | 0.8f, 1.6f, 9.4f, 0.8f |
| 821 | lumière/ombre | `painter.shadow(r.inset(-6), 0.10f, 0.30f);` | 0.10f, 0.30f |
| 825 | autre | `paint.iconSize = r.h * 0.8f;` | 0.8f |
| 831 | lumière/ombre | `paint.sheen = 0.3f;` | 0.3f |
| 832 | forme/placement | `painter.key(painter.plate(r.w, r.h, 6, 1.8f, 6.0f, -2),` | 1.8f, 6.0f |
| 851 | caméra/angle | `painter.glass(layout.first(Kind::Lcd)->rect, 0.4f, eye);` | 0.4f |
| 853 | caméra/angle | `painter.glass(layout.first(Kind::Cover)->rect, 0.4f, eye);` | 0.4f |
| 942 | couleur | `impl_->painter.metal(impl_->body, glm::mat4(1), vec(color), false, roughness, 0.04f, 0, 0);` | 0.04f |

## `plugins/common/gles_core/painter.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 17 | autre | `constexpr float kBrushTile = 512.0f;` | 512.0f |
| 26 | autre | `const float half = white ? 1.0f : 16.0f;` | 16.0f |
| 30 | autre | `std::clamp(1 - std::sqrt(dx * dx + dy * dy) / (white ? 30.0f : 15.0f), 0.0f, 1.0f);` | 30.0f, 15.0f |
| 150 | couleur | `return glm::vec3(tone / 0.93f);` | 0.93f |
| 237 | autre | `shown ? paint.iconSize / 2 / paint.size.x : 0.0001f,` | 0.0001f |
| 238 | autre | `shown ? paint.iconSize / 2 / paint.size.y : 0.0001f));` | 0.0001f |
| 311 | couleur | `const glm::vec3 body = color * (0.16f + 0.84f * intensity) + glm::vec3(0.06f);` | 0.16f, 0.84f, 0.06f |
| 312 | forme/placement | `metal(plate(dot.w, dot.h, radius, radius * 0.45f, radius * 0.5f, 0),` | 0.45f |
| 313 | couleur | `glm::translate(base, worldPoint(center, z)), glm::vec3(0.25f), false, 0.2f, 0.1f, 0,` | 0.25f, 0.2f, 0.1f |
| 316 | forme/placement | `const Rect lens = dot.inset(radius * 0.18f);` | 0.18f |
| 317 | lumière/ombre | `image(lens, z + radius * 0.55f, glow_, 1, false, base,` | 0.55f |
| 318 | couleur | `glm::vec4(glm::min(body * 1.35f, glm::vec3(1)), 1));` | 1.35f |
| 319 | couleur | `solid(dot.inset(radius * 0.5f), z + radius * 0.6f, glm::vec4(body, 1), 0.9f, base);` | 0.6f, 0.9f |
| 321 | lumière/ombre | `image(dot.inset(-radius * 2.2f), z + radius * 0.65f, glow_, 0.55f * intensity, false,` | 2.2f, 0.65f, 0.55f |
| 337 | caméra/angle | `glass_.set("uShift", glm::vec2((cameraEye.x - currentFormat().width / 2) * 0.0012f,` | 0.0012f |
| 338 | forme/placement | `(cameraEye.y - currentFormat().height / 2) * 0.0012f));` | 0.0012f |

## `plugins/common/gles_core/geometry.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 23 | autre | `constexpr float kPi = 3.14159265358979f;` | 3.14159265358979f |
| 50 | autre | `if (length > 1e-5f) {` | 5f |
| 55 | autre | `return length > 1e-5f ? sum / length : glm::vec2(1.0f, 0.0f);` | 5f |
| 72 | forme/placement | `radius = std::clamp(radius, 0.01f, std::min(width, height) / 2 - 0.01f);` | 0.01f, 0.01f |
| 119 | autre | `flat = length > 1e-5f ? flat / length : 1.0f;` | 5f |
| 120 | autre | `up = length > 1e-5f ? up / length : 0.0f;` | 5f |
| 144 | autre | `if (glm::dot(face, face) < 1e-8f) {` | 8f |
| 185 | autre | `if (std::abs(area) < 1e-5f) {` | 5f |
| 219 | autre | `constexpr float kFootWidth = 100.0f;` | 100.0f |
| 220 | forme/placement | `constexpr float kFootInset = 80.0f;` | 80.0f |
| 221 | autre | `constexpr float kFootLength = 70.0f;   // profondeur d'un pied` | 70.0f |
| 222 | autre | `constexpr float kFootSetback = 24.0f;  // retrait par rapport à l'avant et à l'arrière` | 24.0f |
| 223 | forme/placement | `const MeshData foot = extrudedPlate(kFootWidth, kFootHeight, 8.0f, 3.0f, 0.0f, -kFootLength,` | 8.0f, 3.0f |
| 294 | forme/placement | `const float k = radius / 11.0f;` | 11.0f |
| 299 | autre | `addBand(head, rim, 0.1f, cap, 2.5f, true);` | 0.1f, 2.5f |
| 300 | autre | `addFlat(head, cap, {Outline(hex.rbegin(), hex.rend())}, 2.5f);` | 2.5f |
| 301 | autre | `addBand(head, hex, 2.5f, translated(circle(3 * k, 24), at), 0.2f, false);` | 2.5f, 0.2f |
| 302 | autre | `addFlat(head, translated(circle(3 * k, 24), at), {}, 0.2f);` | 0.2f |
| 356 | autre | `constexpr float kTurn = 6.28318530718f;` | 6.28318530718f |
| 361 | forme/placement | `const float r = radius * (i % 2 == 0 ? 1.0f : 0.94f);` | 0.94f |
| 366 | autre | `shoulder.push_back(p * 0.9f);` | 0.9f |
| 368 | forme/placement | `addBand(out.skirt, knurl, 0, knurl, height * 0.78f, true);` | 0.78f |
| 369 | forme/placement | `addBand(out.skirt, knurl, height * 0.78f, shoulder, height * 0.9f, true, false);` | 0.78f, 0.9f |
| 370 | forme/placement | `out.capRadius = radius * 0.80f;` | 0.80f |
| 374 | forme/placement | `const Outline inner = circle(out.capRadius - std::min(4.0f, radius * 0.08f), round);` | 4.0f, 0.08f |
| 375 | forme/placement | `addFlat(out.skirt, shoulder, {Outline(outer.rbegin(), outer.rend())}, height * 0.9f);` | 0.9f |
| 376 | forme/placement | `addBand(out.cap, outer, height * 0.9f, inner, height, true);` | 0.9f |
| 420 | autre | `const float width = std::max(1.0f, std::floor(baseWidth * 0.95f));` | 0.95f |
| 422 | autre | `1.0f, std::floor(std::floor((area.h - barGap * (rows - 1)) / rows) * 1.02f));` | 1.02f |

## `plugins/common/gles_core/surface.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 42 | couleur | `const float source = std::min(coverage, 1.0f) * color.a / 255.0f;` | 255.0f |
| 44 | autre | `const float below = p[3] / 255.0f * (1.0f - source);` | 255.0f |
| 53 | autre | `p[3] = static_cast<uint8_t>(alpha * 255.0f + 0.5f);` | 255.0f |
| 93 | autre | `const float length = std::max(1e-6f, dx * dx + dy * dy);` | 6f |
| 107 | caméra/angle | `const int steps = std::max(2, static_cast<int>(std::abs(toDeg - fromDeg) / 3.0f) + 1);` | 3.0f |
| 111 | caméra/angle | `(fromDeg + (toDeg - fromDeg) * i / steps) * 3.14159265358979f / 180.0f;` | 3.14159265358979f, 180.0f |
| 148 | autre | `int scaledDotSize(const Config& cfg) { return std::max(1, static_cast<int>(cfg.dotSize * 1.5 + 0.5)); }` | 1.5 |
| 149 | autre | `int scaledDotGap(const Config& cfg) { return std::max(0, static_cast<int>(cfg.dotGap * 1.5 + 0.5)); }` | 1.5 |
| 163 | autre | `const int areaWidth = static_cast<int>(width * 0.8);` | 0.8 |
| 228 | caméra/angle | `const float dot = pitch * 0.82f;` | 0.82f |
| 242 | couleur | `lit ? color : off, dot * 0.25f);` | 0.25f |
| 327 | autre | `bitmap[static_cast<size_t>(row) * w + col] / 255.0f);` | 255.0f |

## `plugins/common/gles_core/finish.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 147 | autre | `Rgb::bytes(42, 46, 52), 0.68f, Rgb::bytes(48, 52, 58), 1.0f, 1.0f};` | 0.68f |
| 150 | autre | `Rgb::bytes(205, 208, 214), 0.72f, Rgb::bytes(176, 180, 188), 1.35f, 3.2f};` | 0.72f, 1.35f, 3.2f |
| 155 | autre | `Rgb::bytes(70, 48, 20), 150.0f / 255.0f, Rgb::bytes(62, 50, 32), 1.0f, 1.0f};` | 150.0f, 255.0f |
| 175 | autre | `const double count = 255.0 * (textures.surface.rgba.size() / 4);` | 255.0 |

## `plugins/common/gles_core/feet.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 35 | couleur | `program_.set("uColor", glm::vec3(0.11f, 0.11f, 0.12f));` | 0.11f, 0.11f, 0.12f |
| 43 | autre | `for (const float x : {80.0f, format_.width - 80.0f}) {` | 80.0f, 80.0f |
| 44 | forme/placement | `for (const float z : {-24.0f, -(depth_ - 24.0f)}) {` | -24.0f, 24.0f |

## `plugins/common/gles_core/camera.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 11 | autre | `constexpr float kPi = 3.14159265358979f;` | 3.14159265358979f |
| 12 | caméra/angle | `float radians(float degrees) { return degrees * kPi / 180.0f; }` | 180.0f |
| 33 | autre | `const float farPlane = distance_ * 1.5f;` | 1.5f |
| 44 | autre | `const float farPlane = std::max(distance_ * 1.5f, distance_ - deepest);` | 1.5f |
| 113 | durée/vitesse | `lastMs_ < 0 ? 0.0f : static_cast<float>(std::clamp(nowMs - lastMs_, 0.0, 100.0));` | 100.0 |
| 120 | autre | `float timeConstant = 250.0f;` | 250.0f |
| 123 | autre | `timeConstant = 75.0f;` | 75.0f |
| 131 | durée/vitesse | `static_cast<float>(std::fmod(nowMs / (config_.idlePeriodS * 1000.0), 1.0)) * 2 * kPi;` | 1000.0 |
| 140 | caméra/angle | `if (std::abs(targetYaw - yaw) < 0.01f && std::abs(targetPitch - pitch) < 0.01f &&` | 0.01f, 0.01f |

## `plugins/common/gles_core/anim.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 9 | autre | `constexpr float kPi = 3.14159265358979f;` | 3.14159265358979f |
| 20 | autre | `return 4.0f * t * t * t;` | 4.0f |
| 22 | autre | `const float u = -2.0f * t + 2.0f;` | -2.0f |
| 34 | durée/vitesse | `constexpr float decay = 6.0f;` | 6.0f |
| 35 | autre | `if (overshoot <= 0.001f) {` | 0.001f |
| 38 | autre | `const float logValue = std::log(std::min(overshoot, 0.9f));` | 0.9f |

## `plugins/common/gles_core/player_sequence.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 211 | autre | `const float inverse = 1.0f / std::max(scale, 1e-6f);` | 6f |
| 244 | autre | `const float keep = 1.0f - std::clamp(config.fitMargin, 0.0f, 0.8f);` | 0.8f |

## `plugins/player_champagne_gles/core/animator.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 9 | autre | `constexpr float kPi = 3.14159265358979f;` | 3.14159265358979f |
| 148 | durée/vitesse | `const float phase = static_cast<float>((nowMs - countdownStart_) / 1000.0) * 2 * kPi;` | 1000.0 |

## `plugins/player_champagne_gles/core/cd_tray.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 83 | autre | `d.plateWidth = std::min(opening.width * config.plateWidthRatio, opening.width - 4.0f);` | 4.0f |
| 164 | autre | `constexpr float kLift = 0.4f;` | 0.4f |
| 202 | autre | `const float slotNear = hub + 8.0f;` | 8.0f |
| 203 | autre | `const float slotFar = reach * 0.88f;` | 0.88f |
| 205 | autre | `holes.push_back(translated(roundedRect(slotWidth, slotFar - slotNear, slotWidth / 2.2f,` | 2.2f |
| 245 | autre | `return sequence.discTurns * 6.28318531f * remaining;` | 6.28318531f |

## `plugins/player_champagne_gles/core/facade.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 83 | forme/placement | `roundedRect(o.width + 3, o.height + 3, o.radius + 1.5f, segments), o.center);` | 1.5f |
| 86 | autre | `addBand(out.lips, outer, 0, mid, 1.6f, true);` | 1.6f |
| 87 | autre | `addBand(out.lips, inner, -0.5f, mid, 1.6f, false);` | -0.5f, 1.6f |

## `plugins/player_champagne_gles/core/popup_layout.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 34 | autre | `const float keyWidth = std::max(24.0f, std::floor((p.w - 40 - gap * 2) / 3));` | 24.0f |
| 35 | forme/placement | `const float keyHeight = std::max(24.0f, std::floor((p.h - 84 - 16 - gap * 3) / 4));` | 24.0f |
| 48 | forme/placement | `const float rowHeight = std::max(16.0f, std::floor((r.h - 20 - 64 - 6) / 4));` | 16.0f |
| 53 | autre | `const float boxWidth = std::max(160.0f, std::floor((r.w - 60) / 2));` | 160.0f |

## `plugins/radio_gles/core/radio_gauge.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 15 | autre | `constexpr float kPi = 3.14159265358979f;` | 3.14159265358979f |
| 29 | autre | `return natural > width ? std::max(8.0f, size * width / natural) : size;` | 8.0f |
| 33 | autre | `const auto byte = [](float v) { return static_cast<uint8_t>(v * 255.0f + 0.5f); };` | 255.0f |
| 89 | forme/placement | `surface.arc(geometry.pivotX, geometry.pivotY, geometry.arcRadius, 2.2f,` | 2.2f |
| 91 | forme/placement | `surface.arc(geometry.pivotX, geometry.pivotY, geometry.arcRadius + 1.5f, 6.0f, zeroAngle,` | 1.5f, 6.0f |
| 107 | couleur | `centred(surface, font, "VU", w / 2, h * 0.72f, 18, ink, 2);` | 0.72f |
| 131 | autre | `major ? base : dial.tickTop + (base - dial.tickTop) * 0.45f,` | 0.45f |
| 132 | couleur | `major ? 1.4f : 0.9f, ink);` | 1.4f, 0.9f |
| 148 | autre | `const float room = std::max(34.0f, right - left + (w - 2 * kEdge) / stations);` | 34.0f |
| 169 | autre | `const float cy = h * 0.43f;` | 0.43f |
| 170 | forme/placement | `const float radius = std::min(w, h) * 0.22f;` | 0.22f |
| 172 | couleur | `surface.arc(cx, cy, radius, 2.2f, 0, 360, tint);` | 2.2f |
| 174 | forme/placement | `const float base = cy + radius * 0.26f;` | 0.26f |
| 175 | forme/placement | `surface.fillRect(cx - radius * 0.09f, base - radius * 0.09f, radius * 0.18f,` | 0.09f, 0.09f, 0.18f |
| 176 | couleur | `radius * 0.18f, tint, radius * 0.09f);` | 0.18f, 0.09f |
| 177 | couleur | `surface.arc(cx, base, radius * 0.30f, 3.4f, -62, 62, tint);` | 0.30f, 3.4f |
| 178 | couleur | `surface.arc(cx, base, radius * 0.52f, 3.4f, -62, 62, tint);` | 0.52f, 3.4f |
| 179 | forme/placement | `surface.line(cx - radius * 0.65f, base + radius * 0.2f, cx + radius * 0.65f,` | 0.65f, 0.2f, 0.65f |
| 180 | couleur | `base + radius * 0.2f, 1.4f, tint);` | 0.2f, 1.4f |
| 182 | autre | `const float room = w * 0.86f;` | 0.86f |
| 183 | typographie | `const float size = std::max(13.0f, fitted(font, title, room, 21, 3.5f));` | 13.0f, 3.5f |
| 184 | typographie | `centred(surface, font, clipped(font, title, room, size, 3.5f), cx, cy + radius + 34, size,` | 3.5f |
| 185 | autre | `{243, 232, 210, 255}, 3.5f);` | 3.5f |
| 186 | typographie | `const float small = fitted(font, tags, room, 12, 1.5f);` | 1.5f |
| 187 | typographie | `centred(surface, font, clipped(font, tags, room, small, 1.5f), cx, cy + radius + 56, small,` | 1.5f |
| 188 | couleur | `tint, 1.5f);` | 1.5f |
| 193 | autre | `const float dot = size * 0.14f;` | 0.14f |
| 196 | autre | `surface.arc(cx, bottom - dot, size * (0.18f + 0.26f * arc), size * 0.13f, -46, 46,` | 0.18f, 0.26f, 0.13f |

## `usb/surface/key_sequence.cpp`

| Ligne | Catégorie | Code | Littéraux |
|---:|---|---|---|
| 10 | autre | `constexpr float kPi = 3.14159265358979f;` | 3.14159265358979f |
| 27 | autre | `return k < 0.5f ? 4.0f * k * k * k : 1.0f - std::pow(-2.0f * k + 2.0f, 3.0f) / 2.0f;` | 4.0f, -2.0f, 3.0f |
| 159 | autre | `const float f = std::clamp(c.clickAt, 0.05f, 0.95f);` | 0.05f, 0.95f |
| 199 | autre | `const float f = std::clamp(config_.clickAt, 0.05f, 0.95f);` | 0.05f, 0.95f |

## Couleurs construites avec des valeurs littérales

| Fichier | Ligne | Code |
|---|---:|---|
| `plugins/player_champagne_gles/render/scene.cpp` | 406 | `metalMesh(lips, identity, glm::vec3(0.86f, 0.84f, 0.78f), 0.15f, 0.12f, 0.0f, 0.8f);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 469 | `solid(glm::mat4(1), config.facadeShape.drawer, -kDrawerDepth + 0.1f, rgba(6, 6, 6), 1,` |
| `plugins/player_champagne_gles/render/scene.cpp` | 665 | `solid(identity, s.groove.inset(-1.5f), 0.25f, glm::vec4(0.047f, 0.047f, 0.059f, 1), 1, dim);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 667 | `solid(identity, s.groove, 0.35f, glm::vec4(0.118f, 0.118f, 0.137f, 1), 1, dim);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 708 | `glm::vec4(0, 0, 0, 1), 0.5f - 0.15f * press, dim);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 787 | `solid(glm::mat4(1), frameRect.inset(-1), -kCoverDepth, rgba(7, 7, 9), 1, dim);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 808 | `glm::mat4 m = glm::translate(glm::mat4(1), center + glm::vec3(0, 0, (open - 1) * 100));` |
| `plugins/player_champagne_gles/render/scene.cpp` | 827 | `glm::vec3(0.30f, 0.29f, 0.28f) * tone, 0.3f, 0.3f, 0.0f, 0.0f);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 834 | `const Rgba ink = enabled ? Rgba{255, 255, 255, 255} : Rgba{110, 110, 110, 255};` |
| `plugins/player_champagne_gles/render/scene.cpp` | 879 | `solid(base, highlight, kPopupZ + 0.3f, rgba(255, 130, 80, 140.0f / 255), open, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 908 | `solid(base, pin.panel.inset(2), kPopupZ, rgba(36, 36, 36), open, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 909 | `solid(base, pin.digits, kPopupZ + 0.2f, rgba(130, 130, 130), open, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 910 | `solid(base, pin.digits.inset(1), kPopupZ + 0.4f, rgba(20, 20, 20), open, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 933 | `solid(base, ir.panel, kPopupZ, rgba(220, 220, 220), open, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 934 | `solid(base, ir.panel.inset(5), kPopupZ + 0.2f, rgba(28, 28, 28), open, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 944 | `{"LEARN RC", {255, 255, 255, 255}, true, rgba(20, 20, 20, 0.86f), false},` |
| `plugins/player_champagne_gles/render/scene.cpp` | 945 | `{irView.irQuestion, {255, 255, 255, 255}, true, rgba(220, 90, 25, 0.86f), true},` |
| `plugins/player_champagne_gles/render/scene.cpp` | 1210 | `s.solid(glm::mat4(1), {8, 0, s.config.format.width - 16, 3}, 0.6f, rgba(0, 0, 0), 0.55f, 0);` |
| `plugins/player_champagne_gles/render/scene.cpp` | 1211 | `s.solid(glm::mat4(1), {8, 3, s.config.format.width - 16, 5}, 0.6f, rgba(0, 0, 0), 0.22f, 0);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 407 | `const glm::vec3 background = colour * 0.028f + glm::vec3(0.012f, 0.013f, 0.016f);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 485 | `view.power ? color4(26, 22, 18) : color4(8, 8, 8));` |
| `plugins/radio_gles/render/radio_scene.cpp` | 574 | `needle({4.0f, -4.0f, -1.2f}, 2.6f, color4(0, 0, 0), 0.22f);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 575 | `needle({0.0f, 0.0f, 0.0f}, 2.0f, color4(20, 16, 12), 1);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 610 | `painter.solid({x + 3, top + 3, 2.5f, height}, z + 0.2f, color4(0, 0, 0), 0.4f);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 612 | `painter.solid({x - 4, top, 8, height}, z + 1.0f, color4(255, 60, 44), 0.14f);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 617 | `view.power ? glm::vec3(1.0f, 0.22f, 0.16f) : glm::vec3(0.42f, 0.10f, 0.08f),` |
| `plugins/radio_gles/render/radio_scene.cpp` | 638 | `const glm::vec3 tint = i >= count - 1   ? glm::vec3(0.95f, 0.20f, 0.14f)` |
| `plugins/radio_gles/render/radio_scene.cpp` | 639 | `: i >= count - 3 ? glm::vec3(0.98f, 0.68f, 0.05f)` |
| `plugins/radio_gles/render/radio_scene.cpp` | 640 | `: glm::vec3(0.16f, 0.74f, 0.30f);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 642 | `painter.solid(r.inset(-1), 0.3f, color4(20, 20, 22), 0.45f);` |
| `plugins/radio_gles/render/radio_scene.cpp` | 644 | `glm::vec4(i < lit ? tint : glm::vec3(0.48f, 0.49f, 0.52f), 1));` |
| `plugins/radio_gles/render/radio_scene.cpp` | 794 | `painter.solid(display.inset(-1.2f), z - 0.1f, color4(20, 20, 22));` |
| `plugins/radio_gles/render/radio_scene.cpp` | 795 | `painter.solid(display, z, view.power ? color4(6, 6, 8) : color4(2, 2, 2));` |
| `plugins/radio_gles/render/radio_scene.cpp` | 941 | `painter.solid(groove.inset(-1.5f), 0.25f, color4(12, 12, 15));` |
| `plugins/radio_gles/render/radio_scene.cpp` | 942 | `painter.solid(groove, 0.35f, color4(30, 30, 35));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 273 | `const Rgba ink = rgba({0.80f, 0.80f, 0.83f});` |
| `plugins/usb_gles/render/usb_scene.cpp` | 434 | `const glm::vec4 lip = color4(196, 196, 202);` |
| `plugins/usb_gles/render/usb_scene.cpp` | 444 | `painter.solid(r, floor, color4(5, 5, 7));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 448 | `painter.solid(tongue, floor + 0.2f, color4(120, 120, 128));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 449 | `painter.solid({tongue.x, tongue.y + tongue.h - 1.4f, tongue.w, 1.4f}, floor + 0.25f, color4(40, 40, 46));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 453 | `floor + 0.3f, color4(214, 178, 84));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 501 | `painter.solid(back, kPlateHeight + 0.2f, color4(6, 6, 9), 1);` |
| `plugins/usb_gles/render/usb_scene.cpp` | 571 | `const glm::vec3 background = colour * 0.028f + glm::vec3(0.012f, 0.013f, 0.016f);` |
| `plugins/usb_gles/render/usb_scene.cpp` | 672 | `painter.solid(window.inset(-1), floor, view.power ? color4(14, 14, 17) : color4(8, 8, 8));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 795 | `painter.solid(s.groove.inset(-1.5f), 0.25f, color4(12, 12, 15));` |
| `plugins/usb_gles/render/usb_scene.cpp` | 796 | `painter.solid(s.groove, 0.35f, color4(30, 30, 35));` |
| `plugins/common/gles_core/feet.cpp` | 35 | `program_.set("uColor", glm::vec3(0.11f, 0.11f, 0.12f));` |
| `plugins/common/gles_core/surface.cpp` | 187 | `Rgba{0, 0, 0, 255});` |
| `plugins/common/gles_core/surface.cpp` | 217 | `drawPattern(surface, kLinkIcon, 7, 6, y, cfg, Rgba{60, 255, 60, 255});` |
| `plugins/radio_gles/core/radio_gauge.cpp` | 86 | `const Rgba ink = lit ? Rgba{34, 28, 20, 255} : Rgba{26, 25, 22, 255};` |
| `plugins/radio_gles/core/radio_gauge.cpp` | 87 | `const Rgba red = lit ? Rgba{192, 48, 32, 255} : Rgba{92, 34, 26, 255};` |
| `plugins/radio_gles/core/radio_gauge.cpp` | 115 | `const Rgba ink = lit ? Rgba{206, 188, 146, 255} : Rgba{80, 76, 66, 255};` |
| `plugins/radio_gles/core/radio_gauge.cpp` | 116 | `const Rgba bright = lit ? Rgba{255, 250, 232, 255} : ink;` |
