"use strict";
/*
 * Smart Relay Ladder Editor (GENIE PC-LINK)
 *
 * GX-Works2-style ladder programming for the Smart AI Relay board:
 *  - 15 GENIE ladder pages, each 5 rows x 4 contact elements + 4 output coils (53-char element block)
 *  - compile/download via GENIE PC-LINK frames (STX ?COMMAND CS(H)CS(L) ETX, checksum incl. STX)
 *  - upload (LR), monitor (CR), and a built-in virtual board simulator for bench testing
 * Pure logic (compile/parse/validate/eval, frame codec) is DOM-free and unit-testable under Node.
 */

const PAGE_COUNT = 15;
const ROWS = 5;        /* product-extended GENIE block: R1..R5 (stock GENIE/PC12 is 3) */
const COLS = 4;
const OUTS = 4;
const ROW_STRIDE = COLS * 2 + 1;        /* 9 chars per row: 4x TYNUM + 1 V digit */
const OUT_OFFSET = ROWS * ROW_STRIDE;   /* 45: output coils start after 5 rows */
const ELEM_LEN = OUT_OFFSET + OUTS * 2; /* 53 chars total */
const TY_LIST = ["I", "Q", "M", "T", "C", "R", "G"];
const NUM_CHARS = "123456789ABCDEF";

/* ---------------- pure model ---------------- */

function openElem() { return { kind: "open" }; }
function shortElem() { return { kind: "short" }; }
function contactElem(ty, num, nc) { return { kind: "contact", ty: ty, num: num, nc: !!nc }; }

function defaultPage() {
  const rows = [];
  for (let r = 0; r < ROWS; r++) {
    const row = [];
    for (let c = 0; c < COLS; c++) row.push(openElem());
    rows.push(row);
  }
  return { rows: rows, outputs: new Array(OUTS).fill(null), comment: "",
           rowComments: new Array(ROWS).fill(""), comments: {} };
}

function defaultProject() {
  const pages = [];
  for (let i = 0; i < PAGE_COUNT; i++) pages.push(defaultPage());
  return { version: 1, pages: pages };
}

function numToChar(n) {
  return (n >= 1 && n <= 9) ? String(n) : (n >= 10 && n <= 15) ? String.fromCharCode(55 + n) : " ";
}

function charToNum(ch) {
  if (ch >= "1" && ch <= "9") return ch.charCodeAt(0) - 48;
  if (ch >= "A" && ch <= "F") return ch.charCodeAt(0) - 55;
  return 0;
}

function elemToChars(e) {
  if (!e || e.kind === "open") return "  ";
  if (e.kind === "short") return "--";
  const ty = e.nc ? e.ty.toLowerCase() : e.ty.toUpperCase();
  return ty + numToChar(e.num);
}

function compilePage(page) {
  let s = "";
  for (let r = 0; r < ROWS; r++) {
    for (let c = 0; c < COLS; c++) s += elemToChars(page.rows[r][c]);
    s += "0"; /* V digit: firmware phase-1 evaluates rows OR-ed; V link encoding is future work */
  }
  for (let o = 0; o < OUTS; o++) {
    const out = page.outputs[o];
    s += out ? (out.ty.toUpperCase() + numToChar(out.num)) : "O ";
  }
  return s; /* exactly ELEM_LEN (53) chars */
}

function parsePage(str) {
  if (typeof str !== "string" || str.length !== ELEM_LEN) {
    throw new Error("ladder page block must be " + ELEM_LEN + " chars");
  }
  const page = defaultPage();
  for (let r = 0; r < ROWS; r++) {
    for (let c = 0; c < COLS; c++) {
      const pos = r * ROW_STRIDE + c * 2;
      const ty = str[pos];
      const nm = str[pos + 1];
      if (ty === " " && nm === " ") { page.rows[r][c] = openElem(); continue; }
      if (ty === "-") { page.rows[r][c] = shortElem(); continue; }
      const nc = (ty >= "a" && ty <= "z");
      page.rows[r][c] = contactElem(ty.toUpperCase(), charToNum(nm), nc);
    }
  }
  for (let o = 0; o < OUTS; o++) {
    const ty = str[OUT_OFFSET + o * 2];
    const nm = str[OUT_OFFSET + o * 2 + 1];
    page.outputs[o] = (ty === "O") ? null : { ty: ty.toUpperCase(), num: charToNum(nm) };
  }
  return page;
}

function validateProject(project) {
  const errors = [];
  if (!project || !Array.isArray(project.pages) || project.pages.length !== PAGE_COUNT) {
    errors.push("project must contain exactly " + PAGE_COUNT + " pages");
    return errors;
  }
  project.pages.forEach(function (page, pi) {
    const pg = "PG" + (pi + 1);
    if (!page || !Array.isArray(page.rows) || page.rows.length !== ROWS ||
        !Array.isArray(page.outputs) || page.outputs.length !== OUTS) {
      errors.push(pg + ": malformed page structure");
      return;
    }
    page.rows.forEach(function (row, r) {
      if (!Array.isArray(row) || row.length !== COLS) { errors.push(pg + " row " + (r + 1) + ": needs " + COLS + " elements"); return; }
      row.forEach(function (e, c) {
        const where = pg + " r" + (r + 1) + "c" + (c + 1);
        if (!e || e.kind === "open" || e.kind === "short") return;
        if (e.kind !== "contact") { errors.push(where + ": unknown element kind"); return; }
        if (TY_LIST.indexOf(e.ty) < 0) errors.push(where + ": type must be one of " + TY_LIST.join("/"));
        if (!(e.num >= 1 && e.num <= 15)) errors.push(where + ": number must be 1..15");
      });
    });
    page.outputs.forEach(function (out, o) {
      if (out === null) return;
      if (out.ty !== "Q" && out.ty !== "M") errors.push(pg + " out" + (o + 1) + ": only Q/M coils are executable (firmware phase 1)");
      if (!(out.num >= 1 && out.num <= 15)) errors.push(pg + " out" + (o + 1) + ": number must be 1..15");
    });
  });
  return errors;
}

/* Bring a loaded/auto-saved project up to the current geometry (5 rows). Old v1 projects were
 * 3 rows x 4 contacts + 4 outputs; missing rows/cells are padded with OPEN elements so no work is lost. */
function migrateProject(p) {
  if (!p || !Array.isArray(p.pages)) return p;
  while (p.pages.length < PAGE_COUNT) p.pages.push(defaultPage());
  if (p.pages.length > PAGE_COUNT) p.pages.length = PAGE_COUNT;
  p.pages = p.pages.map(function (pg) {
    if (!pg || typeof pg !== "object") return defaultPage();
    if (!Array.isArray(pg.rows)) pg.rows = [];
    pg.rows = pg.rows.map(function (row) {
      if (!Array.isArray(row)) row = [];
      while (row.length < COLS) row.push(openElem());
      if (row.length > COLS) row.length = COLS;
      return row;
    });
    while (pg.rows.length < ROWS) {
      const row = [];
      for (let c = 0; c < COLS; c++) row.push(openElem());
      pg.rows.push(row);
    }
    if (pg.rows.length > ROWS) pg.rows.length = ROWS;
    if (!Array.isArray(pg.outputs)) pg.outputs = [];
    while (pg.outputs.length < OUTS) pg.outputs.push(null);
    if (pg.outputs.length > OUTS) pg.outputs.length = OUTS;
    if (!pg.comments || typeof pg.comments !== "object") pg.comments = {};
    if (!Array.isArray(pg.rowComments)) pg.rowComments = [];
    while (pg.rowComments.length < ROWS) pg.rowComments.push("");
    if (pg.rowComments.length > ROWS) pg.rowComments.length = ROWS;
    if (typeof pg.comment !== "string") pg.comment = "";
    return pg;
  });
  return p;
}

