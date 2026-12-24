/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Page navigation, ordering, editing and the House and Energy page settings.
 */
// Drag and drop reordering of the pages list: the order is the order of the navigation bar.
let draggedPageId = null;

function attachPageDrag(li, page) {
  li.draggable = true;
  li.classList.add("draggable");
  li.addEventListener("dragstart", (event) => {
    draggedPageId = page.id;
    event.dataTransfer.effectAllowed = "move";
    try { event.dataTransfer.setData("text/plain", page.id); } catch (_) { /* ignore */ }
    li.classList.add("dragging");
  });
  li.addEventListener("dragend", () => {
    draggedPageId = null;
    document.querySelectorAll("#pagesList .drop-before, #pagesList .drop-after, #pagesList .dragging")
      .forEach((node) => node.classList.remove("drop-before", "drop-after", "dragging"));
  });
  li.addEventListener("dragover", (event) => {
    if (!draggedPageId || draggedPageId === page.id) return;
    event.preventDefault();
    event.dataTransfer.dropEffect = "move";
    const rect = li.getBoundingClientRect();
    const after = event.clientY > rect.top + rect.height / 2;
    li.classList.toggle("drop-after", after);
    li.classList.toggle("drop-before", !after);
  });
  li.addEventListener("dragleave", () => li.classList.remove("drop-before", "drop-after"));
  li.addEventListener("drop", (event) => {
    event.preventDefault();
    const after = li.classList.contains("drop-after");
    li.classList.remove("drop-before", "drop-after");
    const pages = editor.layout.pages;
    const from = pages.findIndex((p) => p.id === draggedPageId);
    if (from < 0 || draggedPageId === page.id) return;
    layoutHistoryBoundary();
    const [moved] = pages.splice(from, 1);
    let to = pages.findIndex((p) => p.id === page.id);
    if (after) to += 1;
    pages.splice(to, 0, moved);
    draggedPageId = null;
    renderAll();
  });
}

function renderPages() {
  renderDeviceBars(); // page titles, icons and order are its tabs
  el.pagesList.innerHTML = "";
  for (const page of editor.layout.pages) {
    const li = document.createElement("li");
    li.className = `list-item ${page.id === editor.selectedPageId ? "active selected" : ""}`;
    attachPageDrag(li, page);

    const label = document.createElement("span");
    const badge = pageIconEmoji(page);
    label.textContent = `${badge ? badge + " " : ""}${page.title || page.id}${page.visible === false ? " · " + t("layout.pages.hidden") : ""}`;
    label.title = `[${page.id}] ${t(isEnergyPage(page) ? "layout.pages.kind_energy" : (isHousePage(page) ? "layout.pages.kind_house" : "layout.pages.kind_page"))}`;
    label.className = "list-item-label";
    li.appendChild(label);
    li.onclick = () => {
      editor.selectedPageId = page.id;
      editor.selectedWidgetId = null;
      renderAll();
    };

    const actions = document.createElement("span");
    actions.className = "row-actions";

    const renameBtn = document.createElement("button");
    renameBtn.type = "button";
    renameBtn.className = "row-icon-btn";
    renameBtn.title = t("layout.pages.rename");
    renameBtn.textContent = "✎";
    renameBtn.onclick = (ev) => {
      ev.stopPropagation();
      startInlinePageRename(li, label, page);
    };
    actions.appendChild(renameBtn);

    if (!isFixedPage(page)) {
      const dupBtn = document.createElement("button");
      dupBtn.type = "button";
      dupBtn.className = "row-icon-btn";
      dupBtn.title = t("layout.pages.duplicate");
      dupBtn.textContent = "⧉";
      dupBtn.setAttribute("aria-label", t("layout.pages.duplicate"));
      dupBtn.onclick = (ev) => {
        ev.stopPropagation();
        duplicatePage(page);
      };
      actions.appendChild(dupBtn);
    }

    const delBtn = document.createElement("button");
    delBtn.type = "button";
    delBtn.className = "row-icon-btn row-delete-btn";
    delBtn.title = t("layout.pages.delete") || "Delete";
    delBtn.textContent = "✕";
    delBtn.setAttribute("aria-label", t("layout.pages.delete") || "Delete");
    delBtn.onclick = (ev) => {
      ev.stopPropagation();
      editor.selectedPageId = page.id;
      deletePage();
    };
    actions.appendChild(delBtn);

    li.appendChild(actions);
    el.pagesList.appendChild(li);
  }
  renderPagesMini();
}

