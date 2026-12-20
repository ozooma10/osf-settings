#pragma once

#include "Settings/SettingsSchema.h"

#include <charconv>
#include <span>
#include <utility>
#include <variant>

namespace OSFSettings
{
    // Scalars use the same types as the movie bridge; int64 settings remain NUL-terminated strings.
    // String pointers borrow from the definition, value, or a stack buffer during the callback only.
    using RowValue = std::variant<bool, double, const char*>;

    template <class Emit>
    void VisitConditionFields(const SettingCondition& condition, Emit&& emit)
    {
        emit("key", RowValue{ condition.key.c_str() });
        if (condition.external) emit("mod", RowValue{ condition.ExternalMod() });
        if (condition.negate) emit("negate", RowValue{ true });
        if (condition.branch) emit("branch", RowValue{ static_cast<double>(condition.branch) });
        if (!condition.comparison.empty()) emit("compare", RowValue{ condition.comparison.c_str() });
    }

    struct SettingRowSink
    {
        void* context{};
        void (*field)(void*, const char*, RowValue){};
        void (*options)(void*, std::span<const EnumOption>){};
        void (*previews)(void*, const char*, std::span<const PreviewImage>){};
    };

    void VisitSettingRow(const SettingDefinition& setting, const SettingValue& value, SettingRowSink sink);

    // Converts a SettingValue into the movie/preview row wire representation
    // (int64 as decimal string, key as VK double, enum as option string).
    template <class Emit>
    void VisitRowValue(const SettingValue& value, Emit&& emit)
    {
        if (const auto* boolean = std::get_if<bool>(&value)) {
            emit(RowValue{ *boolean });
        } else if (const auto* integer = std::get_if<std::int64_t>(&value)) {
            char buffer[32];
            const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer) - 1, *integer);
            *end = '\0';
            emit(RowValue{ static_cast<const char*>(buffer) });
        } else if (const auto* floating = std::get_if<double>(&value)) {
            emit(RowValue{ *floating });
        } else if (const auto* text = std::get_if<std::string>(&value)) {
            emit(RowValue{ text->c_str() });
        } else if (const auto* binding = std::get_if<KeyBinding>(&value)) {
            emit(RowValue{ static_cast<double>(binding->keyCode) });
        } else if (const auto* enumeration = std::get_if<EnumValue>(&value)) {
            emit(RowValue{ enumeration->value.c_str() });
        }
    }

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
