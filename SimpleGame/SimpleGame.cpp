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
#include <GL/glew.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "Renderer.h"
#include "Prototype.h"
#include "TitleScreen.h"
#include "RenderDiagnostics.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <cmath>
#include <ratio>

namespace
{
    Renderer* renderer = nullptr;
    Prototype world;
    TitleScreen title;
    bool worldStarted = false;
    bool exitPrepared = false;
    TitleScreen::Command pendingTitleCommand = TitleScreen::Command::None;
    bool keys[GLFW_KEY_LAST + 1] = {};
    using Clock = std::chrono::steady_clock;
    auto lastTick = Clock::now();
    bool focused = true, iconified = false, resizePending = true, resetSchedule = true;
    int framebufferWidth = 1280, framebufferHeight = 800;
    double pointerWheel = 0;

    struct LoopOptions
    {
        // A 60 Hz software deadline is independent of the monitor's refresh rate.
        // --vsync=1 remains available as a mutually exclusive pacing mode.
        int swapInterval = 0;
        double targetFps = 60;
    };

    struct LoopMetrics
    {
        double eventMs = 0, updateMs = 0, waitMs = 0, targetFps = 0;
        bool focused = true, resumed = false;
        int swapInterval = 0;
    };

    class FrameDeadlineWaiter
    {
    public:

