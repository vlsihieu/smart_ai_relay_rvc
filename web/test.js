"use strict";
/* Node unit tests for the pure logic in app.js (DOM-free). Run: node web/test.js */
const m = require("./app.js");

let pass = 0, fail = 0;
function ok(cond, msg) {
  if (cond) { pass++; console.log("ok - " + msg); }
  else { fail++; console.error("FAIL - " + msg); process.exitCode = 1; }
}
function eq(a, b, msg) { ok(JSON.stringify(a) === JSON.stringify(b), msg); }

/* 1. parseInstructionTokens */
const t = m.parseInstructionTokens("I1 i2 T3 =Q1 =M2 BAD =X1");
ok(t.contacts.length === 3 && t.outputs.length === 2 && t.errors.length === 2, "token parse counts: " + JSON.stringify(t.errors));
eq(t.contacts[0], { kind: "contact", ty: "I", num: 1, nc: false }, "token I1");
ok(t.contacts[1].nc === true && t.contacts[1].num === 2, "token i2 is NC");
eq(t.outputs[0], { ty: "Q", num: 1 }, "coil =Q1");
eq(t.outputs[1], { ty: "M", num: 2 }, "coil =M2");

/* 2. defaultProject + validateProject */
const proj = m.defaultProject();
ok(proj.pages.length === m.PAGE_COUNT, "default project has " + m.PAGE_COUNT + " pages");
const verr = m.validateProject(proj);
ok(verr.length === 0, "default project validates: " + JSON.stringify(verr));

/* 3. buildImage */
const img = m.buildImage(proj.pages);
ok(img.pages.length === m.PAGE_COUNT, "built image: " + img.pages.length + " pages");
ok(img.pages.every(function (p) { return p.length === m.ELEM_LEN; }), "each page is " + m.ELEM_LEN + " chars");
const img2 = m.buildImage(proj.pages);
ok(img.checksum === img2.checksum, "checksum deterministic: " + img.checksum.toString(16));
ok(img.pages[0].indexOf("O O O O") >= 0, "empty page compiles to open outputs");

/* 4. compilePage/parsePage round-trip with mixed elements */
const p = m.defaultPage();
p.rows[0][0] = { kind: "contact", ty: "I", num: 1, nc: false };
p.rows[0][1] = { kind: "contact", ty: "I", num: 2, nc: true };
p.rows[0][2] = { kind: "short" };
p.rows[0][3] = { kind: "open" };
p.outputs[0] = { ty: "Q", num: 1 };
const s = m.compilePage(p);
ok(s.length === m.ELEM_LEN, "compiled page is " + m.ELEM_LEN + " chars: " + JSON.stringify(s));
const p2 = m.parsePage(s);
eq(p2.rows[0], p.rows[0], "row 1 round-trips");
eq(p2.outputs, p.outputs, "outputs round-trip");
const vproj = m.defaultProject();
vproj.pages[0] = p;
const verr2 = m.validateProject(vproj);
ok(verr2.length === 0, "modified page still validates");

/* 5. evalPage basics */
const q = m.defaultPage();
q.rows[0] = [{ kind: "short" }, { kind: "short" }, { kind: "short" }, { kind: "short" }];
q.outputs[0] = { ty: "Q", num: 1 };
const r = m.evalPage(q, {});
ok(r.result === true, "all-short row makes page result true");
ok(r.qmask === 1, "Q1 coil energized, qmask=1");
ok(r.outputsOn[0] === true, "Q1 output on");
const ncPage = m.defaultPage();
ncPage.rows[0][0] = { kind: "contact", ty: "I", num: 1, nc: true };
const rn = m.evalPage(ncPage, { inputs: [true, false, false, false] });
ok(rn.cells[0][0] === false, "NC contact i1 with input high reads false");

console.log((fail ? "FAILURES: " + fail : "ALL TESTS PASS (" + pass + " checks)"));
