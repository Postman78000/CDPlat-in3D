// Sortie à alpha prémultiplié. HALO : lueur des points des LCD
precision mediump float;

uniform sampler2D uTexture;
uniform vec4 uTint;
uniform float uOpacity;
uniform float uDim;
#ifdef HALO
uniform vec2 uTexel;
#endif

varying vec2 vUv;

void main() {
    vec4 t = texture2D(uTexture, vUv) * uTint;
    vec4 color = vec4(t.rgb * t.a, t.a);
#ifdef HALO
    vec4 a = texture2D(uTexture, vUv + vec2(uTexel.x, uTexel.y));
    vec4 b = texture2D(uTexture, vUv + vec2(-uTexel.x, uTexel.y));
    vec4 c = texture2D(uTexture, vUv + vec2(uTexel.x, -uTexel.y));
    vec4 d = texture2D(uTexture, vUv + vec2(-uTexel.x, -uTexel.y));
    vec3 glow = (a.rgb * a.a + b.rgb * b.a + c.rgb * c.a + d.rgb * d.a) * 0.25;
    color.rgb += glow * uTint.rgb * uTint.a * 0.45 * (1.0 - t.a);
#endif
    color.rgb *= 1.0 - uDim;
    gl_FragColor = color * uOpacity;
}
