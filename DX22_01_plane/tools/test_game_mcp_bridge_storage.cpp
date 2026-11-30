#include "GameMcpBridge.h"
#include "GameMcpJson.h"
#include "StageDataLoader.h"
#include "json/json.hpp"
#include "test_checks.h"
#include <Windows.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <thread>

using Clock = std::chrono::steady_clock;

class Game
{
public:
    int executedCommands = 0;
    std::uint64_t appliedStateSequence = 0;
    std::atomic<bool> shutdownStateBuilt{ false };
    Clock::time_point shutdownStateBuiltAt;
};

// Exercise the real bridge file/command lifecycle without a renderer or saves.
std::vector<EnemyData> StageDataLoader::LoadEnemyDefinitions(const std::string&)
{
    return {};
}

nlohmann::json GameMcpBridge::BuildState(Game& game, bool running) const
{
    if (!running)
    {
        game.shutdownStateBuiltAt = Clock::now();
        game.shutdownStateBuilt.store(true, std::memory_order_release);
    }
    return { { "running", running }, { "sequence", m_StateSequence },
        { "executed_commands", game.executedCommands } };
}

nlohmann::json GameMcpBridge::ExecuteCommand(Game& game, const nlohmann::json&)
{
    ++game.executedCommands;
    game.appliedStateSequence = m_StateSequence + 1;
    return GameMcpJson::CommandResult(true, "Applied once.");
}

std::int64_t GameMcpJson::UnixTimeMilliseconds() { return 1234; }
nlohmann::json GameMcpJson::CommandResult(bool ok, const std::string& message)
{
    return { { "ok", ok }, { "message", message } };
}

namespace
{
    class DeleteSharingLock
    {
    public:
        explicit DeleteSharingLock(const std::filesystem::path& path)
            : m_Handle(CreateFileW(path.c_str(), GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL, nullptr))
        {
            assert(m_Handle != INVALID_HANDLE_VALUE);
        }
        DeleteSharingLock(const DeleteSharingLock&) = delete;
        DeleteSharingLock& operator=(const DeleteSharingLock&) = delete;
        ~DeleteSharingLock()
        {
            if (m_Handle != INVALID_HANDLE_VALUE) CloseHandle(m_Handle);
        }
        void Close()
        {
            const HANDLE handle = Take();
            assert(handle != INVALID_HANDLE_VALUE && CloseHandle(handle));
        }
        HANDLE Take()
        {
            const HANDLE handle = m_Handle;
            m_Handle = INVALID_HANDLE_VALUE;
            return handle;
        }
    private:
        HANDLE m_Handle;
    };

    // Restore cerr before checking assertions, so a failure remains visible in
    // the native runner's log rather than being trapped in the captured buffer.
    class ErrorCapture
    {
    public:
        explicit ErrorCapture(std::ostringstream& stream)
            : m_Original(std::cerr.rdbuf(stream.rdbuf())) {}
        ~ErrorCapture() { std::cerr.rdbuf(m_Original); }
    private:
        std::streambuf* m_Original;
    };

    std::string ReadBytes(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    }

    nlohmann::json ReadJson(const std::filesystem::path& path)
    {
        return nlohmann::json::parse(ReadBytes(path));
    }

    void WriteJson(const std::filesystem::path& path, const nlohmann::json& value)
    {
        std::ofstream file(path);
        assert(static_cast<bool>(file));
        file << value.dump();
        file.flush();
        assert(static_cast<bool>(file));
    }
}

