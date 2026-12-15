#include "WebPanelPage.h"

namespace vc::infra {

namespace {

// Each literal stays below the 16 KB limit of MSVC string literals. ES5 and old flexbox: Coherent GT is an old WebKit.
constexpr const char* kStyle = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Virtual Crew</title><link rel="icon" href="/favicon.png">
<style>
html,body{margin:0;padding:0;height:100%;background:#0b0f14;color:#d7e0ea;font-family:Arial,Helvetica,sans-serif;font-size:14px}
.view{display:-webkit-flex;display:flex;-webkit-flex-direction:column;flex-direction:column;height:100%;padding:8px;box-sizing:border-box}
.hidden{display:none !important}
.row{display:-webkit-flex;display:flex;-webkit-align-items:center;align-items:center}
.grow{-webkit-flex:1 1 auto;flex:1 1 auto;min-width:0}
#top{margin-bottom:6px}
#dot{width:10px;height:10px;border-radius:5px;background:#c0392b;margin-right:6px}
#dot.on{background:#2ecc71}
#dot.wait{background:#f1c40f}
#aircraft{font-size:12px;color:#8fa3b8;overflow:hidden;white-space:nowrap;text-overflow:ellipsis;text-align:right;margin-left:8px}
#min{position:relative;width:22px;height:22px;margin-left:8px;border:1px solid #2a3b4d;border-radius:4px;cursor:pointer;background:#1a232d;-webkit-flex:0 0 auto;flex:0 0 auto}
#min:after{content:"";position:absolute;left:6px;right:6px;top:10px;height:2px;background:#8fa3b8}
#min:active{background:#26323f}
#win{position:relative;width:22px;height:22px;margin-left:6px;border:1px solid #2a3b4d;border-radius:4px;cursor:pointer;background:#1a232d;-webkit-flex:0 0 auto;flex:0 0 auto}
#win:after{content:"";position:absolute;left:5px;right:5px;top:6px;bottom:5px;border:1px solid #8fa3b8;border-top-width:3px}
#win:active{background:#26323f}
#mic{width:24px;height:24px;margin-left:6px;-webkit-flex:0 0 auto;flex:0 0 auto}
#mic svg{display:block;width:24px;height:24px}
#phaserow{margin-bottom:6px}
#phase{font-size:12px;letter-spacing:1px;text-transform:uppercase;color:#4fc3f7}
.pbtn{position:relative;width:26px;height:20px;margin-left:4px;border:1px solid #e53935;border-radius:4px;background:#b71c1c;cursor:pointer;-webkit-flex:0 0 auto;flex:0 0 auto}
.pbtn:active{background:#7f0000}
.pbtn:after{content:"";position:absolute;top:4px;border-top:5px solid transparent;border-bottom:5px solid transparent}
#pprev:after{left:7px;border-right:8px solid #fff}
#pnext:after{left:10px;border-left:8px solid #fff}
.btn{display:block;width:100%;box-sizing:border-box;border:1px solid #2a3b4d;border-radius:4px;color:#fff;cursor:pointer;text-align:center;font-family:inherit}
#main.wide{-webkit-flex-direction:row;flex-direction:row}
#side{display:-webkit-flex;display:flex;-webkit-flex-direction:column;flex-direction:column;-webkit-flex:1 1 auto;flex:1 1 auto;min-width:0;min-height:0}
#buttons{display:-webkit-flex;display:flex;-webkit-flex:0 0 auto;flex:0 0 auto;-webkit-justify-content:center;justify-content:center;margin-top:6px}
#main.wide #buttons{-webkit-flex-direction:column;flex-direction:column;margin:0 8px 0 0}
#buttons .btn{display:-webkit-flex;display:flex;-webkit-flex-direction:column;flex-direction:column;-webkit-justify-content:center;justify-content:center;-webkit-flex:0 0 auto;flex:0 0 auto;overflow:hidden;padding:6px;width:120px;height:120px}
#primary{background:#1565c0;border-color:#42a5f5;margin-right:6px}
#main.wide #primary{margin:0 0 6px 0}
#primary:active{background:#0d47a1}
#primary .cap{font-size:11px;letter-spacing:2px;color:#bbdefb}
#primary .act{font-size:16px;font-weight:bold;margin-top:6px}
#primary .hint{font-size:12px;color:#bbdefb;margin-top:6px}
#secondary{background:#26323f;font-size:15px}
#secondary:active{background:#1b242e}
#brief{background:#2e7d32;border-color:#66bb6a;padding:10px 8px;margin-bottom:6px;font-size:15px;font-weight:bold}
#brief:active{background:#1b5e20}
#pre{display:none;background:#111922;border:1px solid #1f2d3b;border-radius:4px;margin-top:6px;padding:6px 8px}
#pre .time{font-family:Consolas,"Courier New",monospace;font-size:26px;font-weight:bold;color:#fff;-webkit-flex:1 1 auto;flex:1 1 auto;text-align:right}
#pre .lbl{font-size:11px;letter-spacing:1px;color:#8fa3b8}
#bar{height:4px;background:#1f2d3b;border-radius:2px;margin-top:4px;overflow:hidden}
#barfill{height:4px;width:0;background:#4fc3f7}
#accel{background:#1a232d;padding:6px 4px;margin-top:6px;font-size:13px}
#accel.on{background:#1565c0;border-color:#42a5f5}
#info{background:#111922;border:1px solid #1f2d3b;border-radius:4px;margin-top:6px;padding:6px 8px;min-height:34px}
#info .lbl{font-size:11px;color:#8fa3b8}
#item{font-size:16px;color:#ffd54f}
#item.disc{color:#ff7043}
#primary .hint.warn{color:#ff7043;font-weight:bold}
#log{background:#0d1319;border:1px solid #1f2d3b;border-radius:4px;margin-top:6px;padding:4px 6px;min-height:84px;-webkit-flex:1 1 auto;flex:1 1 auto;overflow:hidden;font-size:11px;color:#9fb2c5}
#log div{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#log .speech{color:#a5d6a7}
.foot{margin-top:6px}
.foot .btn{background:#1a232d;padding:6px 4px;font-size:12px;margin-right:6px}
.foot .btn:last-child{margin-right:0}
#btitle{font-size:16px;font-weight:bold;color:#a5d6a7;letter-spacing:1px;text-transform:uppercase}
#bfields{-webkit-flex:1 1 auto;flex:1 1 auto;overflow-y:auto;margin-top:8px;min-height:0}
.field{margin-bottom:8px}
.field label{display:block;font-size:11px;letter-spacing:1px;color:#8fa3b8;text-transform:uppercase;margin-bottom:2px}
.field input,.field select{display:block;width:100%;box-sizing:border-box;background:#111922;border:1px solid #2a3b4d;border-radius:4px;color:#fff;font-size:16px;padding:6px 8px;font-family:inherit}
.field input.txt{text-transform:uppercase}
.field input:focus,.field select:focus{border-color:#42a5f5;outline:none}
.dd{position:relative}
.ddcur{display:block;width:100%;box-sizing:border-box;background:#111922;border:1px solid #2a3b4d;border-radius:4px;color:#fff;font-size:16px;padding:6px 24px 6px 8px;min-height:34px;cursor:pointer;position:relative;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.ddcur:after{content:"";position:absolute;right:9px;top:14px;border:5px solid transparent;border-top-color:#8fa3b8}
.dd.open .ddcur{border-color:#42a5f5}
.ddlist{display:none;position:absolute;left:0;right:0;top:100%;margin-top:2px;z-index:50;max-height:180px;overflow-y:auto;background:#111922;border:1px solid #42a5f5;border-radius:4px}
.dd.open .ddlist{display:block}
.ddopt{padding:8px;font-size:16px;color:#fff;cursor:pointer;border-bottom:1px solid #1f2d3b}
.ddopt:last-child{border-bottom:none}
.ddopt.sel{background:#1e3a52}
.ddopt:active{background:#2a5a82}
#sheet{background:#1a232d;padding:10px 8px;margin-bottom:6px;font-size:15px;font-weight:bold}
#sheet.sign{background:#b26a00;border-color:#ffb74d}
#sheet:active{background:#26323f}
#bnote{color:#8fa3b8;font-size:13px;padding:8px 0}
#bperform{background:#2e7d32;border-color:#66bb6a;padding:12px 8px;font-size:16px;font-weight:bold;margin-top:6px}
#bperform:active{background:#1b5e20}
#bcancel{background:#26323f;padding:8px;font-size:14px;margin-top:6px}
</style></head>
)HTML";

constexpr const char* kBody = R"HTML(<body>
<div id="main" class="view">
<div id="buttons"><div id="primary" class="btn"><div class="cap" id="cap">PRIMARY</div><div class="act" id="act">--</div><div class="hint" id="hint"></div></div><div id="secondary" class="btn">SECONDARY</div></div>
<div id="side">
<div id="top" class="row"><div id="dot"></div><div id="conn">--</div><div id="aircraft" class="grow"></div><div id="mic" class="hidden"></div><div id="win" title="Show the Virtual Crew window"></div><div id="min" class="hidden" title="Minimize"></div></div>
<div id="phaserow" class="row"><div id="phase" class="grow">&nbsp;</div><div id="pprev" class="pbtn hidden" title="Previous phase"></div><div id="pnext" class="pbtn hidden" title="Next phase"></div></div>
<div id="brief" class="btn hidden">Briefing</div>
<div id="sheet" class="btn hidden">Load sheet</div>
<div id="pre"><div class="row"><div class="lbl">PREFLIGHT</div><div class="time" id="pretime">00:00</div></div><div id="bar"><div id="barfill"></div></div><div id="accel" class="btn">Accelerate &times;30</div></div>
<div id="info"><div class="lbl" id="infolbl">Checklist</div><div id="item">&nbsp;</div></div>
<div id="log"></div>
<div class="foot row"><div id="start" class="btn">Start flight</div><div id="reset" class="btn">Reset</div></div>
</div>
</div>
<div id="briefing" class="view hidden">
<div class="row"><div id="btitle" class="grow">Briefing</div></div>
<div id="bfields"></div>
<div id="bperform" class="btn">Perform briefing</div>
<div id="bcancel" class="btn">Cancel</div>
</div>
)HTML";

constexpr const char* kScript = R"HTML(<script>
(function () {
  var busy = false;
  var briefingKind = '';
  var restoreTried = '';   // the briefing form of this kind was already looked at for a draft (reopened page)
  var draftTimer = null;
  var focusedInput = null;
  var embedded = window.parent && window.parent !== window;
  function el(id) { return document.getElementById(id); }
  function setText(id, text) { el(id).textContent = text; }
  function show(id, visible) {
    var e = el(id);
    var c = ' ' + e.className + ' ';
    c = c.replace(' hidden ', ' ');
    e.className = (visible ? c : c + 'hidden').replace(/^\s+|\s+$/g, '');
  }

  // Messages to the toolbar panel of MSFS that embeds this page
  function notifyParent(message) {
    if (!embedded) { return; }
    message.source = 'virtualcrew';
    try { window.parent.postMessage(message, '*'); } catch (e) { }
  }

  // Microphone icon: green when listening, orange and crossed out when muted
  function micSvg(muted) {
    var c = muted ? '#f0883e' : '#3fb950';
    var s = '<svg viewBox="0 0 64 64" xmlns="http://www.w3.org/2000/svg">' +
      '<rect x="23" y="6" width="18" height="33" rx="9" ry="9" fill="' + c + '"/>' +
      '<path d="M15 32 A17 15 0 0 0 49 32" fill="none" stroke="' + c + '" stroke-width="5" stroke-linecap="round"/>' +
      '<path d="M32 47 V56 M22 56 H42" fill="none" stroke="' + c + '" stroke-width="5" stroke-linecap="round"/>';
    if (muted) {
      s += '<path d="M10 8 L54 58" stroke="#0b0f14" stroke-width="11" stroke-linecap="round"/>' +
        '<path d="M10 8 L54 58" stroke="' + c + '" stroke-width="6" stroke-linecap="round"/>';
    }
    return s + '</svg>';
  }

  function request(method, url, body, done) {
    var xhr = new XMLHttpRequest();
    xhr.open(method, url, true);
    xhr.timeout = 2000;
    if (body !== null) { xhr.setRequestHeader('Content-Type', 'application/json'); }
    xhr.onload = function () {
      var data = null;
      if (xhr.status === 200) {
        try { data = JSON.parse(xhr.responseText); } catch (e) { data = null; }
      }
      done(data);
    };
    xhr.onerror = function () { done(null); };
    xhr.ontimeout = function () { done(null); };
    xhr.send(body !== null ? body : (method === 'POST' ? '' : null));
  }

  function render(s) {
    var dot = el('dot');
    if (!s) {
      dot.className = '';
      setText('conn', 'App not reachable');
      show('brief', false);
      show('sheet', false);
      return;
    }
    dot.className = s.connection === 'connected' ? 'on' : (s.connection === 'connecting' ? 'wait' : '');
    setText('conn', s.connection === 'connected' ? 'Sim connected' : (s.connection === 'connecting' ? 'Connecting...' : 'Sim disconnected'));
    setText('aircraft', s.module ? s.module : (s.aircraft ? s.aircraft + ' (unsupported)' : ''));
    setText('phase', s.phase || '');
    var inFlight = !!s.phase && s.phase !== 'Idle';
    show('pprev', inFlight);
    show('pnext', inFlight);
    var available = (s.briefings && s.briefings.available) || '';
    show('brief', available !== '');
    el('brief').setAttribute('data-kind', available);
    // a page opened again (the EFB app was closed): the form with what was typed in it comes back by itself
    if (available === '') { restoreTried = ''; }
    else if (available !== restoreTried && briefingKind === '') { openBriefing(available, true); }
    setText('brief', available === 'takeoff' ? 'Takeoff briefing' : 'Approach briefing');
    // the load sheet the dispatcher brought: hidden until he arrives, then to sign it, then to read it
    var sheet = s.loadSheet || {};
    el('sheet').className = sheet.available && !sheet.signed ? 'btn sign' : 'btn';
    show('sheet', !!sheet.available);
    setText('sheet', sheet.signed ? 'Load sheet' : 'Load sheet — sign');
    var pf = s.preflight || {};
    var showPre = s.phase === 'Preflight' && pf.durationS > 0;
    el('pre').style.display = showPre ? 'block' : 'none';
    if (showPre) {
      var rem = Math.max(0, Math.min(pf.remainingS, pf.durationS));
      var mm = Math.floor(rem / 60), ss = rem % 60;
      setText('pretime', (mm < 10 ? '0' : '') + mm + ':' + (ss < 10 ? '0' : '') + ss);
      el('barfill').style.width = (100 * (pf.durationS - rem) / pf.durationS) + '%';
      el('accel').className = pf.accelerated ? 'btn on' : 'btn';
      setText('accel', pf.accelerated ? 'Normal speed' : 'Accelerate ×30');
    }
    var running = s.checklist.name !== '' || s.runningCheck !== '' || s.flowItem !== '';
    setText('act', s.nextAction || (running ? 'In progress' : 'Nothing to do'));
    setText('hint', running ? s.primaryHint : '');
    // Voice recognition: the primary button is the microphone switch, the orders are spoken
    var v = s.voice || {};
    var voiceOn = !!v.enabled;
    var micKey = voiceOn && v.available ? (v.muted ? 'muted' : 'on') : '';
    if (el('mic').getAttribute('data-state') !== micKey) {
      el('mic').setAttribute('data-state', micKey);
      el('mic').innerHTML = micKey === '' ? '' : micSvg(micKey === 'muted');
    }
    show('mic', micKey !== '');
    el('mic').title = micKey === 'muted' ? 'Microphone muted' : 'Listening';
    setText('cap', voiceOn ? 'MICROPHONE' : 'PRIMARY');
    if (voiceOn) {
      if (!v.available) {
        setText('act', 'Speech recognition not available');
        setText('hint', v.reason || '');
      } else if (v.hardMuted) {
        setText('act', 'Muted');
        setText('hint', 'Press to listen');
      } else if (v.softMuted) {
        setText('act', 'Muted (ATC)');
        setText('hint', 'Push-to-talk held');
      } else {
        setText('act', 'Listening');
        setText('hint', v.briefing === 'dictating' ? (v.briefingName || '') + ' briefing: say "any questions" to finish'
                        : v.say && v.say.length ? 'Say: "' + v.say.join('" or "') + '"' : 'Press to mute');
      }
    }
    // a microphone that is open but delivers nothing: shown instead of the hint, in red
    var micWarn = voiceOn && v.available && !v.muted && v.micProblem ? v.micProblem : '';
    if (micWarn !== '') { setText('hint', '\u26A0 ' + micWarn); }
    el('hint').className = micWarn !== '' ? 'hint warn' : 'hint';
    var info = '', lbl = 'Checklist', disc = false;
    if (s.checklist.name !== '') {
      lbl = s.checklist.name + ' checklist';
      info = s.checklist.item;
      disc = s.checklist.step === 'discrepancy';
    } else if (s.runningCheck !== '') {
      lbl = 'Check';
      info = s.runningCheck;
    } else if (s.flowItem !== '') {
      lbl = 'Flow';
      info = s.flowName ? s.flowName + ': ' + s.flowItem : s.flowItem;
    }
    setText('infolbl', lbl);
    el('item').className = disc ? 'disc' : '';
    el('item').textContent = info === '' ? ' ' : info;
    var log = el('log');
    while (log.firstChild) { log.removeChild(log.firstChild); }
    var from = s.log.length > 12 ? s.log.length - 12 : 0;
    for (var i = from; i < s.log.length; i++) {
      var d = document.createElement('div');
      d.className = s.log[i].kind;
      d.textContent = s.log[i].text;
      log.appendChild(d);
    }
  }

  function poll() {
    if (busy || briefingKind !== '') { return; }
    busy = true;
    request('GET', '/api/status', null, function (data) { busy = false; if (briefingKind === '') { render(data); } });
  }

  // Replaces the value of an input keeping the caret where it was
  function setFiltered(input, value) {
    if (value === input.value) { return; }
    var pos = input.selectionStart;
    var removed = input.value.length - value.length;
    input.value = value;
    try {
      if (typeof pos === 'number') {
        var at = Math.max(0, pos - Math.max(0, removed));
        input.setSelectionRange(at, at);
      }
    } catch (e) { }
  }

  function filterNumber() {
    var text = this.value;
    var negative = this.getAttribute('data-neg') === '1';
    var out = '';
    for (var i = 0; i < text.length; i++) {
      var ch = text.charAt(i);
      if ((ch >= '0' && ch <= '9') || (negative && ch === '-' && out === '' && i === 0)) { out += ch; }
    }
    setFiltered(this, out);
  }

  function upperCase() {
    setFiltered(this, this.value.toUpperCase());
  }

  // While a field has focus the keys must not reach the sim bindings (numpad keys included)
  // Also through the app (POST /api/input-focus -> L:VCREW_INPUT_FOCUS), as postMessage may not reach the host panel.
  // A blur is delayed so moving to the next field sends no "false"; the state is refreshed while focused.
  var focusTimer = null;
  var keepAlive = null;
  function sendFocus(focused, numeric) {
    request('POST', '/api/input-focus', JSON.stringify({ focused: focused, numeric: numeric }), function () { });
  }
  function reportFocus(focused, numeric, immediate) {
    notifyParent({ type: 'inputFocus', focused: focused, numeric: numeric });
    if (focusTimer !== null) { clearTimeout(focusTimer); focusTimer = null; }
    if (keepAlive !== null) { clearInterval(keepAlive); keepAlive = null; }
    if (focused) {
      sendFocus(true, numeric);
      keepAlive = setInterval(function () { sendFocus(true, numeric); }, 20000);
    } else if (immediate) {
      sendFocus(false, false);
    } else {
      focusTimer = setTimeout(function () { focusTimer = null; sendFocus(false, false); }, 150);
    }
  }
  function focusInput() {
    focusedInput = this;
    reportFocus(true, this.getAttribute('inputmode') === 'numeric', false);
  }
  function blurInput() {
    if (focusedInput === this) { focusedInput = null; }
    reportFocus(false, false, false);
  }
  function stopKey(e) { e.stopPropagation(); }

  // What the captain wrote or chose in the form is sent to the app as it changes (a draft): a briefing said aloud later
  // does not overwrite it. The values the form was opened with (FMC, defaults) are not part of it.
  // Debounced while typing: the app keeps it, so that the form shows it again when the page is opened later
  function scheduleDraft() {
    if (draftTimer !== null) { clearTimeout(draftTimer); }
    draftTimer = setTimeout(sendDraft, 300);
  }
  function sendDraft() {
    if (draftTimer !== null) { clearTimeout(draftTimer); draftTimer = null; }
    if (briefingKind === '') { return; }
    var typed = {};
    var inputs = el('bfields').getElementsByTagName('input');
    for (var i = 0; i < inputs.length; i++) {
      if (inputs[i].getAttribute('data-typed') === '1' && inputs[i].value !== '') {
        typed[inputs[i].getAttribute('data-key')] = inputs[i].value;
      }
    }
    var dds = el('bfields').getElementsByTagName('div');
    for (var d = 0; d < dds.length; d++) {
      if (dds[d].className.indexOf('dd') === 0 && dds[d].getAttribute('data-key') &&
          dds[d].getAttribute('data-typed') === '1') {
        typed[dds[d].getAttribute('data-key')] = dds[d].getAttribute('data-value');
      }
    }
    request('POST', '/api/briefing/' + briefingKind + '/draft', JSON.stringify(typed), function () { });
  }

)HTML";

// second part of the script (a string literal of MSVC is limited to 16 KB)
constexpr const char* kScript2 = R"HTML(  // Custom dropdown (a native select does not open in the MSFS panel); the value is kept in data-value
  var openDropdown = null;
  function closeDropdown() {
    if (openDropdown) { openDropdown.className = 'dd'; openDropdown = null; }
  }
  function makeDropdown(f) {
    var dd = document.createElement('div');
    dd.className = 'dd';
    dd.setAttribute('data-value', f.value);
    var cur = document.createElement('div');
    cur.className = 'ddcur';
    cur.textContent = f.value;
    var list = document.createElement('div');
    list.className = 'ddlist';
    function pick(choice, opt) {
      dd.setAttribute('data-value', choice);
      dd.setAttribute('data-typed', '1');
      sendDraft();
      cur.textContent = choice;
      for (var k = 0; k < list.childNodes.length; k++) {
        list.childNodes[k].className = list.childNodes[k] === opt ? 'ddopt sel' : 'ddopt';
      }
      closeDropdown();
    }
    for (var c = 0; f.choices && c < f.choices.length; c++) {
      var opt = document.createElement('div');
      opt.className = f.choices[c] === f.value ? 'ddopt sel' : 'ddopt';
      opt.textContent = f.choices[c];
      opt.onclick = (function (choice, o) {
        return function (e) { if (e && e.stopPropagation) { e.stopPropagation(); } pick(choice, o); };
      })(f.choices[c], opt);
      list.appendChild(opt);
    }
    cur.onclick = function (e) {
      if (e && e.stopPropagation) { e.stopPropagation(); }
      var wasOpen = openDropdown === dd;
      closeDropdown();
      if (!wasOpen) { dd.className = 'dd open'; openDropdown = dd; }
    };
    dd.appendChild(cur);
    dd.appendChild(list);
    return dd;
  }
  document.addEventListener('click', closeDropdown, false);

  // Briefing mode: the form replaces the main view until it is performed or cancelled
  // restore: only when the form holds something typed before (a draft of the app), otherwise nothing is shown
  function openBriefing(kind, restore) {
    if (!kind) { return; }
    restoreTried = kind;
    request('GET', '/api/briefing/' + kind, null, function (form) {
      if (!form) { return; }
      if (restore) {
        var hasDraft = false;
        for (var t = 0; form.fields && t < form.fields.length; t++) { hasDraft = hasDraft || form.fields[t].typed === true; }
        if (!hasDraft || briefingKind !== '') { return; }
      }
      briefingKind = kind;
      setText('btitle', form.title);
      var box = el('bfields');
      while (box.firstChild) { box.removeChild(box.firstChild); }
      if (!form.fields || form.fields.length === 0) {
        var note = document.createElement('div');
        note.id = 'bnote';
        note.textContent = 'No briefing data for this aircraft yet';
        box.appendChild(note);
      }
      for (var i = 0; form.fields && i < form.fields.length; i++) {
        var f = form.fields[i];
        var wrap = document.createElement('div');
        wrap.className = 'field';
        var label = document.createElement('label');
        label.textContent = f.label;
        var input;
        if (f.type === 'choice') {
          input = makeDropdown(f);
        } else {
          input = document.createElement('input');
          input.type = 'text';
          input.value = f.value;
          if (f.type === 'number') {
            input.setAttribute('inputmode', 'numeric');
            input.setAttribute('data-neg', f.negative ? '1' : '0');
            input.oninput = filterNumber;
          } else {
            input.className = 'txt';
            input.oninput = upperCase;
          }
          input.addEventListener('input', function () { this.setAttribute('data-typed', '1'); scheduleDraft(); }, false);
          input.onfocus = focusInput;
          input.onblur = function () { sendDraft(); blurInput.call(this); };
          input.onkeydown = function (e) { if (e.keyCode === 13) { performBriefing(); } };
          // after the own handlers: the keys of a focused field never bubble up to the host page
          input.addEventListener('keydown', stopKey, false);
          input.addEventListener('keypress', stopKey, false);
          input.addEventListener('keyup', stopKey, false);
        }
        input.setAttribute('data-key', f.key);
        if (f.typed === true) { input.setAttribute('data-typed', '1'); }
        wrap.appendChild(label);
        wrap.appendChild(input);
        box.appendChild(wrap);
      }
      show('main', false);
      show('briefing', true);
    });
  }

  // The draft is kept (cancelled or performed): performing clears it in the app, the cancelled form shows it again
  function closeBriefing() {
    if (document.activeElement && document.activeElement.blur) { document.activeElement.blur(); }
    focusedInput = null;
    reportFocus(false, false, true);
    if (draftTimer !== null) { sendDraft(); }
    briefingKind = '';
    show('briefing', false);
    show('main', true);
    poll();
  }

  function performBriefing() {
    if (briefingKind === '') { return; }
    if (draftTimer !== null) { clearTimeout(draftTimer); draftTimer = null; }
    var values = {};
    var inputs = el('bfields').getElementsByTagName('input');
    for (var i = 0; i < inputs.length; i++) {
      values[inputs[i].getAttribute('data-key')] = inputs[i].value;
    }
    var dds = el('bfields').getElementsByTagName('div');
    for (var d = 0; d < dds.length; d++) {
      if (dds[d].className.indexOf('dd') === 0 && dds[d].getAttribute('data-key')) {
        values[dds[d].getAttribute('data-key')] = dds[d].getAttribute('data-value');
      }
    }
    request('POST', '/api/briefing/' + briefingKind, JSON.stringify(values), function () { briefingKind = ''; closeBriefing(); });  // no draft is sent after performing
  }

  function bind(id, url) {
    el(id).onclick = function () { request('POST', url, null, function () { poll(); }); };
  }
  bind('primary', '/api/primary');
  bind('secondary', '/api/secondary');
  bind('start', '/api/start-flight');
  bind('accel', '/api/accelerate');
  bind('pprev', '/api/phase/previous');
  bind('pnext', '/api/phase/next');
  bind('reset', '/api/reset');
  el('brief').onclick = function () { openBriefing(el('brief').getAttribute('data-kind')); };
  // opens the load sheet window of the simulator: the app writes L:VCREW_LOADSHEET_REQ (polled by the EFB app and the
  // toolbar panel); the message to the host does the same at once if it reaches it
  el('sheet').onclick = function () {
    notifyParent({ type: 'openLoadSheet' });
    request('POST', '/api/loadsheet/open', null, function () { });
  };
  el('bperform').onclick = performBriefing;
  el('bcancel').onclick = closeBriefing;
  // the toolbar panel of MSFS can be closed from the page; the EFB app (?host=efb) cannot
  show('min', embedded && !/[?&]host=efb/.test(window.location.search));
  el('min').onclick = function () { notifyParent({ type: 'minimize' }); };
  bind('win', '/api/show-window');

  // Responsive layout: the square buttons (fixed size) side by side above the information (portrait) or stacked on the
  // left of it (landscape)
  function layout() {
    var w = window.innerWidth, h = window.innerHeight;
    var wide = w > h * 1.1 && h >= 260;
    var main = el('main'), buttons = el('buttons'), side = el('side');
    main.className = wide ? 'view wide' : 'view';
    if (wide) {
      if (main.firstChild !== buttons) { main.insertBefore(buttons, side); }
    } else if (buttons.parentNode !== side || buttons.nextSibling !== el('info')) {
      side.insertBefore(buttons, el('info'));
    }
  }
  window.addEventListener('resize', layout);
  layout();

  poll();
  setInterval(poll, 500);
})();
</script></body></html>
)HTML";

}  // namespace

QByteArray panelPageHtml() { return QByteArray(kStyle) + QByteArray(kBody) + QByteArray(kScript) + QByteArray(kScript2); }

}  // namespace vc::infra
