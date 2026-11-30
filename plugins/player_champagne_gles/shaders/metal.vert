// Surfaces métalliques : façade, boutons, panneaux des popups
attribute vec3 aPosition;
attribute vec3 aNormal;
attribute vec2 aUv;

uniform mat4 uViewProj;
uniform mat4 uModel;
uniform vec3 uEye;          // dans le repère du lecteur
// Rotation du lecteur : la lumière reste fixe quand il tourne. Les positions,
// elles, restent dans son repère : le brossage ne glisse pas sur ses faces
uniform mat4 uRotation;
uniform float uTile;        // taille d'une répétition du brossage, en unités

varying vec3 vNormal;
// Axes x et y du lecteur, une fois tourné : les reliefs y sont exprimés
varying vec3 vAxisX;
varying vec3 vAxisY;
#ifdef BUTTON
varying float vFront;       // face avant du bouton, dans le repère du lecteur
#endif
varying vec3 vView;
varying vec2 vUv;
varying vec2 vBrushUv;
varying vec2 vLocal;        // position dans la scène, ramenée à 0..1
#ifdef MAPPED
uniform float uFinishTile;  // unités couvertes par les textures de finition
varying vec2 vFinishUv;
#endif

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    mat3 turn = mat3(uRotation[0].xyz, uRotation[1].xyz, uRotation[2].xyz);
    vNormal = turn * (mat3(uModel[0].xyz, uModel[1].xyz, uModel[2].xyz) * aNormal);
    vView = turn * (uEye - world.xyz) * 0.001;
    vAxisX = turn[0];
    vAxisY = turn[1];
#ifdef BUTTON
    vFront = (mat3(uModel[0].xyz, uModel[1].xyz, uModel[2].xyz) * aNormal).z;
#endif
    vUv = aUv;
#ifdef BUTTON
    vBrushUv = aUv;
#elif defined(TRAY_FACE)
    // Brossage lié à la pièce : calé sur la façade quand le tiroir est fermé,
    // il ne glisse pas quand le tiroir bouge
    vBrushUv = vec2(aUv.x * 1024.0, (1.0 - aUv.y) * 600.0) / uTile;
#else
    vBrushUv = world.xy / uTile;
#endif
    vLocal = world.xy * vec2(1.0 / 1024.0, 1.0 / 600.0);
#ifdef MAPPED
#ifdef TRAY_FACE
    vFinishUv = vec2(aUv.x * 1024.0, (1.0 - aUv.y) * 600.0) / uFinishTile;
#else
    vFinishUv = world.xy / uFinishTile;
#endif
#endif
    gl_Position = uViewProj * world;
}
