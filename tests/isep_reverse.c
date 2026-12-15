/* Independent freestanding C widget. The module keeps no host pointers. */
#include <imguistudio/isep/sdk.h>
#define NEED (ISEP_DESIGN | ISEP_PREVIEW | ISEP_SLIDER)
static isep_status ISEP_CALL lifecycle(isep_handle g) {
  return g ? ISEP_OK : ISEP_INVALID;
}
static isep_status ISEP_CALL enumerate_ids(isep_handle r, isep_write write) {
  isep_text name = {"reverse", 7};
  return write(r, name);
}
static isep_status ISEP_CALL create_widget(isep_handle g, isep_handle i,
                                           isep_text name) {
  return g && i && name.length == 7 ? ISEP_OK : ISEP_INVALID;
}
static isep_status ISEP_CALL render(const isep_host *host, isep_frame *f) {
  if (!f || f->size < sizeof(*f) || !f->instance || !f->generation ||
      f->reserved ||
      (f->operation != ISEP_DESIGN && f->operation != ISEP_PREVIEW))
    return ISEP_INVALID;
#ifdef __cplusplus
  return isep::guard([&]() {
    return host->slider(f->frame, f->maximum, f->minimum, &f->value);
  });
#else
  return host->slider(f->frame, f->maximum, f->minimum, &f->value);
#endif
}
static isep_status ISEP_CALL destroy_widget(isep_handle g, isep_handle i) {
  return g && i ? ISEP_OK : ISEP_INVALID;
}
#ifndef TEST_SIZE
#define TEST_SIZE sizeof(isep_module)
#endif
#ifndef TEST_REQUIRED
#define TEST_REQUIRED NEED
#endif
#ifndef TEST_MINOR
#define TEST_MINOR 0
#endif
#ifndef TEST_DRAW
#define TEST_DRAW render
#endif
#ifndef TEST_MAJOR
#define TEST_MAJOR 1
#endif
#ifdef TEST_RELOAD
#ifndef CAPTURE_SCHEMA
#define CAPTURE_SCHEMA 1
#endif
static const uint32_t accepted[] = {1, 2};
static uint64_t suspended;
static isep_status ISEP_CALL capture(uint64_t g, uint64_t i, uint64_t token,
                                     isep_write_state write) {
  const uint8_t state[] = {CAPTURE_SCHEMA, 2, 3, 4};
  return g && i && !suspended ? write(token, state, 4) : ISEP_INVALID;
}
static isep_status ISEP_CALL pause_module(uint64_t g) {
  suspended = g;
  return ISEP_OK;
}
static isep_status ISEP_CALL resume_module(uint64_t g) {
  if (suspended != g)
    return ISEP_INVALID;
  suspended = 0;
  return ISEP_OK;
}
static isep_status ISEP_CALL restore(uint64_t g, uint64_t i, uint32_t schema,
                                     const uint8_t *p, uint32_t n) {
  return g && i && (schema == 1 || schema == 2) && n == 4 && p[0] == schema &&
                 p[1] == 2 && p[2] == 3 && p[3] == 4
             ? ISEP_OK
             : ISEP_INVALID;
}
static const isep_reload_module extended = {
    {{sizeof(isep_reload_module), 1, 1, NEED | ISEP_RELOAD},
     NEED | ISEP_RELOAD,
     lifecycle,
     enumerate_ids,
     create_widget,
     render,
     destroy_widget,
     lifecycle},
    CAPTURE_SCHEMA,
    2,
    accepted,
    lifecycle,
    capture,
    pause_module,
    restore,
    lifecycle,
    resume_module};
#define api extended.base
#else
static const isep_module api = {{TEST_SIZE, TEST_MAJOR, TEST_MINOR, NEED},
                                TEST_REQUIRED,
                                lifecycle,
                                enumerate_ids,
                                create_widget,
                                TEST_DRAW,
                                destroy_widget,
                                lifecycle};
#endif
isep_status ISEP_CALL isep_query_v1(const isep_host *host,
                                    const isep_module **out) {
  if (!host || !out || host->header.size < sizeof(*host) ||
      host->header.major != 1 || (host->header.capabilities & NEED) != NEED ||
      !host->slider)
    return ISEP_INCOMPATIBLE;
  *out = &api;
  return ISEP_OK;
}
