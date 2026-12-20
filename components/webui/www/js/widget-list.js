/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Widget names, search and list selection for the active page.
 */
// Maps a widget's `type` value to the i18n key of its "+ <Name>" Add-menu label (the only place
// each type already has a translated display name), used to build the inspector's live heading.
const WIDGET_TYPE_LABEL_KEYS = {
  air_quality_tile: "layout.widgets.add_room_air",
  sensor: "layout.widgets.add_sensor",
  button: "layout.widgets.add_button",
  slider: "layout.widgets.add_slider",
  gauge: "layout.widgets.add_gauge",
  graph: "layout.widgets.add_graph",
  empty_tile: "layout.widgets.add_empty_tile",
  light_tile: "layout.widgets.add_light_tile",
  heating_tile: "layout.widgets.add_heating_tile",
  weather_tile: "layout.widgets.add_weather_tile",
  solar_forecast: "layout.widgets.add_solar_forecast",
  car_widget: "layout.widgets.add_car",
  bambu_printer: "layout.widgets.add_bambu_printer",
  wallbox_evcc: "evcc.wallbox",
  todo_list: "layout.widgets.add_todo",
  media_player: "layout.widgets.add_media_player",
  sonos_favorites: "layout.widgets.add_sonos_favorites",
  vacuum_tile: "layout.widgets.add_vacuum",
  cover_tile: "layout.widgets.add_cover",
  climate_tile: "layout.widgets.add_climate",
  room_tile: "layout.widgets.add_room",
  scene_tile: "layout.widgets.add_scene",
  select_tile: "layout.widgets.add_select",
  energy_timeline: "layout.widgets.add_energy_timeline",
  energy_price_forecast: "layout.widgets.add_energy_price_forecast",
  parqet_portfolio: "layout.widgets.add_parqet_portfolio",
  stock_quotes: "layout.widgets.add_stock_quotes",
  datetime_tile: "layout.widgets.add_datetime",
  lock_tile: "layout.widgets.add_lock",
  alarm_tile: "layout.widgets.add_alarm",
  alarm_panel: "layout.widgets.add_alarm_panel",
  binary_tile: "layout.widgets.add_binary",
  contact_tile: "layout.widgets.add_contact",
  camera_tile: "layout.widgets.add_camera",
  fan_tile: "layout.widgets.add_fan",
};

function widgetTypeLabel(type) {
  const key = WIDGET_TYPE_LABEL_KEYS[type];
  // Every entry above is "+ <Name>"; strip the Add-menu's own "+ " prefix for reuse in a heading.
  return key ? t(key).replace(/^\+\s*/, "") : type || "";
}

// The list names a widget by its title, or by its kind when it has none; the search still matches type and entity ID.
function widgetDisplayLabel(widget) {
  return (widget.title || "").trim() || widgetTypeLabel(widget.type);
}

// Search both the stored type and its translated Add-menu label.
function widgetMatchesFilter(widget, query) {
  const haystack = [
    widget.title,
    widget.type,
    widgetTypeLabel(widget.type),
    widget.id,
    widget.entity_id,
  ]
    .filter(Boolean)
    .join(" ")
    .toLowerCase();
  return haystack.includes(query);
}

// Tracks whose widgets the search box's text currently applies to, so switching pages clears a
// filter that would otherwise silently hide every widget on the newly selected page too.
let widgetFilterPageId = null;

