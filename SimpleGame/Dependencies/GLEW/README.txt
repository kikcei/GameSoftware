GLEW 2.1.0 - vendored generated source, Windows static library

Source: https://github.com/nigels-com/glew/releases/download/glew-2.1.0/glew-2.1.0.zip
Archive SHA256: 2700383d4de2455f06114fbaf872684f15529d4bdc5cdea69b5fb0e9aa7763f1
License: 2.1.0/LICENSE.txt (upstream BSD/MIT notices)
Official static linking docs: https://glew.sourceforge.net/install.html

Included unchanged: include/, src/glew.c, LICENSE.txt, README.md.
The release's glew.c is already generated; no registry, generator or package manager is needed.
glew.h matches the game's previous 2.1.0 header after newline normalization.
This migration changes linkage/location, not the OpenGL loader version.
.gitattributes preserves upstream bytes.

GLEW.vcxproj is the game's integration file.
GLEW_STATIC is defined in library and application; GLEW_NO_GLU avoids unused GLU.
Debug/Release x Win32/x64; v143 + Windows SDK; static CRT (/MTd or /MT).
Outputs: Dependencies/.build/lib/<Platform>/<Configuration>/glew-static.lib.
glew32.dll, old import libraries and system-wide copies are not used.
