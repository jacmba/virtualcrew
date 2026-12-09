// Load sheet window of Virtual Crew (toolbar panel PANEL_VIRTUAL_CREW_LOADSHEET).
//
// The dispatcher brings a FINAL load sheet: the Virtual Crew application takes a snapshot of the simulator (weights,
// payload stations, CG ...) and keeps it, with the signature of the captain, as the single source of truth. This window
// only shows it: it asks the application (XMLHttpRequest to http://localhost:<port>/api/loadsheet, the same port as the
// Virtual Crew panel, L:VCREW_WEB_PORT or 47820) and, to sign, POSTs /api/loadsheet/sign {"name": "..."}.
//
// - Not signed: the captain types his name (Enter or the Sign button): the name is written in the handwriting font with a
//   hand drawn signature stroke (generated from the name, always the same for the same name), and the window closes 5
//   seconds later (Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", "PANEL_VIRTUAL_CREW_LOADSHEET", false)).
// - Signed (the crew copy, opened later from the EFB or the toolbar): the same sheet, read only, with the signature.
// The window is opened by the EFB app or the Virtual Crew panel when the application writes L:VCREW_LOADSHEET_REQ.
//
// Outside the simulator (a normal browser) add ?mock=unsigned|signing|signed|missing to the URL to see the page with sample
// data and no application: signing is simulated and the window does not close.

var IngamePanelVirtualCrewLoadSheetLoaded = false;
document.addEventListener('beforeunload', function () {
    IngamePanelVirtualCrewLoadSheetLoaded = false;
}, false);

