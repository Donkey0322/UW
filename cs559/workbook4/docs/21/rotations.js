import * as T from "three";

export function init() {
    const container = document.getElementById("rotations-demo");
    if (!container) return;

    // Create 3 columns
    container.style.display = "flex";
    container.style.width = "650px";
    container.style.justifyContent = "space-between";

    // Setup axes configuration
    const axes = [
        { name: "X", color: 0xff0000, axis: new T.Vector3(1, 0, 0) },
        { name: "Y", color: 0x00ff00, axis: new T.Vector3(0, 1, 0) },
        { name: "Z", color: 0x0000ff, axis: new T.Vector3(0, 0, 1) }
    ];

    const scenes = [];

    axes.forEach(item => {
        const col = document.createElement("div");
        col.style.display = "flex";
        col.style.flexDirection = "column";
        col.style.gap = "10px";
        container.appendChild(col);

        // --- Perspective View ---
        const sub1 = document.createElement("div");
        sub1.style.width = "200px";
        sub1.style.height = "200px";
        sub1.style.border = "1px solid black";
        sub1.style.position = "relative";
        
        const label1 = document.createElement("div");
        label1.innerText = `Rotate ${item.name} (3D)`;
        label1.style.position = "absolute";
        label1.style.top = "5px";
        label1.style.left = "5px";
        label1.style.fontFamily = "sans-serif";
        label1.style.fontWeight = "bold";
        sub1.appendChild(label1);

        col.appendChild(sub1);

        const renderer1 = new T.WebGLRenderer({ antialias: true, alpha: true });
        renderer1.setSize(200, 200);
        sub1.appendChild(renderer1.domElement);

        const scene = new T.Scene();
        const camera1 = new T.PerspectiveCamera(50, 1, 0.1, 100);
        camera1.position.set(3, 3, 5);
        camera1.lookAt(0, 0, 0);

        const ambientLight = new T.AmbientLight(0xffffff, 0.6);
        scene.add(ambientLight);
        const dirLight = new T.DirectionalLight(0xffffff, 0.8);
        dirLight.position.set(5, 10, 7);
        scene.add(dirLight);

        // Add coordinate axes helper
        const axesHelper = new T.AxesHelper(2);
        axesHelper.material.depthTest = false;
        scene.add(axesHelper);

        const geometry = new T.BoxGeometry(1.5, 1.5, 1.5);
        const materials = [
            new T.MeshStandardMaterial({color: 0xffaa00}),
            new T.MeshStandardMaterial({color: 0x00aaff}),
            new T.MeshStandardMaterial({color: 0xaaff00}),
            new T.MeshStandardMaterial({color: 0xff00aa}),
            new T.MeshStandardMaterial({color: 0xaa00ff}),
            new T.MeshStandardMaterial({color: 0x00ffaa})
        ];
        const cube = new T.Mesh(geometry, materials);
        scene.add(cube);

        // --- Orthographic View ---
        const sub2 = document.createElement("div");
        sub2.style.width = "200px";
        sub2.style.height = "200px";
        sub2.style.border = "1px solid black";
        sub2.style.position = "relative";
        
        const label2 = document.createElement("div");
        label2.innerText = `Rotate ${item.name} (Head on)`;
        label2.style.position = "absolute";
        label2.style.top = "5px";
        label2.style.left = "5px";
        label2.style.fontFamily = "sans-serif";
        label2.style.fontWeight = "bold";
        sub2.appendChild(label2);

        col.appendChild(sub2);

        const renderer2 = new T.WebGLRenderer({ antialias: true, alpha: true });
        renderer2.setSize(200, 200);
        sub2.appendChild(renderer2.domElement);

        const size = 1.8; // Ortho camera bounds
        const camera2 = new T.OrthographicCamera(-size, size, size, -size, 0.1, 100);
        camera2.position.set(0, 0, 5);
        camera2.lookAt(0, 0, 0);

        scenes.push({
            scene,
            camera1,
            renderer1,
            camera2,
            renderer2,
            cube,
            axis: item.axis
        });
    });

    function animate() {
        requestAnimationFrame(animate);

        scenes.forEach(s => {
            s.cube.rotateOnWorldAxis(s.axis, 0.02);
            s.renderer1.render(s.scene, s.camera1);
            s.renderer2.render(s.scene, s.camera2);
        });
    }

    animate();
}

init();