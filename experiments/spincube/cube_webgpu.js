// This code was written using Gemini
// Using global glMatrix library for math
import { mat4, vec3 } from 'gl-matrix';

const canvas = document.getElementById('webgpuCanvas');
canvas.width = canvas.clientWidth;
canvas.height = canvas.clientHeight;
const errorDiv = document.getElementById('webgpu-error');

async function init() {
    if (!navigator.gpu) {
        errorDiv.style.display = 'block'; return;
    }
    const adapter = await navigator.gpu.requestAdapter();
    const device = await adapter.requestDevice();
    const context = canvas.getContext('webgpu');

    const presentationFormat = navigator.gpu.getPreferredCanvasFormat();
    context.configure({
        device,
        format: presentationFormat,
        alphaMode: 'premultiplied',
    });

    // Defines the depth buffer texture
    const depthTexture = device.createTexture({
        size: [canvas.width, canvas.height],
        format: 'depth24plus',
        usage: GPUTextureUsage.RENDER_ATTACHMENT,
    });

    // --- Shaders (WGSL) ---
    // Note structs and explicit bindings
    const shaderModule = device.createShaderModule({
        code: `
            struct Uniforms {
                modelViewProjectionMatrix : mat4x4<f32>,
                normalMatrix : mat4x4<f32>,
            };
            @binding(0) @group(0) var<uniform> uniforms : Uniforms;

            struct VertexOutput {
                @builtin(position) Position : vec4<f32>,
                @location(0) vNormal : vec3<f32>,
            };

            @vertex
            fn vs_main(@location(0) position : vec4<f32>, @location(1) normal : vec3<f32>) -> VertexOutput {
                var output : VertexOutput;
                output.Position = uniforms.modelViewProjectionMatrix * position;
                // Transform normal to view space
                output.vNormal = (uniforms.normalMatrix * vec4<f32>(normal, 0.0)).xyz;
                return output;
            }

            @fragment
            fn fs_main(@location(0) vNormal : vec3<f32>) -> @location(0) vec4<f32> {
                let normal = normalize(vNormal);
                // Hardcoded directional light
                let lightDir = normalize(vec3<f32>(0.85, 0.8, 0.75));
                let light = max(dot(normal, lightDir), 0.0);
                let ambient = 0.3;
                let lighting = ambient + light;
                let baseColor = vec3<f32>(0.0, 1.0, 0.0);
                return vec4<f32>(baseColor * lighting, 1.0);
            }
        `
    });

    // --- Geometry Data (Same as WebGL - 24 unique vertices) ---
    // Interleaved position (3 floats) and normal (3 floats)
    const vertexData = new Float32Array([
        // Front face
        -1.0, -1.0,  1.0,   0.0,  0.0,  1.0,
         1.0, -1.0,  1.0,   0.0,  0.0,  1.0,
         1.0,  1.0,  1.0,   0.0,  0.0,  1.0,
        -1.0,  1.0,  1.0,   0.0,  0.0,  1.0,
        // Back face
        -1.0, -1.0, -1.0,   0.0,  0.0, -1.0,
        -1.0,  1.0, -1.0,   0.0,  0.0, -1.0,
         1.0,  1.0, -1.0,   0.0,  0.0, -1.0,
         1.0, -1.0, -1.0,   0.0,  0.0, -1.0,
        // Top face
        -1.0,  1.0, -1.0,   0.0,  1.0,  0.0,
        -1.0,  1.0,  1.0,   0.0,  1.0,  0.0,
         1.0,  1.0,  1.0,   0.0,  1.0,  0.0,
         1.0,  1.0, -1.0,   0.0,  1.0,  0.0,
        // Bottom face
        -1.0, -1.0, -1.0,   0.0, -1.0,  0.0,
         1.0, -1.0, -1.0,   0.0, -1.0,  0.0,
         1.0, -1.0,  1.0,   0.0, -1.0,  0.0,
        -1.0, -1.0,  1.0,   0.0, -1.0,  0.0,
        // Right face
         1.0, -1.0, -1.0,   1.0,  0.0,  0.0,
         1.0,  1.0, -1.0,   1.0,  0.0,  0.0,
         1.0,  1.0,  1.0,   1.0,  0.0,  0.0,
         1.0, -1.0,  1.0,   1.0,  0.0,  0.0,
        // Left face
        -1.0, -1.0, -1.0,  -1.0,  0.0,  0.0,
        -1.0, -1.0,  1.0,  -1.0,  0.0,  0.0,
        -1.0,  1.0,  1.0,  -1.0,  0.0,  0.0,
        -1.0,  1.0, -1.0,  -1.0,  0.0,  0.0,
    ]);

    const indexData = new Uint16Array([
        0,  1,  2,      0,  2,  3,    // front
        4,  5,  6,      4,  6,  7,    // back
        8,  9,  10,     8,  10, 11,   // top
        12, 13, 14,     12, 14, 15,   // bottom
        16, 17, 18,     16, 18, 19,   // right
        20, 21, 22,     20, 22, 23,   // left
    ]);

    const vertexBuffer = device.createBuffer({
        size: vertexData.byteLength,
        usage: GPUBufferUsage.VERTEX,
        mappedAtCreation: true,
    });
    new Float32Array(vertexBuffer.getMappedRange()).set(vertexData);
    vertexBuffer.unmap();

    const indexBuffer = device.createBuffer({
        size: indexData.byteLength,
        usage: GPUBufferUsage.INDEX,
        mappedAtCreation: true,
    });
    new Uint16Array(indexBuffer.getMappedRange()).set(indexData);
    indexBuffer.unmap();

    // --- Uniform Buffer Setup ---
    // Size of 2 4x4 float matrices
    const uniformBufferSize = 4 * 16 * 2; 
    const uniformBuffer = device.createBuffer({
        size: uniformBufferSize,
        usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
    });

    const uniformBindGroupLayout = device.createBindGroupLayout({
        entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX, buffer: {} }],
    });

    const uniformBindGroup = device.createBindGroup({
        layout: uniformBindGroupLayout,
        entries: [{ binding: 0, resource: { buffer: uniformBuffer } }],
    });

    // --- The Pipeline State Object (PSO) ---
    const pipelineLayout = device.createPipelineLayout({
        bindGroupLayouts: [uniformBindGroupLayout],
    });

    const pipeline = device.createRenderPipeline({
        layout: pipelineLayout,
        vertex: {
            module: shaderModule,
            entryPoint: 'vs_main',
            buffers: [{
                arrayStride: 24, // 6 floats * 4 bytes
                attributes: [
                    { shaderLocation: 0, offset: 0, format: 'float32x3' }, // position
                    { shaderLocation: 1, offset: 12, format: 'float32x3' }, // normal
                ],
            }],
        },
        fragment: {
            module: shaderModule,
            entryPoint: 'fs_main',
            targets: [{ format: presentationFormat }],
        },
        primitive: {
            topology: 'triangle-list',
            cullMode: 'back',
        },
        depthStencil: {
            depthWriteEnabled: true,
            depthCompare: 'less',
            format: 'depth24plus',
        },
    });

    // --- Render Loop ---
    const mvpMatrixValue = mat4.create();
    const normalMatrixValue = mat4.create();
    const modelViewMatrix = mat4.create();
    const projectionMatrix = mat4.create();

    function frame(now) {
        // Math
        const aspect = canvas.width / canvas.height;
        mat4.perspective(projectionMatrix, (45 * Math.PI) / 180, aspect, 0.1, 100.0);
        mat4.identity(modelViewMatrix);
        mat4.translate(modelViewMatrix, modelViewMatrix, [0.0, 0.0, -5.0]);

        const cubeRotation = now * 0.0006;
        mat4.rotate(modelViewMatrix, modelViewMatrix, cubeRotation * 0.7, [0, 1, 0]);
        mat4.rotate(modelViewMatrix, modelViewMatrix, cubeRotation, [1, 0, 0]);
        mat4.multiply(mvpMatrixValue, projectionMatrix, modelViewMatrix);

        mat4.invert(normalMatrixValue, modelViewMatrix);
        mat4.transpose(normalMatrixValue, normalMatrixValue);

        // Upload uniforms
        device.queue.writeBuffer(uniformBuffer, 0, mvpMatrixValue);
        device.queue.writeBuffer(uniformBuffer, 64, normalMatrixValue);

        // Encode commands
        const commandEncoder = device.createCommandEncoder();
        const textureView = context.getCurrentTexture().createView();

        const renderPassDescriptor = {
            colorAttachments: [{
                view: textureView,
                clearValue: { r: 0.0, g: 0.0, b: 0.0, a: 1.0 },
                loadOp: 'clear', storeOp: 'store',
            }],
            depthStencilAttachment: {
                view: depthTexture.createView(),
                depthClearValue: 1.0,
                depthLoadOp: 'clear', depthStoreOp: 'store',
            },
        };

        const passEncoder = commandEncoder.beginRenderPass(renderPassDescriptor);
        passEncoder.setPipeline(pipeline);
        passEncoder.setBindGroup(0, uniformBindGroup);
        passEncoder.setVertexBuffer(0, vertexBuffer);
        passEncoder.setIndexBuffer(indexBuffer, 'uint16');
        passEncoder.drawIndexed(36);
        passEncoder.end();

        device.queue.submit([commandEncoder.finish()]);
        requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame); // Kick off the loop
}
init();
