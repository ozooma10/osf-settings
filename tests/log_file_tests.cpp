#include "FileLock.h"
#include "Core/Log.h"

#include <spdlog/logger.h>
#include <spdlog/sinks/rotating_file_sink.h>

#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>

namespace
{
    namespace fs = std::filesystem;

    void Check(bool condition, const char* what)
    {
        if (!condition) {
            throw std::runtime_error(what);
        }
    }

    void Write(const fs::path& path, std::string_view text)
    {
        std::ofstream(path, std::ios::binary) << text;
    }

    std::string Read(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(file), {} };
    }

    // The handle a leftover process inherits from the game: the CRT shares reads and writes but not deletes.
    class Holder
    {
    public:
        Holder(const fs::path& path, DWORD share) : m_handle(::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
            share, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr))
        {
            Check(m_handle != INVALID_HANDLE_VALUE, "cannot hold log fixture");
        }
        ~Holder() { ::CloseHandle(m_handle); }
        Holder(const Holder&) = delete;
        Holder& operator=(const Holder&) = delete;
    private:
        HANDLE m_handle;
    };

    void LogTo(const OSFSettings::Log::File& file, std::string_view text)
    {
        Check(file.sink != nullptr, "no log file opened");
        spdlog::logger logger("test", file.sink);
        logger.info(text);
        logger.flush();
    }

    void Run(const fs::path& root)
    {
        const auto reset = [&] {
            fs::remove_all(root);
            fs::create_directories(root);
        };
        const auto main = root / "Mod.log";
        const auto previous = root / "Mod.1.log";
        const auto second = root / "Mod (2).log";
        const auto open = [&] { return OSFSettings::Log::OpenFile(root, "Mod"); };

        reset();
        fs::remove(root);
        LogTo(open(), "first");
        Check(Read(main).contains("first"), "missing directory was not created");
        {
            const auto file = open();
            LogTo(file, "second");
            Check(file.failures.empty(), "ordinary rotation reported a failure");
        }
        Check(Read(previous).contains("first") && Read(main).contains("second") && !Read(main).contains("first"),
            "ordinary rotation");

        for (const DWORD share : { DWORD{ FILE_SHARE_READ | FILE_SHARE_WRITE }, DWORD{ 0 } }) {
            for (const auto& held : { main, previous }) {
                reset();
                Write(main, "main");
                Write(previous, "previous");
                {
                    const Holder holder(held, share);
                    const auto file = open();
                    LogTo(file, "fallback");
                    Check(file.failures.size() == 1, "held file was not reported");
                }
                Check(Read(second).contains("fallback"), "fallback log was not written");
                Check(Read(main) == "main" && Read(previous) == "previous", "held logs were changed");
                LogTo(open(), "recovered");
                Check(Read(main).contains("recovered"), "normal log name was not used again");
            }
        }

        reset();
        {
            const Holder a(main, 0);
            const Holder b(second, 0);
            const Holder c(root / "Mod (3).log", 0);
            const auto file = open();
            Check(!file.sink && file.failures.size() == 3, "all files held must leave no file sink");
        }

        // The failure this replaces: CommonLibSF's sink throws and empties the held log.
        reset();
        Write(main, "main");
        {
            const Holder holder(main, FILE_SHARE_READ | FILE_SHARE_WRITE);
            bool threw = false;
            try {
                spdlog::sinks::rotating_file_sink_mt sink(main.string(), std::numeric_limits<std::size_t>::max(), 1, true);
            } catch (const spdlog::spdlog_ex&) {
                threw = true;
            }
            Check(threw, "spdlog no longer throws for a held log; reconsider Core/Log");
        }
    }
}

int main()
{
    const auto root = fs::temp_directory_path() / std::format("osfsettings-log-tests-{}", ::GetCurrentProcessId());
    int result = 0;
    try {
        Run(root);
        std::cout << "log file tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << '\n';
        result = 1;
    }
    std::error_code error;
    fs::remove_all(root, error);
    return result;
}
