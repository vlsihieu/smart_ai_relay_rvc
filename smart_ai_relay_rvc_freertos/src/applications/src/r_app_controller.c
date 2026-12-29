/*******************************************************************************************************************//**
 * @file r_app_controller.c
 * @brief Reserved application-controller translation unit (intentionally empty).
 *
 * @details The application layer was consolidated into r_app_runtime.c (loop/command queue),
 *          r_app_engine.c (arbiter/programs/rules/schedules), r_app_storage.c (persistence),
 *          r_app_genie.c (protocol dispatcher) and the per-transport controllers
 *          (r_app_rs485.c, r_app_usb.c, r_app_wifi.c, ...). This file is kept as an empty TU so the
 *          historical Debug/src/applications/src/subdir.mk entry stays valid; add code here only for a
 *          genuinely new cross-cutting controller. See docs/DESIGN_OVERVIEW.md for the layer map.
 **********************************************************************************************************************/
