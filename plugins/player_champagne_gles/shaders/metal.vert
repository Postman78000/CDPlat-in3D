// Surfaces métalliques : façade, boutons, panneaux des popups
attribute vec3 aPosition;
attribute vec3 aNormal;
attribute vec2 aUv;

uniform mat4 uViewProj;
uniform mat4 uModel;
uniform vec3 uEye;
uniform float uTile;        // taille d'une répétition du brossage, en unités

varying vec3 vNormal;
varying vec3 vView;
varying vec2 vUv;
varying vec2 vBrushUv;
varying vec2 vLocal;        // position dans la scène, ramenée à 0..1

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vNormal = mat3(uModel[0].xyz, uModel[1].xyz, uModel[2].xyz) * aNormal;
    vView = (uEye - world.xyz) * 0.001;
    vUv = aUv;
#ifdef BUTTON
    vBrushUv = aUv;
#else
    vBrushUv = world.xy / uTile;
#endif
    vLocal = world.xy * vec2(1.0 / 1024.0, 1.0 / 600.0);
    gl_Position = uViewProj * world;
}
