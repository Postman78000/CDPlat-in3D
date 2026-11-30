// Aluminium brossé. QUALITY 0 : matcap ; 1 : Blinn-Phong ; 2 : GGX simplifié.
// Précision mediump uniquement (Mali-400).
precision mediump float;

uniform sampler2D uBrush;
uniform sampler2D uMatcap;
uniform sampler2D uOcclusion;
uniform vec3 uColor;
uniform float uBrushStrength;
uniform float uRoughness;
uniform float uOcclusionStrength;
uniform float uSheen;       // bandes de reflet verticales de la façade
uniform float uDim;
uniform float uOpacity;

#ifdef BUTTON
uniform sampler2D uIcons;
uniform vec4 uIconRect;     // case dans l'atlas : origine, taille
uniform vec4 uIconBox;      // sur la face avant : centre, demi-taille (uv)
uniform vec2 uSize;         // taille du bouton, en unités
uniform vec3 uLedOn;
uniform vec3 uLedOff;
uniform float uLed;
uniform float uEnabled;
uniform float uPress;
uniform float uRing;
uniform float uConcentric;
#endif

varying vec3 vNormal;
varying vec3 vView;
varying vec2 vUv;
varying vec2 vBrushUv;
varying vec2 vLocal;

vec3 shade(vec3 base, vec3 n) {
#if QUALITY == 0
    vec4 m = texture2D(uMatcap, n.xy * 0.48 + 0.5);
    return base * m.rgb * 1.32 + vec3(1.0, 0.95, 0.85) * m.a * (1.0 - uRoughness) * 0.30;
#else
    vec3 v = normalize(vView);
    vec3 l = vec3(-0.42, 0.57, 0.71);
    float diffuse = 0.40 + 0.55 * max(dot(n, l), 0.0);
    // Environnement : plafond clair, sol sombre
    float env = 0.80 + 0.36 * clamp(n.y + 0.45, 0.0, 1.0);
    vec3 h = normalize(l + v);
    float nh = max(dot(n, h), 0.0);
#if QUALITY == 1
    float specular = pow(nh, mix(70.0, 10.0, uRoughness)) * 0.34;
#else
    float a = max(uRoughness * uRoughness, 0.09);
    float a2 = a * a;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float specular = min(a2 / (d * d * 3.14159), 4.0) * 0.07;
    vec3 h2 = normalize(vec3(0.80, -0.10, 0.59) + v);
    float nh2 = max(dot(n, h2), 0.0);
    float d2 = nh2 * nh2 * (a2 - 1.0) + 1.0;
    specular += min(a2 / (d2 * d2 * 3.14159), 4.0) * 0.025;
#endif
    return base * diffuse * env * 1.12 + vec3(1.0, 0.94, 0.82) * specular;
#endif
}

void main() {
    vec4 brush = texture2D(uBrush, vBrushUv);
    vec3 n = normalize(vNormal);
    vec3 base = uColor * (1.0 + (brush.r - 0.5) * uBrushStrength * 0.55);

#if QUALITY > 0 || defined(BUTTON)
    float slope = (brush.g - 0.5) * uBrushStrength * 0.7;
#ifdef BUTTON
    vec2 radial = (vUv - 0.5) * vec2(1.0, -1.0);
    radial /= max(length(radial), 0.02);
    n = normalize(n + vec3(mix(vec2(0.0, 1.0), radial, uConcentric) * slope, 0.0));
#else
    n = normalize(n + vec3(0.0, slope, 0.0));
#endif
#endif

    float x = vLocal.x;
    float band = max(1.0 - abs(x - 0.30) * 4.5, 0.0);
    float shadow = max(1.0 - abs(x - 0.04) * 5.0, 0.0);
    base *= 1.0 + uSheen * (band * band * 0.24 - shadow * 0.18 + (vLocal.y - 0.5) * 0.06);

#ifdef BUTTON
    vec4 icon = vec4(0.0);
    float inside = 0.0;
    vec2 local = (vUv - uIconBox.xy) / uIconBox.zw;
    if (vNormal.z > 0.99 && abs(local.x) < 1.0 && abs(local.y) < 1.0) {
        inside = 1.0;
        icon = texture2D(uIcons, uIconRect.xy + (local * 0.5 + 0.5) * uIconRect.zw);
        vec2 engraved = icon.gb * 2.0 - 1.0;
        n = normalize(vec3(n.xy + engraved * 0.8, n.z));
    }
#endif

    vec3 color = shade(base, n);
    float occlusion = mix(1.0, texture2D(uOcclusion, vUv).r, uOcclusionStrength);
    color *= occlusion;

#ifdef BUTTON
    // Fond de la gravure émissif ; désaturé quand le bouton est désactivé
    vec3 led = mix(uLedOff, uLedOn, uLed);
    float grey = dot(led, vec3(0.30, 0.59, 0.11));
    led = mix(vec3(grey) * 0.8, led, uEnabled);
    float pressed = 1.0 - 0.15 * clamp(uPress, 0.0, 1.0);
    vec3 engraving = led * (0.88 + 0.30 * uLed) * pressed + vec3(0.22 * uLed * icon.r);
    color = mix(color, engraving, icon.r * inside);
    color += uLedOn * icon.a * uLed * uEnabled * (1.0 - icon.r) * 0.45 * inside;

    if (uRing > 0.0 && vNormal.z > 0.99) {
        vec2 p = (vUv - uIconBox.xy) * uSize;
        float radius = uIconBox.w * uSize.y * 0.5 * 2.0 * 0.86 + 4.0;
        float edge = 1.0 - clamp(abs(length(p) - radius) - 1.2, 0.0, 1.0);
        // Remplissage dans le sens horaire à partir du haut
        float turn = fract(atan(p.x, -p.y) / 6.28318 + 1.0);
        color = mix(color, uLedOn + vec3(0.15), edge * step(turn, uRing));
    }
#endif

    gl_FragColor = vec4(color * (1.0 - uDim), 1.0) * uOpacity;
}