function startInlinePageRename(li, labelSpan, page) {
  if (!li || !page) return;
  const input = document.createElement("input");
  input.type = "text";
  input.className = "row-rename-input";
  input.value = page.title || page.id;
  input.maxLength = 63;

  const commit = (save) => {
    if (save) {
      const next = input.value.trim();
      page.title = next || page.id;
      if (isEnergyPage(page)) {
        applyEnergyPageConfig({ render: false });
      }
    }
    renderAll();
  };

  input.onkeydown = (e) => {
    if (e.key === "Enter") {
      e.preventDefault();
      commit(true);
    } else if (e.key === "Escape") {
      e.preventDefault();
      commit(false);
    }
  };
  input.onblur = () => commit(true);

  li.replaceChild(input, labelSpan);
  input.focus();
  input.select();
}

function renderPagesMini() {
  if (!el.pagesMiniList) return;
  el.pagesMiniList.innerHTML = "";
  for (const page of editor.layout.pages) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = `mini-page-btn ${page.id === editor.selectedPageId ? "active" : ""}`;
    if (page.id === editor.selectedPageId) button.setAttribute("aria-current", "page");
    const badge = pageIconEmoji(page);
    button.textContent = `${badge ? badge + " " : ""}${page.title || page.id}${page.visible === false ? " · " + t("layout.pages.hidden") : ""}`;
    button.title = `${page.title || page.id} [${page.id}]`;
    button.onclick = () => {
      editor.selectedPageId = page.id;
      editor.selectedWidgetId = null;
      renderAll();
    };
    el.pagesMiniList.appendChild(button);
  }
}

function renderPageIconOptions() {
  const select = document.getElementById("pageIconSelect");
  if (!select) return;
  const current = select.value;
  select.replaceChildren();
  const add = (value, text) => {
    const option = document.createElement("option");
    option.value = value;
    option.textContent = text;
    select.appendChild(option);
  };
  add("", t("page_icon.auto"));
  add("none", t("page_icon.none"));
  for (const item of PAGE_ICONS) add(item.key, `${item.emoji} ${t(`page_icon.${item.key}`)}`);
  select.value = current;
}

function renderPageEditor() {
  updateInspectorPanels();
  const page = selectedPage();
  if (!page) {
    el.pageTitleInput.value = "";
    el.pageTitleInput.disabled = true;
    el.applyPageBtn.disabled = true;
    if (el.energyPageOptions) {
      el.energyPageOptions.classList.add("hidden");
    }
    if (el.housePageOptions) {
      el.housePageOptions.classList.add("hidden");
    }
    return;
  }
  el.pageTitleInput.disabled = false;
  el.applyPageBtn.disabled = false;
  el.pageTitleInput.value = page.title || page.id;

  const energyPage = isEnergyPage(page);
  if (el.energyPageOptions) {
    el.energyPageOptions.classList.toggle("hidden", !energyPage);
  }
  if (el.housePageOptions) {
    el.housePageOptions.classList.toggle("hidden", !isHousePage(page));
  }
  if (isHousePage(page)) {
    normalizeHouseConfig(page);
    renderHouseOptions(page);
  }
  if (energyPage) {
    normalizeEnergyConfig(page);
    if (el.energySource) {
      el.energySource.value = page.energy.source || ENERGY_SOURCE_HA;
    }
    if (el.energyDetails) {
      el.energyDetails.value = page.energy.details === ENERGY_DETAILS_SIDE ? ENERGY_DETAILS_SIDE : "popup";
    }
    updateEnergySourceUi(page.energy.source);
    const inputs = getEnergyInputs();
    for (const key of ENERGY_ENTITY_KEYS) {
      if (inputs[key]) {
        inputs[key].value = page.energy[key] || "";
      }
    }
  }
}

function updateEnergySourceUi(source) {
  const checkedSource = ENERGY_SOURCES.has(source) ? source : ENERGY_SOURCE_HA;
  const isManual = checkedSource === ENERGY_SOURCE_MANUAL;
  if (el.energyManualOptions) {
    el.energyManualOptions.classList.toggle("hidden", !isManual);
  }
  if (el.energySourceHint) {
    el.energySourceHint.textContent = t(isManual ? "layout.energy.source_hint_manual" : "layout.energy.source_hint_ha");
  }
}

