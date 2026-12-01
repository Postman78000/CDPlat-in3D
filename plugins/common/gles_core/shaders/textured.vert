// Textes, pochette et aplats
attribute vec3 aPosition;
attribute vec2 aUv;

uniform mat4 uViewProj;
uniform mat4 uModel;

varying vec2 vUv;

void main() {
    vUv = aUv;
    gl_Position = uViewProj * (uModel * vec4(aPosition, 1.0));
}
