/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Entity choices, sensor metadata and field visibility in the Inspector.
 */
function renderEntityOptions() {
  const inspectorType = inspectorWidgetType();
  const sliderDomain = inspectorSliderEntityDomain();
  const buttonMode = inspectorButtonMode();
  const secondaryConfig = secondaryEntityConfigForWidgetType(inspectorType);
  const tertiaryConfig = tertiaryEntityConfigForWidgetType(inspectorType);
  const inspectorOptions = listEntitiesForWidgetType(inspectorType, sliderDomain, buttonMode);
  const primaryOptions = inspectorOptions.length > 0 || strictEntitySourceType(inspectorType) ? inspectorOptions : editor.entities;
  setEntityOptionsList(el.entityOptions, primaryOptions.slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS));

  setEntityOptionsList(
    el.sensorEntityOptions,
    (secondaryConfig.domain || inspectorType === "solar_forecast")
      ? applyEntityClassRule(listEntitiesByDomain(inspectorType === "solar_forecast" ? "sensor" : secondaryConfig.domain), inspectorType, "secondary").slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS)
      : [],
  );
  setEntityOptionsList(
    document.getElementById("tertiaryEntityOptions"),
    tertiaryConfig.enabled ? applyEntityClassRule(listEntitiesByDomain(tertiaryConfig.domain), inspectorType, "tertiary").slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS) : [],
  );
  setEntityOptionsList(
    document.getElementById("carPrecondOptions"),
    ["switch", "input_boolean", "climate", "button", "input_button", "select"]
      .flatMap((domain) => listEntitiesByDomain(domain)).slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS),
  );
  setEntityOptionsList(
    document.getElementById("carLockOptions"),
    ["lock", "binary_sensor"].flatMap((domain) => listEntitiesByDomain(domain)).slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS),
  );
  bambuFillOptions(); evccFillOptions();
  if (el.energyEntityOptions) {
    setEntityOptionsList(el.energyEntityOptions, listEntitiesByDomain("sensor").slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS));
  }
  if (el.houseSensorOptions) {
    setEntityOptionsList(el.houseSensorOptions, listEntitiesByDomain("sensor").slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS));
  }
  if (el.settingsWeatherEntityOptions) {
    setEntityOptionsList(
      el.settingsWeatherEntityOptions,
      listEntitiesByDomain("weather").slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS),
    );
  }
  if (el.settingsStockEntityOptions) {
    setEntityOptionsList(
      el.settingsStockEntityOptions,
      listEntitiesByDomain("sensor").slice(0, ENTITY_AUTOCOMPLETE_MAX_ITEMS),
    );
  }

  if (el.fSecondaryEntityLabel) {
    const primaryLabelKey = inspectorType === "solar_forecast"
      ? "layout.inspector.solar_remaining_entity"
      : inspectorType === "energy_timeline"
        ? "layout.inspector.entity_energy_timeline"
        : inspectorType === "parqet_portfolio"
          ? "layout.inspector.parqet_total_value"
          : inspectorType === "stock_quotes"
            ? "layout.inspector.stock_quote_first"
            : "layout.inspector.entity";
    setTextById("fEntityLabel", primaryLabelKey);
    el.fSecondaryEntityLabel.textContent = t(secondaryConfig.labelKey, {}, secondaryConfig.labelFallback);
  }
  if (el.weatherReportHint) {
    el.weatherReportHint.classList.toggle("hidden", inspectorType !== "weather_tile");
    el.weatherReportHint.textContent = t("layout.inspector.weather_report_hint");
  }
  if (el.sonosFavoritesHint) {
    el.sonosFavoritesHint.classList.toggle("hidden", inspectorType !== "sonos_favorites");
    el.sonosFavoritesHint.textContent = t("layout.inspector.sonos_favorites_hint");
  }
  if (el.fTertiaryEntityLabel) {
    el.fTertiaryEntityLabel.textContent = t(tertiaryConfig.labelKey, {}, tertiaryConfig.labelFallback);
  }

  const knxBound = selectedWidget()?.binding?.source === "knx";
  const secondaryEnabled = secondaryConfig.enabled && !knxBound;
  if (el.fSecondaryEntityWrap) {
    el.fSecondaryEntityWrap.classList.toggle("hidden", !secondaryEnabled);
  }
  el.fSecondaryEntity.disabled = !secondaryEnabled;
  if (!secondaryEnabled) {
    el.fSecondaryEntity.value = "";
  }

  const tertiaryEnabled = tertiaryConfig.enabled && !knxBound;
  if (el.fTertiaryEntityWrap) {
    el.fTertiaryEntityWrap.classList.toggle("hidden", !tertiaryEnabled);
  }
  if (el.fTertiaryEntity) {
    el.fTertiaryEntity.disabled = !tertiaryEnabled;
    if (!tertiaryEnabled) {
      el.fTertiaryEntity.value = "";
    }
  }

  const primaryEnabled = inspectorType !== "empty_tile";
  if (el.fEntityWrap) {
    el.fEntityWrap.classList.toggle("hidden", !primaryEnabled || knxBound || inspectorType === "wallbox_evcc");
  }
  if (el.fEntity) {
    el.fEntity.disabled = !primaryEnabled;
    if (!primaryEnabled) {
      el.fEntity.value = "";
    }
  }

  document.querySelectorAll("[data-inspector-entity-target]").forEach((button) => {
    const target = inspectorEntityPickerTarget(button.dataset.inspectorEntityTarget || "");
    button.disabled = !haEnabled() || !target;
  });
}

