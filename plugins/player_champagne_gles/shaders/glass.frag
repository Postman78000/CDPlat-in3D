// Vitre des LCD : reflet procédural (remplace reflet_lcd)
precision mediump float;

uniform float uOpacity;
uniform float uDim;
uniform vec2 uShift;        // le reflet glisse avec le parallaxe

varying vec2 vUv;

void main() {
    float diagonal = vUv.x * 0.75 + vUv.y * 0.55 + uShift.x - uShift.y;
    float wide = max(1.0 - abs(diagonal - 0.32) * 5.0, 0.0);
    float thin = max(1.0 - abs(diagonal - 0.58) * 22.0, 0.0);
    float sky = max(1.0 - vUv.y * 2.6, 0.0);
    float alpha = wide * wide * 0.075 + thin * 0.05 + sky * sky * 0.07;
    gl_FragColor = vec4(vec3(0.80, 0.88, 1.0) * alpha * (1.0 - uDim), alpha * 0.55) * uOpacity;
}