/* Mirror of the firmware ladder evaluation (engine_evaluate_ladder, phase-1 semantics). */
function contactState(e, state) {
  if (!e || e.kind === "open") return false;
  if (e.kind === "short") return true;
  let on = false;
  if (e.ty === "I") on = !!(state.inputs && state.inputs[e.num - 1]);
  else if (e.ty === "Q") on = !!(state.relays && state.relays[e.num - 1]);
  else if (e.ty === "M") on = !!(state.m && state.m[e.num - 1]);
  else if (state.fb && state.fb[e.ty]) on = state.fb[e.ty][e.num] === true;
  return e.nc ? !on : on;
}

function evalPage(page, state) {
  const cells = [];
  let result = false;
  let qmask = 0;
  const mUpdates = {};
  for (let r = 0; r < ROWS; r++) {
    const rowCells = [];
    let rowOk = true;
    for (let c = 0; c < COLS; c++) {
      const v = contactState(page.rows[r][c], state);
      rowCells.push(v);
      if (!v) rowOk = false;
    }
    cells.push(rowCells);
    if (rowOk) result = true;
  }
  const outputsOn = [];
  page.outputs.forEach(function (out, o) {
    const on = !!out && result;
    outputsOn.push(on);
    if (on && out.ty === "Q" && out.num >= 1 && out.num <= 8) qmask |= (1 << (out.num - 1));
    if (out && out.ty === "M" && out.num >= 1 && out.num <= 15) mUpdates[out.num] = result;
  });
  return { result: result, qmask: qmask, mUpdates: mUpdates, cells: cells, outputsOn: outputsOn };
}

/* Compile all pages into a built image with an FNV-1a checksum (GX-style Convert step). */
function buildImage(pages) {
  const compiled = pages.map(function (p) { return compilePage(p); });
  let hash = 0x811C9DC5;
  const joined = compiled.join("");
  for (let i = 0; i < joined.length; i++) {
    hash ^= joined.charCodeAt(i) & 0xFF;
    hash = Math.imul(hash, 0x01000193) >>> 0;
  }
  return { pages: compiled, checksum: hash };
}

/* ---------------- GENIE frame codec ---------------- */

function checksumOf(bytes) {
  let sum = 0;
  for (let i = 0; i < bytes.length; i++) sum += bytes[i];
  return sum & 0xFF;
}

function buildFrameBytes(prefix, body) {
  const byteArr = [0x02];
  const pushStr = function (s) { for (let i = 0; i < s.length; i++) byteArr.push(s.charCodeAt(i) & 0xFF); };
  pushStr(prefix);
  pushStr(body);
  const cs = checksumOf(byteArr).toString(16).toUpperCase().padStart(2, "0");
  pushStr(cs);
  byteArr.push(0x03);
  return new Uint8Array(byteArr);
}

/* Split a byte stream into validated GENIE payloads (strings w/o STX/CS/ETX). */
function parseFramesFromBuffer(buf) {
  const payloads = [];
  let rest = buf;
  for (;;) {
    const stx = rest.indexOf(0x02);
    if (stx < 0) { rest = new Uint8Array(0); break; }
    if (stx > 0) rest = rest.slice(stx);
    const etx = rest.indexOf(0x03);
    if (etx < 0) break; /* incomplete: keep rest */
    const frame = rest.slice(0, etx + 1);
    rest = rest.slice(etx + 1);
    if (frame.length < 5) continue; /* STX + at least 1 payload + 2 CS + ETX */
    const body = frame.slice(1, frame.length - 3);
    const csText = String.fromCharCode(frame[frame.length - 3], frame[frame.length - 2]);
    const expect = checksumOf(frame.slice(0, frame.length - 3));
    if (parseInt(csText, 16) !== expect) continue; /* bad checksum: drop like firmware */
    let s = "";
    body.forEach(function (b) { s += String.fromCharCode(b); });
    payloads.push(s);
  }
  return { payloads: payloads, rest: rest };
}

/* Parse a typed instruction line ("I1 i2 =Q1 =M2") into contact/output elements. */
function parseInstructionTokens(line) {
  const contacts = [];
  const outputs = [];
  const errors = [];
  String(line).split(/\s+/).filter(Boolean).forEach(function (tok) {
    let coil = false;
    let t = tok;
    if (t[0] === "=") { coil = true; t = t.slice(1); }
    const m = /^([A-Za-z])([0-9A-Fa-f])$/.exec(t);
    if (!m) { errors.push("bad token: " + tok); return; }
    const tyUp = m[1].toUpperCase();
    const nc = (m[1] >= "a" && m[1] <= "z");
    const num = charToNum(m[2].toUpperCase());
    if (coil) {
      if (tyUp !== "Q" && tyUp !== "M") { errors.push("coil must be Q/M: " + tok); return; }
      outputs.push({ ty: tyUp, num: num });
    } else {
      if (TY_LIST.indexOf(tyUp) < 0) { errors.push("bad contact type: " + tok); return; }
      contacts.push(contactElem(tyUp, num, nc));
    }
  });
  return { contacts: contacts, outputs: outputs, errors: errors };
}

/* ---------------- virtual board simulator ---------------- */

const SIM_FB_LEN = { T: 8, C: 8, R: 10, G: 6 };
const SIM_BR_LEN = { T: 5, C: 5, R: 4, G: 8 };
const SIM_CR_COUNT = { T: 15, M: 15, G: 4, I: 12, C: 8, R: 8, Q: 8 };

function createVirtualDevice() {
  const dev = {
    pages: [], inputs: new Array(12).fill(false), relays: new Array(8).fill(false),
    m: new Array(15).fill(false), fb: { T: {}, C: {}, R: {}, G: {} }, fbstore: {},
    bw: {}, analog: 0, analogValid: false, running: false, points: 2,
  };
  for (let i = 0; i < PAGE_COUNT; i++) dev.pages.push(compilePage(defaultPage()));
  return dev;
}

function simComputeRelays(dev) {
  let qmask = 0;
  const state = { inputs: dev.inputs, relays: dev.relays, m: dev.m, fb: dev.fb };
  dev.pages.forEach(function (pg) {
    try {
      const r = evalPage(parsePage(pg), state);
      qmask |= r.qmask;
      Object.keys(r.mUpdates).forEach(function (k) { dev.m[Number(k) - 1] = r.mUpdates[k]; });
    } catch (e) { /* invalid stored page: contributes nothing */ }
  });
  for (let i = 0; i < 8; i++) dev.relays[i] = (qmask & (1 << i)) !== 0;
  return qmask;
}

function simContactChar(dev, ty, num) {
  let on = false;
  if (ty === "I") on = num >= 1 && num <= 12 ? dev.inputs[num - 1] : false;
  else if (ty === "Q") { simComputeRelays(dev); on = num >= 1 && num <= 8 ? dev.relays[num - 1] : false; }
  else if (ty === "M") on = num >= 1 && num <= 15 ? dev.m[num - 1] : false;
  else if (dev.fb[ty]) on = dev.fb[ty][num] === true;
  return on ? "1" : "0";
}

function simValidateElemBlock(s) {
  if (s.length !== ELEM_LEN) return false;
  const tyOk = function (c) { return "TCGR IQM-".indexOf(c) >= 0 || (c >= "a" && c <= "z" && "tcrgiqm".indexOf(c) >= 0); };
  for (let r = 0; r < ROWS; r++) {
    for (let c = 0; c < COLS; c++) {
      const ty = s[r * ROW_STRIDE + c * 2];
      const nm = s[r * ROW_STRIDE + c * 2 + 1];
      if (!tyOk(ty)) return false;
      if (!(nm === " " || nm === "-" || (nm >= "1" && nm <= "9") || (nm >= "A" && nm <= "F"))) return false;
    }
    if (!/^[0-9A-F]$/.test(s[r * ROW_STRIDE + COLS * 2])) return false;
  }
  return true;
}

