/* Procedural texture + lighting */

varying vec2 v_uv;
varying vec3 v_normal;

// world-space light direction
const vec3 lightDirWorld = vec3(0.0, 1.0, 0.0);

float rand(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void main()
{
    // procedural brick texture
    vec2 uv = v_uv;

    float rows = 8.0;
    float cols = 5.0;

    vec2 grid = vec2(uv.x * cols, uv.y * rows);
    float row = floor(grid.y);

    // stagger every other row
    grid.x += mod(row, 2.0) * 0.5;

    vec2 cell = fract(grid);
    vec2 brickId = floor(grid);

    float mortar = 0.06;

    float verticalMortar =
        step(cell.x, mortar) + step(1.0 - mortar, cell.x);

    float horizontalMortar =
        step(cell.y, mortar) + step(1.0 - mortar, cell.y);

    float isMortar = clamp(verticalMortar + horizontalMortar, 0.0, 1.0);

    float variation = rand(brickId);

    vec3 brickColor = mix(
        vec3(0.45, 0.08, 0.03),
        vec3(0.80, 0.22, 0.08),
        variation
    );

    float stripe = 0.08 * sin(cell.y * 30.0 + variation * 6.28);
    brickColor += vec3(stripe);

    vec3 mortarColor = vec3(0.72, 0.65, 0.55);

    vec3 textureColor = mix(brickColor, mortarColor, isMortar);

    vec3 lightDir = normalize((viewMatrix * vec4(lightDirWorld, 0.0)).xyz);
    vec3 normal = normalize(v_normal);

    float diffuse = max(dot(normal, lightDir), 0.0);

    float ambient = 0.08;

    vec3 finalColor = textureColor * (ambient + diffuse * 1.4);
    finalColor += vec3(0.08) * pow(diffuse, 8.0);

    gl_FragColor = vec4(clamp(finalColor, 0.0, 1.0), 1.0);
}