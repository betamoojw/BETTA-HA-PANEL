/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Save and exchange layouts within the device size and orientation limits.
 */
async function saveLayout() {
  await refreshLayoutLimits();
  if (layoutOrientationStale()) throw new Error(t("layout.capacity.rotated"));
  validateLayoutStructure(editor.layout);
  if (isEnergyPage(selectedPage())) {
    applyEnergyPageConfig({ render: false });
  }
  normalizeLayoutWidgets(editor.layout);
  layoutHistoryBoundary();
  markDirty();
  setStatus(t("layout.status.saving"));
  const body = JSON.stringify(editor.layout);
  const bytes = new Blob([body]).size;
  const wireLimit = MAX_LAYOUT_BYTES * (editor.layout.orientation ? 2 : 1);
  if (bytes > wireLimit) {
    // Tab5 projections include transient aliases; the server enforces the stored 32 KiB limit.
    throw new Error(t("layout.status.too_large", { size: bytes, max: wireLimit }));
  }
  const response = await fetch("/api/layout", {
    method: "PUT",
    headers: { "Content-Type": "application/json" },
    body,
  });
  if (!response.ok) {
    let detail = await response.text();
    try {
      const json = JSON.parse(detail);
      detail = (json.errors || []).join(", ") || detail;
    } catch (_) {}
    throw new Error(detail);
  }
  setStatus(t("layout.status.saved"));
  clearDirty(body);
  // A save can fix (or introduce) a missing-entity reference; the banner otherwise only
  // catches up on the next periodic poll (up to 30 s later, see startEditor()). The device's
  // ha_client watchdog reclassifies entities asynchronously after a layout reload, not
  // instantly, so poll a couple of times shortly after too, same pattern as on startup.
  loadHaDiagnostics();
  window.setTimeout(loadHaDiagnostics, 3000);
  window.setTimeout(loadHaDiagnostics, 8000);
}

function exportLayout() {
  if (isEnergyPage(selectedPage())) {
    applyEnergyPageConfig({ render: false });
  }
  normalizeLayoutWidgets(editor.layout);
  const blob = new Blob([JSON.stringify(editor.layout, null, 2)], { type: "application/json" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  const deviceId = (editor.settings && editor.settings.device && editor.settings.device.id) || "panel";
  a.download = `betta-layout-${deviceId}-${new Date().toISOString().slice(0, 10)}.json`;
  a.click();
  URL.revokeObjectURL(url);
}

// A widget outside the current device's canvas most often means the file was exported from a
// panel with a different screen size (e.g. panel10's 1280x680 imported into panel4's 720x600), not
// a corrupt layout: still worth importing (everything is still editable), but worth a clear warning
// instead of the widget silently landing off-screen until it is noticed by chance.
function countWidgetsOutsideCanvas(layout) {
  let count = 0;
  for (const page of layout.pages) {
    if (!page || isFixedPage(page) || !Array.isArray(page.widgets)) continue;
    for (const widget of page.widgets) {
      const rect = widget?.rect;
      if (!rect) continue;
      if (rect.x < 0 || rect.y < 0 || rect.x + rect.w > CANVAS_WIDTH || rect.y + rect.h > CANVAS_HEIGHT) count++;
    }
  }
  return count;
}

function importLayoutFromText(text) {
  if (layoutOrientationStale()) throw new Error(t("layout.capacity.rotated"));
  // The panel itself refuses more than APP_LAYOUT_MAX_JSON_LEN at Save; checking it here too means
  // that is known right away instead of only after editing and trying to save.
  const bytes = new Blob([text]).size;
  if (bytes > MAX_LAYOUT_BYTES) {
    throw new Error(t("layout.status.too_large", { size: bytes, max: MAX_LAYOUT_BYTES }));
  }
  layoutHistoryBoundary();
  const parsed = JSON.parse(text); // a syntax error's own message is already specific enough
  if (parsed?.format === PAGE_FILE_FORMAT) throw new Error(t("layout.status.is_page_file"));
  if (!parsed || !Array.isArray(parsed.pages)) {
    throw new Error(t("layout.status.invalid_json"));
  }
  const badPageIndex = parsed.pages.findIndex((page) => !page || typeof page !== "object" || typeof page.id !== "string");
  if (badPageIndex >= 0) {
    throw new Error(t("layout.status.invalid_json_page", { index: badPageIndex }));
  }
  validateLayoutStructure(parsed);
  if (parsed.orientation && editor.layout?.orientation && parsed.orientation !== editor.layout.orientation) {
    throw new Error(t("layout.status.orientation_import"));
  }
  normalizeLayoutWidgets(parsed);
  const outOfBounds = countWidgetsOutsideCanvas(parsed);
  editor.layout = parsed;
  editor.selectedPageId = parsed.pages[0]?.id || null;
  editor.selectedWidgetId = null;
  renderAll();
  setStatus(
    outOfBounds > 0
      ? t("layout.status.imported_out_of_bounds", { count: outOfBounds, w: CANVAS_WIDTH, h: CANVAS_HEIGHT })
      : t("layout.status.imported"),
  );
}
