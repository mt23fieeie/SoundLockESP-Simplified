#pragma once
#include <Arduino.h>

static const char PAGE_CONTENT_TYPE[] PROGMEM = "text/html; charset=utf-8";
static const char DAY2_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
  <meta name="application-version" content="20261202-ui-v22">
  <title>音量谜题盒 · 控制台</title>
  <style>
    :root{font:16px/1.6 system-ui,-apple-system,"Segoe UI","Microsoft YaHei",sans-serif;color:#17283a;background:#edf2f7;--accent:#126e64;--line:#dbe4ec}
    *{box-sizing:border-box}body{margin:0}h1,h2,p{margin:0}button{font:inherit;cursor:pointer}button:disabled{cursor:not-allowed;opacity:.45}button:focus-visible{outline:3px solid #4688d0;outline-offset:3px}
    .shell{width:min(100% - 32px,720px);margin:28px auto 40px}header,.brand,.row{display:flex;align-items:center;justify-content:space-between;gap:12px}header{margin-bottom:22px}.brand{justify-content:flex-start}.mark{width:40px;height:40px;display:grid;place-items:center;border-radius:13px;background:#173b4d;color:white;font-size:24px;font-weight:700}.brand strong{font-size:1.1rem}
    .pill{padding:5px 10px;border:1px solid var(--line);border-radius:30px;font-size:.875rem;white-space:nowrap;background:white}.pill.good{color:#126650;border-color:#aad2c4;background:#edf8f1}.pill.bad{color:#a22e31;border-color:#e8b6b8;background:#fff0f0}
    .card{background:white;border:1px solid var(--line);border-radius:22px;padding:24px;margin:14px 0;box-shadow:0 8px 24px #182b4405}.eyebrow{color:var(--accent);font-weight:650;font-size:.875rem}.request{font-size:.875rem;font-variant-numeric:tabular-nums}.state-title{font-size:1.85rem;line-height:1.4;letter-spacing:-.03em;margin-top:12px}.card.pass{border-color:#aad2c4}.card.pass .state-title{color:#126650}.card.fail .state-title{color:#a22e31}
    .instruction{margin-top:12px}.target{padding:20px;background:#eef7f3;border:1px solid #c2ddcf;border-radius:16px;margin-top:22px}.target span{font-size:.875rem;color:#396452}.target strong{display:block;font-size:1.5rem;margin:3px 0}.target p{font-size:1rem;color:#24513f;font-variant-numeric:tabular-nums}
    .actions{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-top:22px}.primary,.danger{padding:13px 18px;border-radius:12px;font-weight:650;border:1px solid transparent;min-height:50px}.primary{background:var(--accent);color:white}.danger{background:white;color:#a53538;border-color:#e1babc}.ready{width:100%;margin-top:18px}
    h2{font-size:1rem}.metric{background:#f4f7fa;border-radius:14px;padding:20px;margin-top:16px}.metric p{font-size:2.8rem;font-weight:700;line-height:1.25;font-variant-numeric:tabular-nums;color:#234660}.metric span{display:block;font-size:.875rem;color:#36566f;margin-top:7px}.lock-box{margin-top:22px;padding-top:16px;border-top:1px solid var(--line)}.lock-box h2{font-size:.875rem;color:var(--accent);margin-bottom:4px}
    @media(max-width:420px){.shell{width:calc(100% - 24px);margin-top:20px}.card{padding:20px}.brand strong{font-size:1rem}.mark{width:34px;height:34px}.pill{padding:4px 8px}.state-title{font-size:1.6rem}.actions{gap:9px}.primary,.danger{padding:12px 10px}}
    [hidden]{display:none!important}
  </style>
</head>
<body>
<main class="shell">
  <header><div class="brand"><span class="mark" aria-hidden="true">≋</span><strong>音量谜题盒</strong></div><span id="connection" class="pill" role="status">正在连接</span></header>
  <section id="stateCard" class="card">
    <div class="row"><p class="eyebrow">主人控制台</p><p id="request" class="request" hidden></p></div>
    <h1 id="status" class="state-title" role="status">正在连接控制台</h1>
    <p id="instruction" class="instruction" hidden></p>
    <div id="targetBlock" class="target" hidden><span>本次目标音量</span><strong id="targetName"></strong><p id="challenge"></p></div>
    <div id="decisionActions" class="actions" hidden><button id="approve" class="primary" type="button" hidden disabled>同意本次挑战</button><button id="deny" class="danger" type="button" hidden disabled>拒绝</button></div>
    <button id="ready" class="primary ready" type="button" hidden disabled>已看清目标，开始</button>
    <div id="lockBlock" class="lock-box" hidden><h2>锁控指令</h2><p id="lock"></p></div>
  </section>
  <section id="audioCard" class="card" hidden aria-label="录音数据">
    <h2 id="audioTitle">本次录音</h2>
    <div class="metric"><p id="result" hidden></p><p id="live" hidden></p><span>RMS · ADC 计数</span></div>
  </section>
</main>
<script>
  const el = id => document.getElementById(id);
  const labels = {LOW:"小声",MID:"正常",HIGH:"较大声"};
  const statuses = {
    idle:"等待挑战", wait_decision:"有人请求挑战", wait_challenge:"已同意，正在获取目标",
    wait_denial:"正在拒绝请求", challenge:"已批准，确认目标",
    wait_result:"正在开始", countdown:"准备中", recording:"正在录音",
    checking:"正在判定", result:"录音完成", denied:"已拒绝本次请求",
    timeout:"本次请求已超时", link_lost:"本轮通信中断",
    relocking:"正在回锁",board_offline:"主板未连接"
  };
  let current = null, timer = null, flight = null, pending = false;
  function show(id, text) { el(id).textContent = text; el(id).hidden = !text; }
  function controls() {
    for (const name of ["approve","deny","ready"]) {
      const phase = name === "ready" ? "challenge" : "wait_decision";
      const enabled = current && current.phase !== "board_offline" && current.phase === phase && (name !== "ready" || current.challenge);
      el(name).hidden = !enabled;
      el(name).disabled = !enabled || pending || document.hidden;
    }
    el("decisionActions").hidden = el("approve").hidden && el("deny").hidden;
  }
  function render(state) {
    if (!Object.prototype.hasOwnProperty.call(statuses,state.phase)) throw Error("unknown_state");
    current = state;
    show("request", state.request_id === null ? "" : "请求 #" + state.request_id);
    el("status").textContent = statuses[state.phase];
    const online = state.phase !== "board_offline";
    el("connection").textContent = online ? "设备已连接" : "主板未连接";
    el("connection").className = "pill " + (online ? "good" : "bad");
    const instructions = {idle:"按下箱体按钮发起请求。", wait_decision:"是否允许本次声音挑战？", challenge:"确认目标后点击开始。",
      countdown:"准备发声，预热不计分。", recording:"保持目标音量，录音 3 秒。", denied:"将箱体按钮复位后可重试。",
      timeout:"将箱体按钮复位后可重试。", link_lost:"恢复连接，将箱体按钮复位后重试。", board_offline:"未收到主板心跳，请检查电源与接线。"};
    show("instruction", instructions[state.phase] || "");
    const t = online ? state.challenge : null;
    el("targetBlock").hidden = !t;
    show("targetName",t ? labels[t.band] : "");
    show("challenge",t ? (t.min_x10/10).toFixed(1) + " ≤ RMS < " + (t.max_x10/10).toFixed(1) : "");
    const r = state.phase === "result" ? state.result : null;
    const isLive = ["countdown","recording"].includes(state.phase);
    show("live", isLive ? (state.live_rms_x10 >= 0 ? (state.live_rms_x10/10).toFixed(1) : "—") : "");
    show("result",r ? (r.rms_x10/10).toFixed(1) : "");
    el("audioCard").hidden = !isLive && !r;
    el("audioTitle").textContent = r ? "3 秒整体 RMS" : state.phase === "countdown" ? "准备期 RMS" : "实时 RMS";
    el("stateCard").className = "card" + (r ? (r.verdict === "PASS" ? " pass" : " fail") : "");
    if (r) {
      el("status").textContent = r.verdict === "PASS" ? "音量验证通过" : "本次未通过";
      show("instruction", r.verdict === "PASS" ? "" : "将箱体按钮复位后可重试。");
    }
    const servo = {OFF:"等待声音验证",OPENING:"顺时针开启至 180°",HOLD:"保持打开；再次按箱体按钮复位后回锁",RETURNING:"逆时针返回 0°",LOCK:"保持 0°",MANUAL:"手动调试",UNKNOWN:"等待状态"};
    el("lockBlock").hidden = !online || !["OPENING","HOLD","RETURNING","LOCK","MANUAL"].includes(state.servo);
    show("lock", online ? (servo[state.servo] || "等待状态") : "");
    controls();
  }
  function offline(message) {
    current = null; controls();
    el("connection").textContent = "连接中断";
    el("connection").className = "pill bad";
    el("stateCard").className = "card";
    el("status").textContent = message;
    for (const id of ["request","instruction","challenge","result","lock","live"]) show(id,"");
    for (const id of ["targetBlock","audioCard","lockBlock"]) el(id).hidden = true;
  }
  async function exchange(path="/api/state", fields=null) {
    if (document.hidden || pending) return;
    clearTimeout(timer);
    if (flight) flight.abort();
    const job = new AbortController();
    flight = job; pending = !!fields; controls();
    const deadline = setTimeout(() => job.abort(),4000);
    try {
      const options = {cache:"no-store",credentials:"same-origin",signal:job.signal};
      if (fields) { options.method="POST"; options.body=new URLSearchParams(fields); }
      const response = await fetch(path,options);
      if (!response.ok) throw Error(String(response.status));
      const data = await response.json();
      if (flight === job && !document.hidden) render(data);
    } catch (err) {
      if (flight === job && !document.hidden) offline(err.message === "409"
        ? "控制权或请求状态已变化，正在重新读取…" : "暂未收到确认，正在读取主板状态…");
    } finally {
      clearTimeout(deadline);
      if (flight === job) {
        flight = null; pending = false; controls();
        if (!document.hidden) timer = setTimeout(() => exchange(),600);
      }
    }
  }
  function act(action) {
    const ready = action === "READY";
    if (!current || pending || document.hidden ||
        current.phase !== (ready ? "challenge" : "wait_decision") || (ready && !current.challenge)) return;
    const fields = {request_id:current.request_id};
    if (!ready) fields.decision = action;
    exchange(ready ? "/api/ready" : "/api/decision",fields);
  }
  el("approve").onclick = () => act("APPROVE");
  el("deny").onclick = () => act("DENY");
  el("ready").onclick = () => act("READY");
  document.addEventListener("visibilitychange",() => {
    clearTimeout(timer);
    if (flight) flight.abort();
    flight = null; pending = false;
    offline(document.hidden ? "页面在后台，已暂停控制。" : "正在重新读取主板状态…");
    if (!document.hidden) exchange();
  });
  if (!document.hidden) exchange();
</script>
</body>
</html>)HTML";