function handleVirtual(dev, payload) {
  /* returns response body (without prefix) or {error: codeChar} */
  const err = function (c) { return { error: c }; };
  if (!payload || payload[0] !== "?") return null;
  const body = payload.slice(1);
  const cmd = body.slice(0, 2);
  const args = body.slice(2);
  const guard = function () { return dev.running ? err("2") : null; };

  switch (cmd) {
    case "MR":
      if (args.length !== 0) return err("1");
      return { body: "MR" + (dev.running ? "1" : "0") + "01" + String(dev.points) + "1" };
    case "ST": dev.running = false; return { body: "ST" };
    case "RU": dev.running = true; return { body: "RU" };
    case "CL": {
      const g = guard(); if (g) return g;
      const d = createVirtualDevice();
      dev.pages = d.pages; dev.m = d.m; dev.fb = d.fb; dev.fbstore = d.fbstore; dev.bw = {};
      simComputeRelays(dev);
      return { body: "CL" };
    }
    case "FC": {
      const g = guard(); if (g) return g;
      if (args.length !== 1) return err("1");
      if (args === "1") return { body: "FC1" };
      if (args === "2") return { body: "FC210" };
      return err("4");
    }
    case "MW":
      if (args.length !== 1) return err("1");
      if (args !== "1" && args !== "2") return err("4");
      dev.points = Number(args);
      return { body: "MW" + args };
    case "PA":
      if (args === "0") return { body: "PA0" + (dev.password || "0000") + (dev.password ? "1" : "0") };
      if (args.length === 5 && args[0] === "1" && /^[0-9]{4}$/.test(args.slice(1))) {
        dev.password = args.slice(1);
        return { body: "PA11" };
      }
      return (args.length === 1 || args.length === 5) ? err("4") : err("1");
    case "LR": {
      if (args.length !== 2) return err("1");
      const pg = parseInt(args, 16);
      if (!(pg >= 1 && pg <= PAGE_COUNT)) return err("4");
      return { body: "LR" + args + dev.pages[pg - 1] };
    }
    case "LW": {
      const g = guard(); if (g) return g;
      if (args.length !== 2 + ELEM_LEN) return err("1");
      const pg = parseInt(args.slice(0, 2), 16);
      if (!(pg >= 1 && pg <= PAGE_COUNT)) return err("4");
      if (!simValidateElemBlock(args.slice(2))) return err("4");
      dev.pages[pg - 1] = args.slice(2);
      simComputeRelays(dev);
      return { body: "LW" + args.slice(0, 2) };
    }
    case "CR": {
      if (args.length !== 3) return err("1");
      const ty = args[0];
      if (TY_LIST.indexOf(ty) < 0) return err("4");
      if (args.slice(1) === "FF") {
        let s = "";
        for (let n = 1; n <= SIM_CR_COUNT[ty]; n++) s += simContactChar(dev, ty, n);
        return { body: "CR" + s };
      }
      const num = parseInt(args.slice(1), 16);
      if (!(num >= 1 && num <= 15)) return err("4");
      return { body: "CR" + simContactChar(dev, ty, num) };
    }
    case "CW": {
      if (args.length !== 4) return err("1");
      const ty = args[0];
      const num = parseInt(args.slice(1, 3), 16);
      if (TY_LIST.indexOf(ty) < 0 || ty === "G" || !(num >= 1 && num <= 15) ||
          (args[3] !== "0" && args[3] !== "1")) return err("4");
      if (ty === "Q" && num <= 8) dev.relays[num - 1] = (args[3] === "1");
      return { body: "CW" };
    }
    case "BR": {
      if (args.length !== 3) return err("1");
      const ty = args[0];
      const num = parseInt(args.slice(1), 16);
      if (TY_LIST.indexOf(ty) < 0 || !(num >= 1 && num <= 15)) return err("4");
      if (ty === "G") {
        return { body: "BR" + (dev.analogValid ? dev.analog.toString(16).toUpperCase().padStart(8, "0") : "00000000") };
      }
      const stored = dev.bw[ty + num] || "";
      const len = SIM_BR_LEN[ty] || 5;
      return { body: "BR" + (stored + "00000000").slice(0, len) };
    }
    case "BW": {
      if (args.length < 3) return err("1");
      const ty = args[0];
      const num = parseInt(args.slice(1, 3), 16);
      if (TY_LIST.indexOf(ty) < 0 || !(num >= 1 && num <= 15)) return err("4");
      if (args.length !== 3 + 5) return err("1");
      const content = args.slice(3);
      if (!/^[0-9A-F]{5}$/.test(content)) return err("4");
      if (ty === "G") {
        dev.analog = Math.min(4000, parseInt(content, 16));
        dev.analogValid = true;
        if (!dev.fb.G) dev.fb.G = {};
        dev.fb.G[num] = dev.analog > 0;
      } else {
        dev.bw[ty + num] = content;
        if (ty === "T" || ty === "C") dev.fb[ty][num] = content !== "00000";
      }
      return { body: "BW" };
    }
    case "FR": {
      if (args.length !== 3) return err("1");
      const ty = args[0];
      const num = parseInt(args.slice(1), 16);
      if (["T", "C", "R", "G"].indexOf(ty) < 0 || !(num >= 1 && num <= 15)) return err("4");
      const len = SIM_FB_LEN[ty] || 8;
      return { body: "FR" + (dev.fbstore[ty + num] || "0".repeat(len)) };
    }
    case "FW": {
      const g = guard(); if (g) return g;
      if (args.length < 3) return err("1");
      const ty = args[0];
      const num = parseInt(args.slice(1, 3), 16);
      if (["T", "C", "R", "G"].indexOf(ty) < 0 || !(num >= 1 && num <= 15)) return err("4");
      if (args.length !== 3 + (SIM_FB_LEN[ty] || 8)) return err("1");
      dev.fbstore[ty + num] = args.slice(3);
      return { body: "FW" + args.slice(0, 3) };
    }
    default:
      return err("1");
  }
}

/* ---------------- transports + client ---------------- */

class GenieClient {
  constructor(transport) {
    this.transport = transport;
    this.buffer = new Uint8Array(0);
    this.pending = null;
    this.chain = Promise.resolve();
    transport.onData = (chunk) => this._onBytes(chunk);
  }
  _onBytes(chunk) {
    const merged = new Uint8Array(this.buffer.length + chunk.length);
    merged.set(this.buffer); merged.set(chunk, this.buffer.length);
    const parsed = parseFramesFromBuffer(merged);
    this.buffer = parsed.rest;
    parsed.payloads.forEach((p) => {
      if (!this.pending) return;
      const res = this.pending;
      if (p[0] === "#") { this.pending = null; res.resolve(p.slice(1)); }
      else if (p[0] === "%") { this.pending = null; res.reject({ genieError: p[1] || "?" }); }
    });
  }
  request(body) {
    const run = () => this._requestWithRetry(body);
    const result = this.chain.then(run, run);
    this.chain = result.then(() => undefined, () => undefined);
    return result;
  }
  async _requestWithRetry(body) {
    let lastErr = null;
    for (let attempt = 0; attempt < 3; attempt++) {
      try {
        return await this._attempt(body);
      } catch (e) {
        lastErr = e;
        if (e && e.genieError) throw e; /* device answered with an error frame: do not retry */
      }
    }
    throw lastErr || new Error("timeout");
  }
  _attempt(body) {
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        if (this.pending && this.pending.resolve === resolve) this.pending = null;
        reject(new Error("timeout"));
      }, 400);
      this.pending = {
        resolve: (v) => { clearTimeout(timer); resolve(v); },
        reject: (e) => { clearTimeout(timer); reject(e); },
      };
      this.transport.send(buildFrameBytes("?", body));
    });
  }
}

