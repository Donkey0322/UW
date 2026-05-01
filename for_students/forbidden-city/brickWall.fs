/* ===========================================================
 * Forbidden City - Brick Wall fragment shader
 * --------------------------------------------
 * Procedural running-bond brick masonry built around the
 * workbook 06-28 brick example, extended with:
 *   - per-wall UV scaling (uScale)
 *   - per-instance tint (uTint) so palace walls (cinnabar red)
 *     and city walls (deep red) share the same shader
 *   - simple Lambert + warm ambient + sunset rim lighting so
 *     the bricks still react to the scene's sunset key light
 *   - mortar lines + horizontal grain stripe + per-brick
 *     pseudo-random shading variation
 *
 * The shader is intentionally unlit-with-baked-shading so it
 * works with raw THREE.ShaderMaterial without pulling in the
 * lights chunks - this keeps the shader portable and easy to
 * read for a class submission. (The original
 * MeshStandardMaterial-based brick is preserved for non-wall
 * objects so cosmetics remain intact elsewhere.)
 * ========================================================= */

uniform float uTime;
uniform vec2  uScale;
uniform vec3  uTint;
uniform vec3  uLightDir;     // world-space, pre-normalised in JS
uniform vec3  uAmbient;
uniform vec3  uSunset;

varying vec2 v_uv;
varying vec3 v_worldNormal;
varying vec3 v_worldPos;

float rand(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void main() {
    /* ----- 1. Brick lattice in UV space --------------------- */
    vec2 uv = v_uv * uScale;

    float rows = 12.0;
    float cols = 6.0;
    vec2 grid = vec2(uv.x * cols, uv.y * rows);

    // Half-brick offset on alternating rows for running-bond.
    float row = floor(grid.y);
    grid.x += mod(row, 2.0) * 0.5;

    vec2 cell = fract(grid);
    vec2 brickId = floor(grid);

    /* ----- 2. Mortar lines --------------------------------- */
    float mortar = 0.06;
    float verticalMortar = step(cell.x, mortar) + step(1.0 - mortar, cell.x);
    float horizontalMortar = step(cell.y, mortar) + step(1.0 - mortar, cell.y);
    float isMortar = clamp(verticalMortar + horizontalMortar, 0.0, 1.0);

    /* ----- 3. Brick face shading --------------------------- */
    float variation = rand(brickId);
    vec3 brickBase = mix(
        vec3(0.42, 0.07, 0.03),
        vec3(0.78, 0.22, 0.07),
        variation
    );
    brickBase *= uTint;

    // Subtle horizontal grain so each brick has a baked highlight.
    float stripe = 0.07 * sin(cell.y * 30.0 + variation * 6.28);
    brickBase += vec3(stripe);

    // Blend in flecks driven by world position so neighbour walls
    // don't look like wallpaper repeats of each other.
    float fleck = rand(floor(v_worldPos.xz * 1.7));
    brickBase += vec3(0.03) * (fleck - 0.5);

    vec3 mortarColor = vec3(0.74, 0.66, 0.55);
    vec3 surface = mix(brickBase, mortarColor, isMortar);

    /* ----- 4. Lighting (Lambert + ambient + sunset rim) ----- */
    vec3 N = normalize(v_worldNormal);
    vec3 L = normalize(uLightDir);
    float ndl = max(dot(N, L), 0.0);

    // Up-facing surfaces also catch a bit of warm sky bounce.
    float upBounce = max(N.y, 0.0) * 0.18;

    // Soft sunset rim along the camera-facing edges (cheap fresnel
    // approximation using just the normal).
    float rim = pow(1.0 - max(N.y, 0.0), 3.0) * 0.35;

    vec3 lit = surface * (uAmbient + ndl * vec3(1.0) + upBounce);
    lit += uSunset * rim;

    /* ----- 5. Optional time-driven flicker for sunset glow --- */
    // Tiny, slow brightening — useful as a sanity check that the
    // uniform is actually plumbed through. Multiplier stays near 1.
    float pulse = 1.0 + 0.03 * sin(uTime * 0.4);
    lit *= pulse;

    gl_FragColor = vec4(lit, 1.0);
}
