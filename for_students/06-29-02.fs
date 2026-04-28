/* Procedural shading example */
/* the student should make this more interesting */

/* pass interpolated variables to from the vertex */
varying vec2 v_uv;
varying vec3 v_normal;
varying vec3 v_position;

uniform float fuzz;
uniform float time;

const vec3 lightDirWorld = normalize(vec3(1.0, 1.0, 0.5));

float noise(vec3 p) {
    return sin(p.x * 4.0) * sin(p.y * 4.0) * sin(p.z * 4.0);
}

void main()
{
    vec3 normal = normalize(v_normal);

    vec3 lightDir = normalize((viewMatrix * vec4(lightDirWorld, 0.0)).xyz);
    float diffuse = max(dot(normal, lightDir), 0.0);

    float n = noise(v_position * 2.0);

    vec3 darkGreen = vec3(0.02, 0.18, 0.05);
    vec3 midGreen = vec3(0.1, 0.6, 0.2);
    vec3 brightGreen = vec3(0.4, 1.0, 0.3);

    float t = 0.5 + 0.5 * n;

    vec3 baseColor = mix(darkGreen, midGreen, t);

    // slight glow on spikes
    baseColor += brightGreen * pow(t, 3.0 + fuzz * 4.0) * (0.2 + fuzz * 0.5);

    float pulse = sin(fuzz * 10.0 + time * 6.0);
    baseColor *= (0.9 + 0.2 * pulse);

    float ambient = 0.12;

    vec3 color = baseColor * (ambient + diffuse * 1.3);

    gl_FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}