// Talking to the pager: the serial protocol (PROTOCOL.md) while the firmware
// runs, and the ROM bootloader for writing firmware.
import { ESPLoader, Transport } from "./vendor/esptool-js-0.7.1.js";
import { md5 } from "./md5.js";

export const USB_VENDOR = 0x303a;
const PROTOCOL = 1;
const MAX_LINE = 8192;

// default_16MB.csv: where the settings and messages are kept.
const NVS = { address: 0x9000 };
const MESSAGES = { address: 0xc90000 };
const NVS_END = 0xe000;
const APP = 0x10000;

// The pager answered ERR. The message is written for people.
export class PagerError extends Error {
  constructor(reason) {
    super(explain(reason));
    this.name = "PagerError";
    this.reason = reason;
  }
}

function explain(reason) {
  const wait = /^wait (\d+) s$/.exec(reason);
  if (wait) return `Too many wrong PINs. Try again in ${wait[1]} seconds.`;
  if (reason === "wrong pin") return "That PIN is not correct. Nothing was changed.";
  if (reason.startsWith("locked")) return "This change needs the pager's PIN. Nothing was changed.";
  const text = reason.charAt(0).toUpperCase() + reason.slice(1);
  return `The pager did not accept this: ${text}${/[.!?]$/.test(text) ? "" : "."}`;
}

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function openPort(port, options) {
  try {
    await port.open(options);
  } catch (error) {
    throw new Error("Could not open the port. Close other programs using it, or reconnect the pager.",
      { cause: error });
  }
}

class SerialSession {
  constructor(port) {
    this.port = port;
    this.text = "";
    this.pending = null;
    this.decoder = new TextDecoder();
  }

  // The ESP32-S3's USB port restarts the chip if RTS is ever raised while DTR
  // is low. Opening raises both and closing drops both, in an order the system
  // chooses, so lower RTS first and keep it low.
  async open() {
    await openPort(this.port, { baudRate: 115200, bufferSize: 16384 });
    await this.port.setSignals({ requestToSend: false });
    this.reader = this.port.readable.getReader();
    this.writer = this.port.writable.getWriter();
  }

  async close() {
    await this.reader.cancel().catch(() => {});
    this.reader.releaseLock();
    await Promise.race([this.writer.abort().catch(() => {}), sleep(500)]);
    this.writer.releaseLock();
    await this.port.setSignals({ dataTerminalReady: false, requestToSend: false }).catch(() => {});
    await this.port.close().catch(() => {});
  }

  // The next line, or null at the deadline.
  async readLine(deadline) {
    while (!this.text.includes("\n")) {
      // A read that outlives its deadline is kept for the next call.
      this.pending ??= this.reader.read();
      let timer;
      const timeout = new Promise((resolve) => {
        timer = setTimeout(resolve, Math.max(0, deadline - Date.now()), null);
      });
      const result = await Promise.race([this.pending, timeout]);
      clearTimeout(timer);
      if (result === null) return null;
      this.pending = null;
      if (result.done) throw new Error("The serial port closed.");
      this.text += this.decoder.decode(result.value, { stream: true });
    }
    const end = this.text.indexOf("\n");
    const line = this.text.slice(0, end).replace(/\r$/, "");
    this.text = this.text.slice(end + 1);
    return line;
  }

  // Send a command and return its data lines. Other output is ignored.
  async command(line, timeout = 5000) {
    let timer;
    await Promise.race([
      this.writer.write(new TextEncoder().encode(line + "\n")),
      new Promise((_, reject) => {
        timer = setTimeout(reject, timeout, new Error("Timed out sending to the pager."));
      }),
    ]).finally(() => clearTimeout(timer));
    const deadline = Date.now() + timeout;
    const data = [];
    for (;;) {
      const reply = await this.readLine(deadline);
      if (reply === null) throw new Error("No reply from the pager.");
      if (reply === "OK") return data;
      if (reply.startsWith("ERR ")) throw new PagerError(reply.slice(4));
      if (reply.startsWith("= ")) data.push(reply.slice(2));
    }
  }