class VirtualTransport {
  constructor(dev) { this.dev = dev; this.onData = null; }
  send(bytes) {
    const parsed = parseFramesFromBuffer(bytes);
    parsed.payloads.forEach((payload) => {
      const r = handleVirtual(this.dev, payload);
      if (!r) return;
      const frame = r.error ? buildFrameBytes("%", r.error) : buildFrameBytes("#", r.body);
      const self = this;
      setTimeout(() => { if (self.onData) self.onData(frame); }, 2);
    });
  }
  async close() { /* nothing to close */ }
}

class WebSerialTransport {
  async connect() {
    if (!("serial" in navigator)) throw new Error("WebSerial is not available (use Chrome/Edge over localhost or HTTPS)");
    this.port = await navigator.serial.requestPort();
    await this.port.open({ baudRate: 19200 });
    this.writer = this.port.writable.getWriter();
    const reader = this.port.readable.getReader();
    this._reader = reader;
    (async () => {
      for (;;) {
        const { value, done } = await reader.read();
        if (done) break;
        if (value && this.onData) this.onData(value);
      }
    })().catch(() => undefined);
  }
  send(bytes) { return this.writer.write(bytes); }
  async close() {
    try { this._reader.releaseLock(); } catch (e) { /* ignore */ }
    try { await this.writer.releaseLock(); } catch (e) { /* ignore */ }
    if (this.port) await this.port.close();
  }
}

/* ---------------- browser UI ---------------- */

