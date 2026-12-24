/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Show the active page or widget and load its values into the Inspector.
 */
// The right column shows the page settings while no widget is selected, and the widget inspector otherwise.
function updateInspectorPanels() {
  const widget = selectedWidget();
  const noWidget = !widget;
  const showLayout = editor.activePane === "layout";
  const pageSection = document.getElementById("pageInspectorSection");
  const widgetSection = document.getElementById("inspectorSection");
  if (pageSection) pageSection.classList.toggle("hidden", !showLayout || !noWidget);
  if (widgetSection) widgetSection.classList.toggle("hidden", !showLayout || noWidget);
  const heading = document.getElementById("pageInspectorHeading");
  const page = selectedPage();
  const iconSelect = document.getElementById("pageIconSelect");
  const visible = document.getElementById("pageVisible");
  if (visible) {
    visible.checked = !!page && page.visible !== false;
    visible.disabled = !page;
  }
  if (iconSelect && page) iconSelect.value = typeof page.icon === "string" ? page.icon : "";
  const navWarning = document.getElementById("pageNavWarning");
  if (navWarning) {
    const index = page ? editor.layout.pages.indexOf(page) : -1;
    const issue = index >= 0 ? navIconIssue(editor.layout, index, fullNavPages()) : "";
    navWarning.hidden = issue === "";
    navWarning.textContent = issue ? t(`layout.pages.nav_icon_${issue}`, { max: fullNavPages() }) : "";
  }
  if (heading && page) heading.textContent = t(isHousePage(page) ? "layout.pages.menu_house" : isEnergyPage(page) ? "layout.pages.menu_energy" : "layout.pages.type_normal");
  const hint = document.getElementById("pageInspectorHint");
  if (hint) hint.hidden = !!page && isFixedPage(page); /* energy and house pages have no tiles to click */
  // Kept in sync with the current selection (not just set once) and left visible while scrolling
  // through a long field list below it, so a tile that looks like several others is still
  // identifiable without scrolling back up to the canvas.
  const widgetHeading = document.getElementById("inspectorHeading");
  if (widgetHeading) {
    widgetHeading.textContent = widget
      ? t("layout.widgets.inspector_heading", { type: widgetTypeLabel(widget.type), title: widget.title || widget.id })
      : t("layout.inspector.heading");
  }
}

// alarm_tile: show the layout's alarm_actions (no key: every action is offered)
function alarmLoadInspector(widget) {
  if (el.alarmOptions) el.alarmOptions.classList.toggle("hidden", widget.type !== "alarm_tile");
  for (const [key, action] of ALARM_ACTION_FIELDS) {
    if (el[key]) el[key].checked = !Array.isArray(widget.alarm_actions) || widget.alarm_actions.includes(action);
  }
}

