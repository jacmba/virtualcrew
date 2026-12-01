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
        this.setConnected(false);
        this.probe();
    }

    disconnectedCallback() {
        if (this.m_timer) {
            clearTimeout(this.m_timer);
            this.m_timer = null;
        }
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