var VcLoadSheet = (function () {
    var MAX_NAME = 40;

    function esc(text) {
        return String(text).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
    }

    // --- Stable pseudo random numbers (the same text always gives the same ink) --------------------------------------
    function hash(text) {
        var h = 2166136261;
        for (var i = 0; i < text.length; i++) {
            h ^= text.charCodeAt(i);
            h = (h * 16777619) >>> 0;
        }
        return h >>> 0;
    }

    function random(seed) {
        var s = seed >>> 0;
        return function () {
            s = (s + 0x6D2B79F5) >>> 0;
            var t = s;
            t = Math.imul(t ^ (t >>> 15), t | 1);
            t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
            return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
        };
    }

    // --- Formatting ----------------------------------------------------------------------------------------------------
    var NONE = '----';

    function isNumber(v) { return typeof v === 'number' && isFinite(v); }

    function weight(v) { return isNumber(v) ? String(Math.round(v)) : null; }

    function pad2(n) { return (n < 10 ? '0' : '') + n; }

    function dateText(sheet) {
        if (!isNumber(sheet.year) || !isNumber(sheet.month) || !isNumber(sheet.day)) { return null; }
        var months = ['JAN', 'FEB', 'MAR', 'APR', 'MAY', 'JUN', 'JUL', 'AUG', 'SEP', 'OCT', 'NOV', 'DEC'];
        return pad2(sheet.day) + months[sheet.month - 1] + pad2(sheet.year % 100);
    }

    function timeText(sheet) {
        if (!isNumber(sheet.zuluMinutes)) { return null; }
        return pad2(Math.floor(sheet.zuluMinutes / 60)) + pad2(sheet.zuluMinutes % 60) + 'Z';
    }

    function flightText(sheet) {
        var airline = sheet.airline || '';
        var number = sheet.flightNumber || '';
        var text = (airline + number).replace(/\s+/g, '');
        return text === '' ? null : text;
    }

    // --- Handwriting ---------------------------------------------------------------------------------------------------
    // A value written by hand: a little rotation, offset and size different for every value (stable: from its key)
    function hand(text, key) {
        if (text === null || text === undefined || text === '') {
            return '<span class="ls-none">' + NONE + '</span>';
        }
        var rnd = random(hash(key + '|' + text));
        var rot = (rnd() - 0.5) * 4.4;
        var dy = (rnd() - 0.5) * 3.0;
        var dx = (rnd() - 0.5) * 3.0;
        var size = 17 + rnd() * 2.2;
        return '<span class="hw" style="font-size:' + size.toFixed(1) + 'px;-webkit-transform:translate(' + dx.toFixed(1) + 'px,' +
            dy.toFixed(1) + 'px) rotate(' + rot.toFixed(1) + 'deg);transform:translate(' + dx.toFixed(1) + 'px,' +
            dy.toFixed(1) + 'px) rotate(' + rot.toFixed(1) + 'deg)">' + esc(text) + '</span>';
    }

    // The signature: a pen stroke generated from the name, an irregular line of loops and peaks that ends with a flourish
    function signaturePath(name) {
        var rnd = random(hash(name.toLowerCase()));
        var letters = name.replace(/[^A-Za-z]/g, '');
        if (letters.length === 0) { letters = 'x'; }
        var n = Math.max(5, Math.min(11, letters.length));
        var width = 222;
        var body = width - 62;
        var x = 6;
        var y = 40 + (rnd() - 0.5) * 6;
        var parts = ['M' + x.toFixed(1) + ' ' + y.toFixed(1)];
        // a first big stroke up, the capital letter
        var cap = 26 + rnd() * 14;
        parts.push('C' + (x + 2).toFixed(1) + ' ' + (y - cap).toFixed(1) + ' ' + (x + 16).toFixed(1) + ' ' + (y - cap * 1.1).toFixed(1) +
            ' ' + (x + 14).toFixed(1) + ' ' + (y - 6).toFixed(1));
        x += 14;
        y -= 6;
        for (var i = 0; i < n; i++) {
            var c = letters.charCodeAt(i % letters.length);
            var step = body / n * (0.75 + rnd() * 0.5);
            var peak = 6 + (c % 9) * 2.2 + rnd() * 7;
            var drop = (rnd() - 0.45) * 12;
            var nx = x + step;
            var ny = Math.max(22, Math.min(50, 38 + drop));
            if (rnd() > 0.62) {
                // a loop: up and back over itself
                parts.push('C' + (x + step * 0.2).toFixed(1) + ' ' + (y - peak * 1.6).toFixed(1) + ' ' +
                    (x + step * 0.75).toFixed(1) + ' ' + (y - peak * 1.4).toFixed(1) + ' ' + (x + step * 0.55).toFixed(1) + ' ' + (y + 2).toFixed(1));
                parts.push('S' + (nx - step * 0.1).toFixed(1) + ' ' + (ny + peak * 0.4).toFixed(1) + ' ' + nx.toFixed(1) + ' ' + ny.toFixed(1));
            } else {
                parts.push('C' + (x + step * 0.3).toFixed(1) + ' ' + (y - peak).toFixed(1) + ' ' +
                    (x + step * 0.6).toFixed(1) + ' ' + (ny + peak * 0.6).toFixed(1) + ' ' + nx.toFixed(1) + ' ' + ny.toFixed(1));
            }
            x = nx;
            y = ny;
        }
        // the flourish: a long stroke out to the right and a line back under the name
        var tailY = 44 + rnd() * 8;
        parts.push('C' + (x + 14).toFixed(1) + ' ' + (y - 8).toFixed(1) + ' ' + (width - 8).toFixed(1) + ' ' + (tailY - 14).toFixed(1) +
            ' ' + (width - 4).toFixed(1) + ' ' + (tailY - 4).toFixed(1));
        parts.push('C' + (width - 60).toFixed(1) + ' ' + (tailY + 10).toFixed(1) + ' ' + (width * 0.45).toFixed(1) + ' ' + (tailY + 8).toFixed(1) +
            ' ' + (width * 0.16).toFixed(1) + ' ' + (tailY + 3).toFixed(1));
        return parts.join(' ');
    }

    // --- The sheet -----------------------------------------------------------------------------------------------------
    function row(cells) {
        // cells: [label, value, label2, value2] as html; the classes are fixed by the column
        var html = '<tr>';
        for (var i = 0; i < cells.length; i++) {
            var cls = ['ls-label', 'ls-val', 'ls-label', 'ls-val'][i];
            html += '<td class="' + cls + '">' + cells[i] + '</td>';
        }
        return html + '</tr>';
    }

    function table(rows, widths) {
        var cols = '';
        for (var i = 0; i < widths.length; i++) { cols += '<col style="width:' + widths[i] + '"/>'; }
        return '<table class="ls-table"><colgroup>' + cols + '</colgroup>' + rows.join('') + '</table>';
    }

    function zoneRows(zones, kind) {
        var rows = [];
        for (var i = 0; i < zones.length; i += 2) {
            var a = zones[i];
            var b = zones[i + 1];
            var value = function (z) { return kind === 'pax' ? String(z.pax) : String(Math.round(z.weight)); };
            rows.push(row([esc(a.name), hand(value(a), 'z' + kind + i),
                b ? esc(b.name) : '', b ? hand(value(b), 'z' + kind + (i + 1)) : '']));
        }
        return rows;
    }

    function sheetHtml(state) {
        var s = state.sheet || {};
        var html = '';
        html += '<div class="ls-title">LOADSHEET&nbsp;&nbsp;FINAL</div>';
        html += '<div class="ls-sub">VIRTUAL CREW DISPATCH</div>';
        html += '<hr class="ls-rule"/>';
        html += table([
            row(['DATE', hand(dateText(s), 'date'), 'TIME', hand(timeText(s), 'time')]),
            row(['FLIGHT', hand(flightText(s), 'flight'), 'A/C REG', hand(s.registration, 'reg')]),
            row(['TYPE', hand(s.aircraftType, 'type'), 'VERSION', hand(null, 'version')]),
            row(['CREW', hand('2', 'crew') + '<span class="ls-none">/' + NONE + '</span>', '', ''])
        ], ['19%', '31%', '22%', '28%']);
        html += '<hr class="ls-rule"/>';

        var maxZfw = weight(s.maxZfw), maxTow = weight(s.maxTow), maxLaw = weight(s.maxLaw);
        var underload = isNumber(s.underload) ? s.underload : null;
        var over = underload !== null && underload < 0;
        html += table([
            row(['DOW', hand(weight(s.dow), 'dow'), 'DOI', hand(null, 'doi')]),
            row(['PAX (ADULTS)', hand(isNumber(s.pax) ? String(s.pax) : null, 'pax'),
                '', isNumber(s.paxWeight) ? '<span class="ls-small">&times;84 = ' + Math.round(s.paxWeight) + '</span>' : '']),
            row(['BAGS + CARGO', hand(weight(s.cargo), 'cargo'), '', '']),
            row(['TOTAL TRAFFIC LOAD', hand(weight(s.trafficLoad), 'ttl'), '', '']),
            row(['ZFW', hand(weight(s.zfw), 'zfw'), 'MAX', hand(maxZfw, 'maxzfw')]),
            row(['TAKE OFF FUEL', hand(weight(s.fuel), 'fuel'), '', '']),
            row(['TOW', hand(weight(s.tow), 'tow'), 'MAX', hand(maxTow, 'maxtow')]),
            row(['TRIP FUEL', hand(weight(s.tripFuel), 'trip'), '', '']),
            row(['LAW', hand(weight(s.law), 'law'), 'MAX', hand(maxLaw, 'maxlaw')]),
            row([over ? 'OVERLOAD' : 'UNDERLOAD', hand(underload === null ? null : String(Math.abs(Math.round(underload))), 'under'),
                'LIMIT', hand(s.limitingWeight || null, 'limit')])
        ], ['34%', '17%', '17%', '32%']);
        html += '<hr class="ls-rule"/>';

        html += table([
            row(['MACZFW', hand(null, 'maczfw'), '', '']),
            row(['MACTOW', hand(isNumber(s.macTow) ? s.macTow.toFixed(1) : null, 'mactow'), '', '<span class="ls-small">PERCENT MAC</span>']),
            row(['STAB TRIM', hand(isNumber(s.stabTrim) ? s.stabTrim.toFixed(2) : null, 'trim'), '', '<span class="ls-small">UNITS, APPROX.</span>'])
        ], ['34%', '17%', '4%', '45%']);
        html += '<hr class="ls-rule"/>';

        var paxZones = s.paxZones || [];
        var cargoZones = s.cargoZones || [];
        if (paxZones.length > 0 || cargoZones.length > 0) {
            if (paxZones.length > 0) {
                html += '<div class="ls-head">PAX BY ZONE</div>';
                html += table(zoneRows(paxZones, 'pax'), ['28%', '22%', '28%', '22%']);
            }
            if (cargoZones.length > 0) {
                html += '<div class="ls-head">HOLDS (KG)</div>';
                html += table(zoneRows(cargoZones, 'cargo'), ['28%', '22%', '28%', '22%']);
            }
        } else {
            html += '<div class="ls-head">DISTRIBUTION</div><div class="ls-none">' + NONE + '</div>';
        }
        html += '<hr class="ls-rule"/>';
        html += table([
            row(['LMC', hand('NIL', 'lmc'), '', '']),
            row(['PREPARED BY', hand('Dispatch', 'prep'), '', ''])
        ], ['28%', '26%', '20%', '26%']);
        html += '<hr class="ls-rule"/>';

        html += '<div class="ls-head">CAPTAIN</div>';
        html += '<div class="ls-sign" id="LsSign"></div>';
        html += '<div class="ls-notice">ALL WEIGHTS IN KG. TOW = WEIGHT ON BOARD NOW, TAXI FUEL NOT DEDUCTED. ' +
            'MACTOW IS THE CG OF THE SIMULATOR. STAB TRIM IS AN APPROXIMATION FROM THE CG, NOT A PERFORMANCE FIGURE. ' +
            NONE + ' = THE SIMULATOR DOES NOT GIVE IT.</div>';
        return html;
    }

    function signedHtml(name) {
        var path = signaturePath(name);
        return '<div class="ls-signed"><svg class="ls-sig" viewBox="0 0 230 66" xmlns="http://www.w3.org/2000/svg"><path d="' + path +
            '"/></svg><div class="ls-signname">' + hand(name, 'signname') + '</div></div>';
    }

    return { sheetHtml: sheetHtml, signedHtml: signedHtml, signaturePath: signaturePath, esc: esc, MAX_NAME: MAX_NAME };
})();

