// put some code here
export {};

const span = document.getElementById("ex3-span");
const redButton = document.getElementById("red-button") as HTMLButtonElement;
const greenButton = document.getElementById("green-button") as HTMLButtonElement;
const yellowButton = document.getElementById("yellow-button") as HTMLButtonElement;

let value = 0;
let lastTime = 0;
let lastColor = "#ffffff";
let nextColor = "#ffffff";

redButton!.onclick = () => {
    const color = redButton!.innerText;
    span!.innerText = `some text that will become ${color}`;
    nextColor = redButton!.value;
    value = 0;
    lastTime = performance.now();
    requestAnimationFrame(animate);
};

greenButton!.onclick = () => {
    const color = greenButton!.innerText;
    span!.innerText = `some text that will become ${color}`;
    nextColor = greenButton!.value;
    value = 0;
    lastTime = performance.now();
    requestAnimationFrame(animate);
};

yellowButton!.onclick = () => {
    const color = yellowButton!.innerText;
    span!.innerText = `some text that will become ${color}`;
    nextColor = yellowButton!.value;
    value = 0;
    lastTime = performance.now();
    requestAnimationFrame(animate);
};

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
        return;
    }

    const delta = (time - lastTime) / 2000;
    lastTime = time;

    value += delta;

    const lastColorRGB = hexToRgb(lastColor);
    const nextColorRGB = hexToRgb(nextColor);

    const backgroundR = value * nextColorRGB.r + (1 - value) * lastColorRGB.r;
    const backgroundG = value * nextColorRGB.g + (1 - value) * lastColorRGB.g;
    const backgroundB = value * nextColorRGB.b + (1 - value) * lastColorRGB.b;

    const textR = value * nextColorRGB.r + (1 - value) * 0;
    const textG = value * nextColorRGB.g + (1 - value) * 0;
    const textB = value * nextColorRGB.b + (1 - value) * 0;

    span!.style.color = `rgb(${textR}, ${textG}, ${textB})`;
    span!.style.backgroundColor = `rgb(${backgroundR}, ${backgroundG}, ${backgroundB})`;

    requestAnimationFrame(animate);
}
// 2026 Workbook