function renderInspector() {
  renderKnxInspector(selectedWidget());
  alarmPanelLoadInspector(selectedWidget());
  refreshEntitySourceWarning();
  renderEnergyTimelineColors(selectedWidget());
  updateInspectorPanels();
  const widget = selectedWidget();
  vacuumInspectorSelection(widget);
  if (!widget) {
    renderReadabilityInspector(null);
    el.fTitle.value = "";
    el.fType.value = "sensor";
    el.fEntity.value = "";
    el.fSecondaryEntity.value = "";
    if (el.fTertiaryEntity) {
      el.fTertiaryEntity.value = "";
    }
    el.fX.value = "";
    el.fY.value = "";
    el.fW.value = "";
    el.fH.value = "";
    if (el.buttonOptions) {
      el.buttonOptions.classList.add("hidden");
    }
    if (el.sliderOptions) {
      el.sliderOptions.classList.add("hidden");
    }
    if (el.graphOptions) {
      el.graphOptions.classList.add("hidden");
    }
    if (el.fSliderDirection) {
      el.fSliderDirection.value = DEFAULT_SLIDER_DIRECTION;
    }
    if (el.fSliderEntityDomain) {
      el.fSliderEntityDomain.value = DEFAULT_SLIDER_ENTITY_DOMAIN;
    }
    if (el.fButtonAccentColor) {
      el.fButtonAccentColor.value = DEFAULT_BUTTON_ACCENT_COLOR;
    }
    if (el.fButtonMode) {
      el.fButtonMode.value = DEFAULT_BUTTON_MODE;
    }
    if (el.fSliderAccentColor) {
      el.fSliderAccentColor.value = DEFAULT_SLIDER_ACCENT_COLOR;
    }
    if (el.fGraphLineColor) {
      el.fGraphLineColor.value = DEFAULT_GRAPH_LINE_COLOR;
    }
    if (el.fGraphTimeWindowMin) {
      el.fGraphTimeWindowMin.value = String(DEFAULT_GRAPH_TIME_WINDOW_MIN);
    }
    if (el.fGraphPointCount) {
      el.fGraphPointCount.value = "";
    }
    if (el.fGraphDisplayMode) {
      el.fGraphDisplayMode.value = DEFAULT_GRAPH_DISPLAY_MODE;
    }
    if (el.fGraphBarBucketMin) {
      el.fGraphBarBucketMin.value = String(DEFAULT_GRAPH_BAR_BUCKET_MIN);
    }
    if (el.fGraphBarBucketMinWrap) {
      el.fGraphBarBucketMinWrap.classList.add("hidden");
    }
    if (el.heatingOptions) {
      el.heatingOptions.classList.add("hidden");
    }
    if (el.fHeatingStyleVariant) {
      el.fHeatingStyleVariant.value = "default";
    }
    if (el.fHeatingArcOpening) {
      el.fHeatingArcOpening.value = "left";
    }
    if (el.fHeatingArcOpeningWrap) {
      el.fHeatingArcOpeningWrap.classList.add("hidden");
    }
    if (el.solarForecastFields) {
      el.solarForecastFields.classList.add("hidden");
    }
    if (el.carExtraFields) {
      el.carExtraFields.classList.add("hidden");
    }
    if (el.cameraOptions) el.cameraOptions.classList.add("hidden");
    if (el.priceOptions) el.priceOptions.classList.add("hidden");
    if (el.parqetOptions) el.parqetOptions.classList.add("hidden");
    if (el.parqetEntities) el.parqetEntities.classList.add("hidden");
    if (el.fParqetDividends) el.fParqetDividends.value = "";
    if (el.fParqetReturn) el.fParqetReturn.value = "";
    if (el.fParqetSelector) el.fParqetSelector.checked = true;
    if (el.fParqetView) el.fParqetView.value = "performance";
    if (el.fParqetInterval) el.fParqetInterval.value = "";
    if (el.fParqetHideAmounts) el.fParqetHideAmounts.checked = false;
    if (el.fCameraLive) el.fCameraLive.checked = false;
    if (el.fCameraSource) el.fCameraSource.value = "";
    bambuResetInspector(); evccResetInspector();
    for (const input of [el.fCarPrecond, el.fCarLock, el.fCarTemp, el.fEtlStyle, el.fEtlCharge, el.fEtlDischarge, el.fEtlSoc, el.fEtlForecast]) {
      if (input) input.value = "";
    }
    if (el.energyTimelineFields) {
      el.energyTimelineFields.classList.add("hidden");
    }
    if (el.roomEntitiesFields) {
      el.roomEntitiesFields.classList.add("hidden");
    }
    if (el.fVacuumBattery) el.fVacuumBattery.value = "";
    if (el.vacuumOptions) {
      el.vacuumOptions.classList.add("hidden");
    }
    if (el.binaryOptions) {
      el.binaryOptions.classList.add("hidden");
    }
    if (el.solarForecastStyleOptions) {
      el.solarForecastStyleOptions.classList.add("hidden");
    }
    if (el.gaugeOptions) {
      el.gaugeOptions.classList.add("hidden");
    }
    if (el.fGaugeStyle) el.fGaugeStyle.value = "linear";
    if (el.fGaugeBarStyle) el.fGaugeBarStyle.value = "smooth";
    if (el.fGaugeSegmentCount) el.fGaugeSegmentCount.value = "";
    if (el.fGaugeMin) el.fGaugeMin.value = "0";
    if (el.fGaugeMax) el.fGaugeMax.value = "100";
    if (el.fGaugeColorMode) el.fGaugeColorMode.value = "";
    if (el.fGaugeTargetLow) el.fGaugeTargetLow.value = "";
    if (el.fGaugeTargetHigh) el.fGaugeTargetHigh.value = "";
    if (el.fGaugeColorLow) el.fGaugeColorLow.value = "#3b82f6";
    if (el.fGaugeColorHigh) el.fGaugeColorHigh.value = "#ef4444";
    if (el.fGaugeTargetColor) el.fGaugeTargetColor.value = "#4fcb7e";
    updateGaugeColorModeVisibility();
    updateStyleGroupVisibility();
    if (el.fSolarForecastBarOrientation) {
      el.fSolarForecastBarOrientation.value = DEFAULT_SOLAR_FORECAST_BAR_ORIENTATION;
    }
    for (const input of [
      el.fSolarForecastToday,
      el.fSolarForecastTomorrow,
      el.fSolarForecastDay3,
      el.fSolarForecastDay4,
      el.fSolarForecastDay5,
      el.fSolarForecastDay6,
      el.fSolarForecastDay7,
      el.fSolarForecastBarMax,
      el.fSolarForecastBaseline,
    ]) {
      if (input) input.value = "";
    }
    renderEntityOptions();
    refreshInspectorLayout();
    return;
  }
  el.fTitle.value = widget.title || "";
  el.fType.value = widget.type;
  el.fEntity.value = widget.entity_id || "";
  el.fSecondaryEntity.value = widget.secondary_entity_id || "";
  if (el.fTertiaryEntity) el.fTertiaryEntity.value = widget.tertiary_entity_id || "";
  if (el.fSolarForecastToday) el.fSolarForecastToday.value = widget.forecast_today_entity_id || "";
  if (el.fSolarForecastTomorrow) el.fSolarForecastTomorrow.value = widget.forecast_tomorrow_entity_id || "";
  if (el.fSolarForecastDay3) el.fSolarForecastDay3.value = widget.forecast_day_3_entity_id || "";
  if (el.fSolarForecastDay4) el.fSolarForecastDay4.value = widget.forecast_day_4_entity_id || "";
  if (el.fSolarForecastDay5) el.fSolarForecastDay5.value = widget.forecast_day_5_entity_id || "";
  if (el.fSolarForecastDay6) el.fSolarForecastDay6.value = widget.forecast_day_6_entity_id || "";
  if (el.fSolarForecastDay7) el.fSolarForecastDay7.value = widget.forecast_day_7_entity_id || "";
  airLoadInspector(widget);
  bambuLoadInspector(widget); evccLoadInspector(widget); stockLoadInspector(widget); sensorListLoadInspector(widget);
  if (el.fCarPrecond) el.fCarPrecond.value = widget.precond_entity_id || "";
  if (el.fCarLock) el.fCarLock.value = widget.lock_entity_id || "";
  if (el.fCarTemp) el.fCarTemp.value = widget.interior_temp_entity_id || "";
  if (el.fEtlStyle) el.fEtlStyle.value = widget.style_variant === "nested" ? "nested" : "";
  if (el.fEtlCharge) el.fEtlCharge.value = widget.battery_charge_entity_id || "";
  if (el.fEtlDischarge) el.fEtlDischarge.value = widget.battery_discharge_entity_id || "";
  if (el.fEtlSoc) el.fEtlSoc.value = widget.battery_soc_entity_id || "";
  if (el.fEtlForecast) el.fEtlForecast.value = widget.forecast_today_entity_id || "";
  if (el.fBinaryDisplayMode) el.fBinaryDisplayMode.value = widget.display_mode || "";
  if (el.fVacuumBattery) el.fVacuumBattery.value = widget.type === "vacuum_tile" ? String(widget.battery_entity_id || "") : "";
  if (widget.type === "vacuum_tile") {
    fillVacuumModeSelect([], widget.default_mode || "");
    loadVacuumModeOptions(widget.tertiary_entity_id);
  }
  if (el.fRoomEntities) el.fRoomEntities.value = Array.isArray(widget.room_entities) ? widget.room_entities.join("\n") : "";
  if (widget.type === "room_tile") {
    refreshRoomExtraControls(widget.entity_id, widget.room_entities, widget.room_extra_mode, widget.room_extra_entity_id);
  }
  if (el.fRoomControls) el.fRoomControls.checked = widget.type === "room_tile" && widget.room_controls === true;
  if (el.fSolarForecastBarMax) el.fSolarForecastBarMax.value = widget.solar_forecast_bar_max_kwh > 0 ? String(widget.solar_forecast_bar_max_kwh) : "";
  if (el.fSolarForecastBaseline) el.fSolarForecastBaseline.value = widget.solar_forecast_baseline_kwh > 0 ? String(widget.solar_forecast_baseline_kwh) : "";
  if (el.fSolarForecastBarOrientation) {
    el.fSolarForecastBarOrientation.value = normalizeSolarForecastBarOrientation(widget.solar_forecast_bar_orientation);
  }
  if (el.fGaugeStyle) el.fGaugeStyle.value = GAUGE_STYLES.includes(widget.style_variant) ? widget.style_variant : "linear";
  if (el.fGaugeBarStyle) el.fGaugeBarStyle.value = widget.gauge_bar_style === "segmented" ? "segmented" : "smooth";
  if (el.fGaugeSegmentCount) {
    const segments = normalizeGaugeSegmentCount(widget.gauge_segment_count);
    el.fGaugeSegmentCount.value = segments ? String(segments) : "";
  }
  if (el.fGaugeMin) el.fGaugeMin.value = String(Number.isFinite(widget.gauge_min) ? widget.gauge_min : 0);
  if (el.fGaugeMax) el.fGaugeMax.value = String(Number.isFinite(widget.gauge_max) ? widget.gauge_max : 100);
  if (el.fGaugeColorMode) {
    el.fGaugeColorMode.value = ["gradient", "range"].includes(widget.gauge_color_mode) ? widget.gauge_color_mode : "";
  }
  if (el.fGaugeTargetLow) el.fGaugeTargetLow.value = Number.isFinite(widget.gauge_target_low) ? String(widget.gauge_target_low) : "";
  if (el.fGaugeTargetHigh) el.fGaugeTargetHigh.value = Number.isFinite(widget.gauge_target_high) ? String(widget.gauge_target_high) : "";
  if (el.fGaugeColorLow) el.fGaugeColorLow.value = normalizeHexColor(widget.gauge_color_low, "#3b82f6");
  if (el.fGaugeColorHigh) el.fGaugeColorHigh.value = normalizeHexColor(widget.gauge_color_high, "#ef4444");
  if (el.fGaugeTargetColor) el.fGaugeTargetColor.value = normalizeHexColor(widget.gauge_target_color, "#4fcb7e");
  updateGaugeColorModeVisibility();
  updateGaugeBarStyleVisibility();
  el.fX.value = widget.rect.x;
  el.fY.value = widget.rect.y;
  el.fW.value = widget.rect.w;
  el.fH.value = widget.rect.h;

  const isButton = widget.type === "button";
  const isSlider = widget.type === "slider";
  const isGraph = widget.type === "graph";
  const isHeating = widget.type === "heating_tile";
  const isSolarForecast = widget.type === "solar_forecast";
  const isGauge = widget.type === "gauge";
  const isRoomTile = widget.type === "room_tile";
  const isBinaryTile = widget.type === "binary_tile";
  if (el.buttonOptions) {
    el.buttonOptions.classList.toggle("hidden", !isButton);
  }
  if (el.sliderOptions) {
    el.sliderOptions.classList.toggle("hidden", !isSlider);
  }
  if (el.graphOptions) {
    el.graphOptions.classList.toggle("hidden", !isGraph);
  }
  if (el.heatingOptions) {
    el.heatingOptions.classList.toggle("hidden", !isHeating);
  }
  if (el.solarForecastFields) {
    el.solarForecastFields.classList.toggle("hidden", !isSolarForecast);
  }
  if (el.carExtraFields) {
    el.carExtraFields.classList.toggle("hidden", widget.type !== "car_widget");
  }
  if (el.bambuFields) {
    el.bambuFields.classList.toggle("hidden", widget.type !== "bambu_printer");
  }
  if (el.energyTimelineFields) {
    el.energyTimelineFields.classList.toggle("hidden", widget.type !== "energy_timeline");
    if (el.energyTimelineHint) el.energyTimelineHint.textContent = t("layout.inspector.energy_timeline_hint");
  }
  if (el.roomEntitiesFields) {
    el.roomEntitiesFields.classList.toggle("hidden", !isRoomTile);
  }
  if (el.vacuumOptions) {
    el.vacuumOptions.classList.toggle("hidden", widget.type !== "vacuum_tile");
  }
  if (el.binaryOptions) {
    el.binaryOptions.classList.toggle("hidden", !isBinaryTile);
  }
  if (el.solarForecastStyleOptions) {
    el.solarForecastStyleOptions.classList.toggle("hidden", !isSolarForecast);
  }
  if (el.sensorOptions) {
    el.sensorOptions.classList.toggle("hidden", widget.type !== "sensor");
  }
  if (el.cameraOptions) el.cameraOptions.classList.toggle("hidden", widget.type !== "camera_tile");
  if (el.fCameraLive) el.fCameraLive.checked = widget.type === "camera_tile" && widget.camera_live === true;
  if (el.fCameraSource) {
    el.fCameraSource.value = widget.camera_source || "";
    el.fCameraSource.placeholder = cameraEditor.sourceSupported("local") ? "local" : "";
  }
  if (el.lockOptions) el.lockOptions.classList.toggle("hidden", widget.type !== "lock_tile");
  if (el.fLockConfirm) el.fLockConfirm.checked = widget.type === "lock_tile" && widget.lock_confirm === true;
  if (el.parqetOptions) el.parqetOptions.classList.toggle("hidden", widget.type !== "parqet_portfolio");
  if (el.parqetEntities) el.parqetEntities.classList.toggle("hidden", widget.type !== "parqet_portfolio");
  if (el.fParqetDividends) el.fParqetDividends.value = widget.type === "parqet_portfolio" ? String(widget.dividends_entity_id || "") : "";
  if (el.fParqetReturn) el.fParqetReturn.value = widget.type === "parqet_portfolio" ? String(widget.return_entity_id || "") : "";
  if (el.fParqetHideAmounts) el.fParqetHideAmounts.checked = widget.type === "parqet_portfolio" && widget.parqet_hide_amounts === true;
  if (el.fParqetSelector) el.fParqetSelector.checked = widget.type === "parqet_portfolio" && widget.parqet_selector !== false;
  if (el.fParqetView) el.fParqetView.value = widget.type === "parqet_portfolio" && widget.parqet_view === "holdings" ? "holdings" : "performance";
  if (el.fParqetInterval) el.fParqetInterval.value = widget.type === "parqet_portfolio" && ["1d", "1w", "1m", "ytd"].includes(widget.parqet_interval) ? widget.parqet_interval : "";
  if (el.priceOptions) el.priceOptions.classList.toggle("hidden", widget.type !== "energy_price_forecast");
  if (el.fPriceSelector) el.fPriceSelector.checked = widget.type === "energy_price_forecast" && widget.price_selector === true;
  if (el.fPriceCheapTimes) el.fPriceCheapTimes.checked = widget.type === "energy_price_forecast" && widget.price_cheap_times === true;
  if (el.fPriceLine) el.fPriceLine.checked = widget.type === "energy_price_forecast" && widget.price_line === true;
  if (el.fPriceAverage) el.fPriceAverage.value = widget.type === "energy_price_forecast" && widget.price_average > 0 ? String(widget.price_average) : "";
  alarmLoadInspector(widget);
  if (el.historyOptions) el.historyOptions.classList.toggle("hidden",
    !["sensor", "binary_tile", "contact_tile", "lock_tile", "alarm_tile", "vacuum_tile"].includes(widget.type));
  if (el.fHistoryPopup) el.fHistoryPopup.checked = widget.history_popup === true;
  if (el.fShowName) {
    el.fShowName.checked = widgetShowsName(widget);
    el.fShowName.disabled = !widgetSupportsName(widget.type);
  }
  // The optional icon before the name exists on the room cards only (Room and Room air), off by default.
  const iconTypes = ["room_tile", "air_quality_tile"];
  if (el.fShowIconRow) el.fShowIconRow.classList.toggle("hidden", !iconTypes.includes(widget.type));
  if (el.fShowIcon) el.fShowIcon.checked = iconTypes.includes(widget.type) && widget.show_icon === true;
  if (el.fSensorShowAge) {
    el.fSensorShowAge.checked = widget.type !== "sensor" || widget.sensor_show_age !== false;
  }
  updateSensorEntityInfo(widget);
  if (el.gaugeOptions) {
    el.gaugeOptions.classList.toggle("hidden", !isGauge);
  }
  updateGaugeBarStyleVisibility();
  if (el.weatherNowOptions) el.weatherNowOptions.classList.toggle("hidden", widget.type !== "weather_tile");
  if (el.fWeatherHourly) el.fWeatherHourly.checked = widget.type === "weather_tile" && widget.weather_hourly === true;
  // One view choice drives the rows below it: hours only while today shows, days and rain only while the days can show.
  const weatherTile = widget.type === "weather_tile";
  const weatherView = widget.weather_view === "days" ? "days" : "now";
  if (el.fWeatherView) el.fWeatherView.value = weatherTile ? weatherView : "now";
  if (el.fWeatherSelector) el.fWeatherSelector.checked = weatherTile && widget.weather_selector === true;
  if (el.fWeatherDays) el.fWeatherDays.value = weatherTile && Number.isInteger(widget.forecast_days) ? String(widget.forecast_days) : "";
  if (el.fWeatherTilePrecip) el.fWeatherTilePrecip.checked = !weatherTile || widget.show_precipitation !== false;
  updateWeatherViewRows(weatherView, widget.weather_selector === true);
  renderReadabilityInspector(widget);
  updateStyleGroupVisibility();
  if (isButton) {
    const accent = normalizeHexColor(widget.button_accent_color, DEFAULT_BUTTON_ACCENT_COLOR);
    const buttonMode = normalizeButtonMode(widget.button_mode);
    widget.button_accent_color = accent;
    widget.button_mode = buttonMode;
    if (el.fButtonAccentColor) {
      el.fButtonAccentColor.value = accent;
    }
    if (el.fButtonMode) {
      el.fButtonMode.value = buttonMode;
    }
  } else {
    if (el.fButtonAccentColor) {
      el.fButtonAccentColor.value = DEFAULT_BUTTON_ACCENT_COLOR;
    }
    if (el.fButtonMode) {
      el.fButtonMode.value = DEFAULT_BUTTON_MODE;
    }
  }
  if (isSlider) {
    const sliderEntityDomain = normalizeSliderEntityDomain(widget.slider_entity_domain);
    const direction = normalizeSliderDirection(widget.slider_direction);
    const accent = normalizeHexColor(widget.slider_accent_color, DEFAULT_SLIDER_ACCENT_COLOR);
    widget.slider_entity_domain = sliderEntityDomain;
    widget.slider_direction = direction;
    widget.slider_accent_color = accent;
    if (el.fSliderEntityDomain) {
      el.fSliderEntityDomain.value = sliderEntityDomain;
    }
    if (el.fSliderDirection) {
      el.fSliderDirection.value = direction;
    }
    if (el.fSliderAccentColor) {
      el.fSliderAccentColor.value = accent;
    }
  } else {
    if (el.fSliderEntityDomain) {
      el.fSliderEntityDomain.value = DEFAULT_SLIDER_ENTITY_DOMAIN;
    }
    if (el.fSliderDirection) {
      el.fSliderDirection.value = DEFAULT_SLIDER_DIRECTION;
    }
    if (el.fSliderAccentColor) {
      el.fSliderAccentColor.value = DEFAULT_SLIDER_ACCENT_COLOR;
    }
  }
  if (isGraph) {
    const lineColor = normalizeHexColor(widget.graph_line_color, DEFAULT_GRAPH_LINE_COLOR);
    const timeWindowMin = normalizeGraphTimeWindowMin(widget.graph_time_window_min);
    const pointCount = normalizeGraphPointCount(widget.graph_point_count);
    const displayMode = normalizeGraphDisplayMode(widget.graph_display_mode);
    const barBucketMin = normalizeGraphBarBucketMin(widget.graph_bar_bucket_min);
    widget.graph_line_color = lineColor;
    widget.graph_time_window_min = timeWindowMin;
    widget.graph_display_mode = displayMode;
    widget.graph_bar_bucket_min = barBucketMin;
    if (pointCount > 0) {
      widget.graph_point_count = pointCount;
    } else {
      delete widget.graph_point_count;
    }
    if (el.fGraphLineColor) {
      el.fGraphLineColor.value = lineColor;
    }
    if (el.fGraphTimeWindowMin) {
      el.fGraphTimeWindowMin.value = String(widget.graph_time_window_min);
    }
    if (el.fGraphHaHistory) {
      el.fGraphHaHistory.checked = widget.graph_ha_history === true;
    }
    if (el.fGraphPointCount) {
      el.fGraphPointCount.value = pointCount > 0 ? String(pointCount) : "";
    }
    if (el.fGraphDisplayMode) {
      el.fGraphDisplayMode.value = displayMode;
    }
    if (el.fGraphBarBucketMin) {
      el.fGraphBarBucketMin.value = String(barBucketMin);
    }
    if (el.fGraphBarBucketMinWrap) {
      el.fGraphBarBucketMinWrap.classList.toggle("hidden", displayMode !== "bars");
    }
    if (el.fGraphPointCountWrap) {
      el.fGraphPointCountWrap.classList.toggle("hidden", displayMode !== "line");
    }
  } else {
    if (el.fGraphLineColor) {
      el.fGraphLineColor.value = DEFAULT_GRAPH_LINE_COLOR;
    }
    if (el.fGraphTimeWindowMin) {
      el.fGraphTimeWindowMin.value = String(DEFAULT_GRAPH_TIME_WINDOW_MIN);
    }
    if (el.fGraphPointCount) {
      el.fGraphPointCount.value = "";
    }
    if (el.fGraphDisplayMode) {
      el.fGraphDisplayMode.value = DEFAULT_GRAPH_DISPLAY_MODE;
    }
    if (el.fGraphBarBucketMin) {
      el.fGraphBarBucketMin.value = String(DEFAULT_GRAPH_BAR_BUCKET_MIN);
    }
    if (el.fGraphBarBucketMinWrap) {
      el.fGraphBarBucketMinWrap.classList.add("hidden");
    }
  }

  if (isHeating) {
    const styleVariant = widget.style_variant === "arc_semi" ? "arc_semi" : "default";
    const arcOpening = ["left", "right", "top", "bottom"].includes(widget.arc_opening) ? widget.arc_opening : "left";
    widget.style_variant = styleVariant;
    widget.arc_opening = arcOpening;
    if (el.fHeatingStyleVariant) {
      el.fHeatingStyleVariant.value = styleVariant;
    }
    if (el.fHeatingArcOpening) {
      el.fHeatingArcOpening.value = arcOpening;
    }
    if (el.fHeatingArcOpeningWrap) {
      el.fHeatingArcOpeningWrap.classList.toggle("hidden", styleVariant !== "arc_semi");
    }
  } else {
    if (el.fHeatingStyleVariant) {
      el.fHeatingStyleVariant.value = "default";
    }
    if (el.fHeatingArcOpening) {
      el.fHeatingArcOpening.value = "left";
    }
    if (el.fHeatingArcOpeningWrap) {
      el.fHeatingArcOpeningWrap.classList.add("hidden");
    }
  }

  renderEntityOptions();
  refreshInspectorLayout();
  refreshEntitySourceWarning(widget);
}