// "Panel follows": the page chosen in the editor is shown on the panel too (POST /api/navigate), off by default and
// remembered by this browser. Only a page the panel has (the saved layout) is sent, and only when the choice changes.
const FOLLOW_PAGE_KEY = "betta.editor.followPage";
let followPageSent = null;

function followPageEnabled() {
  return storageGet(FOLLOW_PAGE_KEY) === "1";
}

function syncPanelPage() {
  const id = editor.selectedPageId;
  if (!followPageEnabled() || !id) return;
  let saved = null;
  try { saved = savedLayoutSnapshot ? JSON.parse(savedLayoutSnapshot) : null; } catch (_) { saved = null; }
  if (!saved?.pages?.some(page => page?.id === id && page.visible !== false)) {
    if (followPageSent === id) followPageSent = null;
    return;
  }
  if (id === followPageSent) return;
  followPageSent = id;
  fetch("/api/navigate", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ page: id }) })
    .then(response => { if (!response.ok && followPageSent === id) followPageSent = null; })
    .catch(() => { if (followPageSent === id) followPageSent = null; });
}

function setFollowPage(on) {
  if (on) storageSet(FOLLOW_PAGE_KEY, "1");
  else storageRemove(FOLLOW_PAGE_KEY);
  followPageSent = null;
  syncPanelPage();
}

function addPage() {
  if (!requireLayoutCapacity({ pages: 1 })) return;
  layoutHistoryBoundary();
  const pageId = uniqueId("page", editor.layout.pages);
  const pageNumber = editor.layout.pages.length + 1;
  editor.layout.pages.push({
    id: pageId,
    title: t("layout.pages.new_title", { number: pageNumber }),
    widgets: [],
  });
  editor.selectedPageId = pageId;
  editor.selectedWidgetId = null;
  renderAll();
}

// Copies a normal page (all its tiles) right behind the original. Energy pages
// have no tiles of their own, so they are not duplicated.
function duplicatePage(page) {
  layoutHistoryBoundary();
  if (!page || isFixedPage(page)) return;
  if (page.widgets?.some(widget => widget.type === "camera_tile" && !cameraEditor.sourceSupported(widget.camera_source))) {
    setStatus(t("cam.unavailable"), true);
    return;
  }
  if (!requireLayoutCapacity({ pages: 1, widgets: page.widgets?.length || 0 })) return;
  if (editor.layout.pages.length >= maxPages()) {
    setStatus(t("layout.status.max_pages", { max: maxPages() }), true);
    return;
  }
  const copy = JSON.parse(JSON.stringify(page));
  copy.id = uniqueId("page", editor.layout.pages);
  copy.title = importedPageTitle(page.title || page.id, editor.layout.pages);
  const index = editor.layout.pages.indexOf(page);
  // Widget ids are unique across the whole layout (the panel rejects duplicates on save): give
  // every copied tile a new id. The copy joins the layout first with no tiles, and the tiles are
  // added back one by one, so createWidgetIdForPage() also sees the ids already given out here.
  const widgets = Array.isArray(copy.widgets) ? copy.widgets : [];
  copy.widgets = [];
  editor.layout.pages.splice(index + 1, 0, copy);
  for (const widget of widgets) {
    widget.id = createWidgetIdForPage(copy, widget.type);
    copy.widgets.push(widget);
  }
  editor.selectedPageId = copy.id;
  editor.selectedWidgetId = null;
  renderAll();
  setStatus(t("layout.status.duplicated", { name: copy.title }));
}

function normalizeHouseConfig(page) {
  if (!page || !isHousePage(page)) return;
  if (!page.house || typeof page.house !== "object" || Array.isArray(page.house)) page.house = { rooms: [] };
  if (!Array.isArray(page.house.rooms)) page.house.rooms = [];
  page.house.rooms = page.house.rooms
    .filter((room) => room && typeof room.entity_id === "string" && room.entity_id)
    .slice(0, 32)
    .map((room) => ({
      name: String(room.name || room.entity_id),
      floor: String(room.floor || ""),
      entity_id: room.entity_id,
      room_entities: Array.isArray(room.room_entities) ? room.room_entities.slice(0, 7) : [],
      ...(ROOM_EXTRA_MODES.includes(room.room_extra_mode) && room.room_extra_mode !== "default" && room.room_extra_entity_id
        ? { room_extra_mode: room.room_extra_mode, room_extra_entity_id: String(room.room_extra_entity_id) } : {}),
    }));
  for (const room of page.house.rooms) normalizeRoomExtra(room, room.entity_id, room.room_entities);
  page.widgets = [];
}

