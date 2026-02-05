// put some code here
export {};

const span = document.getElementById("ex3-span");

const colors = [
    { text: "Green", value: "#00ff00" },
    { text: "Yellow", value: "#ffff00" },
    { text: "Red", value: "#ff0000" },
    { text: "Blue", value: "#0000ff" },
    { text: "Purple", value: "#800080" },
    { text: "Orange", value: "#ffa500" },
    { text: "Pink", value: "#ffc0cb" },
];
const colorQueue: string[] = [];
let pointer = 0;
const colorBox = document.getElementById("color-box");
colors.forEach((color) => {
    const box = document.createElement("button");
    box.value = color.value;
    box.innerText = color.text;
    box.onclick = () => {
        colorQueue.push(color.value);
    };
    colorBox!.appendChild(box);
});

let value = 0;
let lastTime = performance.now();
let lastColor = "#000000";
let nextColor = "#ffffff";

function hexToRgb(hex: string) {
    return {
        r: parseInt(hex.slice(1, 3), 16),
        g: parseInt(hex.slice(3, 5), 16),
        b: parseInt(hex.slice(5, 7), 16),
    };
}

function animate(time: number) {
    if (value >= 1) {
        lastColor = nextColor;
        if (nextColor === "#ffffff") {
            if (colorQueue.length > pointer) {
                nextColor = colorQueue[pointer];
                pointer++;
            } else {
                nextColor = colors[Math.floor(Math.random() * colors.length)].value;
            }
            value = 0;
            lastTime = time;
        } else if (time - lastTime > 1000) {
            nextColor = "#ffffff";
            value = 0;
            lastTime = time;
        }
    } else {
        const delta = (time - lastTime) / 500;
        lastTime = time;

        value += delta;

        const lastColorRGB = hexToRgb(lastColor);
        const nextColorRGB = hexToRgb(nextColor);

        const textR = value * nextColorRGB.r + (1 - value) * lastColorRGB.r;
        const textG = value * nextColorRGB.g + (1 - value) * lastColorRGB.g;
        const textB = value * nextColorRGB.b + (1 - value) * lastColorRGB.b;

        span!.style.color = `rgb(${textR}, ${textG}, ${textB})`;
    }
    requestAnimationFrame(animate);
}
requestAnimationFrame(animate);
// 2026 Workbook
