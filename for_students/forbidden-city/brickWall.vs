/* ===========================================================
 * Forbidden City - Brick Wall vertex shader
 * -----------------------------------------
 * Pass UV + world-space normal + world-space position to the
 * fragment shader so it can:
 *   - tile the procedural brick pattern in UV space
 *   - apply a Lambert-style key + ambient term using the
 *     scene's static sun direction (set by the JS uniforms)
 *   - introduce mortar/face variation that depends on the
 *     world position (so adjacent walls don't look identical
 *     even when they share the same brick atlas).
 * ========================================================= */

varying vec2 v_uv;
varying vec3 v_worldNormal;
varying vec3 v_worldPos;

void main() {
    v_uv = uv;

    // World-space normal (no non-uniform scale on walls, so this is fine)
    v_worldNormal = normalize(mat3(modelMatrix) * normal);

    vec4 worldPos = modelMatrix * vec4(position, 1.0);
    v_worldPos = worldPos.xyz;

    gl_Position = projectionMatrix * viewMatrix * worldPos;
}
