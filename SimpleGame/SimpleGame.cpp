/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Prototype.h"
#include "RenderDiagnostics.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace
{
    Renderer* renderer = nullptr;
    Prototype world;
    bool keys[256] = {};
    using Clock = std::chrono::steady_clock;
    auto lastTick = Clock::now();

    unsigned char Lower(unsigned char key)
    {
        return key >= 'A' && key <= 'Z' ? key - 'A' + 'a' : key;
    }

    void Cleanup()
    {
        if (renderer)
        {
            world.Save();
        }

        delete renderer;
        renderer = nullptr;
    }

    // Count every frame; rate-limit console I/O to avoid profiling the logger itself.
    void LogFrame(const Renderer::FrameStats& stats, double drawMilliseconds,
                  double swapMilliseconds)
    {
        const double renderMilliseconds = drawMilliseconds + swapMilliseconds;
        static auto windowStart =
            Clock::now() - std::chrono::duration_cast<Clock::duration>(
                               std::chrono::duration<double, std::milli>(renderMilliseconds));
        static unsigned frames = 0;
        static unsigned minimum = (std::numeric_limits<unsigned>::max)();
        static unsigned maximum = 0;
        static unsigned long long drawSum = 0;
        static double renderSum = 0;
        static unsigned long long frameNumber = 0;
        static auto lastFrame = windowStart;
        const auto frameEnd = Clock::now();
        const double frameInterval =
            std::chrono::duration<double, std::milli>(frameEnd - lastFrame).count();
        lastFrame = frameEnd;
        ++frameNumber;
        std::ostringstream csv;
        csv << std::fixed << std::setprecision(3) << frameNumber << ','
            << RenderDiagnostics::Get().Milliseconds() << ',' << frameInterval << ','
            << drawMilliseconds << ',' << swapMilliseconds << ',' << stats.syncMs << ','
            << stats.prepareMs << ',' << stats.worldMs << ',' << stats.postMs << ',' << stats.uiMs
            << ',' << stats.width << ',' << stats.height << ',' << stats.actors << ','
            << stats.DrawCalls() << ',' << stats.worldDrawCalls << ',' << stats.uiDrawCalls << ','
            << stats.postDrawCalls << ',' << stats.legacyEstimatedCalls << ',' << stats.flushes
            << ',' << stats.textBarriers << ',' << stats.instances << ',' << stats.triangles << ','
            << stats.quads << ',' << stats.ellipses << ',' << stats.uploadBytes << ','
            << stats.bufferGrowths << ',' << stats.maxBatch << ',' << stats.bitmapCharacters << ','
            << stats.hdr << ',' << stats.bloom << ',' << stats.edgeBlur << ','
            << stats.models.drawCalls << ',' << stats.models.instances << ','
            << stats.models.triangles << ',' << stats.models.meshUploads << ','
            << stats.models.poseEvaluations << ',' << stats.models.poseCacheHits << ','
            << stats.models.uploadBytes << '\n';
        RenderDiagnostics::Get().Frame(csv.str());
        ++frames;
        drawSum += stats.DrawCalls();
        minimum = (std::min)(minimum, stats.DrawCalls());
        maximum = (std::max)(maximum, stats.DrawCalls());
        renderSum += renderMilliseconds;

        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - windowStart).count();
        if (elapsed < 1.0)
        {
            return;
        }

        std::ostringstream line;
        line << std::fixed << std::setprecision(1) << "[Render] frame=" << frameNumber
             << " drawCalls=" << stats.DrawCalls() << " (world=" << stats.worldDrawCalls
             << " ui=" << stats.uiDrawCalls << " post=" << stats.postDrawCalls << ")"
             << " | calls/frame avg=" << static_cast<double>(drawSum) / frames << " min=" << minimum
             << " max=" << maximum << " | fps=" << frames / elapsed
             << " render+swap_ms(avg)=" << renderSum / frames << " | flushes=" << stats.flushes
             << " instances=" << stats.instances << " bitmapChars=" << stats.bitmapCharacters
             << " legacy_est=" << stats.legacyEstimatedCalls
             << " upload_bytes=" << stats.uploadBytes << " text_barriers=" << stats.textBarriers
             << " stages_ms(sync/prepare/world/post/ui)=" << stats.syncMs << '/' << stats.prepareMs
             << '/' << stats.worldMs << '/' << stats.postMs << '/' << stats.uiMs << '\n';
        RenderDiagnostics::Get().Event(line.str());

        const auto position = world.GetWorldPosition();
        std::ostringstream summary;
        summary << std::fixed << std::setprecision(1) << "[렌더링] FPS=" << frames / elapsed
                << " | 그리기 호출=" << stats.DrawCalls() << " | 위치=(" << position.first << ", "
                << position.second << ")\n";
        std::cout << summary.str();

        windowStart = now;
        frames = 0;
        drawSum = 0;
        renderSum = 0;
        minimum = (std::numeric_limits<unsigned>::max)();
        maximum = 0;
    }

    void Display()
    {
        if (renderer)
        {
            const auto start = Clock::now();
            world.Draw(*renderer);
            const auto drawn = Clock::now();
            glutSwapBuffers();
            const auto swapped = Clock::now();
            LogFrame(renderer->Stats(),
                     std::chrono::duration<double, std::milli>(drawn - start).count(),
                     std::chrono::duration<double, std::milli>(swapped - drawn).count());
        }
    }

    void Resize(int w, int h)
    {
        if (renderer)
        {
            renderer->Resize(w, h);
        }

        world.Resize(w, h);
    }

    void KeyDown(unsigned char key, int, int)
    {
        key = Lower(key);

        if (!keys[key])
        {
            if (key == 27)
            {
                glutLeaveMainLoop();

                return;
            }

            if (key == 'g')
            {
                world.ToggleGrid();
            }

            if (key == 'q')
            {
                world.ToggleRange();
            }

            if (key == 'm')
            {
                world.ToggleVillageMap();
            }

            if (key == 'r')
            {
                world.Home();
            }

            if (key == 'e')
            {
                world.Interact();
            }

            if (key == 'j')
            {
                world.Journal();
            }

            if (key == '[')
            {
                world.Browse(-1);
            }

            if (key == ']')
            {
                world.Browse(1);
            }

            if (key >= '1' && key <= '3')
            {
                world.Mood(key - '1');
            }

            if (key == '+' || key == '=')
            {
                world.Zoom(.1f);
            }

            if (key == '-' || key == '_')
            {
                world.Zoom(-.1f);
            }
        }

        keys[key] = true;
    }

    void KeyUp(unsigned char key, int, int)
    {
        keys[Lower(key)] = false;
    }

    void SpecialKey(int key, int, int)
    {
        if (!renderer)
        {
            return;
        }

        auto& fx = renderer->Effects().settings;

        switch (key)
        {
        case GLUT_KEY_F1:
            fx.enabled = !fx.enabled;
            break;
        case GLUT_KEY_F2:
            fx.bloom = !fx.bloom;
            break;
        case GLUT_KEY_F3:
            fx.vignette = !fx.vignette;
            break;
        case GLUT_KEY_F4:
            fx.edgeBlur = !fx.edgeBlur;
            break;
        case GLUT_KEY_F5:
            fx.exposure = (std::max)(.25f, fx.exposure - .1f);
            break;
        case GLUT_KEY_F6:
            fx.exposure = (std::min)(3.f, fx.exposure + .1f);
            break;
        case GLUT_KEY_F7:
            fx = PostProcessing::Settings();
            break;
        case GLUT_KEY_F8:
            renderer->ModelSystem().enabled = !renderer->ModelSystem().enabled;
            break;
        }

        glutPostRedisplay();
    }

    void Tick(int)
    {
        if (!renderer)
        {
            return;
        }

        auto now = Clock::now();
        float dt = std::chrono::duration<float>(now - lastTick).count();
        lastTick = now;
        dt = (std::min)(dt, .05f);
        // Windows focus loss must not leave movement keys stuck.
        bool focused = GetForegroundWindow() == GetActiveWindow();

        if (!focused)
        {
            for (bool& key : keys)
            {
                key = false;
            }
        }

        bool fast = focused && (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        world.Update(focused ? dt : 0.f, (keys['d'] ? 1.f : 0.f) - (keys['a'] ? 1.f : 0.f),
                     (keys['s'] ? 1.f : 0.f) - (keys['w'] ? 1.f : 0.f), fast, keys['x'], dt);
        glutPostRedisplay();
        glutTimerFunc(16, Tick, 0);
    }
} // namespace

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    glutInitWindowSize(1280, 800);
    glutCreateWindow("SimpleGame");
    // FreeGLUT's narrow title API uses the Windows ANSI code page; set Unicode explicitly.
    if (const HWND window = WindowFromDC(wglGetCurrentDC()))
    {
        SetWindowTextW(window, L"기록되지 않은 세계 - 레벨 1: 잿빛 숲");
    }
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental = GL_TRUE;
    GLenum result = glewInit();

    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 호환 컨텍스트와 GLEW 초기화가 필요합니다.\n";

        return 1;
    }

    renderer = new Renderer(1280, 800);

    if (!renderer->IsInitialized())
    {
        Cleanup();

        return 1;
    }

    world.OpenSave(&renderer->ModelSystem().Assets());
    glutDisplayFunc(Display);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutSpecialFunc(SpecialKey);
    glutCloseFunc(Cleanup); // Release GPU objects while the context still exists.
    glutIgnoreKeyRepeat(1);
    lastTick = Clock::now();
    glutTimerFunc(0, Tick, 0);
    std::cout << "WASD 이동 | 자동 조준·공격·습득 | Q 사거리 | E 교감·채집 | R 캠프 | J 기억 | "
                 "F8 모델 전환 | Esc 저장·종료\n";
    glutMainLoop();
    world.Save();

    return 0;
}