// Sample data of the page outside the simulator (?mock=...): a loaded 737-8, or one with what the simulator did not give
function vcMockState(kind) {
    var sheet = {
        registration: 'EC-LAE', airline: 'LAE', flightNumber: '1234', aircraftType: 'B737-8',
        year: 2026, month: 12, day: 9, zuluMinutes: 10 * 60 + 45,
        dow: 42065, pax: 137, paxWeight: 11508, cargo: 2980, trafficLoad: 14488,
        zfw: 56553, maxZfw: 65952, fuel: 12400, tow: 68953, maxTow: 82191,
        tripFuel: null, law: null, maxLaw: 69308, underload: 9399, limitingWeight: 'ZFW',
        macTow: 23.4, macZfw: null, stabTrim: 4.5,
        paxZones: [{ name: 'Economy fwd', weight: 4620, pax: 55 }, { name: 'Economy aft', weight: 6888, pax: 82 }],
        cargoZones: [{ name: 'Cargo fwd', weight: 1480, pax: 0 }, { name: 'Cargo aft', weight: 1500, pax: 0 }]
    };
    if (kind === 'missing') {
        sheet = { aircraftType: 'B737-8', maxZfw: 65952, maxTow: 82191, maxLaw: 69308, paxZones: [], cargoZones: [] };
    }
    var signed = kind === 'signed';
    return { available: true, signed: signed, captain: signed ? 'J. Mba Cantero' : '', sheet: sheet };
}

