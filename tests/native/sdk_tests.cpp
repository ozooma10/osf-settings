#include "../../sdk/OSFSettings.h"
#include <iostream>
#include <type_traits>

namespace
{
    int checks{}, failures{};
    void Check(bool passed, const char* message)
    {
        ++checks;
        if (!passed) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
    }

    void TestSDK()
    {
        using namespace OSFSettings::API;
        static_assert(std::is_abstract_v<ISettings>);
        static_assert(!std::is_destructible_v<ISettings>);
        static_assert(Supports(0x00010001u, kBaseVersion));
        static_assert(!Supports(kBaseVersion, 0x00010001u));
        static_assert(!Supports(0x00020000u, kBaseVersion));

        struct Provider final : ISettings
        {
            bool ready{};
            std::string language{ "en" };
            std::string enumValue{ "quiet" };
            std::string nextEnumValue;
            Status enumCopyStatus{ Status::Ok };
            bool IsReady() noexcept override { return ready; }
            Status GetBool(const char*, const char*, bool* out) noexcept override
            {
                if (!ready) return Status::NotReady;
                *out = true;
                return Status::Ok;
            }
            Status GetInt(const char*, const char*, std::int64_t*) noexcept override { return Status::NotReady; }
            Status GetFloat(const char*, const char*, double*) noexcept override { return Status::NotReady; }
            Status GetEnum(const char*, const char*, char* out, std::uint32_t capacity, std::uint32_t* required) noexcept override
            {
                if (!ready) return Status::NotReady;
                if (out && enumCopyStatus != Status::Ok) return enumCopyStatus;
                *required = static_cast<std::uint32_t>(enumValue.size() + 1);
                if (!out) {
                    if (!nextEnumValue.empty()) {
                        enumValue.swap(nextEnumValue);
                        nextEnumValue.clear();
                    }
                    return Status::BufferTooSmall;
                }
                if (capacity < *required) return Status::BufferTooSmall;
                enumValue.copy(out, enumValue.size());
                out[enumValue.size()] = '\0';
                return Status::Ok;
            }
            Status SetBool(const char*, const char*, bool) noexcept override { return Status::SaveFailed; }
            Status SetInt(const char*, const char*, std::int64_t) noexcept override { return Status::NotReady; }
            Status SetFloat(const char*, const char*, double) noexcept override { return Status::NotReady; }
            Status SetEnum(const char*, const char*, const char*) noexcept override { return Status::NotReady; }
            Status Reset(const char*, const char*) noexcept override { return Status::NotReady; }
            Status ResetMod(const char*) noexcept override { return Status::NotReady; }
            Status Subscribe(const char*, ChangedFn, void*, Subscription*) noexcept override { return Status::NotReady; }
            Status Unsubscribe(Subscription) noexcept override { return Status::NotReady; }
            Status GetKey(const char*, const char*, std::uint32_t*) noexcept override { return Status::NotReady; }
            Status SetKey(const char*, const char*, std::uint32_t) noexcept override { return Status::NotReady; }
            Status RegisterHotkey(const char*, const char*, HotkeyFn, void*) noexcept override { return Status::NotReady; }
            Status AcquireHotkeyBlock(HotkeyBlock*) noexcept override { return Status::NotReady; }
            Status ReleaseHotkeyBlock(HotkeyBlock) noexcept override { return Status::NotReady; }
            Status GetString(const char*, const char*, char*, std::uint32_t, std::uint32_t*) noexcept override { return Status::NotReady; }
            Status SetString(const char*, const char*, const char*, std::uint32_t) noexcept override { return Status::NotReady; }
            Status ReadRegistry(const char*, RegistryFn, void*) noexcept override { return Status::NotReady; }
            Status RegisterAction(const char*, const char*, ActionFn, void*) noexcept override { return Status::NotReady; }
            Status CompleteAction(Invocation, bool, const char*) noexcept override { return Status::NotReady; }
            std::string translation{ "{1} nahm {0} Credits." };
            Status translateStatus{ Status::Ok };
            int translateCalls{};
            Status Translate(const char*, const char*, const char*, char* out, std::uint32_t capacity, std::uint32_t* required) noexcept override
            {
                ++translateCalls;
                if (translateStatus != Status::Ok) return translateStatus;
                *required = static_cast<std::uint32_t>(translation.size() + 1);
                if (!out || capacity < *required) return Status::BufferTooSmall;
                translation.copy(out, translation.size());
                out[translation.size()] = '\0';
                return Status::Ok;
            }
            int contextCalls{};
            Status SetContextHotkeyEnabled(const char*, const char*, bool) noexcept override { ++contextCalls; return Status::Ok; }
            Status GetLanguage(char* out, std::uint32_t capacity, std::uint32_t* required) noexcept override
            {
                if (!ready) return Status::NotReady;
                *required = static_cast<std::uint32_t>(language.size() + 1);
                if (!out || capacity < *required) return Status::BufferTooSmall;
                language.copy(out, language.size());
                out[language.size()] = '\0';
                return Status::Ok;
            }
        } provider;

        Client client;
        bool enabled = false;
        std::uint32_t required = 42;
        Subscription subscription = 17;
        char text[] = "unchanged";
        std::string mode = "unchanged";
        Check(!client && !client.IsReady() && !client.Raw() && client.Version() == 0 && !client.Has(kBaseVersion),
            "a new SDK client has no service");
        Check(client.GetBool("learning", "notifications", &enabled) == Status::NotReady && !enabled &&
            client.GetEnum("learning", "mode", text, sizeof(text), &required) == Status::NotReady &&
            std::string_view(text) == "unchanged" && required == 42 &&
            client.Subscribe("learning", nullptr, nullptr, &subscription) == Status::NotReady && subscription == 17,
            "detached SDK reads and subscriptions preserve caller outputs");
        Check(client.GetEnum("learning", "mode", mode) == Status::NotReady && mode == "unchanged",
            "detached SDK string reads preserve the caller's string");

        Check(client.SetContextHotkeyEnabled("learning", "advance", true) == Status::NotReady, "a detached client has no contexts");
        Check(client.Attach(&provider, kBaseVersion) && client.SetContextHotkeyEnabled("learning", "advance", true) == Status::Unavailable &&
            provider.contextCalls == 0, "a 1.0 service lacks the context slot, so the client never calls it");
        Check(client.Attach(&provider, 0x00010001u) && client && client.Raw() == &provider &&
            client.Version() == 0x00010001u && client.Has(kBaseVersion) && !client.Has(0x00010002u) && !client.IsReady(),
            "SDK attachment accepts a newer compatible minor independently of readiness");
        Check(client.Has(kContextHotkeysVersion) && client.SetContextHotkeyEnabled("learning", "advance", true) == Status::Ok &&
            provider.contextCalls == 1, "a 1.1 service receives context changes");
        Check(client.GetBool("learning", "notifications", &enabled) == Status::NotReady && !enabled,
            "an attached SDK client preserves provider readiness failures");
        Check(client.GetEnum("learning", "mode", mode) == Status::NotReady && mode == "unchanged",
            "SDK string reads preserve output when the provider is not ready");
        provider.ready = true;
        Check(client.IsReady() && client.GetBool("learning", "notifications", &enabled) == Status::Ok && enabled,
            "an SDK client observes provider readiness and current values");
        Check(client.SetBool("learning", "notifications", false) == Status::SaveFailed,
            "SDK writes preserve a provider save failure");
        Check(client.GetEnum("learning", "mode", mode) == Status::Ok && mode == "quiet",
            "SDK string reads exclude the terminating NUL");
        provider.nextEnumValue = std::string(80, 'x');
        Check(client.GetEnum("learning", "mode", mode) == Status::Ok && mode == std::string(80, 'x'),
            "SDK string reads retry when the value grows after the size query");
        provider.nextEnumValue = "quiet";
        Check(client.GetEnum("learning", "mode", mode) == Status::Ok && mode == "quiet",
            "SDK string reads use the actual length when the value shrinks after the size query");
        provider.enumCopyStatus = Status::UnknownSetting;
        Check(client.GetEnum("learning", "mode", mode) == Status::UnknownSetting && mode == "quiet",
            "SDK string reads preserve output when copying fails after a successful size query");
        provider.enumCopyStatus = Status::Ok;

        std::string language = "unchanged";
        client.Attach(nullptr);
        Check(client.GetLanguage(language) == Status::NotReady && language == "unchanged",
            "detached SDK language reads preserve the caller's string");
        provider.language = "ptbr";
        Check(client.Attach(&provider, kBaseVersion) && client.GetLanguage(language) == Status::Ok && language == "ptbr",
            "SDK language reads use the current 1.0 contract and exclude the terminating NUL");

        const auto robbed = [&] { return client.Translate("learning", "robbed", "{1} took {0} credits.", 250, "Bandit"); };
        client.Attach(nullptr);
        Check(robbed() == "Bandit took 250 credits.", "a detached client shows the English text with its values");
        Check(client.Attach(&provider, kContextHotkeysVersion) && robbed() == "Bandit took 250 credits." && provider.translateCalls == 0,
            "a 1.1 service lacks the translate slot, so the client never calls it");
        Check(client.Attach(&provider, kTranslateVersion) && robbed() == "Bandit nahm 250 Credits.", "a 1.2 service supplies the translation");
        provider.translateStatus = Status::InternalError;
        Check(robbed() == "Bandit took 250 credits.", "a failed translation shows the English text");
        provider.translateStatus = Status::Ok;
        const auto fill = [&](const char* text, const auto&... values) {
            provider.translation = text;
            return client.Translate("learning", "text", "English", values...);
        };
        Check(fill("Öffnen") == "Öffnen" && fill("") == "" && fill("{0} {") == "{0} {", "a text without values stays as it is");
        Check(fill("{0}/{0}", 1.5f) == "1.5/1.5" && fill("{0}", std::string("text")) == "text" && fill("{0}", std::string_view("view")) == "view",
            "numbers and strings fill repeated placeholders");
        Check(fill("{0}{1}", "{1}", "{0}") == "{1}{0}", "placeholders inside values are not replaced");
        Check(fill("{0} {1} {name} {} {-1} {0", 5) == "5 {1} {name} {} {-1} {0", "placeholders without a value stay visible");

        Check(!client.Attach(&provider, 0x00020000u) && !client && !client.Raw() && client.Version() == 0,
            "incompatible SDK attachment clears an existing service");
        client.Attach(&provider);
        Check(!client.Attach(nullptr) && !client && client.Version() == 0,
            "null SDK attachment clears an existing service");

        std::uint32_t actual = 42;
        Check(RequestInterface(kBaseVersion, &actual) == nullptr && actual == 0,
            "SDK discovery reports a missing provider without loading it");
        client.Attach(&provider);
        Check(!client.Init() && !client && !client.Raw() && client.Version() == 0,
            "failed SDK discovery clears an existing attachment");
    }

}

int main()
{
    TestSDK();
    std::cout << checks - failures << '/' << checks << " SDK checks passed\n";
    return failures ? 1 : 0;
}
