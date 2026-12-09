// Toolbar panel of Virtual Crew: an iframe with the web panel served by the app on localhost. The app is probed with an
// XMLHttpRequest; while it does not answer, a message is shown and the probe is retried every few seconds.
//
// The page in the iframe talks to this panel with window.parent.postMessage:
//   { source: "virtualcrew", type: "minimize" }                    closes the panel (reopened from the toolbar)
//   { source: "virtualcrew", type: "inputFocus", focused: bool, numeric: bool }   keys typed in a field do not reach the sim bindings
// The same state also arrives through the app (the page POSTs /api/input-focus, the app writes L:VCREW_INPUT_FOCUS:
// 0 none, 1 text, 2 numeric), polled every 100 ms, because the cross-origin postMessage may not reach this panel.
//   { source: "virtualcrew", type: "openLoadSheet" }               opens the load sheet window (PANEL_VIRTUAL_CREW_LOADSHEET)
// The load sheet window is opened when the app changes L:VCREW_LOADSHEET_REQ (the dispatcher brought the sheet, or the
// "Load sheet" button of the page was pressed): this panel polls the variable and, if loaded, triggers
// Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", "PANEL_VIRTUAL_CREW_LOADSHEET", true). The EFB app does the same.
// The window of an in-game panel is managed by the simulator (position, size): it cannot be resized or moved from here.
var IngamePanelVirtualCrewLoaded = false;
document.addEventListener('beforeunload', function () {
    IngamePanelVirtualCrewLoaded = false;
}, false);

class IngamePanelVirtualCrew extends HTMLElement {
    constructor() {
        super();
        this.m_panelId = "PANEL_VIRTUAL_CREW";
        this.m_defaultPort = 47820;
        this.m_retryMs = 3000;
        this.m_timer = null;
        this.m_frameLoaded = false;
        this.m_inputFocused = false;
        this.m_inputNumeric = false;
        this.m_focusId = "VCREW_" + Math.random().toString(36).substr(2, 9) + Date.now();
        this.m_messageHandler = null;
        this.m_focusPoll = null;
        this.m_lastLvar = 0;
        this.m_loadSheetPanelId = "PANEL_VIRTUAL_CREW_LOADSHEET";
        this.m_lastLoadSheetRequest = 0;
    }

    connectedCallback() {
        var self = this;
        this.m_frame = document.querySelector("#VcFrame");
        this.m_message = document.querySelector("#VcMessage");
        this.m_messageHandler = function (event) { self.onMessage(event); };
        window.addEventListener("message", this.m_messageHandler, false);
        this.setConnected(false);
        this.probe();
        this.m_lastLvar = 0;
        this.m_lastLoadSheetRequest = 0;
        this.m_focusPoll = setInterval(function () { self.pollInputFocus(); self.pollLoadSheetRequest(); }, 100);
    }

    // L:VCREW_LOADSHEET_REQ is a counter written by the app at every request (0 when none for a minute): a value that
    // differs from the last one seen and is not 0 opens the load sheet window
    pollLoadSheetRequest() {
        var value = 0;
        try {
            value = Math.round(SimVar.GetSimVarValue("L:VCREW_LOADSHEET_REQ", "number")) || 0;
        } catch (e) {
            return;
        }
        if (value === this.m_lastLoadSheetRequest) {
            return;
        }
        this.m_lastLoadSheetRequest = value;
        if (value !== 0) {
            console.log("VirtualCrew: load sheet requested via lvar " + value);
            this.openLoadSheet();
        }
    }

    openLoadSheet() {
        try {
            Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", this.m_loadSheetPanelId, true);
        } catch (e) {
            console.log("VirtualCrew: cannot open the load sheet " + e);
        }
    }

    // Input focus from the app (L:VCREW_INPUT_FOCUS); only changes of the variable are applied, so the postMessage path still works
    pollInputFocus() {
        var value = 0;
        try {
            value = Math.round(SimVar.GetSimVarValue("L:VCREW_INPUT_FOCUS", "number")) || 0;
        } catch (e) {
            return;
        }
        if (value === this.m_lastLvar) {
            return;
        }
        this.m_lastLvar = value;
        console.log("VirtualCrew: input focus via lvar " + value);
        this.setInputFocus(value > 0, value === 2);
    }

