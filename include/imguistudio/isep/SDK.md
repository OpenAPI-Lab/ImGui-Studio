# ISEP SDK ABI 1.2

[Español](SDK.es.md) · [External generator protocol v1](GENERATOR.md)

Include `<imguistudio/isep/sdk.h>` in C11 or C++20. The CMake interface target is `isep_sdk`. The host defines ISEP_HOST_BUILD. Export exactly `isep_query_v1` with C linkage and the target C calling convention. See the [independent C example](../../../tests/isep_reverse.c) and [package recipe test](../../../tests/verify_isep_native.py).

## Frozen base layout

Natural alignment, little endian, 64-bit pointers and handles, IEEE binary32 values. The following byte offsets apply to x86_64-w64-mingw32 (UCRT), x86_64-pc-windows-msvc and x86_64-linux-gnu. ARM64 uses the same intended 64-bit layout pending hardware verification. No 32-bit host is enabled by this profile.

| Type | Size | Member offsets |
|---|---:|---|
| isep_header | 16 | size 0, major 4, minor 6, capabilities 8 |
| isep_text | 16 | data 0, length 8 |
| isep_host | 32 | header 0, log 16, slider 24 |
| isep_module | 72 | header 0, required_host 16, initialize 24, enumerate 32, create 40, invoke 48, destroy 56, shutdown 64 |
| isep_frame | 48 | size 0, operation 4, generation 8, instance 16, frame 24, minimum 32, maximum 36, value 40, reserved 44 |

Mask bits are 0 Designer, 1 Preview, 2 slider, 3 log. The first three are required for this widget profile. Require major 1 and enough bytes for each accessed slot. Minor 0 is the base. Compatible higher minors may append fields. Reject missing functions and unsupported required bits. Zero reserved fields. No asynchronous operations are advertised. Return i32 0 for success, 1 pending (unsupported), 2 incompatible, 3 invalid, 4 cancelled, 5 busy, 6 internal error. Never let exceptions cross calls. C++ adapters can use isep::guard.

## Call lifetime

The module returns a pointer to an immutable table valid through shutdown. Other pointers are borrowed for one call. Strings are UTF-8 byte spans. Use the supplied receiver once during enumeration for the contribution ID. No cross-allocator frees. Zero handles are invalid. Do not keep callbacks, frames, document addresses, or host tables. Use the host table passed to invoke. Log messages are copied synchronously, up to 1024 bytes. Do not send secrets. No independent threads, hooks, system dependencies, constructors or GPU objects.

After initialize and enumerate the host creates instances lazily for each node and drawing mode. Designer ignores edits. Preview owns a temporary value. During invoke, call slider once on the invoking thread with the current frame token. The reverse slider passes maximum first, minimum second. Commit the returned value through frame.value. Reentrant, late and foreign-thread calls are invalid. Destroy instances before shutdown. Failure to release can keep the module resident until exit.

## Optional generation reload

The 72-byte ABI 1.0 module remains the prefix. For the synchronous generation adapter, return the address of `isep_reload_module.base` and set its header size to 136, major to 1 and minor to 1. Advertise and require `ISEP_RELOAD` (16) in addition to the base widget capabilities. Check the host capability before use. Keep the package's base ABI declaration and declare `activation.mode` as `sdk-module`, `activation.reload` as `generation` and `activation.stateSchema` as the nonzero uint32 emitted by capture. This optional ABI tail does not change the ISEP container version.

| Offset | Field |
| --- | --- |
| 72, 76, 80 | schema, accepted_count (1–32), accepted (immutable array of uint32 schemas for restore) |
| 88, 96, 104 | prepareReload, captureState, suspend |
| 112, 120, 128 | restoreState, validate, resume |