class IngamePanelVirtualCrewLoadSheet extends HTMLElement {
    constructor() {
        super();
        this.m_panelId = "PANEL_VIRTUAL_CREW_LOADSHEET";
        this.m_defaultPort = 47820;
        this.m_pollMs = 1500;
        this.m_closeMs = 5000;
        this.m_timer = null;
        this.m_closeTimer = null;
        this.m_state = null;
        this.m_renderedKey = "";
        this.m_signing = false;
        this.m_signedHere = false;
        this.m_focusId = "VCREW_LS_" + Math.random().toString(36).substr(2, 9) + Date.now();
        this.m_inputFocused = false;
        var match = /[?&]mock=([a-z]+)/.exec(window.location.search || "");
        this.m_mock = match ? match[1] : "";
    }

    connectedCallback() {
        // in a normal browser the element is connected before its children are parsed
        var self = this;
        if (document.readyState === "loading") {
            document.addEventListener("DOMContentLoaded", function () { self.init(); }, false);
        } else {
            this.init();
        }
    }

    init() {
        if (this.m_mock) {
            document.documentElement.className += " ls-mock";
        }
        this.m_paper = document.querySelector("#LsPaper");
        this.m_message = document.querySelector("#LsMessage");
        this.m_status = document.querySelector("#LsStatus");
        var self = this;
        var close = document.querySelector("#LsClose");
        if (close) {
            close.addEventListener("click", function () { self.closePanel(); }, false);
        }
        if (this.m_mock) {
            this.onState(vcMockState(this.m_mock));
            if (this.m_mock === "signing") {
                var input = document.querySelector("#LsName");
                if (input) { input.value = "J. Mba Cantero"; }
            }
            return;
        }
        this.poll();
    }