        FrameDeadlineWaiter()
        {
            timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                           TIMER_MODIFY_STATE | SYNCHRONIZE);
            highResolution = timer != nullptr;
            if (!timer)
            {
                timer =
                    CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_MODIFY_STATE | SYNCHRONIZE);
            }
        }

        ~FrameDeadlineWaiter()
        {
            if (timer)
            {
                CloseHandle(timer);
            }
        }

        FrameDeadlineWaiter(const FrameDeadlineWaiter&) = delete;
        FrameDeadlineWaiter& operator=(const FrameDeadlineWaiter&) = delete;

        const char* Mode() const
        {
            return !timer ? "glfw_event_wait"
                          : (highResolution ? "high_resolution_timer" : "waitable_timer");
        }

        void WaitUntil(Clock::time_point deadline)
        {
            const auto remaining = deadline - Clock::now();
            if (remaining <= Clock::duration::zero())
            {
                return;
            }
            if (timer)
            {
                LARGE_INTEGER due;
                due.QuadPart = -(std::max)(
                    LONGLONG(1),
                    std::chrono::duration_cast<
                        std::chrono::duration<LONGLONG, std::ratio<1, 10000000>>>(remaining)
                        .count());
                if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE) &&
                    MsgWaitForMultipleObjectsEx(1, &timer, INFINITE, QS_ALLINPUT,
                                                MWMO_INPUTAVAILABLE) != WAIT_FAILED)
                {
                    // Input wakes the loop early; glfwPollEvents handles it before waiting again.
                    return;
                }
            }
            glfwWaitEventsTimeout(std::chrono::duration<double>(remaining).count());
        }

    private:

        HANDLE timer = nullptr;
        bool highResolution = false;
    };

    double Milliseconds(Clock::time_point start, Clock::time_point end)
    {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    void ClearKeys()
    {
        pointerWheel = 0;
        title.InvalidatePointer();
        world.InvalidateRpgPointer();
        for (bool& key : keys)
        {
            key = false;
        }
    }

    LoopOptions ReadOptions(int argc, char** argv)
    {
        LoopOptions options;
        for (int i = 1; i < argc; ++i)
        {
            if (std::strcmp(argv[i], "--vsync=0") == 0)
            {
                options.swapInterval = 0;
            }
            else if (std::strcmp(argv[i], "--vsync=1") == 0)
            {
                options.swapInterval = 1;
            }
            else if (std::strncmp(argv[i], "--fps=", 6) == 0)
            {
                const char* value = argv[i] + 6;
                char* end = nullptr;
                const double fps = std::strtod(value, &end);
                if (!*value || !end || *end || !std::isfinite(fps) || fps < 0 || fps > 1000 ||
                    (fps > 0 && fps < 1))
                {
                    throw std::invalid_argument("--fps 값은 0(무제한) 또는 1~1000이어야 합니다.");
                }
                options.targetFps = fps;
            }
            else
            {
                throw std::invalid_argument("지원 인자: --vsync=0|1 --fps=0|1..1000");
            }
        }
        return options;
    }

    void Cleanup()
    {
        if (renderer && worldStarted)
        {
            try
            {
                const bool captured = exitPrepared || world.SaveCheckpoint();
                const bool flushed = world.FlushSave();
                if (!captured || !flushed)
                {
                    std::cerr << "[Save] Final snapshot write failed. Check save status and free "
                                 "disk space.\n";
                }
            }
            catch (const std::exception& error)
            {
                std::cerr << "[Save] Final snapshot error: " << error.what() << '\n';
            }
        }

        delete renderer;
        renderer = nullptr;
    }

    // Count every frame; rate-limit console I/O to avoid profiling the logger itself.
    void LogFrame(const Renderer::FrameStats& stats, double drawMilliseconds,
                  double swapMilliseconds, const LoopMetrics& loop)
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
        if (loop.resumed)
        {
            windowStart = frameEnd;
            frames = 0;
            drawSum = 0;
            renderSum = 0;
            minimum = (std::numeric_limits<unsigned>::max)();
            maximum = 0;
        }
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
            << stats.models.uploadBytes << ',' << loop.eventMs << ',' << loop.updateMs << ','
            << loop.waitMs << ',' << loop.targetFps << ',' << loop.swapInterval << ','
            << loop.focused << ',' << loop.resumed << ',' << stats.models.persistentPoseHits << ','
            << stats.models.paletteBuilds << ',' << stats.models.poseCacheBytes << ','
            << loop.eventMs + loop.updateMs + drawMilliseconds << ',' << stats.gameplayMs << ','
            << stats.societyMs << ',' << stats.monitorMs << ',' << stats.sceneCreates << ','
            << stats.sceneRemoves << ',' << stats.visibleActors << ',' << stats.modelSubmitMs << ','
            << stats.primitiveSubmitMs << ',' << stats.fontRasterMs << ',' << stats.fontUploadMs
            << ',' << stats.fontUploadCalls << '\n';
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

    void Display(GLFWwindow* window, const LoopMetrics& loop)
    {
        if (renderer)
        {
            const auto start = Clock::now();
            if (title.Active())
            {
                title.Draw(*renderer, framebufferWidth, framebufferHeight);
            }
            else
            {
                world.Draw(*renderer);
            }
            const auto drawn = Clock::now();
            glfwSwapBuffers(window);
            const auto swapped = Clock::now();
            LogFrame(renderer->Stats(),
                     std::chrono::duration<double, std::milli>(drawn - start).count(),
                     std::chrono::duration<double, std::milli>(swapped - drawn).count(), loop);
        }
    }

    void Resize(int w, int h)
    {
        title.InvalidatePointer();
        if (renderer)
        {
            renderer->Resize(w, h);
        }

        world.Resize(w, h);
    }

    void ApplyTitleCommand(TitleScreen::Command command)
    {
        if (command != TitleScreen::Command::None &&
            pendingTitleCommand == TitleScreen::Command::None)
        {
            pendingTitleCommand = command;
            title.InvalidatePointer();
        }
    }

    void PauseGame()
    {
        title.OpenPause();
        ClearKeys();
        lastTick = Clock::now();
        resetSchedule = true;
        RenderDiagnostics::Get().Event("application_phase=pause");
    }

    void ProcessTitleCommand(GLFWwindow* window)
    {
        using Command = TitleScreen::Command;
        const auto command = pendingTitleCommand;
        pendingTitleCommand = Command::None;
        if (command == Command::None)
        {
            return;
        }
        if (command == Command::Start || command == Command::Resume)
        {
            const bool firstStart = !worldStarted;
            if (firstStart)
            {
                if (command != Command::Start)
                {
                    return;
                }
                world.OpenSave(&renderer->ModelSystem().Assets());
                renderer->ModelSystem().Warmup(world.ModelAppearances());
                worldStarted = true;
            }
            title.Dismiss();
            RenderDiagnostics::Get().Event(firstStart ? "title_start_game" : "title_resume_game");
        }
        else if (!worldStarted)
        {
            if (command == Command::Exit)
            {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }
        else
        {
            bool saved = false;
            try
            {
                saved = world.SaveCheckpoint();
            }
            catch (const std::exception& error)
            {
                RenderDiagnostics::Get().Event(std::string("save_checkpoint_error reason=") +
                                               error.what());
            }
            if (!saved)
            {
                title.ShowSaveError();
                RenderDiagnostics::Get().Event("save_checkpoint_failed");
            }
            else if (command == Command::Home)
            {
                title.OpenHome();
                RenderDiagnostics::Get().Event("application_phase=title_resume_available");
            }
            else
            {
                exitPrepared = true;
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }
        ClearKeys();
        lastTick = Clock::now();
        resetSchedule = true;
    }

    void KeyDown(int key)
    {
        if (!keys[key])
        {
            keys[key] = true;
            if (key == GLFW_KEY_ESCAPE)
            {
                if (!world.CloseRpg())
                {
                    PauseGame();
                }

                return;
            }

            if (key == GLFW_KEY_I || key == GLFW_KEY_L || key == GLFW_KEY_C || key == GLFW_KEY_B ||
                key == GLFW_KEY_K || key == GLFW_KEY_O || key == GLFW_KEY_P ||
                (key == GLFW_KEY_T && (world.LivingWorldOpen() || !world.AtlasOpen())))
            {
                world.ToggleRpg(key == GLFW_KEY_I   ? RpgMenu::Page::Inventory
                                : key == GLFW_KEY_L ? RpgMenu::Page::Journal
                                : key == GLFW_KEY_C ? RpgMenu::Page::Crafting
                                : key == GLFW_KEY_B ? RpgMenu::Page::Shop
                                : key == GLFW_KEY_O ? RpgMenu::Page::Exploration
                                : key == GLFW_KEY_P ? RpgMenu::Page::Bosses
                                : key == GLFW_KEY_T ? RpgMenu::Page::Patrol
                                                    : RpgMenu::Page::Skills);
                return;
            }

            if (key == GLFW_KEY_F9)
            {
                world.ToggleDiagnostics();
                return;
            }
            if (key == GLFW_KEY_F10)
            {
                world.ToggleAtmosphere();
                return;
            }
            if (key == GLFW_KEY_H)
            {
                world.ToggleHelp();
                return;
            }
            if (world.HelpOpen())
            {
                return;
            }
            if (key == GLFW_KEY_U)
            {
                world.ClearSupplyGuide();
                return;
            }
            if (key == GLFW_KEY_BACKSPACE)
            {
                world.ClearNpcGuide();
                return;
            }
            if (key == GLFW_KEY_Y)
            {
                world.ToggleLivingWorld();
                return;
            }
            if (world.LivingWorldOpen())
            {
                return;
            }

            if (world.RpgOpen())
            {
                if (key == GLFW_KEY_TAB)
                {
                    world.ToggleAtlas();
                }
                else if (key == GLFW_KEY_HOME || key == GLFW_KEY_END || key == GLFW_KEY_T)
                {
                    world.FocusAtlas(key == GLFW_KEY_HOME ? 0 : key == GLFW_KEY_END ? 1 : 2);
                }
                else if (key == GLFW_KEY_UP || key == GLFW_KEY_DOWN)
                {
                    world.NavigateRpg(key == GLFW_KEY_UP ? -1 : 1);
                }
                else if (key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT)
                {
                    world.AdjustTradeQuantity(key == GLFW_KEY_LEFT ? -1 : 1);
                }
                else if (key == GLFW_KEY_PAGE_UP || key == GLFW_KEY_PAGE_DOWN)
                {
                    world.ScrollRpgDetails(key == GLFW_KEY_PAGE_UP ? -1 : 1);
                }
                else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)
                {
                    world.ActivateRpg();
                }
                return;
            }

            if (key == GLFW_KEY_G)
            {
                world.ToggleGrid();
            }

            if (key == GLFW_KEY_6 || key == GLFW_KEY_KP_6)
            {
                world.ToggleExpeditionReport();
                return;
            }

            if (key == GLFW_KEY_5 || key == GLFW_KEY_KP_5)
            {
                world.ToggleRest();
                return;
            }

            if (key == GLFW_KEY_4 || key == GLFW_KEY_KP_4)
            {
                world.UseQuickTonic();
                return;
            }

            if (key == GLFW_KEY_Z || key == GLFW_KEY_X || key == GLFW_KEY_V)
            {
                world.UseSkill(key == GLFW_KEY_Z   ? PlayerSkills::Id::Bolt
                               : key == GLFW_KEY_X ? PlayerSkills::Id::Ward
                                                   : PlayerSkills::Id::Reclaim);
            }

            if (key == GLFW_KEY_Q)
            {
                world.ToggleRange();
            }
            if (key == GLFW_KEY_SPACE || key == GLFW_KEY_F)
            {
                world.UseSkill(key == GLFW_KEY_SPACE ? PlayerSkills::Id::Dash
                                                     : PlayerSkills::Id::Surge);
            }

            if (key == GLFW_KEY_M)
            {
                world.ToggleVillageMap();
            }
            if (key == GLFW_KEY_N)
            {
                world.ToggleMinimap();
            }

            if (key == GLFW_KEY_R)
            {
                world.Home();
            }

            if (key == GLFW_KEY_E)
            {
                world.Interact();
            }

            if (key == GLFW_KEY_J)
            {
                world.Journal();
            }

            if (key >= GLFW_KEY_1 && key <= GLFW_KEY_3)
            {
                world.Mood(key - GLFW_KEY_1);
            }

            if (key == GLFW_KEY_EQUAL || key == GLFW_KEY_KP_ADD)
            {
                world.Zoom(.1f);
            }

            if (key == GLFW_KEY_MINUS || key == GLFW_KEY_KP_SUBTRACT)
            {
                world.Zoom(-.1f);
            }
        }

        keys[key] = true;
    }

    void SpecialKey(int key)
    {
        if (!renderer)
        {
            return;
        }

        auto& fx = renderer->Effects().settings;

        switch (key)
        {
        case GLFW_KEY_F1:
            fx.enabled = !fx.enabled;
            break;
        case GLFW_KEY_F2:
            fx.bloom = !fx.bloom;
            break;
        case GLFW_KEY_F3:
            fx.vignette = !fx.vignette;
            break;
        case GLFW_KEY_F4:
            fx.edgeBlur = !fx.edgeBlur;
            break;
        case GLFW_KEY_F5:
            fx.exposure = (std::max)(.25f, fx.exposure - .1f);
            break;
        case GLFW_KEY_F6:
            fx.exposure = (std::min)(3.f, fx.exposure + .1f);
            break;
        case GLFW_KEY_F7:
            fx = PostProcessing::Settings();
            break;
        case GLFW_KEY_F8:
            renderer->ModelSystem().enabled = !renderer->ModelSystem().enabled;
            break;
        }
    }

    void KeyCallback(GLFWwindow*, int key, int, int action, int)
    {
        if (key < 0 || key > GLFW_KEY_LAST || action == GLFW_REPEAT)
        {
            return;
        }
        if (action == GLFW_RELEASE)
        {
            keys[key] = false;
            return;
        }
        if (action != GLFW_PRESS || !focused)
        {
            return;
        }
        if (title.Active())
        {
            if (keys[key])
            {
                return;
            }
            keys[key] = true;
            using Input = TitleScreen::Input;
            if (key == GLFW_KEY_UP || key == GLFW_KEY_W)
            {
                title.Key(Input::Up);
            }
            else if (key == GLFW_KEY_DOWN || key == GLFW_KEY_S || key == GLFW_KEY_TAB)
            {
                title.Key(Input::Down);
            }
            else if (key == GLFW_KEY_LEFT)
            {
                title.Key(Input::Left);
            }
            else if (key == GLFW_KEY_RIGHT)
            {
                title.Key(Input::Right);
            }
            else if (key == GLFW_KEY_ESCAPE)
            {
                ApplyTitleCommand(title.Key(Input::Back));
            }
            else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_SPACE)
            {
                ApplyTitleCommand(title.Key(Input::Confirm));
            }
            return;
        }
        if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F8)
        {
            if (!keys[key])
            {
                SpecialKey(key);
            }
            keys[key] = true;
        }
        else
        {
            KeyDown(key);
        }
    }

    bool PointerPosition(GLFWwindow* window, float& x, float& y)
    {
        if (!renderer || !focused || iconified || resizePending ||
            (!title.Active() && !world.RpgOpen() && !world.HudInteractive()) ||
            framebufferWidth <= 0 || framebufferHeight <= 0)
        {
            return false;
        }
        int logicalWidth = 0, logicalHeight = 0;
        glfwGetWindowSize(window, &logicalWidth, &logicalHeight);
        if (logicalWidth <= 0 || logicalHeight <= 0)
        {
            return false;
        }
        double cursorX = 0, cursorY = 0;
        glfwGetCursorPos(window, &cursorX, &cursorY);
        if (!std::isfinite(cursorX) || !std::isfinite(cursorY) || cursorX < 0 || cursorY < 0 ||
            cursorX >= logicalWidth || cursorY >= logicalHeight)
        {
            return false;
        }
        // GLFW cursor coordinates use window units; all drawn UI uses framebuffer pixels.
        x = static_cast<float>(cursorX * framebufferWidth / logicalWidth);
        y = static_cast<float>(cursorY * framebufferHeight / logicalHeight);
        return true;
    }

    void MouseButtonCallback(GLFWwindow* window, int button, int action, int)
    {
        if (action != GLFW_PRESS ||
            (button != GLFW_MOUSE_BUTTON_LEFT && button != GLFW_MOUSE_BUTTON_RIGHT))
        {
            return;
        }
        pointerWheel = 0;
        float x = 0, y = 0;
        if (PointerPosition(window, x, y))
        {
            if (title.Active())
            {
                ApplyTitleCommand(title.Click(x, y, framebufferWidth, framebufferHeight,
                                              button == GLFW_MOUSE_BUTTON_RIGHT));
            }
            else if (world.RpgOpen())
            {
                world.ClickRpgPointer(x, y, button == GLFW_MOUSE_BUTTON_RIGHT);
            }
            else if (button == GLFW_MOUSE_BUTTON_LEFT)
            {
                world.ClickHudPointer(x, y);
            }
        }
    }

    void ScrollCallback(GLFWwindow* window, double, double offset)
    {
        if (title.Active() || !world.RpgOpen())
        {
            pointerWheel = 0;
            return;
        }
        float x = 0, y = 0;
        if (!std::isfinite(offset) || !PointerPosition(window, x, y))
        {
            pointerWheel = 0;
            return;
        }
        // Accumulate high-resolution touchpad fractions instead of scrolling per tiny event.
        pointerWheel += (std::max)(-3.0, (std::min)(3.0, offset));
        if (std::abs(pointerWheel) >= 1)
        {
            const int direction = pointerWheel > 0 ? -1 : 1;
            pointerWheel = std::fmod(pointerWheel, 1.0);
            world.ScrollRpgPointer(x, y, direction);
        }
    }

    void FocusCallback(GLFWwindow*, int state)
    {
        focused = state == GLFW_TRUE;
        ClearKeys();
        resetSchedule = true;
    }

    void IconifyCallback(GLFWwindow*, int state)
    {
        iconified = state == GLFW_TRUE;
        ClearKeys();
        resetSchedule = true;
    }

    void FramebufferCallback(GLFWwindow*, int width, int height)
    {
        framebufferWidth = width;
        framebufferHeight = height;
        resizePending = true;
        resetSchedule = true;
    }

    void CloseCallback(GLFWwindow* window)
    {
        if (!worldStarted || exitPrepared)
        {
            return;
        }
        // Native close requests must also keep the session alive if saving fails.
        glfwSetWindowShouldClose(window, GLFW_FALSE);
        if (!title.Active())
        {
            PauseGame();
        }
        pendingTitleCommand = TitleScreen::Command::SaveExit;
        title.InvalidatePointer();
    }

    void Tick(bool active)
    {
        const auto now = Clock::now();
        const float elapsed = std::chrono::duration<float>(now - lastTick).count();
        lastTick = now;
        if (title.Active())
        {
            title.Update(active ? elapsed : 0.f);
            return;
        }
        const bool playing = active && !world.RpgOpen();
        const float dt = playing ? (std::min)(elapsed, .05f) : 0.f;
        const bool fast = playing && (keys[GLFW_KEY_LEFT_SHIFT] || keys[GLFW_KEY_RIGHT_SHIFT]);
        // Background society keeps advancing; large suspend/debugger gaps are bounded.
        world.Update(dt, (keys[GLFW_KEY_D] ? 1.f : 0.f) - (keys[GLFW_KEY_A] ? 1.f : 0.f),
                     (keys[GLFW_KEY_S] ? 1.f : 0.f) - (keys[GLFW_KEY_W] ? 1.f : 0.f), fast,
                     (std::min)(elapsed, .5f));
    }

    void RunLoop(GLFWwindow* window, const LoopOptions& options)
    {
        FrameDeadlineWaiter deadlineWaiter;
        RenderDiagnostics::Get().Event(std::string("frame_pacing_wait=") + deadlineWaiter.Mode());
        auto nextFrame = Clock::now();
        lastTick = nextFrame;
        LoopMetrics loop;
        bool resumed = true;
        int appliedWidth = framebufferWidth, appliedHeight = framebufferHeight;
        while (!glfwWindowShouldClose(window))
        {
            const auto eventsStart = Clock::now();
            glfwPollEvents();
            loop.eventMs += Milliseconds(eventsStart, Clock::now());
            if (glfwWindowShouldClose(window))
            {
                break;
            }
            // Loading and save waits happen on the main loop, never inside GLFW callbacks.
            ProcessTitleCommand(window);
            if (glfwWindowShouldClose(window))
            {
                break;
            }
            if (resetSchedule)
            {
                nextFrame = Clock::now();
                resetSchedule = false;
                resumed = true;
            }
            const auto now = Clock::now();
            if (now < nextFrame)
            {
                const auto waitStart = Clock::now();
                deadlineWaiter.WaitUntil(nextFrame);
                loop.waitMs += Milliseconds(waitStart, Clock::now());
                continue;
            }
            const bool visible = !iconified && framebufferWidth > 0 && framebufferHeight > 0;
            const bool active = visible && focused;
            // Use one pacing source: VSync OR software deadlines. Never add a timer
            // delay after a blocking swap on the foreground VSync path.
            const double limit =
                !visible ? 4.0
                         : (!focused ? 10.0 : (options.swapInterval ? 0.0 : options.targetFps));
            if (visible && resizePending)
            {
                if (appliedWidth != framebufferWidth || appliedHeight != framebufferHeight)
                {
                    Resize(framebufferWidth, framebufferHeight);
                    appliedWidth = framebufferWidth;
                    appliedHeight = framebufferHeight;
                }
                resizePending = false;
            }
            const auto updateStart = Clock::now();
            if (active && title.Active())
            {
                float x = 0, y = 0;
                if (PointerPosition(window, x, y))
                {
                    title.Hover(x, y, framebufferWidth, framebufferHeight);
                }
            }
            else if (active && !world.RpgOpen())
            {
                float x = 0, y = 0;
                if (PointerPosition(window, x, y))
                {
                    world.HoverHudPointer(x, y);
                }
                else
                {
                    world.LeaveHudPointer();
                }
            }
            Tick(active);
            loop.updateMs = Milliseconds(updateStart, Clock::now());
            loop.focused = active;
            loop.resumed = resumed;
            loop.targetFps = limit;
            loop.swapInterval = options.swapInterval;
            if (visible)
            {
                Display(window, loop);
                resumed = false;
            }
            else
            {
                resumed = true;
            }
            if (limit > 0)
            {
                nextFrame += std::chrono::duration_cast<Clock::duration>(
                    std::chrono::duration<double>(1.0 / limit));
                // Slow frames do not accumulate a burst of catch-up renders.
                nextFrame = (std::max)(nextFrame, Clock::now());
            }
            else
            {
                nextFrame = Clock::now();
            }
            loop = LoopMetrics();
        }
    }
} // namespace

