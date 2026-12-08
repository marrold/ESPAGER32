// The backup file: one JSON object holding the config and the stored messages.
import { FREQUENCY_HELP, validFrequency } from "./frequency.js";

const FORMAT = "espager32-backup";
// Backups made before the project was renamed ESPAGER32 (firmware 0.8.2).
const OLD_FORMAT = "espage32-backup";
const VERSION = 2;

export function encodeBackup({ firmware, config, messages }) {
  return JSON.stringify({
    format: FORMAT,
    version: VERSION,
    created: new Date().toISOString(),
    firmware,
    config,
    messages,
  }, null, 2) + "\n";
}

const isObject = (value) => typeof value === "object" && value !== null && !Array.isArray(value);

export function decodeBackup(text) {
  let file;
  try {
    file = JSON.parse(text);
  } catch (error) {
    throw new Error("That file is not valid JSON.", { cause: error });
  }
  if (file?.format !== FORMAT && file?.format !== OLD_FORMAT) {
    throw new Error("That is not an ESPAGER32 backup.");
  }
  if (file.version !== VERSION) throw new Error("This page cannot read that version of backup.");
  if (!isObject(file.config) || !Array.isArray(file.messages) || !file.messages.every(isObject)) {
    throw new Error("The backup is incomplete.");
  }
  return file;
}

// Why the backup's config cannot be restored, or an empty string.
export function configProblem(config) {
  const frequency = config.settings?.frequency_hz;
  return frequency === undefined || validFrequency(frequency) ? "" : FREQUENCY_HELP;
}
