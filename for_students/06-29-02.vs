/*
 * Simple Shader
 * The student should make this more interesting, but the interesting parts
 * might be the fragment shader.
  */

/* pass interpolated variables to the fragment */
varying vec2 v_uv;
varying vec3 v_normal;
varying vec3 v_position;

uniform float fuzz;
uniform float time;

// smooth pseudo noise
float noise(vec3 p) {
    return sin(p.x) * sin(p.y) * sin(p.z);
}

/* the vertex shader just passes stuff to the fragment shader after doing the
 * appropriate transformations of the vertex information
 */
void main() {
    // pass the texture coordinate to the fragment
    v_uv = uv;

    vec3 n = normalize(normal);

    // 多頻率 noise（均勻分布）
    float n1 = noise(position * (3.0 + fuzz * 12.0) + time);
    float n2 = noise(position * (6.0 + fuzz * 18.0) - time * 0.5);

    float combined = abs(n1 * n2);

    float threshold = 0.75 - fuzz * 0.7;
    float spikes = smoothstep(threshold, 1.0, combined);

    float f = pow(fuzz * 2.0, 2.0);

    float pulse = 0.85 + 0.25 * sin(time * 2.0);

    float displacement = spikes * (0.05 + f * 1.5) * pulse;

    vec3 displacedPosition = position + n * displacement;

    vec4 pos = modelViewMatrix * vec4(displacedPosition, 1.0);

    v_position = pos.xyz;
    v_normal = normalMatrix * n;

    gl_Position = projectionMatrix * pos;
}