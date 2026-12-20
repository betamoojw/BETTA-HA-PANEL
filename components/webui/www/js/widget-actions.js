/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
function validateLayoutStructure(layout, { stored = false } = {}) {
  if (!layout || !Array.isArray(layout.pages)) throw new Error(t("layout.status.invalid_json"));
  const pageLimit = stored ? (editor.appMaxPagesCapacity || pageLimitForWidth(Math.max(editor.appScreenW || CANVAS_WIDTH, editor.appScreenH || 0))) : maxPages();
  if (layout.pages.length > pageLimit) throw new Error(t("layout.status.max_pages", { max: pageLimit }));
  const pages = new Set(), widgets = new Set();
  const validId = (id) => typeof id === "string" && id.length > 0 && !id.includes("\0") && layoutJsonBytes(id) < 32;
  for (const page of layout.pages) {
    if (!page || typeof page !== "object" || !validId(page.id) || pages.has(page.id)) {
      throw new Error(t("layout.status.invalid_ids"));
    }
    pages.add(page.id);
    if (page.visible !== undefined && typeof page.visible !== "boolean") {
      throw new Error(t("layout.status.invalid_json"));
    }
    if (page.widgets === undefined) page.widgets = [];
    if (!Array.isArray(page.widgets)) throw new Error(t("layout.status.invalid_json"));
    if (page.widgets.length > maxWidgetsPerPage()) throw new Error(t("layout.status.max_widgets_page", { max: maxWidgetsPerPage() }));
    for (const widget of page.widgets) {
      if (!widget || !validId(widget.id) || widgets.has(widget.id) || typeof widget.type !== "string") {
        throw new Error(t("layout.status.invalid_ids"));
      }
      widgets.add(widget.id);
    }
  }
  const totalLimit = stored ? Math.min(224, pageLimit * maxWidgetsPerPage()) : maxWidgetsTotal();
  if (widgets.size > totalLimit) throw new Error(t("layout.status.max_widgets_total", { max: totalLimit }));
}

// Mirror the API's projection cleanup for the stored JSON budget. A newly added
// portrait card has no landscape alias; its current rect is a conservative byte
// estimate until firmware clamps the new landscape placement.
function layoutStoredBytes(layout) {
  const stored = JSON.parse(JSON.stringify(layout));
  for (const page of stored.pages) for (const widget of page.widgets || []) {
    if (stored.orientation === "portrait") {
      widget.portrait_rect = { ...widget.rect };
      if (widget.landscape_rect) widget.rect = widget.landscape_rect;
    }
    delete widget.landscape_rect;
  }
  delete stored.orientation;
  delete stored.canvas_w;
  delete stored.canvas_h;
  return layoutJsonBytes(JSON.stringify(stored));
}

