import { configProblem, decodeBackup, encodeBackup } from "./backup.js";
import * as device from "./device.js";
import { editedConfig, mergeConfig, showConfig } from "./editor.js";
import { compareVersions } from "./version.js";

// Temporary: with ?noserial in the address the page never talks to the pager's
// firmware, only to its bootloader, so a pager that crashes on serial commands
// can still be flashed.
const NO_SERIAL = new URLSearchParams(location.search).has("noserial");

const $ = (id) => document.getElementById(id);

let port = null;
let releases = [];
let busy = false;
let pager = null;  // What the pager said in the handshake, or null.
let loaded = null;  // The config as last read from the pager, to spot edits.

// ---- Page state ----

function log(text) {
  $("log").textContent += text;
}

function say(text, warn = false) {
  $("status").hidden = false;
  $("message").textContent = text;
  $("message").classList.toggle("warn", warn);
}

function progress(label) {
  say(label);
  $("progress").hidden = false;
  $("progress").removeAttribute("value");
  return (fraction) => { $("progress").value = fraction; };
}

function selectedRelease() {
  return releases.find((release) => release.version === $("release").value);
}

function edited() {
  return !$("editor").hidden && loaded !== null && JSON.stringify(editedConfig()) !== loaded;
}

function refresh() {
  const supported = "serial" in navigator;
  $("connect").disabled = busy || !supported;
  $("connect").textContent = port ? "Reconnect" : "Connect";
  $("connect").classList.toggle("primary", !port);
  for (const button of document.querySelectorAll("[data-action]")) {
    button.disabled = busy || !port || ("firmware" in button.dataset && !selectedRelease());
  }
  $("editor-fields").disabled = busy;
  $("save").disabled = busy || !port || !edited();
  $("revert").disabled = busy || !port || !edited();
  $("pin").hidden = $("editor").hidden || !pager?.features?.includes("pin");
  $("events").hidden = !pager?.features?.includes("eventlog");
  $("pin-set").disabled = busy;
  $("pin-clear").disabled = busy;
  showPin();
  $("release").disabled = busy || !releases.length;
  // Without a handshake there is nothing to keep, so the only choice is a clean install.
  $("upgrade").hidden = !pager && !NO_SERIAL;
  $("install").textContent = pager ? "Reinstall" : "Install";
  $("firmware-help").textContent = pager
    ? "Upgrade keeps settings and messages. Reinstall and Erase remove them."
    : "Install and Erase remove everything on the device.";
}

function setDevice(text, state, info = null) {
  pager = info;
  $("device").textContent = text;
  $("device").dataset.state = state;
}

function hideConfig() {
  $("editor").hidden = true;
  loaded = null;
  refresh();
}

function showReleases(manifest) {
  releases = manifest.releases ?? [];
  $("release").replaceChildren(...releases.map((release) => new Option(
    `${release.version}${release.beta ? " (beta)" : ""}`, release.version,
    release.version === manifest.default, release.version === manifest.default)));
  if (!releases.length) $("release").replaceChildren(new Option("No firmware published", ""));
  refresh();
}

function describe(info) {
  if (info) {
    setDevice(`Connected: ESPAGER32 ${info.firmware}`, "pager", info);
  } else {
    setDevice("Not recognised. If it is a pager, press a button on it and reconnect.", "unknown");
  }
}

// A dialog resolving to the chosen button's value, or null if dismissed.
function ask(title, text, buttons, options = [], cancel = true) {
  $("dialog-title").textContent = title;
  $("dialog-text").textContent = text;
  $("dialog-options").replaceChildren(...options);
  const dialog = $("dialog");
  return new Promise((resolve) => {
    let answer = null;
    const all = cancel ? [["Cancel", null], ...buttons] : buttons;
    $("dialog-buttons").replaceChildren(...all.map(([label, value, style]) => {
      const button = document.createElement("button");
      button.textContent = label;
      button.className = style ?? "";
      button.onclick = () => { answer = value; dialog.close(); };
      return button;
    }));
    dialog.onclose = () => resolve(answer);
    dialog.showModal();
  });
}

