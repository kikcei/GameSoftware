#pragma once

#include "Dependencies/glew.h"

namespace ShaderLoader
{
    // Paths resolve against <executable directory>/Shaders, never the working directory.
    // Returns 0 with a diagnostic on failure; the caller owns the linked program.
    GLuint LoadProgram(const wchar_t* vertexFile, const wchar_t* fragmentFile);
} // namespace ShaderLoader
