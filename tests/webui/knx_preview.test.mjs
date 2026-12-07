// SPDX-License-Identifier: LicenseRef-FNCL-1.1
import test from "node:test";
import assert from "node:assert/strict";
import {loadEditor} from "./load_editor.mjs";

function editorWith(count) {
  const {run} = loadEditor();
  run('Object.defineProperty(knxSettings, "status", {value: {enabled: true}})');
  const objects = Array.from({length: count}, (_, i) => ({
    id: "灯/" + i, group_address: "1/0/" + i, readable: true, widget_types: ["sensor"],
    widget_roles: ["value_feedback"], valid: false, live_feedback: false
  }));
  const route = {generation: 2, instance: 42, state: "running", routing_epoch: 1, revision: 5};
  const update = (i, value) => ({id: objects[i].id, value, valid: true, live_feedback: true});
  run("editor.activePane = 'layout'; editor.selectedPageId = 'a'; let renders = 0; renderCanvas = () => renders++");
  run("objects => editor.layout = {pages: [{id: 'a', widgets: objects.map(o => " +
      "({type: 'sensor', binding: {source:'knx',roles:{value_feedback:o.id}}}))}, {id:'b', widgets:[]}] }")(objects);
  const install = (fields = {}) => run("p => publishKnxPreview(++knxPreviewRequest, p)")({
    ...route, objects: objects.map(o => ({...o})), ...fields
  });
  install();
  const page = (updates, fields = {}) => ({...route, updates, has_more: false, next_offset: count, ...fields});
  const calls = [];
  const get = handler => run("get => { apiGet = get; }")(async path => {
    const params = Object.fromEntries(new URL(path, "http://localhost").searchParams);
    calls.push(params);
    return handler(params);
  });
  return {run, get, page, install, update, calls, poll: () => run("pollKnxPreview()")};
}

test("sparse batches keep the first revision so changes to earlier pages are replayed", async () => {
  const {run, page, get, update, calls, poll} = editorWith(30);
  run("selectedPage().widgets.splice(20, 9)");
  get(({offset}) => offset === "0"
    ? page(Array.from({length: 20}, (_, i) => update(i, i)), {next_offset: 29, has_more: true})
    : page([update(29, false)], {revision: 7}));
  await poll();
  assert.deepEqual(calls, ["0", "29"].map(offset => ({offset, since: "0", watch: "fffff002"})));
  assert.equal(run("knxCursor.revision"), 5);
  assert.equal(run("knxRegistry.get('灯/29').value"), false);
  get(() => page([update(0, 62)], {revision: 7}));
  await poll();
  assert.equal(calls.at(-1).since, "5");
  assert.equal(run("knxRegistry.get('灯/0').value"), 62);
  run("selectedPage().widgets.splice(1)");
  get(() => page([update(0, 0)], {revision: 7}));
  await poll();
  assert.deepEqual(calls.at(-1), {watch: "1", since: "0", offset: "0"});
  assert.equal(run("knxRegistry.size"), 1);
  assert.equal(run("knxRegistry.get('灯/0').value"), 0);
});

test("never publish partial batches across reconnect, replacement, reboot or malformed pages", async () => {
  for (const fields of [{routing_epoch: 2}, {state: "disabled"}, {instance: 41}, {generation: 3},
                        {updates: []}, {next_offset: 1}, {updates: [{id: "灯/0", value: 7}]}]) {
    const {run, page, get, update, poll} = editorWith(2);
    get(({offset}) => offset === "0" ? page([update(0, 0)], {next_offset: 1, has_more: true})
      : page([update(1, 62)], fields));
    await poll();
    assert.equal(run("knxRegistry.size"), 0);
    assert.equal(run("knxCursor"), null);
    if (fields.generation || fields.instance) assert.ok(!run("knxLatestSnapshot.index"));
  }
});

test("registry replacement reloads permissions and reindexes an object before applying feedback", async () => {
  const {run, get, page, update, calls, poll} = editorWith(2);
  const [first, second] = run("knxLatestSnapshot.objects");
  run("selectedPage().widgets.pop()");
  get(() => page([update(1, 99)], {generation: 3}));
  await poll();
  get(() => page([], {generation: 3, objects: [second, {...first, writable: false}]}));
  await poll();
  assert.deepEqual(calls.at(-1), {offset: "0"});
  get(() => page([{...update(0, 62), writable: true}], {generation: 3}));
  await poll();
  assert.deepEqual(calls.at(-1), {offset: "0", since: "0", watch: "2"});
  assert.equal(run("knxRegistry.get('灯/0').value"), 62);
  assert.equal(run("knxRegistry.get('灯/0').writable"), false);
});

