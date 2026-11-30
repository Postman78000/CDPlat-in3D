precision mediump float;

uniform float uOpacity;
uniform float uDim;

varying vec3 vColor;
varying float vLit;

void main() {
    gl_FragColor = vec4(vColor * (1.0 - uDim), 1.0) * uOpacity;
}
