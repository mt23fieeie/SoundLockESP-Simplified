#pragma once
#include <Arduino.h>

static const char PAGE_CONTENT_TYPE[] PROGMEM = "text/html; charset=utf-8";
static const char DAY2_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>声音挑战授权</title>
  <style>
    body{font:17px/1.55 system-ui,sans-serif;color:#153930;margin:2rem auto;padding:0 1rem;max-width:35rem}
    h1{font-size:1.65rem}button{font:inherit;padding:.55rem .95rem;margin:0 .4rem .4rem 0}
    [hidden]{display:none!important}
  </style>
</head>
<body>
  <h1 id="request">声音挑战授权</h1>
  <p id="status" role="status">正在读取 ESP 状态…</p>
  <button id="approve" type="button" hidden disabled>同意</button>
  <button id="deny" type="button" hidden disabled>拒绝</button>
  <p id="challenge" hidden></p>
  <button id="ready" type="button" hidden disabled>已看清目标，开始</button>
  <p id="result" hidden></p>
  <p id="live" hidden></p>
  <p id="lock" hidden></p>
<script>
  const el = id => document.getElementById(id);
  const labels = {LOW:"低",MID:"中",HIGH:"高"};
  const statuses = {
    idle:"等待 TM4C 发起请求", wait_decision:"等待授权", wait_challenge:"已同意，等待主板发送目标",
    wait_denial:"等待主板确认拒绝", challenge:"请看清目标音量，再点击开始",
    wait_result:"已确认开始，等待主板状态", countdown:"主板正在倒计时", recording:"主板正在采音（三秒）",
    checking:"主板正在判定", result:"主板已返回结果", denied:"主板已拒绝本次请求",
    timeout:"本次请求已超时", link_lost:"主板已结束失联请求"
  };
  let current = null, timer = null, flight = null, pending = false;
  function show(id, text) { el(id).textContent = text; el(id).hidden = !text; }
  function controls() {
    for (const name of ["approve","deny","ready"]) {
      const phase = name === "ready" ? "challenge" : "wait_decision";
      const enabled = current && current.phase === phase && (name !== "ready" || current.challenge);
      el(name).hidden = !enabled;
      el(name).disabled = !enabled || pending || document.hidden;
    }
  }
  function render(state) {
    if (!Object.prototype.hasOwnProperty.call(statuses,state.phase)) throw Error("unknown_state");
    current = state;
    el("request").textContent = state.request_id === null ? "声音挑战授权" : "声音挑战 · 请求 " + state.request_id;
    el("status").textContent = statuses[state.phase];
    const t = state.challenge;
    show("challenge",t ? "目标音量 " + labels[t.band] + "（" + t.band + "）："
         + (t.min_x10/10).toFixed(1) + " ≤ RMS < " + (t.max_x10/10).toFixed(1) + " ADC 计数" : "");
    const r = state.result;
    show("live", ["countdown","recording"].includes(state.phase) && state.live_rms_x10 >= 0
         ? "实时 RMS：" + (state.live_rms_x10/10).toFixed(1) + " ADC 计数" : "");
    show("result",r ? "主板判定：" + (r.verdict === "PASS" ? "通过" : "未通过")
         + "（" + r.verdict + "）。整段三秒 RMS：" + (r.rms_x10/10).toFixed(1) + " ADC 计数。" : "");
    show("lock",state.relocked ? "TM4C 已发出回锁命令。" : "");
    controls();
  }
  function offline(message) {
    current = null; controls();
    el("request").textContent = "声音挑战授权";
    el("status").textContent = message;
    for (const id of ["challenge","result","lock","live"]) show(id,"");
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
