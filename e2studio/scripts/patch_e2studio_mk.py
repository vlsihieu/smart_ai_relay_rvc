"""
Post-generation patch for e2studio managed-build files (Debug/**/subdir.mk).

Run this after e2studio regenerates the makefiles (clean build from the IDE,
project refresh after adding folders, .cproject changes):

    python scripts/patch_e2studio_mk.py

It applies, to the generated compile lines of third_party/ (LVGL) and
src/ui/core/src/ (EEZ-generated screens + lvgl_port) ONLY:

  1. Adds the include paths those sources need
     (src/ui/core/inc, src/third_party, src/third_party/lvgl) if missing.
  2. Replaces the project's strict warning set
     (-Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations
      -Wconversion -Wpointer-arith -Wshadow -Wlogical-op
      -Waggregate-return -Wfloat-equal)
     with just -Wall -Wno-unused-parameter -Wno-type-limits.

Rationale: LVGL and EEZ-generated code are upstream/generated code; the
strict flags produce thousands of benign warnings there (sign/conversion,
shadowing in nested EEZ blocks) that bury real warnings in our own code,
which keeps the full strict set (0 warnings at time of writing).

Our own sources (drivers/services/applications/hal_entry/ra_gen) are
deliberately NOT patched.

The script is idempotent and only touches files under Debug/.
"""
import glob
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEBUG = os.path.join(ROOT, "Debug")

INCLUDES = (
    ' -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc"'
    ' -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party"'
    ' -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl"'
    ' -DLV_CONF_INCLUDE_SIMPLE=1'
)
STRICT = ("-Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations "
          "-Wconversion -Wpointer-arith -Wshadow -Wlogical-op "
          "-Waggregate-return -Wfloat-equal")
RELAXED = "-Wall -Wno-unused-parameter -Wno-type-limits"


def patch(path):
    text = open(path, encoding="utf-8", errors="ignore").read()
    orig = text
    if STRICT in text:
        text = text.replace(STRICT, RELAXED)
    if "LV_CONF_INCLUDE_SIMPLE" not in text and " -std=c99" in text:
        text = text.replace(" -std=c99", INCLUDES + " -std=c99", 1)
    if text != orig:
        open(path, "w", encoding="utf-8").write(text)
        return True
    return False


targets = []
targets += glob.glob(os.path.join(DEBUG, "src", "ui", "core", "src", "subdir.mk"))
targets += glob.glob(os.path.join(DEBUG, "src", "third_party", "**", "subdir.mk"), recursive=True)

patched = 0
for mk in targets:
    if patch(mk):
        patched += 1
        print("patched:", os.path.relpath(mk, ROOT))
print(f"done: {patched}/{len(targets)} subdir.mk patched")


# ---------------------------------------------------------------------------
# Per-driver demo sources (src/applications/src/r_demo_*.c)
#
# e2studio normally picks new files up on refresh/regenerate; this keeps a
# makefile-regenerated tree buildable without opening the IDE.
# ---------------------------------------------------------------------------
DEMO_SOURCES = (
    "r_demo_button.c",
    "r_demo_relay.c",
    "r_demo_iopin.c",
    "r_demo_display.c",
    "r_demo_rtc.c",
    "r_demo_rs485.c",
    "r_demo_camera.c",
    "r_demo_wifi.c",
    "r_demo_usb.c",
    "r_demo_ui.c",
    "r_demo_lcdtest.c",
)


def ensure_demo_sources():
    path = os.path.join(DEBUG, "src", "applications", "src", "subdir.mk")
    if not os.path.exists(path):
        print("skip demo sources: missing", path)
        return
    with open(path, encoding="utf-8", errors="ignore") as fh:
        lines = fh.read().splitlines()

    changed = False
    for section, prefix, suffix in (
        ("C_SRCS", "../src/applications/src/", ".c"),
        ("C_DEPS", "./src/applications/src/", ".d"),
        ("OBJS", "./src/applications/src/", ".o"),
    ):
        start = None
        for idx, line in enumerate(lines):
            if line.startswith(section + " += "):
                start = idx
                break
        if start is None:
            print("skip demo sources: section not found", section)
            continue

        end = start + 1
        while end < len(lines) and lines[end].rstrip().endswith("\\"):
            end += 1
        block = lines[start + 1:end + 1]
        existing = " ".join(block)
        missing = [name for name in DEMO_SOURCES
                   if (prefix + name[:-2] + suffix) not in existing]
        if not missing:
            continue

        entries = [ln.rstrip().rstrip("\\").rstrip() for ln in block]
        for name in missing:
            entries.append(prefix + name[:-2] + suffix)
        final = []
        for i, entry in enumerate(entries):
            final.append(entry + (" \\" if i < len(entries) - 1 else " "))
        lines[start + 1:end + 1] = final
        changed = True

    if changed:
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            fh.write("\n".join(lines) + "\n")
        print("patched: Debug/src/applications/src/subdir.mk (demo sources)")
    else:
        print("demo sources: already present in subdir.mk")


ensure_demo_sources()
