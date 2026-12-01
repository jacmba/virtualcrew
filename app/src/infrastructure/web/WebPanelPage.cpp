#include "WebPanelPage.h"

namespace vc::infra {

namespace {

// Each literal stays below the 16 KB limit of MSVC string literals
constexpr const char* kHead = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Virtual Crew</title>
<style>
html,body{margin:0;padding:0;height:100%;background:#0b0f14;color:#d7e0ea;font-family:Arial,Helvetica,sans-serif;font-size:14px}
#app{display:-webkit-flex;display:flex;-webkit-flex-direction:column;flex-direction:column;height:100%;padding:8px;box-sizing:border-box}
.row{display:-webkit-flex;display:flex;-webkit-align-items:center;align-items:center}
#top{-webkit-justify-content:space-between;justify-content:space-between;margin-bottom:6px}
#dot{width:10px;height:10px;border-radius:5px;background:#c0392b;margin-right:6px}
#dot.on{background:#2ecc71}
#dot.wait{background:#f1c40f}
#aircraft{font-size:12px;color:#8fa3b8;overflow:hidden;white-space:nowrap;text-overflow:ellipsis}
#phase{font-size:12px;letter-spacing:1px;text-transform:uppercase;color:#4fc3f7;margin-bottom:6px}
.btn{display:block;width:100%;box-sizing:border-box;border:1px solid #2a3b4d;border-radius:4px;color:#fff;cursor:pointer;text-align:center;font-family:inherit}
#primary{background:#1565c0;border-color:#42a5f5;padding:14px 8px;min-height:88px;-webkit-flex:1 1 auto;flex:1 1 auto}
#primary:active{background:#0d47a1}
#primary .cap{font-size:11px;letter-spacing:2px;color:#bbdefb}
#primary .act{font-size:22px;font-weight:bold;margin-top:6px}
#primary .hint{font-size:12px;color:#bbdefb;margin-top:6px}
#secondary{background:#26323f;padding:10px 8px;margin-top:6px;font-size:15px}
#secondary:active{background:#1b242e}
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
#log{background:#0d1319;border:1px solid #1f2d3b;border-radius:4px;margin-top:6px;padding:4px 6px;height:84px;overflow:hidden;font-size:11px;color:#9fb2c5}
#log div{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
#log .speech{color:#a5d6a7}
#foot{margin-top:6px}
#foot .btn{background:#1a232d;padding:6px 4px;font-size:12px;margin-right:6px}
#foot .btn:last-child{margin-right:0}
</style></head>
<body><div id="app">
<div id="top" class="row"><div class="row"><div id="dot"></div><div id="conn">--</div></div><div id="aircraft"></div></div>
<div id="phase">&nbsp;</div>
<div id="pre"><div class="row"><div class="lbl">PREFLIGHT</div><div class="time" id="pretime">00:00</div></div><div id="bar"><div id="barfill"></div></div><div id="accel" class="btn">Accelerate &times;30</div></div>
<div id="primary" class="btn"><div class="cap">PRIMARY</div><div class="act" id="act">--</div><div class="hint" id="hint"></div></div>
<div id="secondary" class="btn">SECONDARY</div>
<div id="info"><div class="lbl" id="infolbl">Checklist</div><div id="item">&nbsp;</div></div>
<div id="log"></div>
<div id="foot" class="row"><div id="start" class="btn">Start flight</div><div id="reset" class="btn">Reset</div></div>
</div>
)HTML";

constexpr const char* kScript = R"HTML(<script>
(function () {
  var busy = false;
  function el(id) { return document.getElementById(id); }
  function setText(id, text) { el(id).textContent = text; }

  function request(method, url, done) {
    var xhr = new XMLHttpRequest();
    xhr.open(method, url, true);
    xhr.timeout = 2000;
    xhr.onload = function () {
      var data = null;
      if (xhr.status === 200) {
        try { data = JSON.parse(xhr.responseText); } catch (e) { data = null; }
      }
      done(data);
    };
    xhr.onerror = function () { done(null); };
    xhr.ontimeout = function () { done(null); };
    xhr.send(method === 'POST' ? '' : null);
  }

  function render(s) {
    var dot = el('dot');
    if (!s) {
      dot.className = '';
      setText('conn', 'App not reachable');
      return;
    }
    dot.className = s.connection === 'connected' ? 'on' : (s.connection === 'connecting' ? 'wait' : '');
    setText('conn', s.connection === 'connected' ? 'Sim connected' : (s.connection === 'connecting' ? 'Connecting...' : 'Sim disconnected'));
    setText('aircraft', s.module ? s.module : (s.aircraft ? s.aircraft + ' (unsupported)' : ''));
    setText('phase', s.phase || '');
    var pf = s.preflight || {};
    var showPre = s.phase === 'Preflight' && pf.durationS > 0;
    el('pre').style.display = showPre ? 'block' : 'none';
    if (showPre) {
      var rem = Math.max(0, Math.min(pf.remainingS, pf.durationS));
      var mm = Math.floor(rem / 60), ss = rem % 60;
      setText('pretime', (mm < 10 ? '0' : '') + mm + ':' + (ss < 10 ? '0' : '') + ss);
      el('barfill').style.width = (100 * (pf.durationS - rem) / pf.durationS) + '%';
      el('accel').className = pf.accelerated ? 'btn on' : 'btn';
      setText('accel', pf.accelerated ? 'Normal speed' : 'Accelerate \u00d730');
    }
    var running = s.checklist.name !== '' || s.runningCheck !== '' || s.flowItem !== '';
    setText('act', s.nextAction || (running ? 'In progress' : 'Nothing to do'));
    setText('hint', running ? s.primaryHint : '');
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
    el('item').textContent = info === '' ? ' ' : info;
    var log = el('log');
    while (log.firstChild) { log.removeChild(log.firstChild); }
    var from = s.log.length > 6 ? s.log.length - 6 : 0;
    for (var i = from; i < s.log.length; i++) {
      var d = document.createElement('div');
      d.className = s.log[i].kind;
      d.textContent = s.log[i].text;
      log.appendChild(d);
    }
  }

  function poll() {
    if (busy) { return; }
    busy = true;
    request('GET', '/api/status', function (data) { busy = false; render(data); });
  }

  function bind(id, url) {
    el(id).onclick = function () { request('POST', url, function () { poll(); }); };
  }
  bind('primary', '/api/primary');
  bind('secondary', '/api/secondary');
  bind('start', '/api/start-flight');
  bind('accel', '/api/accelerate');
  bind('reset', '/api/reset');

  poll();
  setInterval(poll, 500);
})();
</script></body></html>
)HTML";

}  // namespace

QByteArray panelPageHtml() { return QByteArray(kHead) + QByteArray(kScript); }

}  // namespace vc::infra
