#ifndef IMGUISTUDIO_ISEP_SDK_H
#define IMGUISTUDIO_ISEP_SDK_H
#include <stddef.h>
#include <stdint.h>
#ifdef _WIN32
#define ISEP_CALL __cdecl
#define ISEP_PUBLIC __declspec(dllexport)
#else
#define ISEP_CALL
#define ISEP_PUBLIC __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef int32_t isep_status;
typedef uint64_t isep_handle;
enum {
  ISEP_OK,
  ISEP_PENDING,
  ISEP_INCOMPATIBLE,
  ISEP_INVALID,
  ISEP_CANCELLED,
  ISEP_BUSY,
  ISEP_FAILURE
};
enum { ISEP_DESIGN = 1, ISEP_PREVIEW = 2, ISEP_SLIDER = 4, ISEP_LOG = 8 };
typedef struct isep_text {
  const char *data;
  uint32_t length;
} isep_text;
typedef struct isep_header {
  uint32_t size;
  uint16_t major, minor;
  uint64_t capabilities;
} isep_header;
typedef isep_status(ISEP_CALL *isep_write)(isep_handle, isep_text);
typedef struct isep_host {
  isep_header header;
  isep_write log;
  /* Valid only during invoke. A descending range reverses the scale. */
  isep_status(ISEP_CALL *slider)(isep_handle frame, float minimum,
                                 float maximum, float *value);
} isep_host;
typedef struct isep_frame {
  uint32_t size, operation;
  isep_handle generation, instance, frame;
  float minimum, maximum, value;
  uint32_t reserved;
} isep_frame;
typedef struct isep_module {
  isep_header header;
  uint64_t required_host;
  isep_status(ISEP_CALL *initialize)(isep_handle generation);
  isep_status(ISEP_CALL *enumerate)(isep_handle receiver, isep_write write);
  isep_status(ISEP_CALL *create)(isep_handle generation, isep_handle instance,
                                 isep_text contribution);
  isep_status(ISEP_CALL *invoke)(const isep_host *host, isep_frame *call);
  isep_status(ISEP_CALL *destroy)(isep_handle generation, isep_handle instance);
  isep_status(ISEP_CALL *shutdown)(isep_handle generation);
} isep_module;
/* Optional minor 1 tail. The 1.0 table remains the complete prefix. */
#define ISEP_RELOAD 16u
typedef isep_status(ISEP_CALL *isep_write_state)(isep_handle, const uint8_t *,
                                                 uint32_t);
typedef struct isep_reload_module {
  isep_module base;
  uint32_t schema, accepted_count;
  const uint32_t *accepted;
  isep_status(ISEP_CALL *prepareReload)(isep_handle);
  isep_status(ISEP_CALL *captureState)(isep_handle, isep_handle, isep_handle,
                                       isep_write_state);
  isep_status(ISEP_CALL *suspend)(isep_handle);
  isep_status(ISEP_CALL *restoreState)(isep_handle, isep_handle, uint32_t,
                                       const uint8_t *, uint32_t);
  isep_status(ISEP_CALL *validate)(isep_handle);
  isep_status(ISEP_CALL *resume)(isep_handle);
} isep_reload_module;
/* Optional ABI 1.2 tail, preserving the widget and reload prefixes. */
#define ISEP_ACTION 32u
typedef struct isep_action_call {
  uint32_t size, reserved;
  isep_handle generation, instance, invocation;
  isep_write result;
} isep_action_call;
typedef struct isep_action_module {
  isep_reload_module prefix;
  isep_status(ISEP_CALL *invokeAction)(const isep_host *, const isep_action_call *);
} isep_action_module;
typedef isep_status(ISEP_CALL *isep_query_fn)(const isep_host *,
                                              const isep_module **);
#ifndef ISEP_HOST_BUILD
ISEP_PUBLIC isep_status ISEP_CALL isep_query_v1(const isep_host *,
                                                const isep_module **);
#endif
#ifdef __cplusplus
}
// C++ adapters must catch exceptions on the module side, before returning to C.
namespace isep {
template <class Operation>
inline isep_status guard(Operation operation) noexcept {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
  try {
    return operation();
  } catch (...) {
    return ISEP_FAILURE;
  }
#else
  return operation();
#endif
}
} // namespace isep
#define ISEP_ASSERT static_assert
#else
#define ISEP_ASSERT _Static_assert
#endif
ISEP_ASSERT(sizeof(isep_header) == 16 &&
                offsetof(isep_header, capabilities) == 8,
            "ISEP header");
ISEP_ASSERT(sizeof(isep_frame) == 48 && offsetof(isep_frame, value) == 40,
            "ISEP frame");
#if UINTPTR_MAX == UINT64_MAX
ISEP_ASSERT(sizeof(isep_action_call) == 40 && offsetof(isep_action_call, result) == 32,
            "ISEP action call");
ISEP_ASSERT(sizeof(isep_action_module) == 144 &&
                offsetof(isep_action_module, invokeAction) == 136,
            "ISEP action module prefix");
ISEP_ASSERT(sizeof(isep_reload_module) == 136 &&
                offsetof(isep_reload_module, prepareReload) == 88,
            "ISEP optional reload prefix");
ISEP_ASSERT(sizeof(isep_text) == 16 && sizeof(isep_host) == 32 &&
                offsetof(isep_host, slider) == 24,
            "ISEP host");
ISEP_ASSERT(sizeof(isep_module) == 72 &&
                offsetof(isep_module, initialize) == 24 &&
                offsetof(isep_module, shutdown) == 64,
            "ISEP module");
#endif
#undef ISEP_ASSERT
#endif