function addHousePage() {
  if (!requireLayoutCapacity({ pages: 1 })) return;
  layoutHistoryBoundary();
  if (editor.layout.pages.length >= maxPages()) {
    setStatus(t("layout.status.max_pages", { max: maxPages() }), true);
    return;
  }
  const pageId = uniqueId("house", editor.layout.pages);
  editor.layout.pages.push({
    id: pageId,
    type: HOUSE_PAGE_TYPE,
    title: t("layout.pages.house_title"),
    house: { rooms: [] },
    widgets: [],
  });
  editor.selectedPageId = pageId;
  editor.selectedWidgetId = null;
  renderAll();
  void importHouseRooms();
}

// A room discovery the panel still holds from an earlier import is reused for this long, so
// importing again (house page, then a room, or a second try) does not read every entity of every
// area from Home Assistant again (459 entities in 17 areas took about 24 s on a paneljc).
const ROOM_ITEMS_MAX_AGE_MS = 3 * 60 * 1000;

// Entities of the house's areas from the panel's Home Assistant discovery (pseudo domain "room"),
// all of them or, with search, those of the areas whose name contains it.
async function fetchAllRoomItems({ search = "", maxAgeMs = ROOM_ITEMS_MAX_AGE_MS } = {}) {
  const url = "/api/ha/light_entities?" + new URLSearchParams(search ? { domain: "room", search } : { domain: "room" });
  let refresh = false;
  let refreshed = false;
  const revision = haAccess.revision;
  for (let poll = 0; poll < 120; poll++) {
    if (revision !== haAccess.revision) throw new Error(t("common.request_failed"));
    const data = await apiGet(url + (refresh ? "&refresh=1" : ""));
    if (refresh) {
      refresh = false;
      refreshed = true;
    }
    if (data.pending !== true && data.status === "ready") {
      if (!refreshed && Number(data.age_ms) > maxAgeMs) {
        refresh = true;
        continue;
      }
      // The registry answer (areas, floors) can arrive a moment after the items.
      if (!Array.isArray(data.areas) || !data.areas.length) {
        const again = await apiGet(url);
        if (Array.isArray(again.areas)) data.areas = again.areas;
      }
      return {
        items: normalizeEntityPickerItems(data.items, "room"),
        areas: new Map((data.areas || []).map((a) => [a.name, a])),
        ageMs: refreshed ? 0 : Number(data.age_ms) || 0,
      };
    }
    if (data.status === "disconnected") throw new Error(t("entity_picker.disconnected"));
    await new Promise((resolve) => setTimeout(resolve, 900));
  }
  throw new Error(t("entity_picker.pending"));
}

async function importHouseRooms() {
  const page = selectedPage();
  if (!isHousePage(page)) return;
  const setHouseStatus = (text) => {
    if (el.houseStatus) el.houseStatus.textContent = text;
  };
  setHouseStatus(t("house.importing"));
  let items;
  let areas = new Map();
  let ageMs = 0;
  try {
    ({ items, areas, ageMs } = await fetchAllRoomItems());
  } catch (error) {
    setHouseStatus(String(error.message || error));
    return;
  }
  const byRoom = new Map();
  const floorOf = new Map();
  for (const item of items) {
    if (!item.room) continue;
    if (!byRoom.has(item.room)) byRoom.set(item.room, []);
    byRoom.get(item.room).push(item);
    if (item.floor) floorOf.set(item.room, item.floor);
  }
  const existing = new Map(page.house.rooms.map((room) => [room.name, room]));
  const rooms = [];
  const roomExtraCleared = [];
  for (const [name, entries] of byRoom) {
    const info = areas.get(name);
    const fill = roomCardFill(entries, name, info);
    const cat = roomCardCategories(entries, name);
    // Rooms without a temperature, window/door sensor or light are not worth a card.
    if (!cat.temperature.length && !cat.contact.length && !cat.light.length && !cat.climate.length) continue;
    const previous = existing.get(name);
    const imported = {
      name,
      level: info && Number.isFinite(info.floor_level) ? info.floor_level : 0,
      floor: previous ? previous.floor : ((info && info.floor) || floorOf.get(name) || ""),
      entity_id: fill.primary,
      room_entities: fill.extras,
    };
    // A chosen extra field survives the import while its entity is still part of the room; otherwise it is cleared.
    if (previous && previous.room_extra_mode) {
      imported.room_extra_mode = previous.room_extra_mode;
      imported.room_extra_entity_id = previous.room_extra_entity_id;
      if (normalizeRoomExtra(imported, imported.entity_id, imported.room_entities)) roomExtraCleared.push(name);
    }
    rooms.push(imported);
  }
  // Keep the order of rooms the user already arranged, new ones after them; floors stay together.
  const order = new Map(page.house.rooms.map((room, index) => [room.name, index]));
  // Like the house: the top floor first, the basement last (floor level from Home Assistant, descending).
  rooms.sort((a, b) => (order.has(a.name) ? order.get(a.name) : 999) - (order.has(b.name) ? order.get(b.name) : 999) ||
    b.level - a.level || a.floor.localeCompare(b.floor) || a.name.localeCompare(b.name));
  for (const room of rooms) delete room.level;
  page.house.rooms = rooms.slice(0, 32);
  const minutes = Math.round(ageMs / 60000);
  setHouseStatus(t("house.imported", { count: page.house.rooms.length }) +
    (minutes >= 1 ? " " + t("house.imported_cached", { minutes }) : "") +
    (roomExtraCleared.length ? ` ${t("layout.inspector.room_extra_cleared")} (${roomExtraCleared.join(", ")})` : ""));
  renderAll();
}