int RunApplication(const LoopOptions& options)
{
    glfwSetErrorCallback(
        [](int code, const char* message)
        {
            std::cerr << "[GLFW] " << code << ": " << (message ? message : "unknown") << '\n';
        });
    if (!glfwInit())
    {
        return 1;
    }

    struct GlfwLifetime
    {
        ~GlfwLifetime()
        {
            glfwTerminate();
        }
    } glfwLifetime;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_COMPAT_PROFILE);
    glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_SAMPLES, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
    std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window(
        glfwCreateWindow(1280, 800, u8"기록되지 않은 세계 - 레벨 1: 잿빛 숲", nullptr, nullptr),
        glfwDestroyWindow);
    if (!window)
    {
        return 1;
    }
    glfwMakeContextCurrent(window.get());
    glfwSwapInterval(options.swapInterval);
    glewExperimental = GL_TRUE;
    const GLenum result = glewInit();
    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        std::cerr << "OpenGL 3.3 호환 컨텍스트와 GLEW 초기화가 필요합니다.\n";
        return 1;
    }
    glfwGetFramebufferSize(window.get(), &framebufferWidth, &framebufferHeight);
    renderer = new Renderer(framebufferWidth, framebufferHeight);

    struct GameLifetime
    {
        ~GameLifetime()
        {
            Cleanup();
        } // GPU resources are released before the window/context.
    } gameLifetime;

    if (!renderer->IsInitialized())
    {
        return 1;
    }
    world.Resize(framebufferWidth, framebufferHeight);
    focused = glfwGetWindowAttrib(window.get(), GLFW_FOCUSED) == GLFW_TRUE;
    iconified = glfwGetWindowAttrib(window.get(), GLFW_ICONIFIED) == GLFW_TRUE;
    glfwSetFramebufferSizeCallback(window.get(), FramebufferCallback);
    glfwSetKeyCallback(window.get(), KeyCallback);
    glfwSetMouseButtonCallback(window.get(), MouseButtonCallback);
    glfwSetScrollCallback(window.get(), ScrollCallback);
    glfwSetWindowFocusCallback(window.get(), FocusCallback);
    glfwSetWindowIconifyCallback(window.get(), IconifyCallback);
    glfwSetWindowCloseCallback(window.get(), CloseCallback);
    RenderDiagnostics::Get().Event(
        std::string("framework=GLFW version=") + glfwGetVersionString() +
        " glew=2.1.0_static vsync=" + std::to_string(options.swapInterval) +
        " compiled_at=" __DATE__ "_" __TIME__ +
        " software_cap=" + std::to_string(options.swapInterval ? 0.0 : options.targetFps) +
        " background_fps=10 minimized_updates_per_second=4");
    int logicalWidth = 0, logicalHeight = 0;
    float scaleX = 1, scaleY = 1;
    glfwGetWindowSize(window.get(), &logicalWidth, &logicalHeight);
    glfwGetWindowContentScale(window.get(), &scaleX, &scaleY);
    RenderDiagnostics::Get().Event(
        "window=" + std::to_string(logicalWidth) + "x" + std::to_string(logicalHeight) +
        " framebuffer=" + std::to_string(framebufferWidth) + "x" +
        std::to_string(framebufferHeight) + " content_scale=" + std::to_string(scaleX) + "," +
        std::to_string(scaleY));
    RenderDiagnostics::Get().Event("application_phase=title");
    std::cout
        << "표지: 게임 시작하기 / 조작법 / 나가기 | WASD 이동 | 자동 조준·공격·습득 | Q "
           "사거리 | E 교감·채집 | R 광장 | N 미니맵 | M "
           "마을 | "
           "4 영약 빠른 사용 | 5 거점 휴식 | 6 귀환 요약 | F8 모델 전환 | Esc 메뉴 닫기·일시정지\n";
    RunLoop(window.get(), options);
    return 0;
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    try
    {
        return RunApplication(ReadOptions(argc, argv));
    }
    catch (const std::exception& error)
    {
        std::cerr << "게임 시작 또는 실행 오류: " << error.what() << '\n';
        return 1;
    }
}
