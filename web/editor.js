// The config form. The choices mirror src/config/settings.cpp; anything the
// form does not know about is passed through unchanged.
import { FREQUENCY_HELP, validFrequency } from "./frequency.js";

const INTERVALS = ["off", "1m", "5m", "15m", "30m", "1h"];
// As in src/clock/time_zone.h.
const TIME_ZONES = [
  "UTC", "Africa/Johannesburg", "Africa/Lagos", "Africa/Nairobi", "America/Anchorage",
  "America/Chicago", "America/Denver", "America/Halifax", "America/Los_Angeles",
  "America/Mexico_City", "America/New_York", "America/Phoenix", "America/Sao_Paulo",
  "America/St_Johns", "America/Toronto", "America/Vancouver", "Asia/Bangkok", "Asia/Dubai",
  "Asia/Hong_Kong", "Asia/Jakarta", "Asia/Karachi", "Asia/Kathmandu", "Asia/Kolkata",
  "Asia/Manila", "Asia/Seoul", "Asia/Shanghai", "Asia/Singapore", "Asia/Taipei", "Asia/Tokyo",
  "Atlantic/Azores", "Atlantic/Canary", "Atlantic/Reykjavik", "Australia/Adelaide",
  "Australia/Brisbane", "Australia/Darwin", "Australia/Hobart", "Australia/Melbourne",
  "Australia/Perth", "Australia/Sydney", "Europe/Amsterdam", "Europe/Athens", "Europe/Berlin",
  "Europe/Brussels", "Europe/Bucharest", "Europe/Budapest", "Europe/Copenhagen", "Europe/Dublin",
  "Europe/Helsinki", "Europe/Istanbul", "Europe/Kyiv", "Europe/Lisbon", "Europe/London",
  "Europe/Luxembourg", "Europe/Madrid", "Europe/Moscow", "Europe/Oslo", "Europe/Paris",
  "Europe/Prague", "Europe/Riga", "Europe/Rome", "Europe/Sofia", "Europe/Stockholm",
  "Europe/Tallinn", "Europe/Vienna", "Europe/Vilnius", "Europe/Warsaw", "Europe/Zurich",
  "Pacific/Auckland", "Pacific/Honolulu",
];
const SETTINGS = {
  owner: {
    label: "Owner", text: true, maxLength: 24, pattern: "([!-~]([ -~]*[!-~])?)?",
    title: "Up to 24 plain characters, without leading or trailing spaces",
  },
  frequency_hz: {
    label: "Frequency (MHz)", min: 300, max: 928, step: "any", scale: 1e6,
    check: (hz) => (validFrequency(hz) ? "" : FREQUENCY_HELP),
  },
  volume: { label: "Volume", range: [0, 10] },
  ringtone: { label: "Ringtone", choices: ["Nokia SMS", "Nokia Tone", "Motorola", "Beep"] },
  led: {
    label: "LED colour",
    choices: ["Off", "Green", "Yellow-green", "Yellow", "Red", "Blue", "Cyan", "Purple", "White"],
  },
  reminder: { label: "Reminder", choices: INTERVALS },
  brightness: { label: "Brightness", range: [1, 8] },
  theme: {
    label: "Theme",
    choices: ["Blue", "Cyan", "Green", "Lime", "Yellow", "Orange", "Red", "Pink", "Purple", "White"],
  },
  timeout: { label: "Timeout", choices: ["off", "15s", "30s", "1m", "5m"] },
  saver: { label: "Battery saver", choices: ["off", "low", "high"] },
  dedupe: { label: "Ignore repeats", choices: INTERVALS },
  mute: { label: "Mute", toggle: true },
  german: { label: "German text", toggle: true },
  eventlog: { label: "Event log", toggle: true },
  baud: { label: "Baud rate", numbers: [512, 1200, 2400] },
  timezone: { label: "Time zone", choices: TIME_ZONES },
  dst: {
    label: "DST", choices: ["auto", "off", "+0:30", "+1", "+2"],
    names: { auto: "Auto", off: "Off", "+0:30": "+30 min", "+1": "+1 hour", "+2": "+2 hours" },
  },
  rubrics: { label: "DAPNET rubrics", toggle: true },
  rubric_select: { label: "Rubric choice", choices: ["open", "locked"] },
  rubric_ric: {
    label: "Rubric news RIC", min: 1, max: 2097151,
    check: (ric) => (ric === readers.rubric_name_ric?.() ? "The names RIC must differ" : ""),
  },
  rubric_name_ric: {
    label: "Rubric names RIC", min: 1, max: 2097151,
    check: (ric) => (ric === readers.rubric_ric?.() ? "The news RIC must differ" : ""),
  },
  chargelights: { label: "Charge lights", toggle: true },
  keylock: { label: "Key lock", toggle: true },
  showall: { label: "Show all RICs", toggle: true },
};
// Shown in groups, following the pager's Settings menu. General holds what the
// pager does not let you change.
const GROUPS = [
  ["General", ["owner", "timezone", "dst", "frequency_hz", "baud", "dedupe", "eventlog"]],
  ["Rubrics", ["rubrics", "rubric_select", "rubric_ric", "rubric_name_ric"]],
  ["Sound", ["volume", "mute", "ringtone"]],
  ["Display", ["brightness", "theme", "german", "timeout", "keylock"]],
  ["Alerts", ["led", "reminder", "showall"]],
  ["Power", ["saver", "chargelights"]],
];
const MAX_RICS = 32;