function transferWidget(sourcePageId, widgetId, targetPageId, mode) {
  if (layoutOrientationStale()) throw new Error(t("layout.capacity.rotated"));
  if (!["copy", "move"].includes(mode)) throw new Error(t("layout.transfer.invalid_target"));
  const source = editor.layout?.pages?.find((page) => page.id === sourcePageId);
  const target = editor.layout?.pages?.find((page) => page.id === targetPageId);
  const original = source?.widgets?.find((widget) => widget.id === widgetId);
  if (!original || !target || isFixedPage(source) || isFixedPage(target) || source === target) {
    throw new Error(t("layout.transfer.invalid_target"));
  }
  if (mode === "copy" && original.type === "camera_tile" && !cameraEditor.sourceSupported(original.camera_source)) {
    throw new Error(t("cam.unavailable"));
  }
  const candidate = JSON.parse(JSON.stringify(editor.layout));
  const from = candidate.pages.find((page) => page.id === sourcePageId);
  const to = candidate.pages.find((page) => page.id === targetPageId);
  const copy = JSON.parse(JSON.stringify(original));
  if (mode === "copy") copy.id = createWidgetIdForPage(target, copy.type);
  copy.rect = clampRectToCanvas(copy.rect || {}, widgetSizeType(copy));
  copy.rect = { ...copy.rect, ...findFreeSpot(to, copy.rect.w, copy.rect.h) };
  if (candidate.orientation === "portrait") copy.portrait_rect = { ...copy.rect };
  else if (mode === "copy") delete copy.portrait_rect; // Let firmware place the independent portrait copy.
  if (mode === "move") from.widgets = from.widgets.filter((widget) => widget.id !== widgetId);
  to.widgets.push(copy);
  normalizeLayoutWidgets(candidate);
  validateLayoutStructure(candidate);
  const bytes = layoutStoredBytes(candidate);
  if (bytes > MAX_LAYOUT_BYTES) throw new Error(t("layout.status.too_large", { size: bytes, max: MAX_LAYOUT_BYTES }));
  const overlaps = to.widgets.some((widget) => widget !== copy && widget.rect &&
    copy.rect.x < widget.rect.x + widget.rect.w && copy.rect.x + copy.rect.w > widget.rect.x &&
    copy.rect.y < widget.rect.y + widget.rect.h && copy.rect.y + copy.rect.h > widget.rect.y);
  layoutHistoryBoundary();
  editor.layout = candidate;
  editor.selectedPageId = targetPageId;
  editor.selectedWidgetId = copy.id;
  editor.widgetFilter = "";
  if (el.widgetSearchInput) el.widgetSearchInput.value = "";
  renderAll();
  setStatus(t(overlaps ? "layout.transfer.overlap" : mode === "move" ? "layout.transfer.moved" : "layout.transfer.copied",
    { name: original.title || original.id, page: target.title || target.id }));
  return copy;
}

function focusSelectedWidgetAction() {
  const button = [...document.querySelectorAll(".widget-actions-toggle")]
    .find((node) => node.dataset.widgetId === editor.selectedWidgetId);
  button?.focus({ preventScroll: true });
}

let widgetActions = null;
let widgetTransfer = null;

function closeWidgetActions(restoreFocus = false) {
  const menu = document.getElementById("widgetActionsMenu");
  if (menu) menu.classList.add("hidden");
  const anchor = widgetActions?.anchor;
  anchor?.setAttribute("aria-expanded", "false");
  if (restoreFocus && anchor?.isConnected) anchor.focus();
  widgetActions = null;
}

function openWidgetActions(pageId, widgetId, anchor, point) {
  const menu = document.getElementById("widgetActionsMenu");
  if (!menu) return;
  if (widgetActions?.anchor === anchor && !point) { closeWidgetActions(true); return; }
  closeWidgetActions();
  const page = editor.layout?.pages?.find((item) => item.id === pageId);
  if (isFixedPage(page) || !page?.widgets?.some((widget) => widget.id === widgetId)) return;
  layoutHistoryBoundary();
  widgetActions = { pageId, widgetId, anchor };
  menu.setAttribute("aria-label", t("layout.transfer.actions"));
  menu.replaceChildren();
  const targets = editor.layout.pages.filter((item) => item !== page && !isFixedPage(item));
  for (const [key, action] of [
    ["layout.widgets.duplicate", () => {
      editor.selectedPageId = pageId;
      duplicateWidget(widgetId);
      focusSelectedWidgetAction();
    }],
    ["layout.transfer.copy", () => openWidgetTransfer(pageId, widgetId, "copy", anchor)],
    ["layout.transfer.move", () => openWidgetTransfer(pageId, widgetId, "move", anchor)],
  ]) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "widget-action-item";
    button.setAttribute("role", "menuitem");
    button.textContent = t(key);
    button.disabled = key !== "layout.widgets.duplicate" && targets.length === 0;
    button.onclick = () => { closeWidgetActions(); action(); };
    menu.appendChild(button);
  }
  menu.classList.remove("hidden");
  anchor?.setAttribute("aria-expanded", "true");
  const rect = anchor?.getBoundingClientRect() || {};
  menu.style.left = `${Math.max(8, Math.min(point?.x ?? rect.left ?? 8, window.innerWidth - menu.offsetWidth - 8))}px`;
  menu.style.top = `${Math.max(8, Math.min(point?.y ?? rect.bottom ?? 8, window.innerHeight - menu.offsetHeight - 8))}px`;
  menu.querySelector("button:not(:disabled)")?.focus({ preventScroll: true });
}