// The rows under the weather view choice: hours belong to today, days and rain to the days, the start view to the switch.
function updateWeatherViewRows(view, selector) {
  // A row that does not apply to the chosen view stays in place, greyed out and with its value kept.
  const grey = (rowId, inputId, off) => {
    document.getElementById(rowId)?.classList.toggle("is-inactive", off);
    const input = document.getElementById(inputId);
    if (input) input.disabled = off;
  };
  const hours = view === "now" || selector, days = view === "days" || selector; // the buttons make both views reachable
  grey("fWeatherHourlyRow", "fWeatherHourly", !hours);
  document.getElementById("fWeatherHourlyHint")?.classList.toggle("is-inactive", !hours);
  grey("fWeatherDaysRow", "fWeatherDays", !days);
  grey("fWeatherTilePrecipRow", "fWeatherTilePrecip", !days);
}

const ROOM_EXTRA_NONE_KEYS = { humidity: "humidity", cover: "cover", media_player: "media" };

// The room list uses a hidden newline-separated input for its existing validation and save path (up to seven extras).
function roomEntitiesFromInspector() {
  return (el.fRoomEntities?.value || "")
    .split(/[\n,;]+/)
    .map((v) => v.trim())
    .filter((v) => /^[a-z0-9_]+\.[A-Za-z0-9_]+$/.test(v))
    .slice(0, 7);
}

// Fills the room card's two extra-field controls from the entities the card already has: the choice is limited to them,
// so the field never adds a subscription; without a fitting entity the hint says how to get one.
function refreshRoomExtraControls(primary, extras, mode, entityId) {
  if (!el.fRoomExtraMode || !el.fRoomExtraEntity) return;
  const current = ROOM_EXTRA_MODES.includes(mode) ? mode : "default";
  el.fRoomExtraMode.value = current;
  const candidates = roomExtraCandidates(current, primary, extras);
  el.fRoomExtraEntity.innerHTML = "";
  for (const id of candidates) {
    const option = document.createElement("option");
    option.value = id;
    option.textContent = id;
    el.fRoomExtraEntity.appendChild(option);
  }
  if (candidates.includes(entityId)) el.fRoomExtraEntity.value = entityId;
  el.fRoomExtraEntity.disabled = candidates.length === 0;
  if (el.fRoomExtraEntityWrap) el.fRoomExtraEntityWrap.classList.toggle("hidden", current === "default");
  if (el.fRoomExtraHint) {
    el.fRoomExtraHint.textContent = t("layout.inspector.room_extra_hint");
  }
  if (el.fRoomExtraWarning) {
    const missing = current !== "default" && candidates.length === 0;
    el.fRoomExtraWarning.hidden = !missing;
    el.fRoomExtraWarning.textContent = missing ? t(`layout.inspector.room_extra_none_${ROOM_EXTRA_NONE_KEYS[current]}`) : "";
  }
}

// Entity metadata names its device class and unit in the Inspector. The Sensor tile offers the time format for a timestamp
// sensor (device_class timestamp, or a format saved before the entity list was loaded).
function entityDisplayInfo(entityId) {
  if (!entityId) return {};
  if (entityId.startsWith("knx:")) return knxPreview.get(entityId) || {};
  const listed = editor.entities.find((entity) => entity?.id === entityId) || {};
  const live = editor.stateMeta?.get(entityId) || {};
  return { ...listed, ...live, device_class: live.device_class || listed.device_class || "", unit: live.unit || listed.unit || "" };
}

