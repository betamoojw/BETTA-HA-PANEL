/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Validate Inspector edits and apply them to the selected widget.
 */
function renderInspectorChange(refreshInspector) {
  if (refreshInspector) {
    renderAll(); // marks dirty on its own
    return;
  }
  renderWidgets();
  renderCanvas();
  markDirty(); // autoApplyInspector()'s live-as-you-type path -- most inspector edits go through here
  refreshInspectorLayout();
}

function applyInspector(options = {}) {
  const widget = selectedWidget();
  if (!widget) return false;

  const refreshInspector = options.refreshInspector !== false;
  const softEntityValidation = options.softEntityValidation === true;

  const widgetType = widget.type;
  let alarmPanelValue = null;
  try { if (widgetType === "alarm_panel") alarmPanelValue = alarmPanelReadInspector(); }
  catch (error) { setStatus(error.message, true); return false; }
  const sliderDomain = widgetType === "slider"
    ? normalizeSliderEntityDomain(el.fSliderEntityDomain?.value)
    : DEFAULT_SLIDER_ENTITY_DOMAIN;
  const buttonMode = widgetType === "button"
    ? normalizeButtonMode(el.fButtonMode?.value)
    : DEFAULT_BUTTON_MODE;
  const secondaryConfig = secondaryEntityConfigForWidgetType(widgetType);
  const tertiaryConfig = tertiaryEntityConfigForWidgetType(widgetType);
  const keepKnx = widget.binding?.source === "knx" && !el.fEntity.value.trim();
  const typedEntityId = el.fEntity.value.trim();
  const nextEntityId = keepKnx || widgetType === "vacuum_tile" ? typedEntityId :
    typedEntityId || pickDefaultEntityForWidgetType(widgetType, sliderDomain, buttonMode);

  const cameraSource=widgetType==="camera_tile"?(el.fCameraSource?.value.trim()||""):"";
  if(cameraSource&&!/^[a-z0-9_-]{1,23}$/.test(cameraSource))return false;
  if(cameraSource!==widget.camera_source && !cameraEditor.sourceSupported(cameraSource)){
    setStatus(t("cam.unavailable"),true);return false;
  }
  const primaryEntityValid = keepKnx || !!cameraSource || (widgetType === "vacuum_tile" && !nextEntityId) ||
    entityMatchesWidgetType({ id: nextEntityId }, widgetType, sliderDomain, buttonMode);
  if (!primaryEntityValid && !softEntityValidation) {
    const allowedDomains = allowedEntityDomainsForWidgetType(widgetType, sliderDomain, buttonMode);
    const allowedHint = allowedDomains.length ? allowedDomains.join(", ") : t("layout.status.expected_domain");
    setStatus(t("layout.status.entity_domain_required", { domains: allowedHint }), true);
    return false;
  }

  widget.title = el.fTitle.value.trim();
  const previousEntityId = String(widget.entity_id || "");
  if (primaryEntityValid) {
    widget.entity_id = cameraSource ? "" : nextEntityId;
    if (!keepKnx) delete widget.binding;
  }
  if(cameraSource)widget.camera_source=cameraSource;else delete widget.camera_source;
  if (widgetType === "solar_forecast") {
    // Store what the user typed; an emptied field stays empty (slot disabled).
    widget.forecast_today_entity_id = el.fSolarForecastToday?.value.trim() ?? "";
    widget.forecast_tomorrow_entity_id = el.fSolarForecastTomorrow?.value.trim() ?? "";
    widget.forecast_day_3_entity_id = el.fSolarForecastDay3?.value.trim() ?? "";
    widget.forecast_day_4_entity_id = el.fSolarForecastDay4?.value.trim() ?? "";
    widget.forecast_day_5_entity_id = el.fSolarForecastDay5?.value.trim() ?? "";
    // Days 6 and 7 are stored only when set: a layout without them keeps its five days.
    for (const [key, input] of [["forecast_day_6_entity_id", el.fSolarForecastDay6], ["forecast_day_7_entity_id", el.fSolarForecastDay7]]) {
      const value = input?.value.trim() ?? "";
      if (value) widget[key] = value; else delete widget[key];
    }
    widget.solar_forecast_bar_orientation = normalizeSolarForecastBarOrientation(el.fSolarForecastBarOrientation?.value);
    const barMax = Number(el.fSolarForecastBarMax?.value);
    if (Number.isFinite(barMax) && barMax > 0) {
      widget.solar_forecast_bar_max_kwh = barMax;
    } else {
      delete widget.solar_forecast_bar_max_kwh;
    }
    const baseline = Number(el.fSolarForecastBaseline?.value);
    if (Number.isFinite(baseline) && baseline > 0) {
      widget.solar_forecast_baseline_kwh = baseline;
    } else {
      delete widget.solar_forecast_baseline_kwh;
    }
    delete widget.secondary_entity_id;
  } else {
    delete widget.forecast_today_entity_id;
    delete widget.forecast_tomorrow_entity_id;
    delete widget.forecast_day_3_entity_id;
    delete widget.forecast_day_4_entity_id;
    delete widget.forecast_day_5_entity_id;
    delete widget.forecast_day_6_entity_id;
    delete widget.forecast_day_7_entity_id;
    delete widget.solar_forecast_bar_max_kwh;
    delete widget.solar_forecast_baseline_kwh;
    delete widget.solar_forecast_bar_orientation;
  }
  for (const [key, input] of [
    ["precond_entity_id", el.fCarPrecond],
    ["lock_entity_id", el.fCarLock],
    ["interior_temp_entity_id", el.fCarTemp],
  ]) {
    const value = widgetType === "car_widget" ? (input?.value.trim() ?? "") : "";
    if (value) widget[key] = value;
    else delete widget[key];
  }
  if (!airSaveInspector(widget, widgetType)) return false;
  bambuSaveInspector(widget, widgetType);
  stockSaveInspector(widget, widgetType);
  sensorListSaveInspector(widget, widgetType);
  alarmPanelSaveInspector(widget, widgetType, alarmPanelValue);
  if (!evccSaveInspector(widget, widgetType)) return false;
  // Energy timeline: the two battery counters go together (the firmware ignores half a battery).
  for (const [key, input] of [
    ["battery_charge_entity_id", el.fEtlCharge],
    ["battery_discharge_entity_id", el.fEtlDischarge],
    ["battery_soc_entity_id", el.fEtlSoc],
    ["forecast_today_entity_id", el.fEtlForecast],
  ]) {
    const value = widgetType === "energy_timeline" ? (input?.value.trim() ?? "") : "";
    if (value) widget[key] = value;
    else if (key !== "forecast_today_entity_id" || widgetType !== "solar_forecast") delete widget[key];
  }
  if (widgetType !== "energy_timeline") {
    delete widget.battery_charge_entity_id;
    delete widget.battery_discharge_entity_id;
    delete widget.battery_soc_entity_id;
  }
  if (widgetType === "vacuum_tile") {
    const defaultMode = (el.fVacuumDefaultMode?.value || "").trim();
    if (defaultMode) widget.default_mode = defaultMode;
    else delete widget.default_mode;
    const battery = (el.fVacuumBattery?.value || "").trim();
    if (battery) widget.battery_entity_id = battery;
    else delete widget.battery_entity_id;
  } else {
    delete widget.default_mode;
    delete widget.battery_entity_id;
  }
  if (widgetType === "binary_tile") {
    const mode = el.fBinaryDisplayMode?.value || "";
    if (mode) widget.display_mode = mode;
    else delete widget.display_mode;
  } else {
    delete widget.display_mode;
  }
  if (widgetType === "room_tile") {
    // One entity id per line (or comma separated), at most 7 besides the main sensor.
    const roomEntities = roomEntitiesFromInspector();
    widget.room_entities = roomEntities;
    // The extra field: an entity of the card that fits the mode, else it is dropped (and the controls say why).
    const extraMode = el.fRoomExtraMode?.value || "default";
    const extraEntity = el.fRoomExtraEntity?.value || "";
    applyRoomExtra(widget, extraMode, extraEntity, widget.entity_id, roomEntities);
    refreshRoomExtraControls(widget.entity_id, roomEntities, extraMode, widget.room_extra_entity_id || extraEntity);
    if (el.fRoomControls?.checked) widget.room_controls = true;
    else delete widget.room_controls; // default: off
  } else {
    delete widget.room_controls;
    delete widget.room_entities;
    delete widget.room_extra_mode;
    delete widget.room_extra_entity_id;
  }
  const weatherViewChoice = widgetType === "weather_tile" ? el.fWeatherView?.value || "now" : "now";
  const weatherButtons = widgetType === "weather_tile" && el.fWeatherSelector?.checked === true;
  // The greyed rows keep their values: the panel ignores a hours or days option its view never shows.
  const precipBox = el.fWeatherTilePrecip;
  if (widgetType === "weather_tile" && precipBox && !precipBox.checked) {
    widget.show_precipitation = false;
  } else {
    delete widget.show_precipitation; // default: shown
  }
  if (widgetType === "weather_tile" && el.fWeatherHourly?.checked) widget.weather_hourly = true;
  else delete widget.weather_hourly;
  if (weatherButtons) widget.weather_selector = true;
  else delete widget.weather_selector;
  if (widgetType === "weather_tile" && weatherViewChoice === "days") widget.weather_view = "days";
  else delete widget.weather_view;
  if (widgetType === "weather_tile" && el.fWeatherDays?.value !== "") widget.forecast_days = clamp(Number(el.fWeatherDays.value), 0, 7);
  else if (widgetType === "weather_tile") delete widget.forecast_days;
  saveReadabilityFields(widget);
  if (widgetSupportsName(widgetType) && el.fShowName && el.fShowName.checked !== widgetNameDefault(widgetType)) {
    widget.show_name = el.fShowName.checked; // only a deviation from the type's default is stored
  } else {
    delete widget.show_name;
  }
  if (["room_tile", "air_quality_tile"].includes(widgetType) && el.fShowIcon?.checked) widget.show_icon = true;
  else delete widget.show_icon; // default: off
  delete widget.sensor_show_label;
  if (widgetType === "camera_tile" && el.fCameraLive?.checked) widget.camera_live = true;
  else delete widget.camera_live; // off by default
  if (widgetType === "lock_tile" && el.fLockConfirm?.checked) {
    widget.lock_confirm = true;
  } else {
    delete widget.lock_confirm; // default: no confirmation
  }
  // parqet_portfolio: the dividends sensor and the percentages-only option (gain is the secondary entity, XIRR the tertiary one)
  const dividends = (el.fParqetDividends?.value || "").trim();
  if (widgetType === "parqet_portfolio" && dividends) widget.dividends_entity_id = dividends;
  else delete widget.dividends_entity_id;
  const portfolioReturn = (el.fParqetReturn?.value || "").trim();
  if (widgetType === "parqet_portfolio" && portfolioReturn) widget.return_entity_id = portfolioReturn;
  else delete widget.return_entity_id;
  if (widgetType === "parqet_portfolio" && el.fParqetHideAmounts?.checked) widget.parqet_hide_amounts = true;
  else delete widget.parqet_hide_amounts;
  // The selector buttons are on unless the layout says false.
  if (widgetType === "parqet_portfolio" && el.fParqetSelector && !el.fParqetSelector.checked) widget.parqet_selector = false;
  else delete widget.parqet_selector;
  if (widgetType === "parqet_portfolio" && el.fParqetView?.value === "holdings") widget.parqet_view = "holdings"; // performance is the default
  else delete widget.parqet_view;
  const parqetInterval = el.fParqetInterval?.value || "";
  if (widgetType === "parqet_portfolio" && ["1d", "1w", "1m", "ytd"].includes(parqetInterval)) widget.parqet_interval = parqetInterval; // max (the sensors) is the default
  else delete widget.parqet_interval;
  // energy_price_forecast: the price timeline card's options, all off by default; the average sensor is the secondary entity
  if (widgetType === "energy_price_forecast" && el.fPriceSelector?.checked) widget.price_selector = true; // off shows the running 24 hours
  else delete widget.price_selector;
  if (widgetType === "energy_price_forecast" && el.fPriceCheapTimes?.checked) widget.price_cheap_times = true;
  else delete widget.price_cheap_times;
  if (widgetType === "energy_price_forecast" && el.fPriceLine?.checked) widget.price_line = true;
  else delete widget.price_line;
  const priceAverage = Number(String(el.fPriceAverage?.value ?? "").replace(",", "."));
  if (widgetType === "energy_price_forecast" && Number.isFinite(priceAverage) && priceAverage > 0 && priceAverage <= 5) widget.price_average = priceAverage;
  else delete widget.price_average;
  const alarmChosen = ALARM_ACTION_FIELDS.filter(([key]) => el[key]?.checked).map(([, action]) => action);
  if (widgetType === "alarm_tile" && alarmChosen.length > 0 && alarmChosen.length < ALARM_ACTION_FIELDS.length) {
    widget.alarm_actions = alarmChosen; // only a deviation from "all actions" is stored
  } else if (widgetType !== "alarm_panel") {
    delete widget.alarm_actions;
  }
  if (!keepKnx && ["sensor", "binary_tile", "contact_tile", "lock_tile", "alarm_tile", "vacuum_tile"].includes(widgetType) && el.fHistoryPopup?.checked) {
    widget.history_popup = true;
  } else {
    delete widget.history_popup;
  }
  if (widgetType === "sensor" && el.fSensorShowAge && !el.fSensorShowAge.checked) {
    widget.sensor_show_age = false;
  } else {
    delete widget.sensor_show_age; // default: shown
  }
  if (widgetType !== "sensor") {
    delete widget.sensor_format;
    delete widget.sensor_unit;
  } else if (widget.sensor_view !== "list") {
    // A choice the device class does not offer (hidden, or the list of another class still shown) keeps the saved
    // value for when such a sensor is chosen again; the first choice is the default and is not saved.
    const format = sensorFormatChoices(widget, nextEntityId);
    const formatValue = el.fSensorFormat?.value || "";
    if (format && format.values.includes(formatValue)) {
      if (formatValue === format.values[0]) delete widget.sensor_format;
      else widget.sensor_format = formatValue;
    }
    const unit = sensorUnitChoices(widget, nextEntityId);
    const unitValue = el.fSensorUnit?.value ?? "";
    if (unit && unit.values.includes(unitValue)) {
      if (!unitValue) delete widget.sensor_unit;
      else widget.sensor_unit = unitValue;
    }
  }
  if (secondaryConfig.enabled && !keepKnx) {
    const typedSecondaryEntityId = el.fSecondaryEntity.value.trim();
    const defaultSecondaryEntityId = widgetType === "sonos_favorites"
      ? DEFAULT_SONOS_FAVORITES_SENSOR
      : pickDefaultSecondaryEntity(widgetType, secondaryConfig.domain);
    const secondaryEntityId = secondaryConfig.optional
      ? typedSecondaryEntityId
      : (typedSecondaryEntityId || defaultSecondaryEntityId);
    const effectiveSecondaryEntityId = widgetType === "sonos_favorites"
      ? (secondaryEntityId || DEFAULT_SONOS_FAVORITES_SENSOR)
      : secondaryEntityId;
    if (effectiveSecondaryEntityId.length > 0 && !effectiveSecondaryEntityId.startsWith(`${secondaryConfig.domain}.`)) {
      if (!softEntityValidation) {
        setStatus(t(secondaryConfig.invalidStatusKey), true);
        return false;
      }
    } else {
      widget.secondary_entity_id = effectiveSecondaryEntityId;
    }
  } else if (widgetType === "bambu_printer" || widgetType === "wallbox_evcc" || widgetType === "solar_forecast") {
    delete widget.secondary_entity_id; // These widgets use named bindings.
  } else {
    widget.secondary_entity_id = "";
  }
  if (tertiaryConfig.enabled && !keepKnx) {
    const typedTertiaryEntityId = el.fTertiaryEntity?.value.trim() || "";
    const tertiaryEntityId = tertiaryConfig.optional
      ? typedTertiaryEntityId
      : (typedTertiaryEntityId || pickDefaultEntityForWidgetType(tertiaryConfig.domain));
    if (tertiaryEntityId.length > 0 && !tertiaryEntityId.startsWith(`${tertiaryConfig.domain}.`)) {
      if (!softEntityValidation) {
        setStatus(t(tertiaryConfig.invalidStatusKey), true);
        return false;
      }
    } else {
      widget.tertiary_entity_id = tertiaryEntityId;
    }
  } else {
    delete widget.tertiary_entity_id;
  }
  if (widgetType === "button") {
    widget.button_mode = buttonMode;
    widget.button_accent_color = normalizeHexColor(el.fButtonAccentColor?.value, DEFAULT_BUTTON_ACCENT_COLOR);
  } else {
    delete widget.button_mode;
    delete widget.button_accent_color;
  }
  if (widgetType === "slider") {
    widget.slider_entity_domain = sliderDomain;
    let direction = normalizeSliderDirection(el.fSliderDirection?.value);
    // A blind or shutter is dragged up and down: choose the vertical direction when a cover is picked.
    if (direction === "auto" && String(widget.entity_id || "").startsWith("cover.") && !previousEntityId.startsWith("cover.")) {
      direction = "bottom_to_top";
      if (el.fSliderDirection) el.fSliderDirection.value = direction;
    }
    widget.slider_direction = direction;
    widget.slider_accent_color = normalizeHexColor(el.fSliderAccentColor?.value, DEFAULT_SLIDER_ACCENT_COLOR);
  } else {
    delete widget.slider_entity_domain;
    delete widget.slider_direction;
    delete widget.slider_accent_color;
  }
  if (widgetType === "graph") {
    widget.graph_line_color = normalizeHexColor(el.fGraphLineColor?.value, DEFAULT_GRAPH_LINE_COLOR);
    widget.graph_time_window_min = normalizeGraphTimeWindowMin(el.fGraphTimeWindowMin?.value);
    widget.graph_display_mode = normalizeGraphDisplayMode(el.fGraphDisplayMode?.value);
    widget.graph_bar_bucket_min = normalizeGraphBarBucketMin(el.fGraphBarBucketMin?.value);
    if (!keepKnx && el.fGraphHaHistory?.checked) {
      widget.graph_ha_history = true;
    } else {
      delete widget.graph_ha_history; // default: the panel collects its own history
    }
    const graphPointCount = normalizeGraphPointCount(el.fGraphPointCount?.value);
    if (graphPointCount > 0) {
      widget.graph_point_count = graphPointCount;
    } else {
      delete widget.graph_point_count;
    }
  } else {
    delete widget.graph_line_color;
    delete widget.graph_time_window_min;
    delete widget.graph_point_count;
    delete widget.graph_display_mode;
    delete widget.graph_bar_bucket_min;
    delete widget.graph_ha_history;
  }
  if (widgetType === "heating_tile") {
    const variant = el.fHeatingStyleVariant?.value === "arc_semi" ? "arc_semi" : "default";
    widget.style_variant = variant;
    if (variant === "arc_semi") {
      const opening = el.fHeatingArcOpening?.value;
      widget.arc_opening = ["left", "right", "top", "bottom"].includes(opening) ? opening : "left";
    } else {
      delete widget.arc_opening;
    }
  } else if (widgetType === "gauge") {
    widget.style_variant = GAUGE_STYLES.includes(el.fGaugeStyle?.value) ? el.fGaugeStyle.value : "linear";
    delete widget.arc_opening;
  } else if (widgetType === "energy_timeline") {
    if (el.fEtlStyle?.value === "nested") widget.style_variant = "nested";
    else delete widget.style_variant;
    delete widget.arc_opening;
  } else {
    delete widget.style_variant;
    delete widget.arc_opening;
  }
  if (widgetType === "gauge") {
    const min = Number(el.fGaugeMin?.value);
    const max = Number(el.fGaugeMax?.value);
    widget.gauge_min = Number.isFinite(min) ? min : 0;
    widget.gauge_max = Number.isFinite(max) && max > widget.gauge_min ? max : widget.gauge_min + 100;
    widget.gauge_bar_style = el.fGaugeBarStyle?.value === "segmented" ? "segmented" : "smooth";
    const segments = widget.gauge_bar_style === "segmented" ? normalizeGaugeSegmentCount(el.fGaugeSegmentCount?.value) : 0;
    if (segments) {
      widget.gauge_segment_count = segments;
    } else {
      delete widget.gauge_segment_count;
    }
    const colorMode = ["gradient", "range"].includes(el.fGaugeColorMode?.value) ? el.fGaugeColorMode.value : "";
    widget.gauge_color_mode = colorMode;
    if (colorMode === "gradient" || colorMode === "range") {
      widget.gauge_color_low = normalizeHexColor(el.fGaugeColorLow?.value, "#3b82f6");
      widget.gauge_color_high = normalizeHexColor(el.fGaugeColorHigh?.value, "#ef4444");
    } else {
      delete widget.gauge_color_low;
      delete widget.gauge_color_high;
    }
    if (colorMode === "range") {
      const targetLow = Number(el.fGaugeTargetLow?.value);
      const targetHigh = Number(el.fGaugeTargetHigh?.value);
      widget.gauge_target_low = Number.isFinite(targetLow) ? targetLow : widget.gauge_min;
      widget.gauge_target_high =
        Number.isFinite(targetHigh) && targetHigh > widget.gauge_target_low ? targetHigh : widget.gauge_target_low + 1;
      widget.gauge_target_color = normalizeHexColor(el.fGaugeTargetColor?.value, "#4fcb7e");
    } else {
      delete widget.gauge_target_low;
      delete widget.gauge_target_high;
      delete widget.gauge_target_color;
    }
  } else {
    delete widget.gauge_min;
    delete widget.gauge_max;
    delete widget.gauge_bar_style;
    delete widget.gauge_segment_count;
    delete widget.gauge_color_mode;
    delete widget.gauge_color_low;
    delete widget.gauge_color_high;
    delete widget.gauge_target_low;
    delete widget.gauge_target_high;
    delete widget.gauge_target_color;
  }
  const previousWidth = widget.rect.w;
  widget.rect = clampRectToCanvas(
    {
      x: Number(el.fX.value || 0),
      y: Number(el.fY.value || 0),
      w: Number(el.fW.value || widget.rect.w),
      h: Number(el.fH.value || widget.rect.h),
    },
    widgetSizeType(widget)
  );
  if (widget.rect.w !== previousWidth) autoGaugeName(widget);
  editor.selectedWidgetId = widget.id;
  renderVacuumSelection(widget, previousEntityId, () => renderInspectorChange(refreshInspector));
  return true;
}

function autoApplyInspector(options = {}) {
  const result = applyInspector({
    refreshInspector: false,
    ...options,
  });
  updateSensorEntityInfo();
  return result;
}

function bindInspectorAutoApply(input, events = ["change"], options = {}) {
  if (!input) return;
  const handler = () => autoApplyInspector(options);
  for (const eventName of events) {
    input.addEventListener(eventName, handler);
  }
}
