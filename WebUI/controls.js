import {
    getSliderState,
    getToggleState
} from "./index.js";

const clamp = (v, min, max) =>
    Math.max(min, Math.min(max, v));

function connectKnob(name) {
    const state = getSliderState(name);
    const knob = document.getElementById(name + "-knob");
    const display = document.getElementById(name + "-value");

    let drag = null;

    function ready() {
        return state.properties.parameterIndex >= 0;
    }

    function render() {
        const db = state.getScaledValue();
        const normal = clamp((db + 60) / 72, 0, 1);

        knob.style.setProperty(
            "--angle", (-135 + normal * 270) + "deg"
        );

        display.textContent =
            (db > 0 ? "+" : "") + db.toFixed(1) + " dB";

        knob.setAttribute("aria-valuenow", db.toFixed(1));
    }

    function setDb(db) {
        if (!ready()) return;

        db = clamp(db, -60, 12);
        state.setNormalisedValue((db + 60) / 72);
        render();
    }

    function discreteChange(db) {
        if (!ready()) return;

        state.sliderDragStarted();
        setDb(db);
        state.sliderDragEnded();
    }

    state.valueChangedEvent.addListener(render);
    state.propertiesChangedEvent.addListener(render);

    knob.addEventListener("pointerdown", e => {
        if (!ready() || e.button !== 0 || drag) return;

        e.preventDefault();

        drag = {
            pointerId: e.pointerId,
            lastY: e.clientY,
            value: state.getScaledValue()
        };

        knob.setPointerCapture(e.pointerId);
        state.sliderDragStarted();
    });

    knob.addEventListener("pointermove", e => {
        if (!drag || drag.pointerId !== e.pointerId) return;

        const delta = drag.lastY - e.clientY;
        drag.lastY = e.clientY;

        drag.value = clamp(
            drag.value + delta * (e.shiftKey ? 0.025 : 0.2),
            -60, 12
        );

        setDb(drag.value);
    });

    function endDrag() {
        if (!drag) return;
        drag = null;
        state.sliderDragEnded();
    }

    knob.addEventListener("pointerup", endDrag);
    knob.addEventListener("pointercancel", endDrag);
    knob.addEventListener("lostpointercapture", endDrag);

    window.addEventListener("blur", endDrag);

    knob.addEventListener("dblclick", () => {
        endDrag();
        discreteChange(0);
    });

    knob.addEventListener("wheel", e => {
        e.preventDefault();

        if (e.deltaY === 0 || drag) return;

        const step = e.shiftKey ? 0.1 : 0.5;

        discreteChange(
            state.getScaledValue() -
            Math.sign(e.deltaY) * step
        );
    }, { passive: false });

    knob.addEventListener("keydown", e => {
        if (drag) return;

        if (e.key === "ArrowUp" || e.key === "ArrowDown") {
            e.preventDefault();

            const step = e.shiftKey ? 0.1 : 0.5;

            discreteChange(
                state.getScaledValue() +
                (e.key === "ArrowUp" ? step : -step)
            );
        }

        if (e.key === "Home") {
            e.preventDefault();
            discreteChange(0);
        }
    });

    render();
}

connectKnob("input");
connectKnob("output");

const bypass = getToggleState("bypass");
const bypassButton = document.getElementById("bypass");

function renderBypass() {
    const off = bypass.getValue();

    bypassButton.textContent = off ? "BYPASSED" : "ACTIVE";
    bypassButton.classList.toggle("off", off);
    bypassButton.setAttribute("aria-pressed", String(off));
}

bypass.valueChangedEvent.addListener(renderBypass);

bypassButton.addEventListener("click", () => {
    bypass.setValue(!bypass.getValue());
    renderBypass();
});

renderBypass();

let left = -60;
let right = -60;
let lastMeterUpdate = 0;

function meterDb(peak) {
    return clamp(
        20 * Math.log10(Math.max(0.000001, peak)),
        -60, 0
    );
}

window.__JUCE__.backend.addEventListener(
    "meterData",
    data => {
        lastMeterUpdate = performance.now();

        left = Math.max(meterDb(data.left), left - 2);
        right = Math.max(meterDb(data.right), right - 2);

        document.getElementById("left-meter").style.transform =
            `scaleY(${(left + 60) / 60})`;

        document.getElementById("right-meter").style.transform =
            `scaleY(${(right + 60) / 60})`;
    }
);