  // The pager's description, or null if nothing identifies itself as one.
  async hello(attempts) {
    for (let attempt = 0; attempt < attempts; attempt++) {
      const nonce = Array.from(crypto.getRandomValues(new Uint8Array(4)),
        (byte) => byte.toString(16).padStart(2, "0")).join("");
      try {
        for (const line of await this.command(`hello ${nonce}`, 1000)) {
          const info = JSON.parse(line);
          // ESPAGE32 is the name firmware before 0.8.2 gives.
          const name = info.device === "ESPAGER32" || info.device === "ESPAGE32";
          if (name && info.nonce === nonce) return info;
        }
      } catch {
        // Still starting, asleep, or not a pager.
      }
    }
    return null;
  }
}

async function withSerial(port, run) {
  const session = new SerialSession(port);
  await session.open();
  try {
    return await run(session);
  } finally {
    await session.close();
  }
}

export function identify(port, attempts = 5) {
  return withSerial(port, (session) => session.hello(attempts));
}

function withPager(port, run) {
  return withSerial(port, async (session) => {
    const info = await session.hello(5);
    if (!info) throw new Error("No pager answered. Press a button on it to wake it, then retry.");
    if (info.protocol !== PROTOCOL) throw new Error("This page does not support the pager's firmware.");
    session.info = info;
    return run(session, info);
  });
}

export function readConfig(port) {
  return withPager(port, async (session) => {
    const lines = await session.command("config export");
    if (lines.length !== 1) throw new Error("Unexpected reply to config export.");
    return JSON.parse(lines[0]);
  });
}

// A command carrying JSON: one line, with anything outside ASCII escaped.
function jsonCommand(command, value) {
  const json = JSON.stringify(value).replace(/[\u007f-￿]/g,
    (c) => "\\u" + c.charCodeAt(0).toString(16).padStart(4, "0"));
  const line = `${command} ${json}`;
  if (line.length > MAX_LINE) throw new Error("The data is too long to send.");
  return line;
}

// Send a command; if the pager says it needs the PIN, ask for it, unlock and
// try once more. askPin resolves to the PIN, or null if cancelled.
async function lockedCommand(session, line, askPin, timeout) {
  try {
    return await session.command(line, timeout);
  } catch (error) {
    if (!error.reason?.startsWith("locked") || !askPin) throw error;
    const pin = await askPin();
    if (pin === null) throw new Error("Cancelled. Nothing was changed.");
    await session.command(`unlock ${pin}`);
    session.unlocked = true;
    return session.command(line, timeout);
  }
}

// Leave the pager locked again after a session that unlocked it.
async function relock(session) {
  if (session.unlocked) await session.command("lock").catch(() => {});
}

export function writeConfig(port, config, askPin) {
  const line = jsonCommand("config import", config);
  return withPager(port, async (session) => {
    try {
      await lockedCommand(session, line, askPin);
    } finally {
      await relock(session);
    }
  });
}

// Set a new PIN, or clear it with null. A pager that has one asks for it first.
export function changePin(port, pin, askPin) {
  return withPager(port, async (session, info) => {
    if (!info.features?.includes("pin")) {
      throw new Error("This firmware has no PIN. Upgrade the pager first.");
    }
    try {
      await lockedCommand(session, pin === null ? "pin clear" : `pin set ${pin}`, askPin);
    } finally {
      // Setting a PIN leaves the session unlocked.
      session.unlocked = true;
      await relock(session);
    }
  });
}

function requireEventLog(info) {
  if (!info.features?.includes("eventlog")) {
    throw new Error("This firmware has no event log. Upgrade the pager first.");
  }
}

// The event log's lines, oldest first.
export function readEventLog(port) {
  return withPager(port, async (session, info) => {
    requireEventLog(info);
    return session.command("log export", 10000);
  });
}