function closeWidgetTransfer() {
  const dialog = document.getElementById("widgetTransferDialog");
  if (dialog) dialog.classList.add("hidden");
  const anchor = widgetTransfer?.anchor;
  widgetTransfer = null;
  if (anchor?.isConnected) anchor.focus();
  else focusSelectedWidgetAction();
}

function openWidgetTransfer(pageId, widgetId, mode, anchor = document.activeElement) {
  const source = editor.layout.pages.find((page) => page.id === pageId);
  const widget = source?.widgets?.find((item) => item.id === widgetId);
  const dialog = document.getElementById("widgetTransferDialog");
  const select = document.getElementById("widgetTransferPage");
  if (!widget || !dialog || !select) return;
  widgetTransfer = { pageId, widgetId, mode, anchor };
  document.getElementById("widgetTransferTitle").textContent = t(mode === "move" ? "layout.transfer.move" : "layout.transfer.copy");
  document.getElementById("widgetTransferName").textContent = widget.title || widget.id;
  document.getElementById("widgetTransferPageLabel").textContent = t("layout.transfer.target");
  document.getElementById("widgetTransferCancel").textContent = t("layout.transfer.cancel");
  document.getElementById("widgetTransferConfirm").textContent = t(mode === "move" ? "layout.transfer.move_button" : "layout.transfer.copy_button");
  document.getElementById("widgetTransferError").textContent = "";
  select.replaceChildren();
  for (const page of editor.layout.pages.filter((page) => page !== source && !isFixedPage(page))) {
    const option = document.createElement("option");
    option.value = page.id;
    option.textContent = page.title || page.id;
    select.appendChild(option);
  }
  document.getElementById("widgetTransferConfirm").disabled = select.options.length === 0;
  dialog.classList.remove("hidden");
  select.focus();
}

function bindWidgetActions() {
  document.getElementById("widgetTransferCancel")?.addEventListener("click", closeWidgetTransfer);
  document.getElementById("widgetTransferConfirm")?.addEventListener("click", () => {
    if (!widgetTransfer) return;
    try {
      const { pageId, widgetId, mode } = widgetTransfer;
      transferWidget(pageId, widgetId, document.getElementById("widgetTransferPage").value, mode);
      closeWidgetTransfer();
    } catch (err) {
      document.getElementById("widgetTransferError").textContent = err.message;
    }
  });
  document.getElementById("widgetTransferDialog")?.addEventListener("click", (event) => {
    if (event.target.id === "widgetTransferDialog") closeWidgetTransfer();
  });
  document.addEventListener("click", (event) => {
    if (!event.target.closest?.("#widgetActionsMenu, .widget-actions-toggle")) closeWidgetActions();
  });
  document.addEventListener("keydown", (event) => {
    if (widgetTransfer) {
      if (event.key === "Escape") { event.preventDefault(); closeWidgetTransfer(); }
      if (event.key === "Tab") {
        const controls = [...document.getElementById("widgetTransferDialog").querySelectorAll("select, button:not(:disabled)")];
        const next = (controls.indexOf(document.activeElement) + (event.shiftKey ? -1 : 1) + controls.length) % controls.length;
        event.preventDefault(); controls[next]?.focus();
      }
      return;
    }
    if (!widgetActions) return;
    if (event.key === "Escape") { event.preventDefault(); closeWidgetActions(true); }
    else if (["ArrowDown", "ArrowUp", "Home", "End"].includes(event.key)) {
      const buttons = [...document.getElementById("widgetActionsMenu").querySelectorAll("button:not(:disabled)")];
      const direction = event.key === "ArrowUp" ? -1 : 1;
      const index = event.key === "Home" ? 0 : event.key === "End" ? buttons.length - 1 :
        (buttons.indexOf(document.activeElement) + direction + buttons.length) % buttons.length;
      event.preventDefault(); buttons[index]?.focus();
    } else if (event.key === "Tab") closeWidgetActions();
  });
  window.addEventListener?.("resize", () => closeWidgetActions());
  document.addEventListener("scroll", () => closeWidgetActions(), true);
}

