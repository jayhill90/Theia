# Spout (vendored)

Source of the Spout SDK's `SpoutGL` library, used on Windows for Output's SHARE button.

- Upstream: https://github.com/leadedge/Spout2 (`SPOUTSDK/SpoutGL`)
- Version: tag 2.007.018
- License: BSD 2-Clause, see `LICENSE` in this folder
- Files not needed for sending (SpoutReceiver) are left out.

Two changes from upstream:

- So the files build on a case-sensitive file system, `#include <GL/GL.h>` and
  `#include <gl/GL.h>` are written `#include <GL/gl.h>`.
- `SpoutUtils.cpp` no longer forces `__declspec(dllexport)` on its functions. In a MinGW
  build, one exported symbol turns off automatic export of the rest, which hid the
  plugin's `init()` from Rack and stopped the plugin loading.