function renderHouseOptions(page) {
  if (!el.houseRoomList) return;
  el.houseRoomList.innerHTML = "";
  page.house.rooms.forEach((room, index) => {
    const row = document.createElement("div");
    row.className = "house-room-row";
    row.style.cssText = "display:flex;gap:6px;margin:4px 0;align-items:center";
    const floor = document.createElement("input");
    floor.type = "text";
    floor.value = room.floor;
    floor.placeholder = t("house.floor");
    floor.style.width = "16%";
    floor.onchange = () => {
      room.floor = floor.value.trim();
      renderCanvas();
      markDirty();
    };
    const name = document.createElement("input");
    name.type = "text";
    name.value = room.name;
    name.onchange = () => {
      room.name = name.value.trim() || room.entity_id;
      renderCanvas();
      markDirty();
    };
    name.style.width = "auto";
    // The room's main sensor (temperature): editable, marked when Home Assistant does not know it.
    const sensor = document.createElement("input");
    sensor.type = "text";
    sensor.value = room.entity_id || "";
    sensor.setAttribute("list", "sensorEntityOptions");
    sensor.placeholder = t("house.sensor_placeholder");
    sensor.style.flex = "1 1 100%";
    sensor.style.minWidth = "0";
    const markMissing = () => {
      const missing = (editor.haDiagnostics?.names || []).includes(sensor.value.trim());
      sensor.style.borderColor = missing ? "#d9534f" : "";
      sensor.title = missing ? t("house.sensor_missing") : "";
    };
    markMissing();
    sensor.onchange = () => {
      room.entity_id = sensor.value.trim();
      markMissing();
      renderCanvas();
      markDirty();
    };
    const remove = document.createElement("button");
    remove.type = "button";
    remove.className = "btn small";
    remove.textContent = "\u00d7";
    remove.onclick = () => {
      page.house.rooms.splice(index, 1);
      renderAll();
    };
    const move = (delta) => {
      const target = index + delta;
      if (target < 0 || target >= page.house.rooms.length) return;
      [page.house.rooms[index], page.house.rooms[target]] = [page.house.rooms[target], page.house.rooms[index]];
      renderAll();
    };
    const up = document.createElement("button");
    up.type = "button";
    up.className = "btn small";
    up.textContent = "\u2191";
    up.onclick = () => move(-1);
    const down = document.createElement("button");
    down.type = "button";
    down.className = "btn small";
    down.textContent = "\u2193";
    down.onclick = () => move(1);
    row.style.flexWrap = "wrap";
    name.style.flex = "1";
    // The extra field of this room's card: a mode and an entity the room already has.
    const extraMode = document.createElement("select");
    extraMode.title = t("layout.inspector.room_extra");
    for (const [value, key] of [["default", "room_extra_default"], ["humidity", "room_extra_humidity"],
      ["cover", "room_extra_cover"], ["media_player", "room_extra_media"]]) {
      const option = document.createElement("option");
      option.value = value;
      option.textContent = t(`layout.inspector.${key}`);
      extraMode.appendChild(option);
    }
    const extraEntity = document.createElement("select");
    const fillExtraEntity = () => {
      const mode = extraMode.value;
      const candidates = roomExtraCandidates(mode, room.entity_id, room.room_entities);
      extraEntity.innerHTML = "";
      for (const id of candidates) {
        const option = document.createElement("option");
        option.value = id;
        option.textContent = id;
        extraEntity.appendChild(option);
      }
      if (candidates.includes(room.room_extra_entity_id)) extraEntity.value = room.room_extra_entity_id;
      extraEntity.disabled = candidates.length === 0;
      extraEntity.classList.toggle("hidden", mode === "default");
      extraEntity.title = mode !== "default" && candidates.length === 0
        ? t(`layout.inspector.room_extra_none_${ROOM_EXTRA_NONE_KEYS[mode]}`) : "";
    };
    extraMode.value = ROOM_EXTRA_MODES.includes(room.room_extra_mode) ? room.room_extra_mode : "default";
    fillExtraEntity();
    const saveExtra = () => {
      applyRoomExtra(room, extraMode.value, extraEntity.value, room.entity_id, room.room_entities);
      renderCanvas();
      markDirty();
    };
    extraMode.onchange = () => { fillExtraEntity(); saveExtra(); };
    extraEntity.onchange = saveExtra;
    extraMode.style.flex = "1 1 40%";
    extraEntity.style.flex = "1 1 50%";
    row.append(floor, name, up, down, remove, sensor, extraMode, extraEntity);
    el.houseRoomList.appendChild(row);
  });
  if (el.houseStatus && !el.houseStatus.textContent) {
    el.houseStatus.textContent = t("house.count", { count: page.house.rooms.length });
  }
}

