#include "SettingRow.h"
#include "FloatSlider.h"

#include <charconv>

namespace OSFSettings
{
    void VisitSettingRow(const SettingDefinition& setting, const SettingValue& value, SettingRowSink sink)
    {
        const auto emit = [&](const char* name, RowValue field) { sink.field(sink.context, name, field); };
        const auto emitPreviews = [&](const char* name, std::span<const PreviewImage> images) {
            if (images.empty()) return;
            if (sink.previews) sink.previews(sink.context, name, images);
            else emit(name, images.front().path.c_str());
        };
        const auto emitInt = [&](const char* name, std::int64_t number) {
            char buffer[32];
            const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer) - 1, number);
            *end = '\0';
            emit(name, static_cast<const char*>(buffer));
        };
        emit("requiresRestart", setting.requiresRestart);
        emitPreviews("preview", setting.preview);
        if (const auto* boolean = std::get_if<BoolDefinition>(&setting.definition)) {
            emit("type", "bool");
            emit("value", std::get<bool>(value));
            emit("defaultValue", boolean->defaultValue);
            emit("editable", true);
            emitPreviews("previewFalse", boolean->previewFalse);
            emitPreviews("previewTrue", boolean->previewTrue);
        } else if (const auto* integer = std::get_if<IntDefinition>(&setting.definition)) {
            emit("type", "int");
            emitInt("value", std::get<std::int64_t>(value));
            emitInt("defaultValue", integer->defaultValue);
            if (integer->minimum) emitInt("minimum", *integer->minimum);
            if (integer->maximum) emitInt("maximum", *integer->maximum);
            // AS3 Number must preserve both bounds; BSSlider stores its range as uint32.
            const bool slider = integer->minimum && integer->maximum && *integer->minimum < *integer->maximum &&
                *integer->minimum >= -kMaxSafeInteger && *integer->maximum <= kMaxSafeInteger &&
                *integer->maximum - *integer->minimum <= 4294967295LL;
            emit("slider", slider);
            // Any non-fixed range can be edited by direct numeric entry, with or without a slider.
            emit("editable", !(integer->minimum && integer->maximum && *integer->minimum == *integer->maximum));
        } else if (const auto* floating = std::get_if<FloatDefinition>(&setting.definition)) {
            emit("type", "float");
            emit("value", std::get<double>(value));
            emit("defaultValue", floating->defaultValue);
            if (floating->minimum) emit("minimum", *floating->minimum);
            if (floating->maximum) emit("maximum", *floating->maximum);
            const auto slider = MakeFloatSlider(*floating);
            emit("slider", slider.has_value());
            emit("editable", !(floating->minimum && floating->maximum && *floating->minimum == *floating->maximum));
            emit("decimals", static_cast<double>(slider ? slider->decimals : -1));
            if (slider) {
                emit("sliderMinimum", static_cast<double>(slider->minimum));
                emit("sliderMaximum", static_cast<double>(slider->maximum));
                emit("sliderStep", static_cast<double>(slider->step));
                emit("sliderScale", static_cast<double>(slider->scale));
                emit("sliderSteps", static_cast<double>(slider->steps));
            }
        } else if (const auto* text = std::get_if<StringDefinition>(&setting.definition)) {
            emit("type", "string");
            emit("value", std::get<std::string>(value).c_str());
            emit("defaultValue", text->defaultValue.c_str());
            emit("maxLength", static_cast<double>(text->maxLength));
            emit("editable", true);
        } else if (const auto* binding = std::get_if<KeyDefinition>(&setting.definition)) {
            emit("type", "key");
            emit("value", static_cast<double>(std::get<KeyBinding>(value).keyCode));
            emit("defaultValue", static_cast<double>(binding->defaultValue.keyCode));
            emit("editable", true);
            emit("allowUnbound", binding->allowUnbound);
            emit("allowMouse", binding->allowMouse);
            if (!binding->contextualAction.empty()) {
                emit("contextualAction", binding->contextualAction.c_str());
                emit("gamepad", binding->gamepad);
                emit("alternateSlot", binding->alternate);
                emit("contextLabel", binding->contextLabel.c_str());
            }
        } else if (const auto* enumeration = std::get_if<EnumDefinition>(&setting.definition)) {
            emit("type", "enum");
            emit("value", std::get<EnumValue>(value).value.c_str());
            emit("defaultValue", enumeration->defaultValue.value.c_str());
            emit("editable", enumeration->options.size() > 1);
            if (sink.options && !enumeration->options.empty()) sink.options(sink.context, enumeration->options);
        }
    }
}