    disconnectedCallback() {
        if (this.m_timer) { clearTimeout(this.m_timer); this.m_timer = null; }
        if (this.m_closeTimer) { clearTimeout(this.m_closeTimer); this.m_closeTimer = null; }
        this.setInputFocus(false);
    }

    // --- Talking to the application ------------------------------------------------------------------------------------
    getBase() {
        var port = 0;
        try {
            port = SimVar.GetSimVarValue("L:VCREW_WEB_PORT", "number");
        } catch (e) {
            port = 0;
        }
        return "http://localhost:" + (port > 0 ? Math.floor(port) : this.m_defaultPort) + "/";
    }

    request(method, path, body, done) {
        var xhr = new XMLHttpRequest();
        xhr.timeout = 2500;
        xhr.onload = function () {
            var data = null;
            if (xhr.status === 200) {
                try { data = JSON.parse(xhr.responseText); } catch (e) { data = null; }
            }
            done(data, xhr.status);
        };
        xhr.onerror = function () { done(null, 0); };
        xhr.ontimeout = function () { done(null, 0); };
        try {
            xhr.open(method, this.getBase() + path, true);
            if (body !== null) { xhr.setRequestHeader("Content-Type", "application/json"); }
            xhr.send(body !== null ? body : (method === "POST" ? "" : null));
        } catch (e) {
            done(null, 0);
        }
    }

    poll() {
        var self = this;
        this.request("GET", "api/loadsheet", null, function (data) {
            self.onState(data);
            self.m_timer = setTimeout(function () { self.poll(); }, self.m_pollMs);
        });
    }

    // --- Showing the state ---------------------------------------------------------------------------------------------
    onState(state) {
        this.m_message.classList.toggle("ls-hidden", state !== null);
        if (state === null) {
            this.setStatus("The Virtual Crew application does not answer");
            return;
        }
        this.m_state = state;
        if (!state.available) {
            this.m_paper.innerHTML = '<div class="ls-title">LOADSHEET</div><hr class="ls-rule"/><div class="ls-none">NO LOAD SHEET YET.<br/>THE DISPATCHER BRINGS IT BEFORE THE DEPARTURE.</div>';
            this.m_renderedKey = "";
            this.setStatus("");
            return;
        }
        var key = JSON.stringify(state.sheet) + "|" + (state.signed ? state.captain : "");
        if (key !== this.m_renderedKey) {
            this.m_renderedKey = key;
            this.m_paper.innerHTML = VcLoadSheet.sheetHtml(state);
            this.renderSignature(state);
        }
    }

