#include "Log.h"

#include "SFSE/API.h"
#include "SFSE/Logger.h"

#include <spdlog/logger.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>
#include <spdlog/spdlog.h>

#include <exception>
#include <format>
#include <mutex>
#include <system_error>

namespace OSFSettings::Log
{
    File OpenFile(const std::filesystem::path& directory, std::string_view name)
    {
        constexpr int kMaxFiles = 3;

        File result;
        for (int i = 1; i <= kMaxFiles; ++i) {
            const auto stem = i == 1 ? std::string(name) : std::format("{} ({})", name, i);
            const auto path = directory / (stem + ".log");
            // Rename here instead of using spdlog's rotating sink, which empties the held file before it throws.
            std::error_code error;
            std::filesystem::rename(path, directory / (stem + ".1.log"), error);
            if (error && error != std::errc::no_such_file_or_directory) {
                result.failures.push_back(std::format("{}.log: cannot rotate (error {})", stem, error.value()));
                continue;
            }
            try {
                result.sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
                break;
            } catch (const std::exception& e) {
                result.failures.push_back(std::format("{}.log: {}", stem, e.what()));
            }
        }
        return result;
    }

    void Initialize()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            const auto directory = SFSE::log::log_directory();
            const auto file = directory ? OpenFile(*directory, SFSE::GetPluginName()) : File{};

            std::vector<spdlog::sink_ptr> sinks{ std::make_shared<spdlog::sinks::msvc_sink_mt>() };
            if (file.sink) {
                sinks.push_back(file.sink);
            }
            auto logger = std::make_shared<spdlog::logger>("global", sinks.begin(), sinks.end());
            logger->set_level(spdlog::level::debug);
            logger->flush_on(spdlog::level::debug);
            spdlog::set_default_logger(std::move(logger));
            spdlog::set_pattern("[%T.%e] [%=5t] [%L] %v");

            REX::INFO("{} v{}", SFSE::GetPluginName(), SFSE::GetPluginVersion());
            for (const auto& failure : file.failures) {
                REX::WARN("[Log] Skipped {}", failure);
            }
        });
    }
}
