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

/* 6. Extended geometry: 5 rows x 4 contacts + 4 outputs = 53 chars. */
ok(m.ROWS === 5 && m.COLS === 4 && m.OUTS === 4, "geometry constants 5/4/4");
ok(m.ROW_STRIDE === 9 && m.OUT_OFFSET === 45 && m.ELEM_LEN === 53, "stride/out-offset/elem-len 9/45/53");

/* 7. Row 5 (index 4) placement compiles to the right offsets and round-trips. */
const p5 = m.defaultPage();
p5.rows[4][0] = { kind: "contact", ty: "I", num: 9, nc: false };
p5.rows[4][1] = { kind: "short" };
p5.rows[4][2] = { kind: "short" };
p5.rows[4][3] = { kind: "short" };
p5.outputs[3] = { ty: "Q", num: 8 };
const s5 = m.compilePage(p5);
ok(s5.length === 53, "5-row page compiles to 53 chars");
ok(s5[36] === "I" && s5[37] === "9", "row5 col1 (I9) at chars 36-37, got " + JSON.stringify(s5.slice(36, 38)));
ok(s5[42] === "-" && s5[43] === "-", "row5 col4 short at chars 42-43");
ok(s5[44] === "0", "row5 V digit at char 44");
ok(s5[51] === "Q" && s5[52] === "8", "output4 (Q8) at chars 51-52, got " + JSON.stringify(s5.slice(51, 53)));
const p5b = m.parsePage(s5);
eq(p5b.rows[4], p5.rows[4], "row5 round-trips");
eq(p5b.outputs[3], { ty: "Q", num: 8 }, "Q8 output round-trips");
const r5 = m.evalPage(p5, { inputs: new Array(12).fill(false).map(function (_, i) { return i === 8; }) });
ok(r5.result === true && r5.qmask === 128, "row5 I9 path drives Q8 (qmask=128)");

/* 8. Migration of an old 3-row project pads to 5 rows without losing elements. */
const oldProj = {
  version: 1,
  pages: Array.from({ length: 15 }, function (_, pi) {
    const pg = m.defaultPage();
    pg.rows = pg.rows.slice(0, 3);
    pg.rowComments = ["a", "b", "c"];
    if (pi === 0) pg.rows[2][3] = { kind: "contact", ty: "M", num: 7, nc: true };
    return pg;
  }),
};
const migrated = m.migrateProject(oldProj);
ok(migrated.pages.length === 15, "migration keeps 15 pages");
ok(migrated.pages[0].rows.length === 5, "migration pads rows to 5");
ok(migrated.pages[0].rowComments.length === 5, "migration pads row comments to 5");
eq(migrated.pages[0].rows[2][3], { kind: "contact", ty: "M", num: 7, nc: true }, "old row3 element preserved");
ok(m.validateProject(migrated).length === 0, "migrated project validates");

/* 9. Virtual board accepts the 53-byte LW block and returns it via LR; old 35-byte LW rejected. */
const dev = m.createVirtualDevice();
const block = m.compilePage(m.defaultPage());
const lw = m.handleVirtual(dev, "?LW01" + block);
ok(lw && lw.body === "LW01", "virtual LW01 accepts 53-byte block");
const lr = m.handleVirtual(dev, "?LR01");
ok(lr && lr.body === "LR01" + block && lr.body.length === 57, "virtual LR01 returns 57-char body");
const oldLw = m.handleVirtual(dev, "?LW01" + new Array(36).join("-"));
ok(oldLw && oldLw.error === "1", "legacy 35-byte LW rejected with frame error 1");

console.log((fail ? "FAILURES: " + fail : "ALL TESTS PASS (" + pass + " checks)"));