int main()
{
    const auto directory = std::filesystem::temp_directory_path() /
        ("dx22_mcp_storage_" + std::to_string(GetCurrentProcessId()) + "_" +
            std::to_string(GetTickCount64()));
    assert(std::filesystem::create_directory(directory));
    const auto config = directory / "config.json";
    const auto statePath = directory / "game_state.json";
    const auto commandPath = directory / "pending_command.json";
    const auto resultPath = directory / "last_result.json";
    WriteJson(config, { { "enabled", true },
        { "bridge_directory", directory.generic_string() },
        { "state_publish_interval_frames", 1 },
        { "command_poll_interval_frames", 1 } });
    Game game;
    GameMcpBridge bridge;
    assert(bridge.Initialize(game, config.string()));

    // An ordinary reader can prevent replacement without preventing reads.
    // Every Update is due to publish, so retries cannot hide in a 60-frame gap.
    constexpr int lockedUpdates = 4;
    constexpr double aggregateBudgetMs = 150.0;
    const std::string oldState = ReadBytes(statePath);
    const auto oldSequence = ReadJson(statePath).at("sequence").get<std::uint64_t>();
    DeleteSharingLock stateLock(statePath);
    bool statePreserved = true;
    std::ostringstream deferredStateErrors;
    double stateLockedMs = 0;
    {
        ErrorCapture capture(deferredStateErrors);
        const auto started = Clock::now();
        for (int update = 0; update < lockedUpdates; ++update)
        {
            bridge.Update(game);
            statePreserved = statePreserved && ReadBytes(statePath) == oldState;
        }
        stateLockedMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    }
    stateLock.Close();
    assert(statePreserved);
    assert(deferredStateErrors.str().empty());
    // Four old bounded retry loops cost about4*79ms. This deliberately avoids
    // a brittle per-frame millisecond requirement on a single disk operation.
    assert(stateLockedMs < aggregateBudgetMs);
    bridge.Update(game);
    const auto unlockedState = ReadJson(statePath);
    assert(unlockedState.at("running") == true);
    assert(unlockedState.at("sequence").get<std::uint64_t>() > oldSequence);
    assert(ReadBytes(statePath) != oldState);
    assert(game.executedCommands == 0);

    WriteJson(resultPath, { { "command_id", "old-command" }, { "complete", "sentinel" } });
    WriteJson(commandPath, { { "command_id", "once-command" },
        { "action", "heal" }, { "arguments", nlohmann::json::object() } });
    const std::string oldResult = ReadBytes(resultPath);
    const std::string pendingCommand = ReadBytes(commandPath);
    DeleteSharingLock resultLock(resultPath);
    bool resultPreserved = true;
    bool pendingPreserved = true;
    bool appliedOnce = true;
    std::ostringstream deferredResultErrors;
    double resultLockedMs = 0;
    {
        ErrorCapture capture(deferredResultErrors);
        const auto started = Clock::now();
        for (int update = 0; update < lockedUpdates; ++update)
        {
            bridge.Update(game);
            appliedOnce = appliedOnce && game.executedCommands == 1;
            pendingPreserved = pendingPreserved && ReadBytes(commandPath) == pendingCommand;
            resultPreserved = resultPreserved && ReadBytes(resultPath) == oldResult;
        }
        resultLockedMs = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    }
    resultLock.Close();
    assert(appliedOnce && pendingPreserved && resultPreserved);
    assert(deferredResultErrors.str().empty());
    assert(resultLockedMs < aggregateBudgetMs);
    assert(std::filesystem::exists(commandPath));

    // ACK after unlocking is the original cached result, including its state
    // sequence, even though later publishes have advanced the bridge sequence.
    bridge.Update(game);
    assert(game.executedCommands == 1);
    assert(!std::filesystem::exists(commandPath));
    const auto result = ReadJson(resultPath);
    assert(result.at("command_id") == "once-command");
    assert(result.at("ok") == true);
    assert(result.at("message") == "Applied once.");
    assert(result.at("completed_at_unix_ms") == 1234);
    assert(result.at("state_sequence") == game.appliedStateSequence);
    assert(result.at("state_sequence").get<std::uint64_t>() <
        ReadJson(statePath).at("sequence").get<std::uint64_t>());
    WriteJson(commandPath, nlohmann::json::parse(pendingCommand));
    bridge.Update(game);
    assert(game.executedCommands == 1);
    assert(!std::filesystem::exists(commandPath));
    assert(ReadJson(resultPath) == result);

    // A real write failure remains diagnostic. It is distinct from a reader's
    // expected sharing conflict, which should simply defer until another frame.
    const auto blockedTemporary = std::filesystem::path(statePath.string() + ".tmp");
    assert(std::filesystem::create_directory(blockedTemporary));
    const std::string stateBeforeError = ReadBytes(statePath);
    std::ostringstream realErrors;
    { ErrorCapture capture(realErrors); bridge.Update(game); }
    assert(ReadBytes(statePath) == stateBeforeError);
    assert(realErrors.str().find("Failed to publish game state") != std::string::npos);
    assert(std::filesystem::remove(blockedTemporary));
    bridge.Update(game);
    assert(ReadBytes(statePath) != stateBeforeError);

    // Shutdown alone retains bounded retry: release its lock from an owned
    // thread5ms after BuildState(false), while the bridge is inside Shutdown.
    DeleteSharingLock shutdownLock(statePath);
    const HANDLE shutdownHandle = shutdownLock.Take();
    bool shutdownMarkerSeen = false;
    bool shutdownLockClosed = false;
    double shutdownReleaseMs = 0;
    std::thread unlock([&]()
    {
        const auto deadline = Clock::now() + std::chrono::seconds(1);
        while (!game.shutdownStateBuilt.load(std::memory_order_acquire) && Clock::now() < deadline)
            std::this_thread::yield();
        shutdownMarkerSeen = game.shutdownStateBuilt.load(std::memory_order_acquire);
        if (shutdownMarkerSeen)
        {
            const auto releaseAt = game.shutdownStateBuiltAt + std::chrono::milliseconds(5);
            while (Clock::now() < releaseAt) std::this_thread::yield();
        }
        shutdownLockClosed = CloseHandle(shutdownHandle) != FALSE;
        if (shutdownMarkerSeen)
            shutdownReleaseMs = std::chrono::duration<double, std::milli>(Clock::now() - game.shutdownStateBuiltAt).count();
    });
    bridge.Shutdown(game);
    unlock.join();
    assert(shutdownMarkerSeen && shutdownLockClosed);
    assert(!bridge.IsEnabled());
    assert(ReadJson(statePath).at("running") == false);
    assert(ReadJson(statePath).at("executed_commands") == 1);
    assert(!std::filesystem::exists(statePath.string() + ".tmp"));
    assert(!std::filesystem::exists(resultPath.string() + ".tmp"));
    for (const auto* name : { "config.json", "game_state.json", "last_result.json" })
        assert(std::filesystem::remove(directory / name));
    assert(std::filesystem::remove(directory));
    std::cout << "MCP bridge storage passed: state4_ms=" << stateLockedMs
        << ", ack4_ms=" << resultLockedMs << ", shutdown_lock_release_ms="
        << shutdownReleaseMs << "\n";
}
