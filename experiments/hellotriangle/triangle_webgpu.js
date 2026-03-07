// This code was written using Gemini
const canvas = document.getElementById('webgpuCanvas');
canvas.width = canvas.clientWidth;
canvas.height = canvas.clientHeight;

async function init() {
    if (!navigator.gpu) {
        document.getElementById('webgpu-error').style.display = 'block';
        return;
    }
    const adapter = await navigator.gpu.requestAdapter();
    const device = await adapter.requestDevice();
    const context = canvas.getContext('webgpu');
    
    const format = navigator.gpu.getPreferredCanvasFormat();
    context.configure({ device, format });

    // --- Shaders (WGSL) ---
    const shaderModule = device.createShaderModule({
        code: `
            @vertex
            fn vs_main(@location(0) pos: vec2<f32>) -> @builtin(position) vec4<f32> {
                return vec4<f32>(pos, 0.0, 1.0);
            }

            @fragment
            fn fs_main() -> @location(0) vec4<f32> {
                return vec4<f32>(1.0, 1.0, 0.0, 1.0); // Solid Yellow
            }
        `
    });

    // --- Data ---
    const vertices = new Float32Array([
         0.0,  0.5,
        -0.5, -0.5,
         0.5, -0.5
    ]);

    const vertexBuffer = device.createBuffer({
        size: vertices.byteLength,
        usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST,
    });
    device.queue.writeBuffer(vertexBuffer, 0, vertices);

    // --- Pipeline State Object (PSO) ---
    // Explicitly defines the entire state of the GPU for this draw call
    const pipeline = device.createRenderPipeline({
        layout: 'auto',
        vertex: {
            module: shaderModule,
            entryPoint: 'vs_main',
            buffers: [{
                arrayStride: 8, // 2 floats * 4 bytes
                attributes: [{ shaderLocation: 0, offset: 0, format: 'float32x2' }]
            }]
        },
        fragment: {
            module: shaderModule,
            entryPoint: 'fs_main',
            targets: [{ format: format }]
        },
        primitive: { topology: 'triangle-list' }
    });

    // --- Render Command ---
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({
        colorAttachments: [{
            view: context.getCurrentTexture().createView(),
            clearValue: { r: 0.0, g: 0.0, b: 0.0, a: 1.0 },
            loadOp: 'clear',
            storeOp: 'store'
        }]
    });

    pass.setPipeline(pipeline);
    pass.setVertexBuffer(0, vertexBuffer);
    pass.draw(3); // Draw 3 vertices
    pass.end();

    device.queue.submit([encoder.finish()]);
}
init();