function renderWidgets() {
  const page = selectedPage();
  el.widgetsList.innerHTML = "";
  if (!page) return;

  if (page.id !== widgetFilterPageId) {
    widgetFilterPageId = page.id;
    editor.widgetFilter = "";
    if (el.widgetSearchInput) el.widgetSearchInput.value = "";
  }

  const energyPage = isFixedPage(page);
  const addButtons = [
    el.addRoomAirBtn, el.addSensorBtn,
    el.addButtonBtn,
    el.addSliderBtn,
    el.addGraphBtn,
    el.addEmptyTileBtn,
    el.addLightTileBtn,
    el.addHeatingTileBtn,
    el.addWeatherTileBtn,
    el.addSolarForecastBtn,
    el.addPriceForecastBtn,
    el.addCarWidgetBtn,
    el.addBambuPrinterBtn, el.addEvccWallboxBtn,
    el.addTodoListBtn,
    el.addMediaPlayerBtn,
    el.addSonosFavoritesBtn,
  ];
  for (const button of addButtons) {
    if (button) button.disabled = energyPage;
  }
  if (el.addTileBtn) {
    el.addTileBtn.disabled = energyPage;
  }
  if (el.duplicateWidgetBtn) {
    el.duplicateWidgetBtn.disabled = energyPage || !editor.selectedWidgetId;
  }
  if (el.deleteWidgetBtn) {
    el.deleteWidgetBtn.disabled = energyPage || !editor.selectedWidgetId;
  }

  if (el.widgetSearchInput) {
    el.widgetSearchInput.classList.toggle("hidden", energyPage);
  }

  if (energyPage) {
    const li = document.createElement("li");
    li.className = "list-item muted";
    li.textContent = t(isHousePage(page) ? "house.no_widgets" : "layout.energy.no_widgets");
    el.widgetsList.appendChild(li);
    return;
  }

  const query = editor.widgetFilter.trim().toLowerCase();
  const widgets = query ? page.widgets.filter((widget) => widgetMatchesFilter(widget, query)) : page.widgets;
  if (query && widgets.length === 0) {
    const li = document.createElement("li");
    li.className = "list-item muted";
    li.textContent = t("layout.widgets.search_no_matches", { query: editor.widgetFilter.trim() });
    el.widgetsList.appendChild(li);
    return;
  }

  for (const widget of widgets) {
    const li = document.createElement("li");
    li.className = `list-item ${widget.id === editor.selectedWidgetId ? "active selected" : ""}`;

    const label = document.createElement("span");
    label.className = "list-item-label";
    label.textContent = `${widgetDisplayLabel(widget)}`;
    label.title = [widgetTypeLabel(widget.type), widget.entity_id].filter(Boolean).join(" \u00B7 ");
    li.appendChild(label);
    li.onclick = () => {
      editor.selectedWidgetId = widget.id;
      renderAll();
    };

    const actions = document.createElement("span");
    actions.className = "row-actions";
    const actionsBtn = document.createElement("button");
    actionsBtn.type = "button";
    actionsBtn.className = "row-icon-btn widget-actions-toggle";
    actionsBtn.dataset.widgetId = widget.id;
    actionsBtn.title = t("layout.transfer.actions");
    actionsBtn.textContent = "⋯";
    actionsBtn.setAttribute("aria-label", t("layout.transfer.actions"));
    actionsBtn.setAttribute("aria-haspopup", "menu");
    actionsBtn.setAttribute("aria-expanded", "false");
    actionsBtn.onclick = (event) => {
      event.stopPropagation();
      openWidgetActions(page.id, widget.id, actionsBtn);
    };
    li.oncontextmenu = (event) => {
      event.preventDefault();
      openWidgetActions(page.id, widget.id, actionsBtn, { x: event.clientX, y: event.clientY });
    };
    const dupBtn = document.createElement("button");
    dupBtn.type = "button";
    dupBtn.className = "row-icon-btn";
    dupBtn.title = t("layout.widgets.duplicate");
    dupBtn.textContent = "⧉";
    dupBtn.setAttribute("aria-label", t("layout.widgets.duplicate"));
    dupBtn.onclick = (ev) => {
      ev.stopPropagation();
      duplicateWidget(widget.id);
    };
    actions.appendChild(dupBtn);
    actions.appendChild(actionsBtn);
    const delBtn = document.createElement("button");
    delBtn.type = "button";
    delBtn.className = "row-icon-btn row-delete-btn";
    delBtn.title = t("layout.widgets.delete") || "Delete";
    delBtn.textContent = "✕";
    delBtn.setAttribute("aria-label", t("layout.widgets.delete") || "Delete");
    delBtn.onclick = (ev) => {
      ev.stopPropagation();
      editor.selectedWidgetId = widget.id;
      if (typeof el.deleteWidgetBtn?.click === "function") {
        el.deleteWidgetBtn.click();
      }
    };
    actions.appendChild(delBtn);
    li.appendChild(actions);

    el.widgetsList.appendChild(li);
  }
}