const $ = (id) => document.getElementById(id);

function element(tag, properties = {}, children = []) {
  const node = Object.assign(document.createElement(tag), properties);
  node.append(...children);
  return node;
}

// Values are shown starting with a capital, as on the pager, but sent as the
// protocol spells them.
const label = (value) => String(value).charAt(0).toUpperCase() + String(value).slice(1);

function select(choices, value, names = {}) {
  // Keep a value this page does not know, such as one from newer firmware.
  const all = choices.includes(value) ? choices : [...choices, value];
  return element("select", {}, all.map((c) => element("option", { value: c, selected: c === value }, [names[c] ?? label(c)])));
}

let original = null;
let readers = {};
let rubricRows = null;

function settingField(key, value) {
  const spec = SETTINGS[key];
  if (!spec) return null;
  let input;
  if (spec.toggle) {
    input = select(["on", "off"], value ? "on" : "off");
    readers[key] = () => input.value === "on";
  } else if (spec.text) {
    input = element("input", { maxLength: spec.maxLength, pattern: spec.pattern, title: spec.title });
    input.value = String(value);
    readers[key] = () => input.value;
  } else if (spec.numbers) {
    input = select(spec.numbers.map(String), String(value));
    readers[key] = () => Number(input.value);
  } else if (spec.range) {
    const [low, high] = spec.range;
    const numbers = Array.from({ length: high - low + 1 }, (_, i) => String(low + i));
    input = select(numbers, String(value));
    readers[key] = () => Number(input.value);
  } else if (spec.choices) {
    input = select(spec.choices, value, spec.names);
    readers[key] = () => input.value;
  } else {
    const scale = spec.scale ?? 1;
    input = element("input", {
      type: "number", required: true, min: spec.min, max: spec.max, step: spec.step ?? 1,
    });
    input.value = value / scale;
    readers[key] = () => Math.round(Number(input.value) * scale);
    if (spec.check) {
      input.oninput = () => input.setCustomValidity(spec.check(readers[key]()));
      input.oninput();
    }
  }
  input.name = key;
  return element("label", {}, [spec.label, input]);
}

function ricRow(ric) {
  const number = element("input", { type: "number", required: true, min: 1, max: 2097151, ariaLabel: "RIC" });
  number.value = ric.ric ?? "";
  const name = element("input", {
    required: true, maxLength: 16, pattern: "[!-~]([ -~]*[!-~])?", ariaLabel: "Name",
    title: "1 to 16 plain characters, without leading or trailing spaces",
  });
  name.value = ric.name ?? "";
  const type = select(["personal", "group"], ric.type ?? "personal");
  type.ariaLabel = "Type";
  const notify = element("input", { type: "checkbox", checked: ric.notify ?? ric.alert ?? true, ariaLabel: "Notify" });
  const remind = element("input", { type: "checkbox", checked: ric.remind ?? true, ariaLabel: "Remind" });
  const muted = element("input", { type: "checkbox", checked: ric.muted ?? false, ariaLabel: "Muted" });
  const priority = element("input", { type: "checkbox", checked: ric.priority ?? false, ariaLabel: "Priority" });
  // New entries take the firmware's defaults for their type.
  if (ric.ric === undefined) type.onchange = () => { remind.checked = type.value === "personal"; };
  const remove = element("button", { type: "button", className: "remove", ariaLabel: "Remove RIC" }, ["×"]);
  const row = element("tr", {}, [number, name, type, notify, remind, muted, priority, remove].map((c) => element("td", {}, [c])));
  remove.onclick = () => { row.remove(); countRics(); };
  const { alert: _, ...rest } = ric;  // The old name for notify.
  row.read = () => ({
    ...rest, ric: Number(number.value), type: type.value, name: name.value,
    notify: notify.checked, remind: remind.checked, muted: muted.checked, priority: priority.checked,
  });
  return row;
}

function countRics() {
  $("add-ric").disabled = $("rics").rows.length >= MAX_RICS;
}

