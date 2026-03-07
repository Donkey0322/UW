// This code was written using Gemini
// Using global glMatrix library for math
import { mat4, vec3, vec4 } from 'gl-matrix';

const canvas = document.getElementById('canvas2d');
canvas.width = canvas.clientWidth;
canvas.height = canvas.clientHeight;
const ctx = canvas.getContext('2d');

const width = canvas.width;
const height = canvas.height;

// Define the 8 vertices of a cube
const vertices = [
    [-1, -1, -1], [1, -1, -1], [1, 1, -1], [-1, 1, -1], // Back
    [-1, -1, 1], [1, -1, 1], [1, 1, 1], [-1, 1, 1]      // Front
];

// Define faces by indices into the vertex array
const faces = [
    [0, 1, 2, 3], // Back
    [4, 7, 6, 5], // Front
    [0, 4, 5, 1], // Bottom
    [1, 5, 6, 2], // Right
    [2, 6, 7, 3], // Top
    [3, 7, 4, 0]  // Left
];

// Helper: Manual Project 3D point to 2D screen space
function project(v, mvpMatrix) {
    const point = vec4.fromValues(v[0], v[1], v[2], 1);
    vec4.transformMat4(point, point, mvpMatrix);
    // Perspective divide
    const x = point[0] / point[3];
    const y = point[1] / point[3];
    // Map from Clip space (-1 to 1) to Screen space
    return [
        (x * 0.5 + 0.5) * width,
        (-y * 0.5 + 0.5) * height
    ];
}

function render(now) {
    ctx.fillStyle = 'black';
    ctx.fillRect(0, 0, width, height);

    // Calculate Matrices
    const fieldOfView = 45 * Math.PI / 180;
    const aspect = width / height;
    const projectionMatrix = mat4.create();
    mat4.perspective(projectionMatrix, fieldOfView, aspect, 0.1, 100.0);

    const cubeRotation = now * 0.0006;
    const modelViewMatrix = mat4.create();
    mat4.translate(modelViewMatrix, modelViewMatrix, [0.0, 0.0, -5.0]);
    mat4.rotate(modelViewMatrix, modelViewMatrix, cubeRotation * .7, [0, 1, 0]);
    mat4.rotate(modelViewMatrix, modelViewMatrix, cubeRotation, [1, 0, 0]);

    const mvpMatrix = mat4.create();
    mat4.multiply(mvpMatrix, projectionMatrix, modelViewMatrix);

    // Calculate transformed vertices
    const transformedVertices = vertices.map(v => {
        const p = vec4.fromValues(v[0], v[1], v[2], 1);
        vec4.transformMat4(p, p, modelViewMatrix); // View space for depth sorting
        return p;
    });

    // 1. Calculate face depths and normals for sorting and shading
    const facesToDraw = faces.map(faceIndices => {
        // Get vertices for this face in view space
        const v0 = transformedVertices[faceIndices[0]];
        const v1 = transformedVertices[faceIndices[1]];
        const v2 = transformedVertices[faceIndices[2]];
        
        // Calculate avg depth (Z value) in view space
        const avgZ = (v0[2] + v1[2] + v2[2] + transformedVertices[faceIndices[3]][2]) / 4.0;

        // Calculate Face Normal for flat shading
        const edge1 = vec3.create(); vec3.subtract(edge1, v1, v0);
        const edge2 = vec3.create(); vec3.subtract(edge2, v2, v0);
        // note: need to flip normal for consistency with other demos
        const normal = vec3.create(); vec3.cross(normal, edge2, edge1);
        vec3.normalize(normal, normal);

        // Simple Lighting calc
        const lightDir = vec3.fromValues(0.85, 0.8, 0.75);
        vec3.normalize(lightDir, lightDir);
        const lightIntensity = Math.max(0, vec3.dot(normal, lightDir));
        // Base green color adjusted by lighting + ambient
        const gVal = Math.floor((lightIntensity * 200) + 55); 
        const color = `rgb(0, ${gVal}, 0)`;

        return { indices: faceIndices, z: avgZ, color: color };
    });

    // 2. PAINTER'S ALGORITHM: Sort faces back-to-front
    facesToDraw.sort((a, b) => a.z - b.z);

    // 3. Draw sorted faces
    facesToDraw.forEach(face => {
        ctx.beginPath();
        face.indices.forEach((idx, i) => {
            // Project final 3D vert to 2D screen coord
            const proj = project(vertices[idx], mvpMatrix);
            if (i === 0) ctx.moveTo(proj[0], proj[1]);
            else ctx.lineTo(proj[0], proj[1]);
        });
        ctx.closePath();
        ctx.fillStyle = face.color;
        ctx.fill();
        ctx.strokeStyle = face.color;
        ctx.stroke(); // Reduce gaps between faces
    });

    requestAnimationFrame(render);
}
requestAnimationFrame(render); // Kick off the loop
