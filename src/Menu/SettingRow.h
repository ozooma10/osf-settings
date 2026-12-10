#pragma once

#include "Settings/SettingsSchema.h"

#include <span>
#include <utility>
#include <variant>

namespace OSFSettings
{
    // Scalars use the same types as the movie bridge; int64 settings remain NUL-terminated strings.
    // String pointers borrow from the definition, value, or a stack buffer during the callback only.
    using RowValue = std::variant<bool, double, const char*>;

    struct SettingRowSink
    {
        void* context{};
        void (*field)(void*, const char*, RowValue){};
        void (*options)(void*, std::span<const EnumOption>){};
        void (*previews)(void*, const char*, std::span<const PreviewImage>){};
    };

    void VisitSettingRow(const SettingDefinition& setting, const SettingValue& value, SettingRowSink sink);

    template <class OnField, class OnOptions, class OnPreviews>
    void VisitSettingRow(const SettingDefinition& setting, const SettingValue& value, OnField&& onField, OnOptions&& onOptions, OnPreviews&& onPreviews)
    {
        struct State { OnField& field; OnOptions& options; OnPreviews& previews; } state{ onField, onOptions, onPreviews };
        VisitSettingRow(setting, value, {
            &state,
            [](void* ctx, const char* name, RowValue v) { static_cast<State*>(ctx)->field(name, v); },
            [](void* ctx, std::span<const EnumOption> opts) { static_cast<State*>(ctx)->options(opts); },
            [](void* ctx, const char* name, std::span<const PreviewImage> imgs) { static_cast<State*>(ctx)->previews(name, imgs); }
        });
    }

    template <class OnField, class OnOptions>
    void VisitSettingRow(const SettingDefinition& setting, const SettingValue& value, OnField&& onField, OnOptions&& onOptions)
    {
        struct State { OnField& field; OnOptions& options; } state{ onField, onOptions };
        VisitSettingRow(setting, value, {
            &state,
            [](void* ctx, const char* name, RowValue v) { static_cast<State*>(ctx)->field(name, v); },
            [](void* ctx, std::span<const EnumOption> opts) { static_cast<State*>(ctx)->options(opts); },
            nullptr
        });
    }
}