if (typeof document !== "undefined") {
  const $ = (id) => document.getElementById(id);
  const ui = {
    project: defaultProject(),
    selPage: 0,
    selCell: { type: "in", row: 0, col: 0 },
    palette: { ty: "I", nc: false, num: 1 },
    dirty: new Set(),
    client: null,
    transport: null,
    virtual: false,
    simDev: null,
    monitorTimer: null,
    monitorState: { inputs: new Array(12).fill(false), relays: new Array(8).fill(false), m: new Array(15).fill(false), fb: { T: {}, C: {}, R: {}, G: {} } },
    xrefDev: null,
    built: null,
    typCursor: { page: 0, cidx: 0, out: 0 },
  };

  function log(msg, cls) {
    const el = $("log");
    const div = document.createElement("div");
    if (cls) div.className = cls;
    div.textContent = new Date().toLocaleTimeString() + "  " + msg;
    el.appendChild(div);
    el.scrollTop = el.scrollHeight;
  }
  function setStatus(msg) { $("statusText").textContent = msg; }
  function markDirty() {
    ui.built = null; /* any edit invalidates the built image (GX-style: re-Build before Download) */
    ui.dirty.add(ui.selPage);
    try { localStorage.setItem("smartrelay_ladder_project_v1", JSON.stringify(ui.project)); } catch (e) { /* storage unavailable */ }
    renderPageList();
  }

  function cellLabel(e) {
    if (!e || e.kind === "open") return "( )";
    if (e.kind === "short") return "---";
    return (e.nc ? "/" : "") + e.ty + e.num.toString(16).toUpperCase();
  }
  function outLabel(o) { return o ? "(" + o.ty + o.num.toString(16).toUpperCase() + ")" : "( )"; }

  function renderPageList() {
    const host = $("pageList");
    host.innerHTML = "";
    ui.project.pages.forEach(function (_pg, i) {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = "PG" + String(i + 1).padStart(2, "0");
      if (i === ui.selPage) b.className = "active";
      if (ui.dirty.has(i)) b.classList.add("dirty");
      b.addEventListener("click", function () {
        ui.selPage = i;
        ui.selCell = { type: "in", row: 0, col: 0 };
        renderPageList(); renderGrid(); renderSelInfo();
        $("pageComment").value = ui.project.pages[i].comment || "";
      });
      b.draggable = true;
      b.addEventListener("dragstart", function (ev) {
        ev.dataTransfer.setData("text/plain", JSON.stringify({ src: "page", idx: i }));
        ev.dataTransfer.effectAllowed = "move";
      });
      b.addEventListener("dragover", function (ev) { ev.preventDefault(); b.classList.add("dragover"); });
      b.addEventListener("dragleave", function () { b.classList.remove("dragover"); });
      b.addEventListener("drop", function (ev) {
        ev.preventDefault();
        b.classList.remove("dragover");
        let data = null;
        try { data = JSON.parse(ev.dataTransfer.getData("text/plain")); } catch (err) { return; }
        if (!data || data.src !== "page" || data.idx === i) return;
        const tmp = ui.project.pages[i];
        ui.project.pages[i] = ui.project.pages[data.idx];
        ui.project.pages[data.idx] = tmp;
        ui.dirty.add(i);
        ui.dirty.add(data.idx);
        if (ui.selPage === data.idx) ui.selPage = i;
        markDirty(); renderPageList(); renderGrid(); renderSelInfo();
        $("pageComment").value = ui.project.pages[ui.selPage].comment || "";
        log("Pages PG" + (data.idx + 1) + " <-> PG" + (i + 1) + " swapped (M-latch scan order changed).");
      });
      host.appendChild(b);
    });
  }

  function ensurePageMeta(page) {
    if (!page.comments) page.comments = {};
    if (!Array.isArray(page.rowComments)) page.rowComments = ["", "", ""];
    if (typeof page.comment !== "string") page.comment = "";
    return page;
  }

  function syncPaletteUI() {
    document.querySelectorAll("#typeGroup button").forEach(function (b) {
      b.classList.toggle("active", b.dataset.ty === ui.palette.ty && !ui.palette.special);
    });
    document.querySelectorAll("#numGroup button").forEach(function (b) {
      b.classList.toggle("active", Number(b.dataset.num) === ui.palette.num && !ui.palette.special);
    });
    $("btnNc").classList.toggle("active", ui.palette.nc);
    $("btnNc").setAttribute("aria-pressed", String(ui.palette.nc));
    $("btnShort").classList.toggle("active", ui.palette.special === "short");
    $("btnOpenCell").classList.toggle("active", ui.palette.special === "open");
  }

  function watchValue(ty, num) {
    const st = (ui.virtual && ui.simDev)
      ? { inputs: ui.simDev.inputs, relays: ui.simDev.relays, m: ui.simDev.m, fb: ui.simDev.fb }
      : ui.monitorState;
    if (ty === "I") return !!(st.inputs && st.inputs[num - 1]);
    if (ty === "Q") return !!(st.relays && st.relays[num - 1]);
    if (ty === "M") return !!(st.m && st.m[num - 1]);
    return !!(st.fb && st.fb[ty] && st.fb[ty][num]);
  }

  function renderWatch() {
    document.querySelectorAll("#watchGrid .watchCell").forEach(function (b) {
      const ty = b.dataset.ty;
      const num = Number(b.dataset.num);
      b.classList.toggle("on", watchValue(ty, num));
      b.classList.toggle("xref", !!(ui.xrefDev && ui.xrefDev.ty === ty && ui.xrefDev.num === num));
    });
  }

  function applyXref() {
    document.querySelectorAll("#grid .cell").forEach(function (c) { c.classList.remove("xref"); });
    renderWatch();
    if (!ui.xrefDev) return;
    const ty = ui.xrefDev.ty;
    const num = ui.xrefDev.num;
    document.querySelectorAll("#grid .cell").forEach(function (cell) {
      const page = ui.project.pages[ui.selPage];
      let e = null;
      if (cell.dataset.kind === "in") e = page.rows[Number(cell.dataset.row)][Number(cell.dataset.col)];
      else e = page.outputs[Number(cell.dataset.idx)];
      const match = e && e.kind === "contact" && e.ty === ty && e.num === num;
      const matchOut = e && cell.dataset.kind === "out" && e.ty === ty && e.num === num;
      if (match || matchOut) cell.classList.add("xref");
    });
    const locs = [];
    ui.project.pages.forEach(function (pg, pi) {
      pg.rows.forEach(function (row, r) {
        row.forEach(function (e, c) {
          if (e && e.kind === "contact" && e.ty === ty && e.num === num) locs.push("PG" + (pi + 1) + " r" + (r + 1) + "c" + (c + 1));
        });
      });
      pg.outputs.forEach(function (o, oi) {
        if (o && o.ty === ty && o.num === num) locs.push("PG" + (pi + 1) + " out" + (oi + 1));
      });
    });
    log("XRef " + ty + num + ": " + (locs.length ? locs.join(", ") : "not used"));
  }

  async function watchClick(ty, num) {
    ui.xrefDev = { ty: ty, num: num };
    applyXref();
    if (ui.virtual && ui.simDev && ty === "I") {
      ui.simDev.inputs[num - 1] = !ui.simDev.inputs[num - 1];
      simComputeRelays(ui.simDev);
      renderSimbar(); applyMonitorHighlights(); renderWatch();
      return;
    }
    if (!ui.virtual && ui.client && (ty === "I" || ty === "Q" || ty === "M")) {
      try {
        const cur = watchValue(ty, num);
        await ui.client.request("CW" + ty + num.toString(16).toUpperCase().padStart(2, "0") + (cur ? "0" : "1"));
        log("CW " + ty + num + " -> " + (cur ? "0 (off)" : "1 (on)"), "ok");
        monitorTick();
      } catch (e) {
        log("CW failed: " + (e && e.genieError ? "GENIE error " + e.genieError : String(e)), "err");
      }
    }
  }

  function buildWatch() {
    const host = $("watchGrid");
    if (!host || host.dataset.built) return;
    host.dataset.built = "1";
    [["I", 12], ["Q", 8], ["M", 15], ["T", 15], ["C", 8], ["R", 8], ["G", 4]].forEach(function (g) {
      const ty = g[0];
      const count = g[1];
      const grp = document.createElement("div");
      grp.className = "watchGroup";
      const t = document.createElement("span");
      t.className = "watchTitle";
      t.textContent = ty;
      grp.appendChild(t);
      for (let n = 1; n <= count; n++) {
        const b = document.createElement("button");
        b.type = "button";
        b.className = "watchCell";
        b.textContent = ty + n.toString(16).toUpperCase();
        b.dataset.ty = ty;
        b.dataset.num = String(n);
        (function (tty, nn) {
          b.addEventListener("click", function () { watchClick(tty, nn); });
        })(ty, n);
        grp.appendChild(b);
      }
      host.appendChild(grp);
    });
  }

  function cloneElem(e) { return (e === null || e === undefined) ? null : JSON.parse(JSON.stringify(e)); }

  function cellElem(page, cell) {
    return (cell.type === "in") ? page.rows[cell.row][cell.col] : page.outputs[cell.idx];
  }

  function setCellElem(page, cell, elem) {
    if (cell.type === "in") page.rows[cell.row][cell.col] = elem;
    else page.outputs[cell.idx] = elem;
  }

  function applyPaletteToCellAt(cell) {
    if (!cell) { log("Select a cell first."); return; }
    const page = ensurePageMeta(ui.project.pages[ui.selPage]);
    const p = ui.palette;
    if (cell.type === "in") {
      if (p.special === "open") page.rows[cell.row][cell.col] = openElem();
      else if (p.special === "short") page.rows[cell.row][cell.col] = shortElem();
      else page.rows[cell.row][cell.col] = contactElem(p.ty, p.num, p.nc);
    } else {
      if (p.special === "open") page.outputs[cell.idx] = null;
      else if (p.special === "short") { log("SHORT is not a valid output element.", "err"); return; }
      else {
        if (p.ty !== "Q" && p.ty !== "M") { log("Outputs accept Q/M coils only (palette type " + p.ty + " ignored).", "err"); return; }
        page.outputs[cell.idx] = { ty: p.ty, num: p.num };
      }
    }
    markDirty();
    renderGrid(); renderSelInfo();
  }

  function attachCellDrag(cellEl, cell) {
    cellEl.draggable = true;
    cellEl.addEventListener("dragstart", function (ev) {
      ev.dataTransfer.setData("text/plain", JSON.stringify({ src: "cell", cell: cell }));
      ev.dataTransfer.effectAllowed = "move";
      cellEl.classList.add("dragsrc");
    });
    cellEl.addEventListener("dragend", function () {
      cellEl.classList.remove("dragsrc");
      document.querySelectorAll("#grid .cell.dragover").forEach(function (el) { el.classList.remove("dragover"); });
    });
    cellEl.addEventListener("dragover", function (ev) {
      ev.preventDefault();
      ev.dataTransfer.dropEffect = "copy";
      cellEl.classList.add("dragover");
    });
    cellEl.addEventListener("dragleave", function () { cellEl.classList.remove("dragover"); });
    cellEl.addEventListener("drop", function (ev) {
      ev.preventDefault();
      cellEl.classList.remove("dragover");
      let data = null;
      try { data = JSON.parse(ev.dataTransfer.getData("text/plain")); } catch (err) { return; }
      if (!data) return;
      ui.selCell = cell;
      if (data.src === "palette") {
        applyPaletteToCellAt(cell);
      } else if (data.src === "cell") {
        if (!data.cell || data.cell.type !== cell.type) {
          log("Drag only within contact cells or within output cells.", "err");
          return;
        }
        const page = ensurePageMeta(ui.project.pages[ui.selPage]);
        const srcElem = cellElem(page, data.cell);
        const dstElem = cellElem(page, cell);
        setCellElem(page, cell, cloneElem(srcElem));
        setCellElem(page, data.cell, dstElem === null ? (cell.type === "out" ? null : openElem()) : cloneElem(dstElem));
        markDirty(); renderGrid(); renderSelInfo();
      }
    });
  }

  function attachRungDrag(rl, row) {
    rl.draggable = true;
    rl.title = "Drag to swap rung rows";
    rl.addEventListener("dragstart", function (ev) {
      ev.dataTransfer.setData("text/plain", JSON.stringify({ src: "rung", row: row }));
      ev.dataTransfer.effectAllowed = "move";
    });
    rl.addEventListener("dragover", function (ev) { ev.preventDefault(); });
    rl.addEventListener("drop", function (ev) {
      ev.preventDefault();
      let data = null;
      try { data = JSON.parse(ev.dataTransfer.getData("text/plain")); } catch (err) { return; }
      if (!data || data.src !== "rung" || data.row === row) return;
      const page = ensurePageMeta(ui.project.pages[ui.selPage]);
      const other = data.row;
      const tmpRow = page.rows[row];
      page.rows[row] = page.rows[other];
      page.rows[other] = tmpRow;
      const tmpC = page.rowComments[row];
      page.rowComments[row] = page.rowComments[other];
      page.rowComments[other] = tmpC;
      for (let c = 0; c < 4; c++) {
        const k1 = "r" + row + "c" + c;
        const k2 = "r" + other + "c" + c;
        const v1 = page.comments[k1];
        const v2 = page.comments[k2];
        if (v2 === undefined) delete page.comments[k1]; else page.comments[k1] = v2;
        if (v1 === undefined) delete page.comments[k2]; else page.comments[k2] = v1;
      }
      markDirty(); renderGrid(); renderSelInfo();
      log("Rungs R" + (other + 1) + " <-> R" + (row + 1) + " swapped on PG" + (ui.selPage + 1));
    });
  }

  function renderGrid() {
    const grid = $("grid");
    grid.innerHTML = "";
    const page = ensurePageMeta(ui.project.pages[ui.selPage]);
    page.rows.forEach(function (row, r) {
      const rowDiv = document.createElement("div");
      rowDiv.className = "lrow";
      const rl = document.createElement("div");
      rl.className = "runglabel";
      rl.textContent = "R" + (r + 1);
      attachRungDrag(rl, r);
      rowDiv.appendChild(rl);
      row.forEach(function (e, c) {
        const cell = document.createElement("div");
        cell.className = "cell";
        if (e.kind === "open") cell.classList.add("open");
        if (e.kind === "short") cell.classList.add("short");
        if (ui.selCell && ui.selCell.type === "in" && ui.selCell.row === r && ui.selCell.col === c) cell.classList.add("selected");
        const sym = document.createElement("span");
        sym.className = "sym" + (e.kind === "contact" && e.nc ? " nc" : "");
        sym.textContent = cellLabel(e);
        cell.appendChild(sym);
        const cmt = page.comments["r" + r + "c" + c];
        if (cmt) {
          const cd = document.createElement("div");
          cd.className = "cellcomment";
          cd.textContent = cmt;
          cell.appendChild(cd);
        }
        cell.dataset.kind = "in"; cell.dataset.row = String(r); cell.dataset.col = String(c);
        cell.addEventListener("click", function () {
          ui.selCell = { type: "in", row: r, col: c };
          renderGrid(); renderSelInfo();
        });
        cell.addEventListener("dblclick", function () {
          const key = "r" + r + "c" + c;
          const txt = prompt("Comment for this cell (local only, not downloaded):", page.comments[key] || "");
          if (txt === null) return;
          if (txt) page.comments[key] = txt; else delete page.comments[key];
          markDirty(); renderGrid();
        });
        attachCellDrag(cell, { type: "in", row: r, col: c });
        rowDiv.appendChild(cell);
      });
      grid.appendChild(rowDiv);
      const rc = document.createElement("div");
      rc.className = "rowcomment";
      const inp = document.createElement("input");
      inp.type = "text";
      inp.placeholder = "Rung " + (r + 1) + " comment (local only)";
      inp.value = page.rowComments[r] || "";
      inp.addEventListener("change", function () {
        page.rowComments[r] = inp.value;
        markDirty();
      });
      rc.appendChild(inp);
      grid.appendChild(rc);
    });
    const outRow = document.createElement("div");
    outRow.className = "outrow";
    const outSpacer = document.createElement("div");
    outSpacer.className = "outlabel";
    outRow.appendChild(outSpacer);
    page.outputs.forEach(function (o, oi) {
      const cell = document.createElement("div");
      cell.className = "cell coil";
      if (ui.selCell && ui.selCell.type === "out" && ui.selCell.idx === oi) cell.classList.add("selected");
      const sym = document.createElement("span");
      sym.className = "sym";
      sym.textContent = outLabel(o);
      cell.appendChild(sym);
      const cmt = page.comments["o" + oi];
      if (cmt) {
        const cd = document.createElement("div");
        cd.className = "cellcomment";
        cd.textContent = cmt;
        cell.appendChild(cd);
      }
      cell.dataset.kind = "out"; cell.dataset.idx = String(oi);
      cell.addEventListener("click", function () {
        ui.selCell = { type: "out", idx: oi };
        renderGrid(); renderSelInfo();
      });
      cell.addEventListener("dblclick", function () {
        const key = "o" + oi;
        const txt = prompt("Comment for this output (local only, not downloaded):", page.comments[key] || "");
        if (txt === null) return;
        if (txt) page.comments[key] = txt; else delete page.comments[key];
        markDirty(); renderGrid();
      });
      attachCellDrag(cell, { type: "out", idx: oi });
      outRow.appendChild(cell);
    });
    grid.appendChild(outRow);
    applyMonitorHighlights();
    applyXref();
  }

  function renderSelInfo() {
    const el = $("selInfo");
    if (!ui.selCell) { el.textContent = "no cell selected"; return; }
    if (ui.selCell.type === "in") {
      el.textContent = "PG" + (ui.selPage + 1) + " row " + (ui.selCell.row + 1) + " col " + (ui.selCell.col + 1) +
        " : " + cellLabel(ui.project.pages[ui.selPage].rows[ui.selCell.row][ui.selCell.col]);
    } else {
      el.textContent = "PG" + (ui.selPage + 1) + " output " + (ui.selCell.idx + 1) +
        " : " + outLabel(ui.project.pages[ui.selPage].outputs[ui.selCell.idx]);
    }
  }

  function applyPaletteToCell() {
    if (!ui.selCell) { log("Select a cell first."); return; }
    applyPaletteToCellAt(ui.selCell);
  }

  function buildPalette() {
    const tg = $("typeGroup");
    tg.innerHTML = "";
    TY_LIST.forEach(function (ty) {
      const b = document.createElement("button");
      b.type = "button"; b.textContent = ty;
      b.dataset.ty = ty;
      if (ty === ui.palette.ty) b.classList.add("active");
      b.draggable = true;
      b.addEventListener("dragstart", function (ev) {
        ui.palette.ty = ty; ui.palette.special = null;
        ev.dataTransfer.setData("text/plain", JSON.stringify({ src: "palette" }));
        ev.dataTransfer.effectAllowed = "copy";
      });
      b.addEventListener("click", function () {
        ui.palette.ty = ty; ui.palette.special = null;
        tg.querySelectorAll("button").forEach(function (x) { x.classList.toggle("active", x === b); });
        $("btnShort").classList.remove("active"); $("btnOpenCell").classList.remove("active");
        applyPaletteToCell();
      });
      tg.appendChild(b);
    });
    const ng = $("numGroup");
    ng.innerHTML = "";
    NUM_CHARS.split("").forEach(function (ch) {
      const b = document.createElement("button");
      b.type = "button"; b.textContent = ch;
      const n = charToNum(ch);
      b.dataset.num = String(n);
      b.draggable = true;
      b.addEventListener("dragstart", function (ev) {
        ui.palette.num = n; ui.palette.special = null;
        ev.dataTransfer.setData("text/plain", JSON.stringify({ src: "palette" }));
        ev.dataTransfer.effectAllowed = "copy";
      });
      if (n === ui.palette.num) b.classList.add("active");
      b.addEventListener("click", function () {
        ui.palette.num = n; ui.palette.special = null;
        ng.querySelectorAll("button").forEach(function (x) { x.classList.toggle("active", x === b); });
        applyPaletteToCell();
      });
      ng.appendChild(b);
    });
    $("btnNc").addEventListener("click", function () {
      ui.palette.nc = !ui.palette.nc;
      this.classList.toggle("active", ui.palette.nc);
      this.setAttribute("aria-pressed", String(ui.palette.nc));
      if (ui.palette.nc) ui.palette.special = null;
      applyPaletteToCell();
    });
    $("btnShort").addEventListener("click", function () {
      ui.palette.special = "short";
      this.classList.add("active"); $("btnOpenCell").classList.remove("active");
      applyPaletteToCell();
    });
    $("btnOpenCell").addEventListener("click", function () {
      ui.palette.special = "open";
      this.classList.add("active"); $("btnShort").classList.remove("active");
      applyPaletteToCell();
    });
  }

  function renderSimbar() {
    const bar = $("simbar");
    const isSim = ui.virtual && ui.simDev;
    bar.hidden = !isSim;
    if (!isSim) return;
    const ih = $("simInputs");
    ih.innerHTML = "";
    for (let i = 0; i < 12; i++) {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = "I" + (i + 1);
      if (ui.simDev.inputs[i]) b.classList.add("on");
      const idx = i;
      b.addEventListener("click", function () {
        ui.simDev.inputs[idx] = !ui.simDev.inputs[idx];
        simComputeRelays(ui.simDev);
        renderSimbar(); applyMonitorHighlights();
      });
      ih.appendChild(b);
    }
    const rh = $("simRelays");
    rh.innerHTML = "";
    for (let i = 0; i < 8; i++) {
      const s = document.createElement("span");
      s.textContent = "Q" + (i + 1);
      if (ui.simDev.relays[i]) s.classList.add("on");
      rh.appendChild(s);
    }
  }

  function applyMonitorHighlights() {
    const page = ui.project.pages[ui.selPage];
    const st = ui.virtual && ui.simDev
      ? { inputs: ui.simDev.inputs, relays: ui.simDev.relays, m: ui.simDev.m, fb: ui.simDev.fb }
      : ui.monitorState;
    const r = evalPage(page, st);
    document.querySelectorAll("#grid .cell").forEach(function (cell) {
      let on = false;
      if (cell.dataset.kind === "in") on = r.cells[Number(cell.dataset.row)][Number(cell.dataset.col)];
      else on = r.outputsOn[Number(cell.dataset.idx)];
      cell.classList.toggle("energized", on === true);
    });
  }

  async function monitorTick() {
    if (!ui.client || !ui.monitorTimer) return;
    try {
      if (ui.virtual) {
        simComputeRelays(ui.simDev);
        renderSimbar();
      } else {
        const gi = await ui.client.request("CRIFF");
        const gq = await ui.client.request("CRQFF");
        const gm = await ui.client.request("CRMFF");
        const gt = await ui.client.request("CRTFF");
        const gc = await ui.client.request("CRCFF");
        for (let i = 0; i < 12; i++) ui.monitorState.inputs[i] = gi[2 + i] === "1";
        for (let i = 0; i < 8; i++) ui.monitorState.relays[i] = gq[2 + i] === "1";
        for (let i = 0; i < 15; i++) ui.monitorState.m[i] = gm[2 + i] === "1";
        for (let i = 1; i <= 15; i++) ui.monitorState.fb.T[i] = gt[2 + i - 1] === "1";
        for (let i = 1; i <= 8; i++) ui.monitorState.fb.C[i] = gc[2 + i - 1] === "1";
      }
      applyMonitorHighlights();
      renderWatch();
    } catch (e) {
      log("monitor error: " + (e && e.genieError ? "GENIE error " + e.genieError : String(e)), "err");
    }
  }

  function setConnected(on, text) {
    $("connDot").classList.toggle("on", on);
    $("connText").textContent = text;
    $("btnConnect").textContent = on ? "Disconnect" : "Connect";
    $("btnDownload").disabled = !on;
    $("btnUpload").disabled = !on;
    $("btnMonitor").disabled = !on;
  }

  async function connectToggle() {
    if (ui.client) {
      stopMonitor();
      if (ui.transport && ui.transport.close) { try { await ui.transport.close(); } catch (e) { /* ignore */ } }
      ui.client = null; ui.transport = null; ui.virtual = false;
      setConnected(false, "disconnected");
      renderSimbar();
      log("Disconnected.");
      return;
    }
    try {
      const mode = $("transportSel").value;
      if (mode === "virtual") {
        ui.simDev = createVirtualDevice();
        ui.transport = new VirtualTransport(ui.simDev);
        ui.virtual = true;
      } else {
        ui.transport = new WebSerialTransport();
        await ui.transport.connect();
        ui.virtual = false;
      }
      ui.client = new GenieClient(ui.transport);
      setConnected(true, ui.virtual ? "virtual board" : "serial");
      renderSimbar();
      const mr = await ui.client.request("MR");
      log("Connected. MR response: " + mr, "ok");
      setStatus("Connected (" + (ui.virtual ? "virtual" : "serial") + ").");
    } catch (e) {
      log("Connect failed: " + (e && e.message ? e.message : String(e)), "err");
      setConnected(false, "disconnected");
    }
  }

  function stopMonitor() {
    if (ui.monitorTimer) { clearInterval(ui.monitorTimer); ui.monitorTimer = null; }
    $("btnMonitor").classList.remove("active");
    $("btnMonitor").setAttribute("aria-pressed", "false");
  }

  function buildProject() {
    const errors = validateProject(ui.project);
    if (errors.length) {
      errors.forEach(function (e) { log("build: " + e, "err"); });
      setStatus("Build failed: " + errors.length + " error(s).");
      ui.built = null;
      return false;
    }
    ui.built = buildImage(ui.project.pages);
    const hex = ui.built.checksum.toString(16).toUpperCase().padStart(8, "0");
    log("Build OK: 15 pages compiled, checksum " + hex, "ok");
    setStatus("Build OK ? checksum " + hex + " (15 pages).");
    return true;
  }

  async function downloadAll() {
    if (!ui.built && !buildProject()) return;
    try {
      log("Download: stop (ST)?");
      await ui.client.request("ST");
      for (let p = 1; p <= PAGE_COUNT; p++) {
        const pgChars = p.toString(16).toUpperCase().padStart(2, "0");
        const body = "LW" + pgChars + ui.built.pages[p - 1];
        await ui.client.request(body);
        log("PG" + pgChars + " written", "ok");
      }
      ui.dirty.clear();
      renderPageList();
      setStatus("Download complete (15 pages). Ladder runs already in the firmware scan.");
      log("Download complete.", "ok");
    } catch (e) {
      if (e && e.genieError) log("Download failed: GENIE error '" + e.genieError + "' (2=RUN mode: stop program first / 3=secret mode)", "err");
      else log("Download failed: " + String(e && e.message ? e.message : e), "err");
      setStatus("Download failed.");
    }
  }

  async function verifyWithBoard() {
    if (!ui.built && !buildProject()) return;
    try {
      let okAll = true;
      for (let p = 1; p <= PAGE_COUNT; p++) {
        const pgChars = p.toString(16).toUpperCase().padStart(2, "0");
        const resp = await ui.client.request("LR" + pgChars);
        const match = resp.slice(4) === ui.built.pages[p - 1];
        log("PG" + pgChars + (match ? " matches built image" : " DIFFERS from built image"), match ? "ok" : "err");
        if (!match) okAll = false;
      }
      setStatus(okAll ? "Verify OK: board matches built image." : "Verify found differences (see log).");
      log(okAll ? "Verify OK." : "Verify found differences.", okAll ? "ok" : "err");
    } catch (e) {
      if (e && e.genieError) log("Verify failed: GENIE error '" + e.genieError + "'", "err");
      else log("Verify failed: " + String(e && e.message ? e.message : e), "err");
    }
  }

  async function uploadAll() {
    try {
      const pages = [];
      for (let p = 1; p <= PAGE_COUNT; p++) {
        const pgChars = p.toString(16).toUpperCase().padStart(2, "0");
        const resp = await ui.client.request("LR" + pgChars);
        const elem = resp.slice(4);
        pages.push(parsePage(elem));
        log("PG" + pgChars + " read", "ok");
      }
      ui.project = { version: 1, pages: pages };
      ui.dirty.clear();
      markDirty();
      ui.dirty.clear();
      renderPageList(); renderGrid(); renderSelInfo();
      try { localStorage.setItem("smartrelay_ladder_project_v1", JSON.stringify(ui.project)); } catch (e) { /* ignore */ }
      setStatus("Upload complete.");
      log("Upload complete.", "ok");
    } catch (e) {
      if (e && e.genieError) log("Upload failed: GENIE error '" + e.genieError + "'", "err");
      else log("Upload failed: " + String(e && e.message ? e.message : e), "err");
    }
  }

  function saveProjectFile() {
    const blob = new Blob([JSON.stringify(ui.project, null, 2)], { type: "application/json" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = "smart_relay_ladder.json";
    a.click();
    URL.revokeObjectURL(a.href);
    log("Project saved to file.", "ok");
  }

  function initUI() {
    try {
      const saved = localStorage.getItem("smartrelay_ladder_project_v1");
      if (saved) {
        const parsed = migrateProject(JSON.parse(saved));
        if (validateProject(parsed).length === 0) ui.project = parsed;
      }
    } catch (e) { /* start with a blank project */ }
    buildPalette();
    renderPageList();
    renderGrid();
    renderSelInfo();
    setConnected(false, "disconnected");
    $("btnConnect").addEventListener("click", connectToggle);
    $("btnDownload").addEventListener("click", function () { if (ui.client) downloadAll(); });
    $("btnBuild").addEventListener("click", function () { buildProject(); });
    $("btnVerify").addEventListener("click", function () { if (ui.client) verifyWithBoard(); });
    $("btnSaveBuilt").addEventListener("click", function () {
      if (!ui.built) { log("No built image yet ? press Build first.", "err"); return; }
      const blob = new Blob([ui.built.pages.join("")], { type: "application/octet-stream" });
      const a = document.createElement("a");
      a.href = URL.createObjectURL(blob);
      a.download = "smart_relay_ladder_built.bin";
      a.click();
      URL.revokeObjectURL(a.href);
      log("Saved built image (" + (ui.built.pages.join("").length) + " bytes, checksum " + ui.built.checksum.toString(16).toUpperCase().padStart(8, "0") + ").", "ok");
    });
    $("btnUpload").addEventListener("click", function () { if (ui.client) uploadAll(); });
    $("btnMonitor").addEventListener("click", function () {
      if (!ui.client) return;
      if (ui.monitorTimer) { stopMonitor(); log("Monitor off."); return; }
      this.classList.add("active");
      this.setAttribute("aria-pressed", "true");
      ui.monitorTimer = setInterval(monitorTick, 600);
      monitorTick();
      log("Monitor on.");
    });
    $("btnNew").addEventListener("click", function () {
      if (confirm("Discard current project and start blank?")) {
        ui.project = defaultProject();
        ui.dirty.clear();
        markDirty();
        ui.dirty.clear();
        renderPageList(); renderGrid(); renderSelInfo();
        log("New blank project.");
      }
    });
    $("btnSave").addEventListener("click", saveProjectFile);
    $("btnOpen").addEventListener("click", function () { $("fileOpen").click(); });
    $("fileOpen").addEventListener("change", function () {
      const f = this.files && this.files[0];
      if (!f) return;
      f.text().then(function (txt) {
        try {
          const parsed = migrateProject(JSON.parse(txt));
          const errs = validateProject(parsed);
          if (errs.length) { errs.forEach(function (e) { log("open: " + e, "err"); }); return; }
          ui.project = parsed;
          ui.dirty.clear();
          renderPageList(); renderGrid(); renderSelInfo();
          log("Opened " + f.name, "ok");
        } catch (e) {
          log("Open failed: " + String(e), "err");
        }
      });
      this.value = "";
    });
    document.addEventListener("keydown", function (ev) {
      if (!ui.selCell || ui.selCell.type !== "in") return;
      const page = ui.project.pages[ui.selPage];
      let row = ui.selCell.row;
      let col = ui.selCell.col;
      if (ev.key === "ArrowRight") col = Math.min(COLS - 1, col + 1);
      else if (ev.key === "ArrowLeft") col = Math.max(0, col - 1);
      else if (ev.key === "ArrowDown") row = Math.min(ROWS - 1, row + 1);
      else if (ev.key === "ArrowUp") row = Math.max(0, row - 1);
      else if (ev.key === "Delete" || ev.key === "Backspace") {
        page.rows[row][col] = openElem();
        markDirty(); renderGrid(); renderSelInfo();
        return;
      } else return;
      ev.preventDefault();
      ui.selCell = { type: "in", row: row, col: col };
      renderGrid(); renderSelInfo();
    });
    buildWatch();
    renderWatch();
    $("zoomSel").addEventListener("change", function () {
      $("grid").className = "zoom-" + this.value;
      applyMonitorHighlights();
    });
    $("pageComment").addEventListener("input", function () {
      ensurePageMeta(ui.project.pages[ui.selPage]).comment = this.value;
      markDirty();
    });
    document.addEventListener("keydown", function (ev) {
      const k = ev.key;
      if (k.length === 1) {
        const up = k.toUpperCase();
        if (TY_LIST.indexOf(up) >= 0 && (k === up || k === up.toLowerCase())) {
          ui.palette.ty = up;
          ui.palette.special = null;
          syncPaletteUI();
          return;
        }
        const nn = charToNum(up);
        if (nn >= 1 && nn <= 15 && /[0-9A-Fa-f]/.test(k)) {
          ui.palette.num = nn;
          ui.palette.special = null;
          syncPaletteUI();
          return;
        }
        if (up === "N") {
          ui.palette.nc = !ui.palette.nc;
          syncPaletteUI();
          return;
        }
      }
      if (k === "Enter" && ui.selCell) applyPaletteToCell();
    });
    [["btnShort", "short"], ["btnOpenCell", "open"]].forEach(function (pair) {
      const el = $(pair[0]);
      el.draggable = true;
      el.addEventListener("dragstart", function (ev) {
        ui.palette.special = pair[1];
        ev.dataTransfer.setData("text/plain", JSON.stringify({ src: "palette" }));
        ev.dataTransfer.effectAllowed = "copy";
      });
    });
    function applyInstructionLine() {
      const parsed = parseInstructionTokens($("instrInput").value);
      parsed.errors.forEach(function (e) { log(e, "err"); });
      const cur = ui.typCursor;
      let placedC = 0;
      let placedO = 0;
      parsed.contacts.forEach(function (e) {
        const pg = ensurePageMeta(ui.project.pages[cur.page]);
        pg.rows[Math.floor(cur.cidx / COLS)][cur.cidx % COLS] = e;
        ui.dirty.add(cur.page);
        placedC++;
        cur.cidx++;
        if (cur.cidx >= ROWS * COLS) { cur.cidx = 0; cur.out = 0; cur.page = Math.min(PAGE_COUNT - 1, cur.page + 1); }
      });
      parsed.outputs.forEach(function (o) {
        const pg = ensurePageMeta(ui.project.pages[cur.page]);
        pg.outputs[cur.out] = o;
        ui.dirty.add(cur.page);
        placedO++;
        cur.out++;
        if (cur.out >= OUTS) { cur.out = 0; cur.cidx = 0; cur.page = Math.min(PAGE_COUNT - 1, cur.page + 1); }
      });
      ui.selPage = cur.page;
      markDirty();
      renderPageList(); renderGrid(); renderSelInfo();
      $("pageComment").value = ui.project.pages[ui.selPage].comment || "";
      log("Typed program: " + placedC + " contacts, " + placedO + " coils placed from cursor PG" + (cur.page + 1) + ".");
    }
    $("btnInstrApply").addEventListener("click", applyInstructionLine);
    $("instrInput").addEventListener("keydown", function (ev) {
      if (ev.key === "Enter") { ev.preventDefault(); applyInstructionLine(); }
    });
    $("btnInstrReset").addEventListener("click", function () {
      ui.typCursor = { page: 0, cidx: 0, out: 0 };
      ui.selPage = 0;
      ui.selCell = { type: "in", row: 0, col: 0 };
      renderPageList(); renderGrid(); renderSelInfo();
      $("pageComment").value = ui.project.pages[0].comment || "";
      log("Typing cursor reset to PG01.");
    });
    log("Editor ready. Connect the virtual board or a USB serial board to download/upload.");
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", initUI);
  else initUI();
}

if (typeof module !== "undefined" && module.exports) {
  module.exports = {
    PAGE_COUNT: PAGE_COUNT, ROWS: ROWS, COLS: COLS, OUTS: OUTS,
    ROW_STRIDE: ROW_STRIDE, OUT_OFFSET: OUT_OFFSET, ELEM_LEN: ELEM_LEN,
    defaultPage: defaultPage, defaultProject: defaultProject,
    compilePage: compilePage, parsePage: parsePage, validateProject: validateProject,
    migrateProject: migrateProject,
    evalPage: evalPage, buildFrameBytes: buildFrameBytes, parseFramesFromBuffer: parseFramesFromBuffer,
    parseInstructionTokens: parseInstructionTokens,
    createVirtualDevice: createVirtualDevice, handleVirtual: handleVirtual, simComputeRelays: simComputeRelays,
    buildImage: buildImage,
  };
}