    renderSignature(state) {
        var box = document.querySelector("#LsSign");
        if (!box) { return; }
        if (state.signed) {
            box.innerHTML = VcLoadSheet.signedHtml(state.captain);
            this.setInputFocus(false);
            this.setStatus(this.m_signedHere ? "Signed. This window closes in a few seconds." : "Signed by the captain (crew copy).");
            return;
        }
        var self = this;
        box.innerHTML = '<div class="ls-signbox"><input id="LsName" class="ls-name" type="text" maxlength="' + VcLoadSheet.MAX_NAME +
            '" placeholder="Captain\'s name" autocomplete="off" spellcheck="false"/><span id="LsSignButton" class="ls-btn">Sign</span></div>';
        var input = document.querySelector("#LsName");
        var button = document.querySelector("#LsSignButton");
        input.addEventListener("focus", function () { self.setInputFocus(true); }, false);
        input.addEventListener("blur", function () { self.setInputFocus(false); }, false);
        // the keys typed in the field must not reach the simulator's key bindings
        var stop = function (e) { e.stopPropagation(); };
        input.addEventListener("keyup", stop, false);
        input.addEventListener("keypress", stop, false);
        input.addEventListener("keydown", function (e) {
            e.stopPropagation();
            if (e.keyCode === 13) { self.sign(); }
        }, false);
        button.addEventListener("click", function () { self.sign(); }, false);
        this.setStatus("Review the load sheet, then write your name to sign.");
    }

    setStatus(text) {
        if (this.m_status) { this.m_status.textContent = text; }
    }

    // --- Signing -------------------------------------------------------------------------------------------------------
    sign() {
        if (this.m_signing || !this.m_state || this.m_state.signed) { return; }
        var input = document.querySelector("#LsName");
        var name = input ? input.value.replace(/\s+/g, " ").replace(/^ | $/g, "") : "";
        if (name === "") {
            this.setStatus("Write your name first.");
            return;
        }
        if (name.length > VcLoadSheet.MAX_NAME) { name = name.substr(0, VcLoadSheet.MAX_NAME); }
        var self = this;
        if (this.m_mock) {
            this.m_signedHere = true;
            this.onState({ available: true, signed: true, captain: name, sheet: this.m_state.sheet });
            return;
        }
        this.m_signing = true;
        this.setStatus("Signing...");
        this.request("POST", "api/loadsheet/sign", JSON.stringify({ name: name }), function (data, status) {
            self.m_signing = false;
            if (data === null) {
                self.setStatus(status === 0
                    ? "The Virtual Crew application does not answer: try again."
                    : "Could not sign (HTTP " + status + "): try again.");
                return;
            }
            self.m_signedHere = true;
            // show the signature at once, the next poll brings the record of the application
            self.onState({ available: true, signed: true, captain: name, sheet: self.m_state.sheet });
            self.scheduleClose();
        });
    }

    // The window closes a few seconds after the signature, as the dispatcher is thanked
    scheduleClose() {
        var self = this;
        if (this.m_closeTimer) { clearTimeout(this.m_closeTimer); }
        this.m_closeTimer = setTimeout(function () { self.closePanel(); }, this.m_closeMs);
    }

    closePanel() {
        this.setInputFocus(false);
        try {
            Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", this.m_panelId, false);
        } catch (e) {
            console.log("VirtualCrew: cannot close the load sheet " + e);
        }
    }

    // While the name field has focus the keystrokes must not reach the sim bindings
    setInputFocus(focused) {
        if (focused === this.m_inputFocused) { return; }
        this.m_inputFocused = focused;
        try {
            if (focused) {
                Coherent.trigger("FOCUS_INPUT_FIELD", this.m_focusId, "", "", "", false);
            } else {
                Coherent.trigger("UNFOCUS_INPUT_FIELD", this.m_focusId);
            }
        } catch (e) {
            // Coherent is not available outside the simulator
        }
    }
}

window.customElements.define("ingamepanel-virtualcrew-loadsheet", IngamePanelVirtualCrewLoadSheet);
if (typeof checkAutoload === "function") {
    checkAutoload();
}
