let running = false;

const slider = document.getElementById("slider");
const start = document.getElementById("start");
const stop = document.getElementById("stop");

start.onclick = () => {
    running = true;
};
stop.onclick = () => {
    running = false;
};
let lasttime;

function advanceSlider(timestamp) {
    let newValue;
    if (lasttime === undefined) {
        newValue = 0;
    } else {
        const delta = running ? timestamp - lasttime : 0;
        const change = (delta / 1000.0) * 100.0;
        newValue = (Number(slider.value) + change) % 100;
    }
    if (running) {
        slider.value = newValue.toString();
    }
    lasttime = timestamp;
    window.requestAnimationFrame(advanceSlider);
}
window.requestAnimationFrame(advanceSlider);
