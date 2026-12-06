// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Optional offline replay. Only the caller's local timing files are read.
import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {join} from "node:path";
import {loadEditor} from "../webui/load_editor.mjs";

const rows = name => readFileSync(join(process.argv[2], name + ".jsonl"), "utf8")
  .trim().split(/\r?\n/).map(JSON.parse).filter(x => x.phase === "main");
const samples = rows("samples"), paints = rows("painted"), http = rows("http");
assert.deepEqual(samples.map(x => x.n), Array.from({length: 100}, (_, i) => i));
const period = loadEditor().run("KNX_PREVIEW_MS");
const round = ms => Number(ms.toFixed(2));
function summary(xs) {
  // A coalesced report counts as a miss at the slow end, never a zero.
  const sorted = [...xs].sort((a,b) => a-b);
  return {
    median: round((sorted[xs.length/2-1] + sorted[xs.length/2])/2),
    p95: round(sorted[Math.ceil(xs.length*.95)-1]),
    lt500: xs.filter(x => x < 500).length, missed: xs.filter(x => !Number.isFinite(x)).length
  };
}
function report(label, [a,b], gets) {
  console.log(JSON.stringify({label, gets, A:summary(a), B:summary(b),
    pooled:summary([...a,...b]), paired:summary(a.map((v,n) => Math.max(v,b[n])))}));
}

// Join the last GET with the preceding cursor to each visible revision.
const clients = [0,1].map(i => {
  const gets = http.filter(x => x.i===i && x.watch).sort((x,y)=>x.t-y.t);
  assert.ok(gets.length && gets.every(q=>q.http===200 && q.end>=q.t));
  const seen = paints.filter(x => x.i===i);
  assert.equal(seen.length,samples.length);
  const obs = samples.map(({n,t,code,ms}) => {
    const view = seen[n];
    assert.ok(view.live && view.visible && Math.abs(t+ms[i]-view.t)<.01);
    assert.equal(Math.round(view.value*255/100),code);
    const k = gets.findLastIndex(q => q.end<=view.t && Number(q.since)+1===view.rev);
    assert.ok(k>=0);
    const q = gets[k], prev = gets[k-1];
    const skipped = prev && prev.since===q.since && prev.end>t && q.t-prev.t>=1.5*period;
    const gap = skipped ? Math.max(0,q.t-Math.max(prev.t+period,prev.end)) : 0;
    const post = view.t-q.end;
    if (ms[i]>=500) console.log(JSON.stringify({sample:n+1, window:"AB"[i],
      pre:round(q.t-t),get:round(q.end-q.t),post:round(post),gap:round(gap),
      previousGet:prev && round(prev.end-prev.t)}));
    return {measured:ms[i], optimistic:ms[i]-gap, post};
  });
  return {gets,obs};
});
for (const key of ["measured","optimistic"]) {
  report(key, clients.map(c=>c.obs.map(x=>x[key])), clients.map(c=>c.gets.length));
}

// Replay the same GET durations by ordinal, with a fixed send schedule.
// The moment the panel samples its cache is unknown. Assume the start of each GET.
const end = samples.at(-1).t + 3000;
async function replay({gets,obs}, fixedInterval, ingress) {
  const {run} = loadEditor();
  const times = samples.map(()=>Infinity);
  let now = gets[0].t, next, count = 0;
  const durations = gets.map(q=>q.end-q.t);
  const tail = [...durations].sort((a,b)=>a-b)[Math.floor(durations.length/2)];
  run("clock => { performance = {now:clock}; }")(()=>now);
  run("schedule => { window.setTimeout = schedule; }")((fn,delay)=>{
    assert.equal(next,undefined);
    assert.equal(fn,run("tickKnxPreview"));
    next=now+delay;
  });
  // Isolate scheduling from rendering, adding the recorded render overhead per sample.
  run("poll => { pollKnxPreview = poll; }")(async () => {
    const index = samples.findLastIndex(s=>s.t+ingress<=now);
    now += durations[count++] ?? tail;
    if (index>=0 && !Number.isFinite(times[index]))
      times[index] = now+obs[index].post-samples[index].t;
  });
  while (now<end) {
    const start=now;
    next=undefined;
    if (fixedInterval) {
      await run("pollKnxPreview()");
      next=start+Math.max(1,Math.ceil((now-start)/period))*period;
    } else await run("tickKnxPreview()");
    assert.ok(next>=now && next>=start+period);
    now=next;
  }
  const missed = times.flatMap((t,i)=>Number.isFinite(t) ? [] : [i+1]);
  if (missed.length) console.log(JSON.stringify({window:"AB"[gets[0].i],fixedInterval,ingress,missed}));
  return {times,count};
}
for (const ingress of [0,60]) for (const fixed of [true,false]) {
  const runs=await Promise.all(clients.map(c=>replay(c,fixed,ingress)));
  report((fixed ? "interval" : "deadline") + "/" + ingress, runs.map(x=>x.times), runs.map(x=>x.count));
}
