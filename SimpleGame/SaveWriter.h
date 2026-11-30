#pragma once

#include <Windows.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

// Owns immutable snapshots and a single writer. Only the newest waiting snapshot is retained.
class SaveWriter
{
public:

    struct Status
    {
        std::uint64_t requested = 0, committed = 0, attempts = 0;
        bool failed = false;
        double writeMilliseconds = 0;
    };

    SaveWriter(std::wstring path, bool backup) : m_Path(std::move(path)), m_Backup(backup)
    {
        m_Worker = std::thread(
            [this]
            {
                Run();
            });
    }

    ~SaveWriter()
    {
        Finish();
    }

    bool Submit(std::string snapshot)
    {
        std::lock_guard<std::mutex> guard(m_Mutex);
        if (m_Stopping)
        {
            return false;
        }
        m_Latest = std::move(snapshot);
        ++m_Status.requested;
        m_Changed.notify_one();
        return true;
    }

    Status Poll()
    {
        std::lock_guard<std::mutex> guard(m_Mutex);
        return m_Status;
    }

    bool Finish()
    {
        {
            std::lock_guard<std::mutex> guard(m_Mutex);
            m_Stopping = true;
            m_Changed.notify_one();
        }
        if (m_Worker.joinable())
        {
            m_Worker.join();
        }
        if (m_Status.committed != m_Status.requested)
        {
            // Shutdown may block. Make one final attempt with the most recent complete snapshot.
            const auto start = std::chrono::steady_clock::now();
            try
            {
                m_Status.failed = !Write(m_Latest);
            }
            catch (...)
            {
                m_Status.failed = true;
            }
            m_Status.writeMilliseconds =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            ++m_Status.attempts;
            if (!m_Status.failed)
            {
                m_Status.committed = m_Status.requested;
            }
        }
        return !m_Status.failed && m_Status.committed == m_Status.requested;
    }

private:

    std::wstring m_Path;
    bool m_Backup = false, m_Stopping = false;
    std::mutex m_Mutex;
    std::condition_variable m_Changed;
    std::thread m_Worker;
    std::string m_Latest;
    Status m_Status;

    bool Write(const std::string& snapshot)
    {
        if (m_Backup)
        {
            if (!CopyFileW(m_Path.c_str(), (m_Path + L".pre-v13.bak").c_str(), TRUE) &&
                GetLastError() != ERROR_FILE_EXISTS)
            {
                return false;
            }
            m_Backup = false;
        }
        const auto temporary = m_Path + L".tmp";
        std::ofstream out(temporary.c_str(), std::ios::binary | std::ios::trunc);
        out.write(snapshot.data(), static_cast<std::streamsize>(snapshot.size()));
        out.flush();
        const bool written = static_cast<bool>(out);
        out.close();
        return written && !out.fail() &&
               MoveFileExW(temporary.c_str(), m_Path.c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }

    void Run()
    {
        std::unique_lock<std::mutex> guard(m_Mutex);
        while (!m_Stopping)
        {
            m_Changed.wait(guard,
                           [this]
                           {
                               return m_Stopping || m_Status.requested > m_Status.committed;
                           });
            if (m_Stopping)
            {
                break;
            }
            const auto generation = m_Status.requested;
            const auto snapshot = m_Latest;
            guard.unlock();
            const auto start = std::chrono::steady_clock::now();
            bool success = false;
            try
            {
                success = Write(snapshot);
            }
            catch (...)
            {
                success = false;
            }
            const double milliseconds =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            guard.lock();
            ++m_Status.attempts;
            m_Status.failed = !success;
            m_Status.writeMilliseconds = milliseconds;
            if (success)
            {
                m_Status.committed = generation;
            }
            else
            {
                // A newer request replaces a failed snapshot. Otherwise retry without busy-waiting.
                m_Changed.wait_for(guard, std::chrono::seconds(2),
                                   [this, generation]
                                   {
                                       return m_Stopping || m_Status.requested > generation;
                                   });
            }
        }
    }
};
