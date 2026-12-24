/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Canvas rendering, widget selection, drag and resize, and editor refresh.
 */
function deselectWidget() {
  if (!editor.selectedWidgetId) return;
  editor.selectedWidgetId = null;
  renderWidgets();
  renderInspector();
  renderCanvas();
}

function geometryStyle(node, rect) {
  node.style.left = `${rect.x}px`;
  node.style.top = `${rect.y}px`;
  node.style.width = `${rect.w}px`;
  node.style.height = `${rect.h}px`;
}

function selectWidgetLive(widgetId, selectedBox) {
  editor.selectedWidgetId = widgetId;
  document.querySelectorAll(".widget-box.selected").forEach((node) => {
    node.classList.remove("selected");
    node.setAttribute("aria-pressed", "false");
  });
  if (selectedBox) {
    selectedBox.classList.add("selected");
    selectedBox.setAttribute("aria-pressed", "true");
  }
  renderWidgets();
  renderInspector();
}

function attachDragAndResize(box, widget) {
  box.addEventListener("contextmenu", (event) => {
    event.preventDefault();
    openWidgetActions(editor.selectedPageId, widget.id, box, { x: event.clientX, y: event.clientY });
  });
  const startMove = (mode, downEvent, captureTarget) => {
    downEvent.preventDefault();
    downEvent.stopPropagation();
    const startX = downEvent.clientX;
    const startY = downEvent.clientY;
    const startRect = { ...widget.rect };
    const pointerId = downEvent.pointerId;
    let moved = false;
    let finished = false;

    // Capture all subsequent pointer events on this element so they don't get
    // hijacked by native drag, hover over iframes/images, or focus changes.
    try { captureTarget.setPointerCapture(pointerId); } catch (_) { /* ignore */ }

    // Suppress full canvas re-renders triggered by HA state pushes / other
    // async events while the user is interacting with the tile.
    layoutHistoryBoundary();
    editor.canvasInteractionActive = true;
    editor.canvasRenderPending = false;

    box.classList.add(mode === "drag" ? "dragging" : "resizing");

    const onMove = (moveEvent) => {
      if (moveEvent.pointerId !== pointerId) return;
      const scale = editor.canvasScale || 1;
      const dx = (moveEvent.clientX - startX) / scale;
      const dy = (moveEvent.clientY - startY) / scale;
      const limits = widgetSizeLimits(widgetSizeType(widget));
      const maxW = Math.min(limits.maxW, CANVAS_WIDTH);
      const maxH = Math.min(limits.maxH, CANVAS_HEIGHT);
      const minW = Math.min(limits.minW, maxW);
      const minH = Math.min(limits.minH, maxH);
      let nextX = widget.rect.x;
      let nextY = widget.rect.y;
      let nextW = widget.rect.w;
      let nextH = widget.rect.h;

      if (mode === "drag") {
        nextX = clamp(snap(startRect.x + dx), 0, CANVAS_WIDTH - startRect.w);
        nextY = clamp(snap(startRect.y + dy), 0, CANVAS_HEIGHT - startRect.h);
      } else {
        nextW = clamp(snap(startRect.w + dx), minW, Math.min(maxW, CANVAS_WIDTH - startRect.x));
        nextH = clamp(snap(startRect.h + dy), minH, Math.min(maxH, CANVAS_HEIGHT - startRect.y));
      }

      if (nextX !== widget.rect.x || nextY !== widget.rect.y || nextW !== widget.rect.w || nextH !== widget.rect.h) {
        moved = true;
        widget.rect.x = nextX;
        widget.rect.y = nextY;
        widget.rect.w = nextW;
        widget.rect.h = nextH;
        if (nextW !== startRect.w) autoGaugeName(widget);
        geometryStyle(box, widget.rect);
        if (box.classList.contains("empty-tile")) geometryStyle(box.nextElementSibling, widget.rect);
        markOverlappingWidgets();
        renderInspector();
      }
    };

    const cleanup = () => {
      if (finished) return;
      finished = true;
      captureTarget.removeEventListener("pointermove", onMove);
      captureTarget.removeEventListener("pointerup", onUp);
      captureTarget.removeEventListener("pointercancel", onUp);
      captureTarget.removeEventListener("lostpointercapture", onUp);
      try { captureTarget.releasePointerCapture(pointerId); } catch (_) { /* ignore */ }
      box.classList.remove("dragging");
      box.classList.remove("resizing");
      editor.canvasInteractionActive = false;
      const hadPendingRender = editor.canvasRenderPending;
      editor.canvasRenderPending = false;
      if (moved) {
        renderWidgets();
        renderInspector();
        markDirty(); // a drag/resize never goes through renderAll(), which would otherwise catch this
      }
      if (hadPendingRender) {
        // Flush any canvas updates that async events requested while we were
        // dragging (e.g. HA state pushes). The geometry is already live via
        // geometryStyle(), so this only matters for content changes.
        renderCanvas();
      }
    };

    const onUp = (upEvent) => {
      if (upEvent && upEvent.pointerId !== undefined && upEvent.pointerId !== pointerId) return;
      cleanup();
    };

    captureTarget.addEventListener("pointermove", onMove);
    captureTarget.addEventListener("pointerup", onUp);
    captureTarget.addEventListener("pointercancel", onUp);
    captureTarget.addEventListener("lostpointercapture", onUp);
  };

  // Keyboard: a tile that receives focus is selected (so the arrow keys move this one), Enter and Space select it.
  box.addEventListener("focus", () => {
    if (editor.selectedWidgetId !== widget.id && box.matches(":focus-visible")) selectWidgetLive(widget.id, box);
  });
  box.addEventListener("keydown", (event) => {
    if ((event.key === "Enter" || event.key === " ") && event.target === box) {
      event.preventDefault();
      selectWidgetLive(widget.id, box);
    }
  });

  box.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    if (event.target.classList.contains("resize-handle")) return;
    selectWidgetLive(widget.id, box);
    startMove("drag", event, box);
  });

  const resizeHandle = box.querySelector(".resize-handle");
  resizeHandle.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.stopPropagation();
    selectWidgetLive(widget.id, box);
    startMove("resize", event, resizeHandle);
  });
}

