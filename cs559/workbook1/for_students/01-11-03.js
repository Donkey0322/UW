const slider = document.getElementById("slider");

slider.oninput = () => {
    console.log(slider.value);
};

let direction = 1;
let lasttime;

function advanceSlider(timestamp) {
    let newValue;
    if (lasttime === undefined) {
        newValue = 0;
    } else {
        const delta = timestamp - lasttime;
        const change = (delta / 1000.0) * 100.0;
        newValue = Number(slider.value) + change * direction;
    }
    if (newValue >= 100) {
        direction = -1;
    } else if (newValue <= 0) {
        direction = 1;
    }
    slider.value = newValue.toString();
    lasttime = timestamp;
    window.requestAnimationFrame(advanceSlider);
}
window.requestAnimationFrame(advanceSlider);