// First free position (scanning row by row in grid steps) where a new tile of
// the given size overlaps no existing tile; falls back to the top left corner.
function findFreeSpot(page, w, h) {
  const rects = (page?.widgets || []).map((widget) => widget.rect).filter(Boolean);
  const overlaps = (x, y) => rects.some((r) => x < r.x + r.w && x + w > r.x && y < r.y + r.h && y + h > r.y);
  for (let y = GRID; y + h <= CANVAS_HEIGHT; y += GRID) {
    for (let x = GRID; x + w <= CANVAS_WIDTH; x += GRID) {
      if (!overlaps(x, y)) return { x, y };
    }
  }
  // No free space: cascade the new tile so it does not hide the previous ones completely.
  const step = (rects.length % 8) * GRID;
  return {
    x: Math.max(0, Math.min(20 + step, CANVAS_WIDTH - w)),
    y: Math.max(0, Math.min(20 + step, CANVAS_HEIGHT - h)),
  };
}

function addWidget(type, options = {}) {
  if (type === "camera_tile" && !cameraEditor.sourceSupported(options.cameraSource)) {
    setStatus(t("cam.unavailable"), true);
    return null;
  }
  layoutHistoryBoundary();
  const page = selectedPage();
  if (!page) return;
  if (!requireLayoutCapacity({ widgets: 1, page })) return null;
  if (isFixedPage(page)) {
    setStatus(t("layout.status.energy_page_only"), true);
    return null;
  }
  const sliderDomain = DEFAULT_SLIDER_ENTITY_DOMAIN;
  const id = createWidgetIdForPage(page, type);
  const entityId = typeof options.entityId === "string"
    ? options.entityId
    : type === "solar_forecast"
      ? DEFAULT_SOLCAST_ENTITIES.remaining
      : pickDefaultEntityForWidgetType(type, sliderDomain);
  const secondaryEntityId = type === "heating_tile" ? pickDefaultSecondaryEntity("heating_tile", "sensor") : "";
  const defaultW = type === "air_quality_tile" ? 360
      : type === "solar_forecast" ? 460
      : type === "car_widget" ? 280
      : type === "wallbox_evcc" ? 360
      : type === "bambu_printer" ? 360
      : type === "energy_timeline" ? 420
      : type === "energy_price_forecast" ? 460
      : type === "parqet_portfolio" ? 360
      : type === "stock_quotes" ? 340
      : type === "todo_list" ? 360
      : type === "media_player" ? 360
      : type === "sonos_favorites" ? 360
      : type === "cover_tile" ? 360
      : (type === "scene_tile" || type === "binary_tile" || type === "select_tile" || type === "datetime_tile") ? 260
      : type === "alarm_panel" ? CANVAS_WIDTH - 40
      : (type === "lock_tile" || type === "alarm_tile") ? 300
      : type === "room_tile" ? 400
      : type === "climate_tile" ? 320
      : type === "contact_tile" ? 240
      : type === "camera_tile" ? 360
      : type === "fan_tile" ? 360
      : type === "vacuum_tile" ? 360
      : (type === "light_tile" || type === "heating_tile" || type === "weather_tile" || type === "empty_tile") ? 300
      : 220;
  const defaultH = type === "air_quality_tile" ? 240
      : type === "solar_forecast" ? 250
      : type === "car_widget" ? 340
      : type === "wallbox_evcc" ? 300
      : type === "bambu_printer" ? 420
      : type === "energy_timeline" ? 260
      : type === "energy_price_forecast" ? 250
      : type === "parqet_portfolio" ? 330
      : type === "stock_quotes" ? 300
      : type === "todo_list" ? 360
      : type === "media_player" ? 280
      : type === "sonos_favorites" ? 300
      : type === "fan_tile" ? 90
      : type === "camera_tile" ? 240
      : type === "contact_tile" ? 80
      : type === "alarm_panel" ? CANVAS_HEIGHT - 40
      : (type === "select_tile" || type === "lock_tile" || type === "alarm_tile" || type === "datetime_tile") ? 100
      : (type === "scene_tile" || type === "binary_tile") ? 90
      : type === "room_tile" ? 200
      : type === "climate_tile" ? 260
      : type === "cover_tile" ? 90
      : type === "vacuum_tile" ? 300
      : (type === "light_tile" || type === "heating_tile" || type === "weather_tile" || type === "empty_tile") ? 260
      : 120;
  const sizeType = widgetSizeType({ type, display_mode: options.displayMode });
  const sized = clampRectToCanvas({ x: 20, y: 20, w: defaultW, h: defaultH }, sizeType);
  const spot = findFreeSpot(page, sized.w, sized.h);
  const rect = clampRectToCanvas({ x: spot.x, y: spot.y, w: sized.w, h: sized.h }, sizeType);

  const widget = {
    id,
    type,
    title:
      typeof options.title === "string" && options.title.trim() ? options.title.trim() : entityFriendlyName(entityId) || id,
    entity_id: entityId,
    secondary_entity_id: secondaryEntityId,
    rect,
  };
  if (options.binding) widget.binding = { ...options.binding };
  if (typeof options.displayMode === "string" && options.displayMode) {
    widget.display_mode = options.displayMode;
  }
  autoGaugeName(widget);
  if (type === "slider") {
    widget.slider_entity_domain = DEFAULT_SLIDER_ENTITY_DOMAIN;
    widget.slider_direction = String(entityId || "").startsWith("cover.") ? "bottom_to_top" : DEFAULT_SLIDER_DIRECTION;
    widget.slider_accent_color = DEFAULT_SLIDER_ACCENT_COLOR;
  }
  if (type === "button") {
    widget.button_mode = DEFAULT_BUTTON_MODE;
    widget.button_accent_color = DEFAULT_BUTTON_ACCENT_COLOR;
  }
  if (type === "graph") {
    widget.graph_line_color = DEFAULT_GRAPH_LINE_COLOR;
    widget.graph_time_window_min = DEFAULT_GRAPH_TIME_WINDOW_MIN;
  }
  if (type === "solar_forecast") {
    widget.title = typeof options.title === "string" && options.title.trim() ? options.title.trim() : t("titles.solar");
    widget.forecast_today_entity_id = DEFAULT_SOLCAST_ENTITIES.today;
    widget.forecast_tomorrow_entity_id = DEFAULT_SOLCAST_ENTITIES.tomorrow;
    widget.forecast_day_3_entity_id = DEFAULT_SOLCAST_ENTITIES.day3;
    widget.forecast_day_4_entity_id = DEFAULT_SOLCAST_ENTITIES.day4;
    widget.forecast_day_5_entity_id = DEFAULT_SOLCAST_ENTITIES.day5;
    widget.forecast_day_6_entity_id = DEFAULT_SOLCAST_ENTITIES.day6;
    widget.forecast_day_7_entity_id = DEFAULT_SOLCAST_ENTITIES.day7;
    widget.solar_forecast_bar_orientation = DEFAULT_SOLAR_FORECAST_BAR_ORIENTATION;
  }
  if (type === "car_widget") {
    widget.title = typeof options.title === "string" && options.title.trim() ? options.title.trim() : t("titles.car");
    widget.secondary_entity_id = "";
    widget.tertiary_entity_id = "";
  }
  if (type === "bambu_printer") {
    widget.title = typeof options.title === "string" && options.title.trim() ? options.title.trim() : t("titles.printer");
  }
  if (type === "room_tile") {
    widget.secondary_entity_id = undefined;
    delete widget.secondary_entity_id;
    widget.room_entities = Array.isArray(options.roomEntities) ? options.roomEntities.slice(0, 7) : [];
  }
  if (type === "vacuum_tile") {
    const battery = suggestVacuumBatterySensor(entityId);
    if (battery) widget.battery_entity_id = battery;
  }
  if (type === "sonos_favorites") {
    widget.title = typeof options.title === "string" && options.title.trim() ? options.title.trim() : t("titles.sonos");
    widget.secondary_entity_id = DEFAULT_SONOS_FAVORITES_SENSOR;
  }

  if(type==="camera_tile"&&options.cameraSource){widget.camera_source=options.cameraSource;widget.camera_live=true;widget.entity_id="";}
  page.widgets.push(widget);
  editor.selectedWidgetId = id;
  renderAll();
  return widget;
}

