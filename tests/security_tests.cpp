#include "FileLock.h"
#include "Persistence/AtomicFile.h"
#include "Settings/SettingsJson.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>

namespace OSFSettings
{
    std::optional<std::uint32_t> KeyCodeFromName(std::string_view) { return std::nullopt; }
    bool IsBindableKey(std::uint32_t) { return false; }
}

int main()
{
    using namespace OSFSettings;
    namespace fs = std::filesystem;
    int checks{};
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        if (!ok) throw std::runtime_error(message);
    };
    const auto read = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    const auto write = [](const fs::path& path, const std::string& text) {
        std::ofstream output(path, std::ios::binary); output << text;
    };
    try {
        std::string error;
        for (const auto* id : {"con", "prn", "aux", "nul", "com0", "com1", "com9", "lpt0", "lpt1", "lpt9", "nul.extra", "com1.more.parts"}) {
            std::istringstream input("{\"groups\":{}}");
            check(!SettingsJson::ParseSchema(input, id, error), "device name must not become a mod filename");
        }
        for (const auto* id : {"console", "null", "com10", "lpt10", "my.mod", "my-nul"})
            check(IsValidModId(id), "ordinary identifiers remain valid");
        check(IsValidModId(std::string(128, 'x')) && !IsValidModId(std::string(129, 'x')), "mod id length boundary");

        // Preview image paths must stay inside Data/Textures or Data/Interface and end in .dds.
        for (const auto* validPath : {
                "textures/mymod/rt_on.dds",
                "Textures\\MyMod\\Sub Dir\\Sample-01.DDS",
                "interface/mymod/preview.dds" }) {
            const auto normalized = NormalizePreviewPath(validPath);
            check(normalized.has_value() && normalized->find('\\') == std::string::npos, "valid preview path normalizes cleanly");
        }
        for (const auto* rejectedPath : {
                "",
                "textures/a.swf",
                "textures/a.png",
                "textures/.dds",
                "textures/a.dds/",
                "textures//a.dds",
                "/textures/a.dds",
                "\\textures\\a.dds",
                "C:/Starfield/Data/textures/a.dds",
                "textures/../scripts/a.dds",
                "textures/./a.dds",
                "img://textures/a.dds",
                "http://example.com/a.dds",
                "scripts/a.dds",
                "data/textures/a.dds",
                "textures/nul.dds",
                "textures/com1/a.dds",
                "textures/lpt9.extra/a.dds",
                "textures/bad:name.dds",
                "textures/bad?name.dds",
                "textures/trailing /a.dds",
                "textures/trailing./a.dds",
                "textures/a.dds ",
                "textures/line\nbreak.dds" }) {
            check(!NormalizePreviewPath(rejectedPath).has_value(), "unsafe or non-DDS preview path is rejected");
        }
        check(NormalizePreviewPath("textures/" + std::string(243, 'a') + ".dds").has_value() &&
            !NormalizePreviewPath("textures/" + std::string(244, 'a') + ".dds").has_value(),
            "preview path length boundary is enforced at 256 bytes");

        const auto root = fs::current_path() / "build" / "tests" / "security" /
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        fs::create_directories(root / "values");
        const auto victim = root / "unrelated.txt";
        const auto saved = root / "values" / "audit.json";
        write(victim, "preserve unrelated content");
        const auto stale = root / "values" / "audit.json.tmp";
        fs::create_hard_link(victim, stale);
        check(Persistence::WriteAtomic(saved, "first", error) && read(saved) == "first" &&
            read(victim) == "preserve unrelated content" && read(stale) == "preserve unrelated content",
            "a pre-existing temporary hard link is never truncated or removed");
        fs::remove(stale);
        fs::remove(saved);
        fs::create_hard_link(victim, saved);
        check(Persistence::WriteAtomic(saved, "second", error) && read(saved) == "second" && read(victim) == "preserve unrelated content",
            "replacement changes destination link without truncating its target");
        {
            Test::FileLock lock(saved);
            check(!Persistence::WriteAtomic(saved, "blocked", error) && !error.empty() && read(saved) == "second",
                "replacement failure preserves existing contents");
            check(std::distance(fs::directory_iterator(root / "values"), fs::directory_iterator{}) == 1,
                "replacement failure removes its temporary file");
        }
        check(Persistence::WriteAtomic(saved, "retry", error) && read(saved) == "retry", "failed save can be retried");
        check(Persistence::WriteAtomic(root / "empty.json", "", error) && fs::file_size(root / "empty.json") == 0, "empty writes succeed");
        const std::string large(2 * 1024 * 1024 + 1, 'x');
        check(Persistence::WriteAtomic(root / "large.json", large, error) && read(root / "large.json") == large, "multi-chunk writes are complete");

        std::cout << checks << " security checks passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