// Ask for the pager's PIN. Resolves to it, or null if cancelled.
async function askPin(title = "Enter the PIN", text = "Changing the RICs, rubric settings, frequency, baud rate or owner needs the pager's PIN.") {
  const input = document.createElement("input");
  Object.assign(input, {
    type: "password", inputMode: "numeric", autocomplete: "off", maxLength: 8,
    ariaLabel: "PIN", className: "pin-input",
  });
  setTimeout(() => input.focus());
  const answer = await ask(title, text, [["OK", true, "primary"]], [input]);
  return answer ? input.value.trim() : null;
}

function download(name, text) {
  const link = document.createElement("a");
  link.href = URL.createObjectURL(new Blob([text], { type: "application/json" }));
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

async function guard(run) {
  if (busy) return;
  busy = true;
  refresh();
  try {
    await run();
  } catch (error) {
    log(`${error.stack ?? error}\n${error.cause ? `Cause: ${error.cause.message}\n` : ""}`);
    $("status").hidden = true;
    const title = error instanceof device.PagerError ? "Not changed" : "Something went wrong";
    await ask(title, error.message, [["OK", true, "primary"]], [], false);
  } finally {
    busy = false;
    $("progress").hidden = true;
    refresh();
  }
}

async function check() {
  if (NO_SERIAL) {
    setDevice("Not checked (no-serial mode). Upgrade still keeps settings and messages.", "unknown");
    $("status").hidden = true;
    return null;
  }
  say("Checking the device…");
  const info = await device.identify(port);
  describe(info);
  $("status").hidden = true;
  return info;
}

// ---- Firmware ----

async function fetchImage(release) {
  const response = await fetch(`firmware/${release.file}`, { cache: "no-store" });
  if (!response.ok) throw new Error(`Could not download the firmware (${response.status}).`);
  const image = new Uint8Array(await response.arrayBuffer());
  device.checkImage(image);
  return image;
}

async function flash(release, label, run) {
  say("Downloading…");
  const image = await fetchImage(release);
  say("Starting the bootloader…");
  await device.withBootloader(port, log, async (loader) => {
    await device.requireFlashSize(loader);
    await run(loader, image, progress(`${label} ${release.version}. Keep the pager connected.`));
  });
  $("progress").hidden = true;
  say("Restarting…");
  if (NO_SERIAL) {
    say(`Written and verified ${release.version}. Reload the page without ?noserial to check it.`);
    return;
  }
  // The port can take a moment to come back.
  await new Promise((resolve) => setTimeout(resolve, 2000));
  const info = await device.identify(port, 10).catch(() => null);
  describe(info);
  if (info) await loadConfig();
  say(info?.firmware === release.version
    ? `Done. The pager is running ${info.firmware}.`
    : "Written and verified, but the pager has not answered. Press RST or reconnect it.");
}

async function install() {
  const release = selectedRelease();
  const info = await check();
  const text = info
    ? `Reinstalling erases the pager's settings, RICs and messages. Use Upgrade to keep them.`
    : "This device was not recognised as an ESPAGER32. Installing overwrites the program on it and " +
      "erases all its data.";
  const title = `${info ? "Reinstall" : "Install"} ${release.version}?`;
  if (!await ask(title, text, [[`Erase and ${info ? "reinstall" : "install"}`, true, "danger"]])) return;
  await flash(release, "Installing", device.install);
}

async function upgrade() {
  const release = selectedRelease();
  const info = await check();
  let title = `Upgrade to ${release.version}?`;
  let text = `${info?.firmware} to ${release.version}. Settings and messages are kept.`;
  let button = ["Upgrade", true, "primary"];
  if (!info && NO_SERIAL) {
    title = `Upgrade to ${release.version} without checking?`;
    text = "No-serial mode: the pager is not asked what it runs. Only the firmware is written; " +
      "settings and messages are kept.";
  } else if (!info) {
    title = "Not recognised";
    text = "This device was not recognised as an ESPAGER32. Continuing overwrites the program on it. " +
      "If it is a pager, cancel, press a button on it and try again.";
    button = ["Overwrite", true, "danger"];
  } else if (info.firmware === release.version) {
    title = "Already installed";
    text = `The pager is already running ${info.firmware}. Reinstall it anyway?`;
    button = ["Force reinstall", true];
  } else if (compareVersions(info.firmware, release.version) > 0) {
    title = `Downgrade to ${release.version}?`;
    text = `The pager has the newer version ${info.firmware}. Older firmware may not read its saved ` +
      "settings or messages, so back up first.";
    button = ["Downgrade", true, "danger"];
  }
  if (!await ask(title, text, [button])) return;
  await flash(release, "Writing", device.upgrade);
}

async function erase() {
  const info = await check();
  const what = info ? "the pager's firmware, settings and messages" : "everything on this device";
  if (!await ask("Erase?", `This permanently erases ${what}.`, [["Erase", true, "danger"]])) return;
  say("Starting the bootloader…");
  await device.withBootloader(port, log, async (loader) => {
    progress("Erasing. This can take a minute.");
    await loader.eraseFlash();
  });
  setDevice("Erased", "unknown");
  hideConfig();
  say("Done. Use Install to flash it.");
}

// ---- Config ----

async function loadConfig() {
  showConfig(await device.readConfig(port));
  loaded = JSON.stringify(editedConfig());
  // Point out anything the pager holds that it cannot use, once the form is
  // enabled again.
  setTimeout(() => $("editor").reportValidity());
}

// Identify whatever is on the port and, if it is a pager, show its config.
async function connected() {
  hideConfig();
  const info = await check();
  if (info) {
    say("Reading the config…");
    await loadConfig();
    $("status").hidden = true;
  }
}

function upload(event) {
  event.preventDefault();
  guard(async () => {
    say("Saving…");
    await device.writeConfig(port, editedConfig(), askPin);
    await loadConfig();
    say("Saved to the pager.");
  });
}

// ---- PIN ----

function showPin() {
  $("pin-state").textContent = pager?.pin ? "A PIN is set." : "No PIN is set.";
  $("pin-set").textContent = pager?.pin ? "Change PIN" : "Set PIN";
  $("pin-clear").hidden = !pager?.pin;
}

async function setPin() {
  const pin = await askPin("New PIN", "4 to 8 digits. It cannot be shown or removed on the pager; " +
    "if it is forgotten, only erasing the pager removes it.");
  if (pin === null) return;
  if (!/^\d{4,8}$/.test(pin)) throw new Error("A PIN is 4 to 8 digits.");
  if (await askPin("Confirm the PIN", "Enter the new PIN again.") !== pin) {
    throw new Error("The PINs did not match. Nothing was changed.");
  }
  await device.changePin(port, pin, () => askPin("Current PIN", "Enter the PIN you have now."));
  pager.pin = true;
  say("PIN set.");
}

async function clearPin() {
  if (!await ask("Remove the PIN?", "Anyone with USB access could then change the RICs, " +
    "rubric settings, frequency, baud rate and owner.", [["Remove", true, "danger"]])) return;
  await device.changePin(port, null, () => askPin("Current PIN", "Enter the PIN to remove it."));
  pager.pin = false;
  say("PIN removed.");
}

// ---- Event log ----

async function downloadLog() {
  say("Reading the event log…");
  const lines = await device.readEventLog(port);
  download(`espager32-events-${new Date().toISOString().slice(0, 10)}.txt`,
    lines.length ? lines.join("\n") + "\n" : "");
  say(`Event log downloaded with ${lines.length} line${lines.length === 1 ? "" : "s"}.`);
}

async function clearLog() {
  if (!await ask("Clear the event log?", "Every line is deleted from the pager.",
    [["Clear", true, "danger"]])) return;
  await device.clearEventLog(port);
  say("Event log cleared.");
}

// ---- Backup ----

async function backup() {
  say("Backing up…");
  const data = await device.readBackup(port);
  const count = data.messages.length;
  download(`espager32-backup-${new Date().toISOString().slice(0, 10)}.json`, encodeBackup(data));
  say(`Backup downloaded with ${count} message${count === 1 ? "" : "s"}. Keep it private.`);
}

function checkbox(label) {
  const input = document.createElement("input");
  input.type = "checkbox";
  input.checked = true;
  const wrapper = document.createElement("label");
  wrapper.append(input, ` ${label}`);
  return [wrapper, input];
}

async function restore(file) {
  const saved = decodeBackup(await file.text());
  const info = await check();
  if (!info) throw new Error("No pager answered. Press a button on it to wake it, then retry.");
  const [settingsLabel, settings] = checkbox("Settings and RICs");
  const [messagesLabel, messages] = checkbox(`Messages (${saved.messages.length})`);
  let text = `Backup from ${new Date(saved.created).toLocaleString()}` +
    `${saved.firmware ? `, version ${saved.firmware}` : ""}. What you select replaces what is on the pager.`;
  if (saved.firmware && compareVersions(saved.firmware, info.firmware) > 0) {
    text += ` It is newer than the pager's ${info.firmware}, so upgrade the pager first.`;
  }
  if (!await ask("Restore?", text, [["Restore", true, "danger"]], [settingsLabel, messagesLabel])) return;
  if (!settings.checked && !messages.checked) return;
  const problem = settings.checked ? configProblem(saved.config) : "";
  if (problem) throw new Error(`The backup's settings cannot be restored. ${problem}`);
  await device.writeBackup(port, {
    config: settings.checked ? saved.config : undefined,
    messages: messages.checked ? saved.messages : undefined,
  }, progress("Restoring. Keep the pager connected."), askPin);
  await loadConfig();
  say("Restored.");
}

// ---- Theme ----

// The browser's choice until the button is used; then the saved choice.
function currentTheme() {
  return document.documentElement.style.colorScheme ||
    (matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light");
}

function showThemeButton() {
  $("theme").textContent = currentTheme() === "dark" ? "Light mode" : "Dark mode";
}

$("theme").onclick = () => {
  const next = currentTheme() === "dark" ? "light" : "dark";
  document.documentElement.style.colorScheme = next;
  try { localStorage.setItem("theme", next); } catch {}
  showThemeButton();
};
matchMedia("(prefers-color-scheme: dark)").addEventListener("change", showThemeButton);
showThemeButton();

// ---- Wiring ----

const actions = {
  install, upgrade, erase, backup, downloadLog, clearLog, restore: () => $("restore-file").click(),
};
for (const button of document.querySelectorAll("[data-action]")) {
  const action = button.dataset.action;
  // The file picker must open straight from the click.
  button.onclick = action === "restore" ? actions.restore : () => guard(actions[action]);
}

function takeFile(input, run) {
  input.onchange = () => {
    const [file] = input.files;
    input.value = "";
    if (file) guard(() => run(file));
  };
}
takeFile($("restore-file"), restore);
takeFile($("config-file"), async (file) => {
  let config;
  try {
    config = JSON.parse(await file.text());
  } catch (error) {
    throw new Error("That file is not valid JSON.", { cause: error });
  }
  mergeConfig(config);
  say("Settings imported. Save to pager to apply them.");
  setTimeout(() => $("editor").reportValidity());
});

$("editor").onsubmit = upload;
$("load-config").onclick = () => $("config-file").click();
$("save-config").onclick = () => {
  if ($("editor").reportValidity()) {
    download("pager.json", JSON.stringify(editedConfig(), null, 2) + "\n");
  }
};
$("pin-set").onclick = () => guard(setPin);
$("pin-clear").onclick = () => guard(clearPin);
$("revert").onclick = () => guard(async () => {
  await loadConfig();
  $("status").hidden = true;
});
// Adding and removing rows changes the config too; let those handlers run first.
for (const type of ["input", "change", "click"]) {
  $("editor").addEventListener(type, () => setTimeout(refresh));
}
$("release").onchange = refresh;

$("connect").onclick = () => guard(async () => {
  try {
    port = await navigator.serial.requestPort({ filters: [{ usbVendorId: device.USB_VENDOR }] });
  } catch (error) {
    if (error.name === "NotFoundError") return;  // The chooser was closed.
    throw error;
  }
  await connected();
});

navigator.serial?.addEventListener("disconnect", (event) => {
  // Restarting the chip can drop the port briefly, so ignore it while working.
  // In no-serial mode keep the port: a crashing pager drops it as it restarts.
  if (busy || NO_SERIAL || event.target !== port) return;
  port = null;
  hideConfig();
  setDevice("Disconnected", "none");
  refresh();
});

navigator.serial?.addEventListener("connect", (event) => {
  if (!port && event.target.getInfo().usbVendorId === device.USB_VENDOR) {
    port = event.target;
    guard(connected);
  }
});

window.addEventListener("beforeunload", (event) => {
  if (busy || edited()) event.preventDefault();
});

$("unsupported").hidden = "serial" in navigator;
refresh();
fetch("firmware/manifest.json", { cache: "no-store" })
  .then((response) => (response.ok ? response.json() : {}))
  .catch(() => ({}))
  .then(showReleases);