function entityHasDeviceClass(entityId) {
  return /^(binary_sensor|button|cover|event|humidifier|media_player|number|sensor|switch|update|valve)\./.test(entityId || "");
}

// A binary sensor's class can mean something else than a sensor's of the same name (power: on/off, not watts).
function deviceClassLabel(deviceClass, entityId = "") {
  if (!deviceClass) return "";
  const fallback = t(`device_class.${deviceClass}`, {}, deviceClass);
  const domain = String(entityId).split(".")[0];
  return t(`device_class.${domain === "binary_sensor" ? "binary" : domain}.${deviceClass}`, {}, fallback);
}

// Show class and unit chips when metadata is ready. Only a listed entity can show “none”.
function entityClassChips(entityId) {
  const listed = editor.entities.find((entity) => entity?.id === entityId);
  if (!listed && !editor.stateMeta?.has(entityId)) return [];
  const info = entityDisplayInfo(entityId);
  // Report a supplied class even for a future/custom domain; only class-capable platforms get a "none" badge.
  if (!entityHasDeviceClass(entityId) && !info.device_class) return [];
  const label = deviceClassLabel(info.device_class || "", entityId);
  if (!label && !listed) return [];
  const chips = [label ? { text: label, title: t("inspector.device_class") }
    : { text: t("inspector.device_class_none"), title: t("inspector.device_class"), none: true }];
  if (info.unit) chips.push({ text: info.unit, title: t("inspector.unit") });
  return chips;
}

// The Sensor tile's sensor_format and sensor_unit choices by device class (ha_sensor_value.h, w_sensor.c); the first
// value is the default. Without a known class a saved value names its class, so it stays editable before the entity
// list has loaded.
const SENSOR_FORMAT_CLASSES = {
  timestamp: { label: "sensor_time_format", values: ["datetime", "date", "time", "relative"] },
  duration: { label: "sensor_format", values: ["text", "clock", "raw"] },
  date: { label: "sensor_format", values: ["date", "relative"] },
};
const SENSOR_UNIT_CLASSES = {
  temperature: { label: "sensor_unit", values: ["", "degree", "hide"] }, // the default reads as the unit itself
  power: { label: "sensor_unit", values: ["", "auto", "hide"], defaultText: "ha" },
  monetary: { label: "sensor_currency", values: ["", "code", "hide"], defaultText: "symbol" },
  plain: { label: "sensor_unit", values: ["", "hide"], defaultText: "show" },
};
const SENSOR_UNIT_CLASS_OF = {
  temperature: "temperature", temperature_delta: "temperature", power: "power", apparent_power: "power",
  reactive_power: "power", energy: "power", energy_storage: "power", monetary: "monetary",
};
const SENSOR_NO_UNIT_CHOICE = ["timestamp", "date", "duration", "enum"];

function sensorFormatChoices(widget, entityId) {
  if ((el.fType?.value || widget?.type) !== "sensor" || !entityId.startsWith("sensor.")) return null;
  const dc = entityDisplayInfo(entityId).device_class || "";
  if (SENSOR_FORMAT_CLASSES[dc]) return SENSOR_FORMAT_CLASSES[dc];
  const saved = widget?.sensor_format;
  if (dc || !saved) return null;
  return ["text", "clock", "raw"].includes(saved) ? SENSOR_FORMAT_CLASSES.duration : SENSOR_FORMAT_CLASSES.timestamp;
}

function sensorUnitChoices(widget, entityId) {
  if ((el.fType?.value || widget?.type) !== "sensor" || !entityId.startsWith("sensor.")) return null;
  const info = entityDisplayInfo(entityId);
  const dc = info.device_class || "";
  if (SENSOR_UNIT_CLASS_OF[dc]) return SENSOR_UNIT_CLASSES[SENSOR_UNIT_CLASS_OF[dc]];
  if (info.unit && !SENSOR_NO_UNIT_CHOICE.includes(dc)) return SENSOR_UNIT_CLASSES.plain;
  const saved = widget?.sensor_unit;
  if (dc || !saved) return null;
  return SENSOR_UNIT_CLASSES[{ degree: "temperature", auto: "power", code: "monetary" }[saved] || "plain"];
}

function sensorChoiceText(choices, kind, value, unit) {
  if (kind !== "unit") return t(`layout.option.sensor_format.${value}`);
  if (value) return t(`layout.option.sensor_unit.${value}`);
  return choices.defaultText || !unit ? t(`layout.option.sensor_unit.${choices.defaultText || "show"}`) : unit;
}