function escapeHtml(value) {
  return String(value ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

// Role sizes of the 720 px and 1280 px boards at the standard step, used until /api/version has answered.
const PREVIEW_ROLE_FALLBACK = { meta: 20, label: 24, value: 28, key: 36, hero: 42 };

// Updates the overlap marks while a tile is dragged (the canvas is not rebuilt during a drag).
function markOverlappingWidgets() {
  const page = selectedPage();
  if (!page || !Array.isArray(page.widgets)) return;
  const ids = overlappingWidgetIds(page.widgets);
  for (const box of el.canvas.querySelectorAll(".widget-box[data-widget-id]")) box.classList.toggle("overlapping", ids.has(box.dataset.widgetId));
}

// The ids of the widgets whose rectangles overlap another widget's on the same page.
function overlappingWidgetIds(widgets) {
  const ids = new Set();
  const rects = widgets.map((widget) => ({ id: widget.id, r: widget.rect || {} }));
  for (let i = 0; i < rects.length; i += 1) {
    for (let j = i + 1; j < rects.length; j += 1) {
      const a = rects[i].r, b = rects[j].r;
      if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) {
        ids.add(rects[i].id);
        ids.add(rects[j].id);
      }
    }
  }
  return ids;
}

function renderCanvas() {
  if (editor.activePane === "remote") return;
  if (editor.activePane === "settings") {
    setActiveSettingsSection(editor.activeSettingsSection);
    return;
  }
  updateCanvasScale();
  renderDeviceBars();
  renderPageConfig();
  el.canvas.classList.toggle("panel4-readable", panel4Typography());
  el.canvas.classList.toggle("text-fixed", !previewTextAdaptive());
  el.canvas.classList.toggle("panel-large", CANVAS_WIDTH >= 1000); // APP_VIEW_WIDTH >= 1000 in the widgets
  // The panel's text roles at the chosen text step (css/preview-roles.css sizes the preview texts with them).
  for (const [role, fallback] of Object.entries(PREVIEW_ROLE_FALLBACK)) {
    el.canvas.style.setProperty(`--r-${role}`, `${textRoleSize(role, fallback)}px`);
  }
  // While the user is actively dragging or resizing a tile we must not rebuild
  // the canvas DOM — doing so would destroy the element that owns the pointer
  // capture and cause the drag to "let go" mid-motion. Remember that a render
  // was requested and replay it once the interaction ends.
  if (editor.canvasInteractionActive) {
    editor.canvasRenderPending = true;
    return;
  }
  const page = selectedPage();
  // Rebuilding the tiles drops the focus of a tile used with the keyboard; give it back below.
  const focusedTile = document.activeElement?.classList?.contains("widget-box") ? document.activeElement.dataset.widgetId : null;
  el.canvas.innerHTML = "";
  if (!page) {
    el.canvasTitle.textContent = t("layout.canvas.title");
    return;
  }

  el.canvasTitle.textContent = `${t("layout.canvas.title")}: ${page.title || page.id}`;

  if (isEnergyPage(page)) {
    renderEnergyCanvasPreview(page);
    return;
  }
  if (isHousePage(page)) {
    renderHouseCanvasPreview(page);
    return;
  }
  if (!page.widgets.length) renderEmptyPageHint(page);

  // Tiles that overlap cover each other on the panel; mark them so a resize that runs into a neighbour is seen.
  const overlapping = overlappingWidgetIds(page.widgets);
  for (const widget of page.widgets) {
    const box = document.createElement("div");
    const isEmptyTile = widget.type === "empty_tile";
    const isMediaPlayerButton = widget.type === "button" && String(widget.entity_id || "").startsWith("media_player.");
    const previewTitle = (isMediaPlayerButton && !String(widget.title || "").trim()) ? "" : (widget.title || widget.id);
    box.className = `widget-box ${isEmptyTile ? "empty-tile" : ""} ${widget.id === editor.selectedWidgetId ? "selected" : ""}`;
    if ((Number(widget.rect && widget.rect.w) || 0) >= 260) box.classList.add("matte-wide");
    box.classList.toggle("name-hidden", !widgetShowsName(widget));
    box.dataset.widgetId = widget.id;
    box.classList.toggle("overlapping", overlapping.has(widget.id));
    const previewId = widget.binding?.source === "knx" ? knxWidgetPreviewKey(widget) : widget.entity_id;
    const previewState = isEmptyTile ? "design" : (previewSourceState(previewId) || "unavailable");
    box.classList.toggle("matte-on", ["on", "open", "playing", "home"].includes(String(previewState).toLowerCase()));
    let extraHint = "";
    if (haPreviewUnavailable(widget)) {
      box.innerHTML = tilePreviewMarkup(widget);
    } else if (widget.type === "solar_forecast") {
      box.innerHTML = solarPreviewMarkup(widget);
    } else if (widget.type === "car_widget") {
      box.innerHTML = carPreviewMarkup(widget);
    } else if (widget.type === "wallbox_evcc") {
      box.innerHTML = evccPreviewMarkup(widget);
    } else if (widget.type === "bambu_printer") {
      box.innerHTML = bambuPreviewMarkup(widget);
    } else if (widget.type === "sonos_favorites") {
      box.innerHTML = sonosFavoritesPreviewMarkup(widget);
    } else if (tilePreviewMarkup(widget) !== null) {
      box.innerHTML = tilePreviewMarkup(widget);
    } else {
      box.innerHTML = `
        <div class="w-type">${escapeHtml(widget.type)}</div>
        <div class="w-title">${escapeHtml(previewTitle)}</div>
        <div class="w-state">${escapeHtml(previewState)}</div>
        ${extraHint}
        <div class="resize-handle"></div>
      `;
    }
    box.tabIndex = 0;
    box.setAttribute("role", "button");
    box.setAttribute("aria-pressed", widget.id === editor.selectedWidgetId ? "true" : "false");
    box.setAttribute("aria-label", `${previewTitle || widget.id}, ${widget.type}`);
    box.setAttribute("aria-keyshortcuts", "ArrowUp ArrowDown ArrowLeft ArrowRight Shift+ArrowUp Shift+ArrowDown Shift+ArrowLeft Shift+ArrowRight Alt+ArrowUp Alt+ArrowDown Alt+ArrowLeft Alt+ArrowRight");
    geometryStyle(box, widget.rect);
    attachDragAndResize(box, widget);
    el.canvas.appendChild(box);
    if (isEmptyTile) {
      // An empty tile stays behind the tiles placed on it, so its selection ring is drawn separately on top.
      const ring = document.createElement("div");
      ring.className = "empty-tile-ring";
      geometryStyle(ring, widget.rect);
      el.canvas.appendChild(ring);
    }
    if (widget.id === focusedTile) box.focus({ preventScroll: true });
  }
}

// An empty page offers the two ways to fill it right on the canvas (this replaced the Quick Setup
// wizard): a room page from Home Assistant, filling this very page, or a single tile.
function renderEmptyPageHint(page) {
  const hint = document.createElement("div");
  hint.className = "canvas-empty-hint";
  hint.addEventListener("pointerdown", (event) => event.stopPropagation());
  const text = document.createElement("p");
  text.textContent = t("layout.canvas.empty");
  const room = document.createElement("button");
  room.type = "button";
  room.className = "btn primary";
  room.textContent = t("layout.canvas.empty_room");
  room.onclick = () => void openRoomImportPicker({ targetPageId: page.id });
  const tile = document.createElement("button");
  tile.type = "button";
  tile.className = "btn";
  tile.textContent = t("layout.canvas.empty_tile");
  tile.onclick = () => openAddTileDialog();
  hint.append(text, room, tile);
  el.canvas.appendChild(hint);
}

function renderAll() {
  normalizeLayoutWidgets(editor.layout);
  renderPages();
  renderPageEditor();
  renderWidgets();
  renderInspector();
  renderCanvas();
  renderLayoutCapacity();
  updateCanvasScale();
  refreshInspectorLayout();
  if (editor.haDiagnostics?.total) renderHaDiagnosticsBanner();
  // Every real edit goes through renderAll(); markDirty() compares the layout with the loaded/saved snapshot,
  // so a render that changed nothing (selecting a page or a widget) leaves the layout marked as saved.
  markDirty();
  syncPanelPage();
}