function addEnergyPage() {
  if (!requireLayoutCapacity({ pages: 1 })) return;
  layoutHistoryBoundary();
  const pageId = uniqueId("energy", editor.layout.pages);
  editor.layout.pages.push({
    id: pageId,
    type: ENERGY_PAGE_TYPE,
    title: t("layout.pages.energy_title"),
    energy: defaultEnergyConfig(),
    widgets: [],
  });
  editor.selectedPageId = pageId;
  editor.selectedWidgetId = null;
  renderAll();
  void loadEnergyPreview();
}

function deletePage() {
  layoutHistoryBoundary();
  if (!editor.layout.pages.length || !editor.selectedPageId) return;
  const page = editor.layout.pages.find((p) => p.id === editor.selectedPageId);
  if (!page) return;
  const name = page.title || page.id;
  if (!window.confirm(t("layout.pages.confirm_delete", { name }))) return;
  editor.layout.pages = editor.layout.pages.filter((p) => p.id !== editor.selectedPageId);
  editor.selectedPageId = editor.layout.pages[0]?.id || null;
  editor.selectedWidgetId = null;
  renderAll();
  offerUndo(t("layout.pages.deleted_undo", { name }), () => layoutHistoryStep(-1));
}

function applyPageName() {
  const page = selectedPage();
  if (!page) return;
  const nextTitle = el.pageTitleInput.value.trim();
  page.title = nextTitle || page.id;
  if (isEnergyPage(page)) {
    applyEnergyPageConfig({ render: false });
  }
  renderAll();
}

function applyEnergyPageConfig(options = {}) {
  const page = selectedPage();
  if (!isEnergyPage(page)) return false;
  normalizeEnergyConfig(page);
  const selectedSource = (el.energySource?.value || page.energy.source || ENERGY_SOURCE_HA).trim();
  page.energy.source = ENERGY_SOURCES.has(selectedSource) ? selectedSource : ENERGY_SOURCE_HA;
  const inputs = getEnergyInputs();
  for (const key of ENERGY_ENTITY_KEYS) {
    page.energy[key] = (inputs[key]?.value || "").trim();
  }
  if ((el.energyDetails?.value || "") === ENERGY_DETAILS_SIDE) page.energy.details = ENERGY_DETAILS_SIDE;
  else delete page.energy.details;
  updateEnergySourceUi(page.energy.source);
  if (options.render !== false) {
    renderAll();
  }
  if (page.energy.source === ENERGY_SOURCE_HA) {
    void loadEnergyPreview();
  }
  return true;
}
