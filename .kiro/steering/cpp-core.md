---
inclusion: fileMatch
fileMatchPattern: "core/**"
---

# C++ Core Conventions

- C++17. Compile clean with `-Wall -Wextra -Wpedantic` (and `/W4` on MSVC).
- No exceptions or RTTI across the C ABI. Inside core, prefer error codes; build with `-fno-exceptions` friendly code.
- No global mutable state: everything hangs off an opaque `grwave_ctx*`.
- Namespace `grwave::`; files `snake_case.cpp/.h`; types `PascalCase`; functions `snake_case`.
- Small focused modules (one analyzer / one layout per file). No monolithic renderer.
- Layouts are data + a `build(DrawList&, const Frame&, Rect viewport)` function; they never read audio directly.
- Every DSP change gets a native test with a synthetic signal (sine at known freq → expected band; silence → decays to floor in expected time).
- Keep params in one header so the web UI can expose them later for tuning.
