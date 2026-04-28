/* a simple procedural texture */
/* the student should change this to implement a checkerboard */

/* passed interpolated variables to from the vertex */
varying vec2 v_uv;

/* colors for the checkerboard */
uniform vec3 light;
uniform vec3 dark;

/* number of checks over the UV range */
uniform float checks;

void main()
{
    float x = v_uv.x * checks;
    float y = v_uv.y * checks;

    float fx = fract(x);
    float fy = fract(y);

    float blur = 0.05;

    float sx = smoothstep(0.5 - blur, 0.5 + blur, fx);
    float sy = smoothstep(0.5 - blur, 0.5 + blur, fy);

    float checker = abs(sx - sy);

    gl_FragColor = vec4(mix(light, dark, checker), 1.0);
}