    disconnectedCallback() {
        if (this.m_focusPoll) {
            clearInterval(this.m_focusPoll);
            this.m_focusPoll = null;
        }
        this.setInputFocus(false);
        if (this.m_messageHandler) {
            window.removeEventListener("message", this.m_messageHandler, false);
            this.m_messageHandler = null;
        }
        if (this.m_timer) {
            clearTimeout(this.m_timer);
            this.m_timer = null;
        }
    }

    onMessage(event) {
        var data = event ? event.data : null;
        if (!data || typeof data !== "object" || data.source !== "virtualcrew") {
            return;
        }
        if (data.type === "minimize") {
            this.closePanel();
        } else if (data.type === "openLoadSheet") {
            console.log("VirtualCrew: load sheet requested via message");
            this.openLoadSheet();
        } else if (data.type === "inputFocus") {
            console.log("VirtualCrew: input focus via message " + data.focused + " numeric " + data.numeric);
            this.setInputFocus(data.focused === true, data.numeric === true);
        }
    }

    // Closes the panel as its toolbar button does (the iframe page asked for it)
    closePanel() {
        this.setInputFocus(false);
        try {
            Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", this.m_panelId, false);
        } catch (e) {
            console.log("VirtualCrew: cannot close the panel " + e);
        }
    }

    // While an input of the iframe has focus, keystrokes must not reach the sim bindings
    setInputFocus(focused, numeric) {
        numeric = focused && numeric === true;
        if (focused === this.m_inputFocused && numeric === this.m_inputNumeric) {
            return;
        }
        try {
            if (this.m_inputFocused) {
                // unfocus first so that a change of the numeric flag (field to field) is applied
                Coherent.trigger("UNFOCUS_INPUT_FIELD", this.m_focusId);
            }
            if (focused) {
                Coherent.trigger("FOCUS_INPUT_FIELD", this.m_focusId, "", "", "", numeric);
            }
        } catch (e) {
            // Coherent is not available outside the sim
        }
        this.m_inputFocused = focused;
        this.m_inputNumeric = numeric;
    }

    // Port of the web panel: L:VCREW_WEB_PORT published by the app when non-zero, default 47820
    getPort() {
        var port = 0;
        try {
            port = SimVar.GetSimVarValue("L:VCREW_WEB_PORT", "number");
        } catch (e) {
            port = 0;
        }
        return port > 0 ? Math.floor(port) : this.m_defaultPort;
    }

    probe() {
        var self = this;
        var base = "http://localhost:" + this.getPort() + "/";
        var xhr = new XMLHttpRequest();
        xhr.timeout = 2000;
        xhr.onload = function () {
            self.onProbe(xhr.status === 200, base);
        };
        xhr.onerror = function () { self.onProbe(false, base); };
        xhr.ontimeout = function () { self.onProbe(false, base); };
        try {
            xhr.open("GET", base + "api/status", true);
            xhr.send();
        } catch (e) {
            this.onProbe(false, base);
        }
    }

    onProbe(ok, base) {
        var self = this;
        if (ok) {
            if (!this.m_frameLoaded) {
                this.m_frame.src = base;
                this.m_frameLoaded = true;
            }
        } else if (this.m_frameLoaded) {
            this.m_frame.src = "";
            this.m_frameLoaded = false;
        }
        this.setConnected(ok);
        // Keep probing: the app can be started or closed at any time
        this.m_timer = setTimeout(function () { self.probe(); }, ok ? this.m_retryMs * 2 : this.m_retryMs);
    }

    setConnected(connected) {
        if (this.m_message) {
            this.m_message.classList.toggle("vc-hidden", connected);
        }
        if (this.m_frame) {
            this.m_frame.classList.toggle("vc-hidden", !connected);
        }
    }
}

window.customElements.define("ingamepanel-virtualcrew", IngamePanelVirtualCrew);
checkAutoload();
