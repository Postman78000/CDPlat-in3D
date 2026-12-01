// Égaliseur : un seul maillage, les niveaux arrivent en uniforme.
// aUv = (colonne, rangée)
attribute vec3 aPosition;
attribute vec2 aUv;

uniform mat4 uViewProj;
uniform mat4 uModel;
uniform float uLevels[32];
uniform float uSweep;       // balayage à la mise sous tension, 0..1
uniform float uColumns;
#ifdef GRADIENT
uniform float uRows;
uniform vec3 uColor;
#endif

varying vec3 vColor;
varying float vLit;

void main() {
    float level = uLevels[int(aUv.x + 0.5)];
    float lit = step(aUv.y + 0.5, level);
    if (uSweep < 1.0) {
        float distance = uSweep * (uColumns + 3.0) - aUv.x;
        // Colonnes pas encore atteintes éteintes, front de balayage plein
        lit = distance < 0.0 ? 0.0 : (distance < 3.0 ? 1.0 : lit);
    }
#ifdef GRADIENT
    // Une seule couleur, plus claire en montant ; segments éteints à peine visibles
    vec3 on = uColor * (0.55 + 0.55 * aUv.y / uRows);
    vColor = mix(uColor * 0.06, on, lit);
#else
    // Mêmes couleurs que l'interface 2D
    vec3 on = aUv.y < 5.5 ? vec3(0.235, 0.471, 1.0)
            : (aUv.y < 9.5 ? vec3(1.0, 0.647, 0.0) : vec3(1.0, 0.0, 0.0));
    vColor = mix(vec3(0.078, 0.039, 0.031), on, lit);
#endif
    vLit = lit;
    gl_Position = uViewProj * (uModel * vec4(aPosition, 1.0));
}
