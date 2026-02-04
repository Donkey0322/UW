const slider1 = document.getElementById('slider1');
const slider2 = document.getElementById('slider2');
const slider3 = document.getElementById('slider3');
const value1 = document.getElementById('value1');
const value2 = document.getElementById('value2');
const value3 = document.getElementById('value3');

function updateSlider3() {
    const val1 = Number(slider1.value);
    const val2 = Number(slider2.value);
    const diff = val2 - val1;

    slider3.value = diff;
    value1.textContent = val1;
    value2.textContent = val2;
    value3.textContent = diff;
}

function onSlider3() {
    const val1 = Number(slider1.value);
    const val2 = Number(slider2.value);
    const val3 = Number(slider3.value);

    let newVal2 = val3 + val1;
    const min2 = Number(slider2.min);
    const max2 = Number(slider2.max);
    
    if (newVal2 < min2 || newVal2 > max2) {
        let newVal1 = val2 - val3;
        const min1 = Number(slider1.min);
        const max1 = Number(slider1.max);
        newVal1 = Math.max(min1, Math.min(max1, newVal1));
        
        slider1.value = newVal1;
        value1.textContent = newVal1;
        value2.textContent = val2;
    } else {
        slider2.value = newVal2;
        value1.textContent = val1;
        value2.textContent = newVal2;
    }
    value3.textContent = val3;
}

slider1.oninput = updateSlider3;
slider2.oninput = updateSlider3;
slider3.oninput = onSlider3;

updateSlider3();