// Where a copy of `rect` goes on `page`: right of the original, else below it, else the first free
// spot (findFreeSpot() cascades when the page is full).
function duplicateWidgetSpot(page, rect) {
  const rects = (page?.widgets || []).map((widget) => widget.rect).filter(Boolean);
  const free = (x, y) => x >= 0 && y >= 0 && x + rect.w <= CANVAS_WIDTH && y + rect.h <= CANVAS_HEIGHT &&
    !rects.some((r) => x < r.x + r.w && x + rect.w > r.x && y < r.y + r.h && y + rect.h > r.y);
  for (const [x, y] of [[rect.x + rect.w + GRID, rect.y], [rect.x, rect.y + rect.h + GRID]]) {
    if (free(x, y)) return { x, y };
  }
  return findFreeSpot(page, rect.w, rect.h);
}

// Copies a widget with all its settings onto the same page, next to the original, and selects the copy.
function duplicateWidget(widgetId = editor.selectedWidgetId) {
  layoutHistoryBoundary();
  const page = selectedPage();
  const widget = page?.widgets?.find((w) => w.id === widgetId);
  if (!page || !widget || isFixedPage(page)) return null;
  if (widget.type === "camera_tile" && !cameraEditor.sourceSupported(widget.camera_source)) {
    setStatus(t("cam.unavailable"), true);
    return null;
  }
  if (!requireLayoutCapacity({ widgets: 1, page })) return null;
  if (page.widgets.length >= MAX_WIDGETS_PER_PAGE) {
    setStatus(t("layout.status.max_widgets_page", { max: MAX_WIDGETS_PER_PAGE }), true);
    return null;
  }
  const copy = JSON.parse(JSON.stringify(widget));
  copy.id = createWidgetIdForPage(page, copy.type);
  const rect = copy.rect || { x: 0, y: 0, w: 120, h: 120 };
  copy.rect = { ...rect, ...duplicateWidgetSpot(page, rect) };
  page.widgets.splice(page.widgets.indexOf(widget) + 1, 0, copy);
  editor.selectedWidgetId = copy.id;
  renderAll();
  setStatus(t("layout.status.widget_duplicated", { name: widgetDisplayLabel(copy) }));
  return copy;
}

function deleteWidget() {
  layoutHistoryBoundary();
  const page = selectedPage();
  if (!page || !editor.selectedWidgetId) return;
  const widget = page.widgets.find((w) => w.id === editor.selectedWidgetId);
  if (!widget) return;
  const name = widgetDisplayLabel(widget);
  if (!window.confirm(t("layout.widgets.confirm_delete", { name }))) return;
  page.widgets = page.widgets.filter((w) => w.id !== editor.selectedWidgetId);
  editor.selectedWidgetId = null;
  renderAll();
  offerUndo(t("layout.widgets.deleted_undo", { name }), () => layoutHistoryStep(-1));
}
