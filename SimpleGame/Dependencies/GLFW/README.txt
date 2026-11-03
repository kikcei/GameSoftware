GLFW 3.5.1 - vendored source, Windows static library

Source: https://github.com/glfw/glfw/archive/refs/tags/3.5.1.zip
Archive SHA256: e9a80355e8a0c59b15ae8576c2c3aeae792c2b1082ec426dc93bde70d5017fda
License: 3.5.1/LICENSE.md (zlib/libpng)
Official docs: https://www.glfw.org/docs/latest/compile.html

Unmodified upstream directories: include/, src/.
Unmodified upstream root files: LICENSE.md, README.md.
Examples, tests, documentation generators and non-Windows build infrastructure are omitted.
No upstream source is modified or formatted. .gitattributes preserves upstream bytes.

GLFW.vcxproj is this game's integration file, not an upstream project.
It builds common, null and Win32/WGL sources listed by upstream src/CMakeLists.txt.
_GLFW_WIN32 selects Win32. Do not define GLFW_INCLUDE_NONE or GLFW_DLL in the library;
GLFW_INCLUDE_NONE is used by the application only.

Debug/Release x Win32/x64; v143 + Windows SDK; static CRT (/MTd or /MT).
Application project references select and build the matching architecture automatically.
No precompiled binary, glfw3.dll, CMake or online download is required at build time.
Outputs: Dependencies/.build/lib/<Platform>/<Configuration>/glfw3.lib.
Commit this directory, GLEW and the two shared .props files together.