1. The host closes ordinary calls and drains outstanding work. Prepare and capture must leave the active generation usable on failure. Call the writer synchronously with its supplied token. Send only portable state bytes, never addresses, handles or executable callbacks. The host copies up to 4 MiB per instance and 32 MiB in total. Suspend must either succeed or leave the module operational.
2. The new generation must coexist independently, initialize, enumerate, create fresh instances and restore from borrowed bytes of an accepted schema. Validate must check invariants without side effects. The host exercises a separate Preview instance and discards its value.
3. Keep the old generation suspended until confirmation. Destruction and shutdown must still work while suspended. On failure the host retires the candidate and calls resume and validate on the original generation. Only ISEP_OK advances a synchronous transition. Keep callbacks short and return a failure if work cannot complete synchronously.

The first adapter supports one unpinned active widget and no module-owned GPU objects or threads. Projects and history that refer to an exact older digest retain it. Unavailable capabilities, changed dependencies or insufficient memory defer the update. A crash may require explicit recovery from Marketplace. See the TEST_RELOAD example in the C fixture.

## Local build

Use a trusted Studio profiles document with activeProfile, schemaVersion 1 and an absolute GCC or Clang compiler for the source language under settings.compiler. Select Release. Run `extension_compiler build build.json profiles.json --authorize-build` on a reviewed local source tree. The recipe supplies profile, source, output, include (absolute SDK include directory), os, arch, sdk equal to isep-1.0 and runtime equal to freestanding. Source and new output are sibling filenames. Use the returned metadata as provenance. For several variants use provenance.variants keyed by variant ID. Prebuilt inputs must identify compiler, SDK SHA-256 and binary SHA-256. Signing and installation are distinct actions.

Use a signed studio-module host variant with ABI major 1, minimumMinor 0 and a module file set. The initial adapter uses sdk-module, deferred, renderer sdk / isep.reverse_slider and numeric value with finite ordered bounds. Declare native.execute at project scope and host.widget.draw and host.widget.input at instance scope. The C++ recipe is isep.reverse_slider with no target libraries. It emits a descending Dear ImGui slider and does not copy the host module. A signature authenticates the bytes. Running native code grants the privileges of the current process.

## Synchronous actions in ABI 1.2

Use the public SDK header and export the same `isep_query_v1` entry point. Return the address of `isep_action_module.prefix.base`, with major 1, minor 2, size 144 on the initial 64-bit profile, and `ISEP_ACTION` (32). Negotiate the host bit before returning the table. The widget host still offers its prior interface. The bases of ABI 1.0 and 1.1 are unchanged. The action table keeps the 136-byte reload prefix and puts `invokeAction` at offset 136. Leave the unused reload fields and widget invoke slot zero. The action host offers logging and action capability. Its slider slot is null.

| Type | Size | Member offsets on the initial 64-bit profile |
|---|---:|---|
| isep_action_call | 40 | size 0, reserved 4, generation 8, instance 16, invocation 24, result 32 |

Declare a signed freestanding `studio-module/host` variant and an `extension` contribution with ABI major 1, minimumMinor 2, required feature `studio.action.v1`, required permission `native.execute@profile`, activation mode `sdk-module` and reload policy `deferred`. Use descriptor version 1, `adapterId: studio.sdk_action`, an empty `resources` object and `options: {"scope":"profile"}`. Omit export and persistent state. The contribution ID must agree with enumeration. Signing and permission to execute are separate.

An explicit action initializes the module, enumerates its ID, creates one instance, calls `invokeAction`, and then destroys the instance and shuts down. Check the call size and zero reserved field. Deliver one UTF-8 result of up to 4096 bytes without NUL using the current invocation token. The callback and its data are borrowed on the calling thread only. Logging is separate from the result. The action is synchronous and provides no document access, events, background services or graphics interfaces. A known revocation blocks new calls. Updates can take effect between invocations. Outstanding references defer changes, and a failed shutdown can keep a module resident until Studio exits. See the [independent C action](../../../tests/isep_action.c).

These are the bounds and capabilities of the initial action profile. Future extensions must preserve the existing prefixes and callback lifetimes, append compatible slots and negotiate versions and capabilities before use. Native modules and external processes execute with the user's privileges. Interface restrictions do not constitute a general security sandbox.