// Fills a select with the class's choices (only when they change, so an open list is not rebuilt) and selects the
// saved value, or the default when the class does not offer it.
function fillSensorChoice(select, wrap, labelEl, choices, kind, saved, unit) {
  wrap?.classList.toggle("hidden", !choices);
  if (!choices || !select) return;
  if (labelEl) labelEl.textContent = t(`layout.inspector.${choices.label}`);
  const texts = choices.values.map((value) => sensorChoiceText(choices, kind, value, unit));
  const key = `${choices.values.join("|")}#${texts.join("|")}`;
  if (select.dataset?.choices !== key) {
    select.innerHTML = choices.values.map((value, i) => `<option value="${value}">${escapeHtml(texts[i])}</option>`).join("");
    if (select.dataset) select.dataset.choices = key;
  }
  select.value = choices.values.includes(saved || "") ? (saved || "") : choices.values[0];
}

function updateSensorEntityInfo(widget = selectedWidget()) {
  const type = el.fType?.value || widget?.type;
  const sensor = type === "sensor";
  const entityId = el.fEntity?.value.trim() || "";
  // A quote list names its quotes, not one sensor's device class.
  const chips = type === "empty_tile" || type === "wallbox_evcc" || type === "stock_quotes" ? [] : entityClassChips(entityId);
  if (el.fEntityClass) {
    el.fEntityClass.innerHTML = chips.map((chip) => `<span class="entity-class-chip${chip.none ? " is-none" : ""}" `
      + `title="${escapeHtml(chip.title)}">${escapeHtml(chip.text)}</span>`).join("");
    el.fEntityClass.dataset.text = chips.map((chip) => chip.text).join(" · ");
    el.fEntityClass.classList.toggle("hidden", chips.length === 0);
  }
  const format = sensor && widget?.sensor_view !== "list" ? sensorFormatChoices(widget, entityId) : null;
  const unit = sensor && widget?.sensor_view !== "list" ? sensorUnitChoices(widget, entityId) : null;
  const shownWidget = sensor && widget?.type === "sensor" ? widget : {};
  fillSensorChoice(el.fSensorFormat, el.fSensorFormatWrap, el.fSensorFormatLabel, format, "format",
    format ? shownWidget.sensor_format || format.values[0] : "", "");
  fillSensorChoice(el.fSensorUnit, el.fSensorUnitWrap, el.fSensorUnitLabel, unit, "unit",
    shownWidget.sensor_unit || "", entityDisplayInfo(entityId).unit || "");
}

// The bar-look choice (smooth/segmented) only means anything for the linear gauge style; the
// radial style always uses the arc, so its wrapper hides whenever "Radial" is selected.
function updateGaugeBarStyleVisibility() {
  if (!el.fGaugeBarStyleWrap) return;
  const isLinear = !el.fGaugeStyle || el.fGaugeStyle.value !== "radial";
  el.fGaugeBarStyleWrap.classList.toggle("hidden", !isLinear);
  // The LED block count only applies to the segmented bar.
  if (el.fGaugeSegmentCountWrap) {
    el.fGaugeSegmentCountWrap.classList.toggle("hidden", !isLinear || el.fGaugeBarStyle?.value !== "segmented");
  }
}

// The color-by-value mode decides which of the extra fields below it are relevant: "gradient"
// needs the two endpoint colors (labeled "at minimum"/"at maximum"), "range" needs the target
// band's numbers, its own "in range" color, and the same two color pickers relabeled
// "below range"/"above range" (they write the same gauge_color_low/high fields either way, see
// applyInspector() -- only the label and which other fields are visible next to them differ).
function updateGaugeColorModeVisibility() {
  if (!el.fGaugeColorMode) return;
  const mode = el.fGaugeColorMode.value;
  const isGradient = mode === "gradient";
  const isRange = mode === "range";
  if (el.fGaugeColorLowHighWrap) el.fGaugeColorLowHighWrap.classList.toggle("hidden", !isGradient && !isRange);
  if (el.fGaugeTargetRangeWrap) el.fGaugeTargetRangeWrap.classList.toggle("hidden", !isRange);
  if (el.fGaugeTargetColorWrap) el.fGaugeTargetColorWrap.classList.toggle("hidden", !isRange);
  setTextById("fGaugeColorLowLabel", isRange ? "layout.gauge.color_below" : "layout.gauge.color_min");
  setTextById("fGaugeColorHighLabel", isRange ? "layout.gauge.color_above" : "layout.gauge.color_max");
}