// One known rubric: its number, name and whether it is shown.
// choice is "shown", "hidden" or "default" (never chosen, which hides it).
function rubricRow(number, name, choice) {
  const shown = choice === "shown";
  const numberInput = element("input", { type: "number", required: true, min: 1, max: 95, ariaLabel: "Rubric" });
  numberInput.value = number ?? "";
  const nameInput = element("input", {
    maxLength: 16, pattern: "([!-~]([ -~]*[!-~])?)?", placeholder: "Not named yet", ariaLabel: "Name",
    title: "Up to 16 plain characters. A name heard from DAPNET replaces it",
  });
  nameInput.value = name ?? "";
  const shownBox = element("input", { type: "checkbox", checked: shown, ariaLabel: "Shown" });
  const remove = element("button", {
    type: "button", className: "delete",
    title: "Remove this rubric and its stored news. It comes back if DAPNET sends it again",
  }, ["Delete"]);
  const row = element("tr", {}, [numberInput, nameInput, shownBox, remove].map((c) => element("td", {}, [c])));
  remove.onclick = () => { row.remove(); checkRubrics(); };
  numberInput.oninput = checkRubrics;
  // Unticking a rubric never chosen leaves it unchosen, so that an unchanged
  // form changes nothing.
  row.read = () => ({
    number: Number(numberInput.value), name: nameInput.value,
    choice: shownBox.checked ? "shown" : choice === "default" ? "default" : "hidden",
  });
  row.numberInput = numberInput;
  return row;
}

// Each rubric may appear once.
function checkRubrics() {
  const seen = new Set();
  for (const row of rubricRows.rows) {
    const value = row.numberInput.value;
    row.numberInput.setCustomValidity(seen.has(value) ? "This rubric is listed twice" : "");
    seen.add(value);
  }
}

// The rubrics known or chosen, as a table. Unticked ones are hidden.
function rubricTable(config) {
  rubricRows = null;
  if (!config.rubric_names && !config.rubric_choices) return [];
  const names = config.rubric_names ?? {};
  const shown = new Set(config.rubric_choices?.shown ?? []);
  const hidden = new Set(config.rubric_choices?.hidden ?? []);
  const numbers = new Set([...Object.keys(names).map(Number), ...shown, ...hidden]);
  const choice = (n) => (shown.has(n) ? "shown" : hidden.has(n) ? "hidden" : "default");
  rubricRows = element("tbody", {}, [...numbers].sort((a, b) => a - b)
    .map((n) => rubricRow(n, names[n], choice(n))));
  const add = element("button", { type: "button", className: "link" }, ["+ Add rubric"]);
  add.onclick = () => {
    const row = rubricRow(undefined, "", "shown");
    rubricRows.append(row);
    row.numberInput.focus();
  };
  const head = element("thead", {}, [element("tr", {}, ["Rubric", "Name", "Shown", ""].map((t) => element("th", {}, [t])))]);
  return [
    element("p", { className: "muted small" }, [
      "Rubrics heard from DAPNET, with their names. Delete removes a rubric and its stored news " +
      "when you save. Changing them needs the PIN, if one is set.",
    ]),
    element("div", { className: "table-wrap" }, [element("table", { className: "rubrics" }, [head, rubricRows])]),
    add,
  ];
}

function readRubrics() {
  const rows = Array.from(rubricRows.rows, (row) => row.read());
  return {
    rubric_names: Object.fromEntries(rows.map((r) => [String(r.number), r.name])),
    rubric_choices: {
      shown: rows.filter((r) => r.choice === "shown").map((r) => r.number),
      hidden: rows.filter((r) => r.choice === "hidden").map((r) => r.number),
    },
  };
}

export function showConfig(config) {
  if (config?.version !== 1 || typeof config.settings !== "object" || !Array.isArray(config.rics)) {
    throw new Error("That is not an ESPAGER32 config.");
  }
  original = config;
  readers = {};
  $("settings").replaceChildren(...GROUPS.flatMap(([name, keys]) => {
    const fields = keys.filter((key) => key in config.settings)
      .map((key) => settingField(key, config.settings[key]));
    if (!fields.length) return [];
    const extra = name === "Rubrics" ? rubricTable(config) : [];
    return [element("h3", {}, [name]), element("div", { className: "settings" }, fields), ...extra];
  }));
  $("rics").replaceChildren(...config.rics.map(ricRow));
  countRics();
  $("editor").hidden = false;
}

export function editedConfig() {
  const settings = { ...original.settings };
  for (const [key, read] of Object.entries(readers)) settings[key] = read();
  const edited = { ...original, settings, rics: Array.from($("rics").rows, (row) => row.read()) };
  if (rubricRows) Object.assign(edited, readRubrics());
  return edited;
}

// A file may hold only part of a config; the rest keeps its current value.
export function mergeConfig(file) {
  const current = editedConfig();
  if (file?.version !== 1) throw new Error("That is not an ESPAGER32 config.");
  showConfig({
    ...current,
    settings: { ...current.settings, ...file.settings },
    rics: file.rics ?? current.rics,
    rubric_choices: file.rubric_choices ?? current.rubric_choices,
    rubric_names: file.rubric_names ?? current.rubric_names,
  });
}

$("add-ric").onclick = () => {
  const row = ricRow({});
  $("rics").append(row);
  row.querySelector("input").focus();
  countRics();
};
