#pragma once

#include <Windows.h>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

// Owns immutable snapshots and a single writer. Only the newest waiting snapshot is retained.
class SaveWriter
{
public:

    using Snapshot = std::function<std::string()>;

    struct Status
    {
        std::uint64_t requested = 0, committed = 0, attempts = 0;
        bool failed = false;
        double writeMilliseconds = 0;
        double serializeMilliseconds = 0;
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

    bool Submit(Snapshot snapshot)
    {
        if (!snapshot)
        {
            return false;
        }
        std::lock_guard<std::mutex> guard(m_Mutex);
        if (m_Stopping)
        {
            return false;
        }
        // Move the replaced job into the parameter so its data is destroyed after the lock.
        m_Latest.swap(snapshot);
        ++m_Status.requested;
        m_Changed.notify_all();
        return true;
    }

    Status Poll()
    {
        std::lock_guard<std::mutex> guard(m_Mutex);
        return m_Status;
    }

    // Wait for this generation's first result without stopping later saves or retries.
    bool Flush()
    {
        std::unique_lock<std::mutex> guard(m_Mutex);
        const auto generation = m_Status.requested;
        m_Changed.wait(guard,
                       [this, generation]
                       {
                           return m_Stopping || m_Status.committed >= generation ||
                                  (m_Status.failed && m_Attempted >= generation);
                       });
        return m_Status.committed >= generation;
    }

    bool Finish()
    {
        {
            std::lock_guard<std::mutex> guard(m_Mutex);
            m_Stopping = true;
            m_Changed.notify_all();
        }
        if (m_Worker.joinable())
        {
            m_Worker.join();
        }
        if (m_Status.committed != m_Status.requested)
        {
            // Shutdown may block. Make one final attempt with the most recent complete snapshot.
            m_Status.failed =
                !Attempt(m_Latest, m_Status.serializeMilliseconds, m_Status.writeMilliseconds);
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
    Snapshot m_Latest;
    Status m_Status;
    std::uint64_t m_Attempted = 0;

    bool Attempt(const Snapshot& snapshot, double& serializeMs, double& writeMs)
    {
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        auto serialized = start;
        bool writing = false;
        serializeMs = writeMs = 0;
        try
        {
            const auto bytes = snapshot();
            serialized = Clock::now();
            serializeMs = std::chrono::duration<double, std::milli>(serialized - start).count();
            writing = true;
            const bool success = Write(bytes);
            writeMs = std::chrono::duration<double, std::milli>(Clock::now() - serialized).count();
            return success;
        }
        catch (...)
        {
            if (writing)
            {
                writeMs =
                    std::chrono::duration<double, std::milli>(Clock::now() - serialized).count();
            }
            else
            {
                serializeMs =
                    std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            }
            return false;
        }
    }

    bool Write(const std::string& snapshot)
    {
        if (m_Backup)
        {
            if (!CopyFileW(m_Path.c_str(), (m_Path + L".pre-v25.bak").c_str(), TRUE) &&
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
            auto snapshot = m_Latest;
            guard.unlock();
            double serializeMs = 0, writeMs = 0;
            const bool success = Attempt(snapshot, serializeMs, writeMs);
            guard.lock();
            ++m_Status.attempts;
            m_Status.failed = !success;
            m_Status.writeMilliseconds = writeMs;
            m_Status.serializeMilliseconds = serializeMs;
            if (success)
            {
                m_Status.committed = generation;
            }
            m_Attempted = generation;
            m_Changed.notify_all();
            // Releasing a large captured state must not block the game thread's Poll/Submit.
            guard.unlock();
            snapshot = Snapshot();
            guard.lock();
            if (!success)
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
