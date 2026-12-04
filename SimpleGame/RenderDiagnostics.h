#pragma once

#include <Windows.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

// Runtime artifacts are relative to the executable, not the launch working directory.
inline std::wstring RenderArtifactDirectory(const wchar_t* child)
{
    wchar_t path[32768] = {};
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length >= 32768)
    {
        return {};
    }
    std::wstring directory(path, length);
    directory = directory.substr(0, directory.find_last_of(L"\\/")) + L"\\" + child;
    if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
    {
        return {};
    }
    return directory;
}

class RenderDiagnostics
{
public:

    static RenderDiagnostics& Get()
    {
        static RenderDiagnostics instance;
        return instance;
    }

    void Event(const std::string& message)
    {
        if (events.is_open() && events)
        {
            events << Milliseconds() << "ms " << message << '\n';
            events.flush();
        }
    }

    void Frame(const std::string& row)
    {
        if (!frames.is_open() || !frames)
        {
            return;
        }
        pending += row;
        const auto now = Clock::now();
        if (pending.size() >= 65536 || now - lastWrite >= std::chrono::seconds(1))
        {
            Drain();
            lastWrite = now;
        }
    }

    double Milliseconds() const
    {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }

    ~RenderDiagnostics()
    {
        Drain();
    }

private:

    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now(), lastWrite = start;
    std::ofstream events, frames;
    std::wstring prefix;
    std::string pending;
    std::size_t fileBytes = 0;
    unsigned segment = 0;

    RenderDiagnostics()
    {
        const auto directory = RenderArtifactDirectory(L"Logs");
        if (directory.empty())
        {
            std::cerr << "[Profile] Logs directory unavailable; console logging remains active.\n";
            return;
        }
        SYSTEMTIME time;
        GetLocalTime(&time);
        std::wostringstream name;
        name << directory << L"\\render-" << time.wYear << L'-' << time.wMonth << L'-' << time.wDay
             << L'-' << time.wHour << L'-' << time.wMinute << L'-' << time.wSecond << L'-'
             << GetCurrentProcessId();
        prefix = name.str();
        events.open((prefix + L"-events.log").c_str(), std::ios::out);
        OpenFrames();
        std::wcerr << L"[Profile] Output prefix: " << prefix << L"\n";
        if (!events || !frames)
        {
            std::cerr << "[Profile] Could not open all log files.\n";
        }
        Event("schema=8 renderer=quad-font-skinned-model-v6 framework=GLFW "
              "frame_csv=4_rotating_segments_of_8MiB "
              "CPU_times_not_GPU bitmap_chars=unicode_characters instances_include_glyphs "
              "upload_bytes_include_glyph_and_model_cache model_instances_count_parts "
              "legacy_estimate_includes_unbatched_model_instances "
              "pose_cache_hits_include_cross_frame_palettes "
              "pose_cache_bytes=retained_matrix_payload_excluding_key_allocator_overhead "
              "cpu_frame_ms=event_plus_update_plus_draw_excludes_swap_wait_and_log "
              "submit_ms=CPU_including_driver_wait font_upload_ms_nested_in_primitive_submit_ms");
    }

    void OpenFrames()
    {
        frames.open((prefix + L"-frames-" + std::to_wstring(segment % 4) + L".csv").c_str(),
                    std::ios::out | std::ios::trunc);
        frames << "frame,elapsed_ms,frame_interval_ms,cpu_draw_ms,swap_ms,sync_ms,prepare_ms,world_"
                  "ms,post_ms,ui_ms,width,height,actors,draw_calls,world_calls,ui_calls,post_calls,"
                  "legacy_estimated_calls,flushes,text_barriers,instances,triangles,quads,ellipses,"
                  "upload_bytes,buffer_growths,max_batch,bitmap_chars,hdr,bloom,edge_blur,"
                  "model_calls,model_instances,model_triangles,model_mesh_uploads,"
                  "model_pose_evaluations,model_pose_cache_hits,model_upload_bytes,"
                  "event_ms,update_ms,wait_ms,target_fps,vsync,focused,resumed,"
                  "model_persistent_pose_hits,model_palette_builds,model_pose_cache_bytes,"
                  "cpu_frame_ms,gameplay_ms,society_ms,monitor_ms,scene_creates,scene_removes,"
                  "visible_actors,model_submit_ms,primitive_submit_ms,font_raster_ms,"
                  "font_upload_ms,font_upload_calls\n";
        fileBytes = 0;
    }

    void Drain()
    {
        if (pending.empty())
        {
            return;
        }
        if (frames.is_open() && frames)
        {
            frames << pending;
            frames.flush();
            fileBytes += pending.size();
            if (!frames)
            {
                std::cerr << "[Profile] CSV write failed; disabling frame file logging.\n";
            }
            else if (fileBytes >= 8 * 1024 * 1024)
            {
                frames.close();
                ++segment;
                OpenFrames();
                Event("frame_csv_rotation segment=" + std::to_string(segment));
            }
        }
        pending.clear();
    }
};
