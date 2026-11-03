#include "stdafx.h"
#include "ShaderLoader.h"
#include <Windows.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

namespace
{
    std::wstring ShaderPath(const wchar_t* filename)
    {
        wchar_t executable[32768] = {};
        DWORD length = GetModuleFileNameW(nullptr, executable, 32768);

        if (!length || length >= 32768)
        {
            std::cerr << "Cannot resolve executable directory for shaders.\n";
            return {};
        }

        std::wstring path(executable, length);
        return path.substr(0, path.find_last_of(L"\\/")) + L"\\Shaders\\" + filename;
    }

    GLuint Compile(GLenum type, const wchar_t* filename)
    {
        std::wstring path = ShaderPath(filename);

        if (path.empty())
        {
            return 0;
        }

        std::ifstream file(path.c_str(), std::ios::binary);

        if (!file)
        {
            std::wcerr << L"Cannot open shader: " << path << L"\n";
            return 0;
        }

        std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

        // Visual Studio may save UTF-8 with a BOM; GLSL expects #version as the first directive.
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
        {
            text.erase(0, 3);
        }

        if (file.bad() || text.empty() ||
            text.size() > static_cast<std::size_t>((std::numeric_limits<GLint>::max)()))
        {
            std::wcerr << L"Shader source is empty or unreadable: " << path << L"\n";
            return 0;
        }

        GLuint shader = glCreateShader(type);

        if (!shader)
        {
            std::wcerr << L"Cannot create shader: " << path << L"\n";
            return 0;
        }

        const char* source = text.c_str();
        GLint length = static_cast<GLint>(text.size());
        glShaderSource(shader, 1, &source, &length);
        glCompileShader(shader);
        GLint success = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

        if (!success)
        {
            GLint logLength = 0;
            glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
            std::vector<char> log(logLength > 0 ? logLength : 1, '\0');
            glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
            std::wcerr << L"Shader compile failed: " << path << L"\n";
            std::cerr << log.data() << '\n';
            glDeleteShader(shader);
            return 0;
        }

        return shader;
    }
} // namespace

GLuint ShaderLoader::LoadProgram(const wchar_t* vertexFile, const wchar_t* fragmentFile)
{
    GLuint vertex = Compile(GL_VERTEX_SHADER, vertexFile);
    GLuint fragment = Compile(GL_FRAGMENT_SHADER, fragmentFile);
    GLuint program = 0;

    if (vertex && fragment)
    {
        program = glCreateProgram();

        if (program)
        {
            glAttachShader(program, vertex);
            glAttachShader(program, fragment);
            glLinkProgram(program);
            GLint success = GL_FALSE;
            glGetProgramiv(program, GL_LINK_STATUS, &success);

            if (!success)
            {
                GLint length = 0;
                glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
                std::vector<char> log(length > 0 ? length : 1, '\0');
                glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
                std::wcerr << L"Shader link failed: " << vertexFile << L" + " << fragmentFile
                           << L"\n";
                std::cerr << log.data() << '\n';
                glDeleteProgram(program);
                program = 0;
            }
            else
            {
                glDetachShader(program, vertex);
                glDetachShader(program, fragment);
            }
        }
    }

    if (vertex)
    {
        glDeleteShader(vertex);
    }

    if (fragment)
    {
        glDeleteShader(fragment);
    }

    return program;
}