test("late replies cannot overwrite another page, edited binding, new picker snapshot or revoked access", async () => {
  for (const change of ["editor.selectedPageId = 'b'", "editor.activePane = 'settings'",
                        "selectedPage().widgets[0].binding.roles.value_feedback = 'new'",
                        "document.hidden = true", "userAccess.authenticated = false", "picker"]) {
    const {get, poll, run, calls, install, page, update} = editorWith(1);
    let finish;
    get(() => new Promise(resolve => { finish = resolve; }));
    const task = poll();
    await poll();
    assert.equal(calls.length, 1);
    if (change === "picker") install({generation: 9});
    else run(change);
    finish(page([update(0, 42)]));
    await task;
    assert.equal(run("renders"), 0);
    assert.equal(run("knxPreviewLoading"), false);
    assert.equal(run("knxCursor"), null);
  }
});

test("hidden, non-Layout, viewer and HA-only pages send no requests", async () => {
  const {run, get, poll, calls} = editorWith(1);
  get(() => ({}));
  for (const change of ["document.hidden = true", "document.hidden = false; editor.activePane = 'live'",
                        "editor.activePane = 'layout'; userAccess.role = 'viewer'",
                        "userAccess.role = 'installer'; selectedPage().widgets = [{entity_id:'sensor.ha'}]"]) {
    run(change);
    await poll();
  }
  assert.equal(calls.length, 0);
});

test("bounded retries repeat only the rate-limited GET, then back off and re-prime", async () => {
  const {run, get, poll, page, calls, update} = editorWith(1);
  run("const timer = setTimeout; setTimeout = (f, ms) => timer(f, ms === 10000 ? ms : 0)");
  get(() => { throw new Error("429 Too Many Requests"); });
  await poll();
  await poll();
  assert.equal(calls.length, 3);
  assert.equal(run("knxRegistry.size"), 0);
  run("knxPollAfter = 0");
  get(() => page([update(0, 0)]));
  await poll();
  assert.equal(calls.at(-1).since, "0");
  assert.equal(run("knxRegistry.get('灯/0').value"), 0);
});

function previewClock(run) {
  run(`let now = 0, timers = [];
    performance = {now: () => now};
    window.setTimeout = (fn, delay) => timers.push({fn, due: now + delay});
    const fire = () => { const timer = timers.shift(); now = timer.due; return timer.fn(); };`);
}

test("a pending preview misses old interval ticks but resumes once at the batch deadline", async () => {
  for (const duration of [349, 350, 351, 699, 700, 2569]) {
    const {run, get, poll, page, calls, update} = editorWith(1);
    previewClock(run);
    let finish;
    get(() => new Promise(resolve => { finish = resolve; }));
    const pending = run("tickKnxPreview()");
    // Reproduce what the old interval did while the first GET was pending.
    for (let t = 350; t <= duration; t += 350) {
      run("now = " + t);
      await poll();
    }
    assert.equal(calls.length, 1);
    assert.equal(run("timers.length"), 0);
    run("now = " + duration);
    finish(page([update(0, 0)]));
    await pending;
    const next = Math.max(350, duration);
    assert.equal(run("timers.length"), 1);
    assert.equal(run("timers[0].due"), next);
    get(() => page([update(0, 62)], {revision: 6}));
    await run("fire()");
    assert.equal(calls.length, 2);
    assert.equal(calls[1].since, "5");
    assert.equal(run("knxRegistry.get('灯/0').value"), 62);
    assert.equal(run("timers.length"), 1);
    assert.equal(run("timers[0].due"), next + 350);
  }
});

test("an overdue tick still respects visibility, picker, access and failure backoff", async () => {
  const {run, get, page, calls, update} = editorWith(1);
  previewClock(run);
  get(() => { run("now += 600"); return page([update(0, 0)]); });
  await run("tickKnxPreview()");
  for (const gate of ["document.hidden = true", "document.hidden = false; knxPickerRequest = {}",
                      "knxPickerRequest = null; userAccess.authenticated = false"]) {
    run(gate);
    await run("fire()");
    assert.equal(calls.length, 1);
    assert.equal(run("timers.length"), 1);
  }
  run("userAccess.authenticated = true");
  get(() => { run("now += 1000"); throw new Error("timeout"); });
  await run("fire()");
  await run("fire()");
  assert.equal(calls.length, 2);
  assert.equal(run("knxRegistry.size"), 0);
  run("knxPollAfter = 0");
  get(() => page([update(0, false)]));
  await run("fire()");
  assert.equal(calls.at(-1).since, "0");
  assert.equal(run("knxRegistry.get('灯/0').value"), false);
});
