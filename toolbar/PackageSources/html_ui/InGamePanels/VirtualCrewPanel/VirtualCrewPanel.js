// Toolbar panel of Virtual Crew: a button that asks the external app to show its window, and an iframe with the web
// panel served by the app on localhost. The app is probed with an XMLHttpRequest; while it does not answer, a message
// is shown and the probe is retried every few seconds.
var IngamePanelVirtualCrewLoaded = false;
document.addEventListener('beforeunload', function () {
    IngamePanelVirtualCrewLoaded = false;
}, false);

class IngamePanelVirtualCrew extends HTMLElement {
    constructor() {
        super();
        this.m_defaultPort = 47820;
        this.m_retryMs = 3000;
        this.m_timer = null;
        this.m_frameLoaded = false;
        this.m_minimized = false;
        this.m_iconSize = 48;
        this.m_iconX = 0;
        this.m_iconY = 0;
        this.m_dragThreshold = 4;
        this.m_drag = null;
        this.m_inputFocused = false;
        this.m_focusId = "VCREW_" + Math.random().toString(36).substr(2, 9) + Date.now();
        this.m_messageHandler = null;
        this.m_docMove = null;
        this.m_docUp = null;
    }

    connectedCallback() {
        var self = this;
        this.m_frame = document.querySelector("#VcFrame");
        this.m_message = document.querySelector("#VcMessage");
        this.m_button = document.querySelector("#VcShowButton");

        if (this.m_button) {
            this.m_button.addEventListener("OnValidate", function () {
                self.showApp();
            });
        }
        this.m_window = document.querySelector("#VirtualCrewPanel");
        this.m_icon = document.querySelector("#VcIcon");
        this.m_minButton = document.querySelector("#VcMinButton");

        if (this.m_minButton) {
            this.m_minButton.addEventListener("click", function () {
                self.minimize();
            });
        }
        this.initIcon();
        this.m_messageHandler = function (event) { self.onMessage(event); };
        window.addEventListener("message", this.m_messageHandler, false);

        this.setConnected(false);
        this.probe();
    }

    disconnectedCallback() {
        this.setInputFocus(false);
        if (this.m_messageHandler) {
            window.removeEventListener("message", this.m_messageHandler, false);
            this.m_messageHandler = null;
        }
        this.endDrag();
        if (this.m_timer) {
            clearTimeout(this.m_timer);
            this.m_timer = null;
        }
    }

    // Messages from the web page in the iframe: { source: "virtualcrew", type: "minimize" } and
    // { source: "virtualcrew", type: "inputFocus", focused: true|false }
    onMessage(event) {
        var data = event ? event.data : null;
        if (!data || typeof data !== "object" || data.source !== "virtualcrew") {
            return;
        }
        if (data.type === "minimize") {
            this.minimize();
        } else if (data.type === "inputFocus") {
            this.setInputFocus(data.focused === true);
        }
    }

    // While an input of the iframe has focus, keystrokes must not reach the sim bindings
    setInputFocus(focused) {
        if (focused === this.m_inputFocused) {
            return;
        }
        this.m_inputFocused = focused;
        try {
            if (focused) {
                Coherent.trigger("FOCUS_INPUT_FIELD", this.m_focusId, "", "", "", false);
            } else {
                Coherent.trigger("UNFOCUS_INPUT_FIELD", this.m_focusId);
            }
        } catch (e) {
            // Coherent is not available outside the sim
        }
    }

    readStored(key) {
        try {
            return GetStoredData(key);
        } catch (e) {
            return null;
        }
    }

    writeStored(key, value) {
        try {
            SetStoredData(key, String(value));
        } catch (e) {
            // storage not available
        }
    }

    setIconPosition(x, y) {
        var maxX = Math.max(0, (window.innerWidth || 0) - this.m_iconSize);
        var maxY = Math.max(0, (window.innerHeight || 0) - this.m_iconSize);
        this.m_iconX = Math.min(Math.max(0, x), maxX);
        this.m_iconY = Math.min(Math.max(0, y), maxY);
        if (this.m_icon) {
            this.m_icon.style.left = this.m_iconX + "px";
            this.m_icon.style.top = this.m_iconY + "px";
        }
    }

    // Restores the stored icon position (default: right side, 30% from the top) and the stored minimized state
    initIcon() {
        var self = this;
        var x = parseFloat(this.readStored("VCREW_ICON_X"));
        var y = parseFloat(this.readStored("VCREW_ICON_Y"));
        if (isNaN(x) || isNaN(y)) {
            x = (window.innerWidth || 0) - this.m_iconSize - 16;
            y = (window.innerHeight || 0) * 0.3;
        }
        this.setIconPosition(x, y);

        if (this.m_icon && !this.m_icon.m_vcBound) {
            this.m_icon.m_vcBound = true;
            this.m_icon.addEventListener("mousedown", function (e) { self.onIconDown(e); }, false);
        }
        this.m_docMove = function (e) { self.onIconMove(e); };
        this.m_docUp = function (e) { self.onIconUp(e); };

        this.applyMinimized(this.readStored("VCREW_MINIMIZED") === "1");
    }

    onIconDown(e) {
        this.endDrag();
        this.m_drag = { startX: e.clientX, startY: e.clientY, offX: e.clientX - this.m_iconX, offY: e.clientY - this.m_iconY, moved: false };
        document.addEventListener("mousemove", this.m_docMove, true);
        document.addEventListener("mouseup", this.m_docUp, true);
        e.preventDefault();
    }

    onIconMove(e) {
        var d = this.m_drag;
        if (!d) {
            return;
        }
        if (!d.moved && Math.abs(e.clientX - d.startX) <= this.m_dragThreshold && Math.abs(e.clientY - d.startY) <= this.m_dragThreshold) {
            return;
        }
        d.moved = true;
        this.setIconPosition(e.clientX - d.offX, e.clientY - d.offY);
        e.preventDefault();
    }

    onIconUp(e) {
        var d = this.m_drag;
        this.endDrag();
        if (!d) {
            return;
        }
        if (d.moved) {
            this.writeStored("VCREW_ICON_X", Math.round(this.m_iconX));
            this.writeStored("VCREW_ICON_Y", Math.round(this.m_iconY));
        } else {
            this.restore();
        }
    }

    endDrag() {
        this.m_drag = null;
        if (this.m_docMove) {
            document.removeEventListener("mousemove", this.m_docMove, true);
        }
        if (this.m_docUp) {
            document.removeEventListener("mouseup", this.m_docUp, true);
        }
    }

    // Hides the window (the iframe stays loaded) and shows the floating icon
    applyMinimized(minimized) {
        this.m_minimized = minimized;
        if (this.m_window) {
            this.m_window.style.visibility = minimized ? "hidden" : "";
        }
        if (this.m_icon) {
            this.m_icon.classList.toggle("vc-hidden", !minimized);
        }
        if (minimized) {
            this.setInputFocus(false);
            // The viewport may have changed since the position was stored
            this.setIconPosition(this.m_iconX, this.m_iconY);
        }
    }

    minimize() {
        this.applyMinimized(true);
        this.writeStored("VCREW_MINIMIZED", "1");
    }

    restore() {
        this.applyMinimized(false);
        this.writeStored("VCREW_MINIMIZED", "0");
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

    // Asks the app to show its window: custom client event VirtualCrew.SHOW
    showApp() {
        try {
            SimVar.SetSimVarValue("K:VirtualCrew.SHOW", "number", 1);
        } catch (e) {
            console.log("VirtualCrew: cannot send K:VirtualCrew.SHOW " + e);
        }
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