export function clearEventLog(port) {
  return withPager(port, async (session, info) => {
    requireEventLog(info);
    await session.command("log clear");
  });
}

function requireMessages(info) {
  if (!info.features?.includes("messages")) {
    throw new Error("This firmware cannot back up or restore. Upgrade the pager first.");
  }
}

// The config and every stored message.
export function readBackup(port) {
  return withPager(port, async (session, info) => {
    requireMessages(info);
    const config = await session.command("config export");
    if (config.length !== 1) throw new Error("Unexpected reply to config export.");
    const messages = await session.command("messages export", 30000);
    return {
      firmware: info.firmware,
      config: JSON.parse(config[0]),
      messages: messages.map((line) => JSON.parse(line)),
    };
  });
}

// Replace the config, the messages or both; pass only what is wanted.
export function writeBackup(port, { config, messages }, progress, askPin) {
  const configLine = config && jsonCommand("config import", config);
  const messageLines = messages?.map((message) => jsonCommand("messages add", message));
  return withPager(port, async (session, info) => {
    requireMessages(info);
    // The pager only collects the messages until told to commit them, so a bad
    // one leaves everything as it was.
    if (messageLines) {
      await session.command("messages begin");
      for (const [index, line] of messageLines.entries()) {
        await session.command(line);
        progress((index + 1) / messageLines.length);
      }
    }
    try {
      // The config goes first, as it decides how many messages each RIC keeps.
      if (configLine) await lockedCommand(session, configLine, askPin);
      if (messageLines) await session.command("messages commit", 30000);
    } finally {
      await relock(session);
    }
  });
}

// Run against the bootloader, then restart the chip.
export async function withBootloader(port, log, run) {
  const transport = new Transport(port, false);
  const loader = new ESPLoader({
    transport,
    baudrate: 115200,
    terminal: { clean() {}, writeLine: (text) => log(text + "\n"), write: log },
  });
  try {
    try {
      await loader.main();
    } catch (error) {
      throw new Error("Could not start the bootloader. Unplug the pager, hold the wheel button " +
        "while plugging it in, then retry.", { cause: error });
    }
    if (loader.chip.CHIP_NAME !== "ESP32-S3") {
      throw new Error(`This is an ${loader.chip.CHIP_NAME}. The firmware needs an ESP32-S3.`);
    }
    return await run(loader);
  } finally {
    try {
      await transport.setDTR(false);
      await transport.setRTS(true);
      await sleep(100);
      await transport.setRTS(false);
    } catch (error) {
      log(`Reset failed: ${error.message}\n`);
    }
    await transport.disconnect().catch(() => {});
  }
}

export async function requireFlashSize(loader) {
  const size = await loader.detectFlashSize();
  if (size !== "16MB") {
    throw new Error(`The firmware needs 16MB of flash; this chip reports ${size ?? "an unknown size"}.`);
  }
}

function write(loader, fileArray, eraseAll, progress) {
  return loader.writeFlash({
    fileArray,
    eraseAll,
    compress: true,
    flashMode: "keep",
    flashFreq: "keep",
    flashSize: "keep",
    calculateMD5Hash: md5,
    reportProgress: (index, written, total) => progress((index + written / total) / fileArray.length),
  });
}

// A merged image, as published in the manifest.
export function checkImage(image) {
  const valid = image.length > APP && image.length <= MESSAGES.address && image[0] === 0xe9 &&
    image[APP] === 0xe9 && image.subarray(NVS.address, NVS_END).every((byte) => byte === 0xff);
  if (!valid) throw new Error("The downloaded firmware is not a valid image.");
}

// Everything on the chip goes.
export function install(loader, image, progress) {
  return write(loader, [{ address: 0, data: image }], true, progress);
}

// Write around the settings partition. Messages lie beyond the image.
export function upgrade(loader, image, progress) {
  return write(loader, [
    { address: 0, data: image.subarray(0, NVS.address) },
    { address: NVS_END, data: image.subarray(NVS_END) },
  ], false, progress);
}
