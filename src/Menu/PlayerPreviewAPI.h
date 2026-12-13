#pragma once
#include <cstdint>

// Experimental Steam 1.16.244 API. Register once at PostLoad. All text is
// UTF-8. Every pointer except the process-lifetime callback is borrowed.
namespace OSFSettings::Preview
{
    // World-space framing for one provider-owned, menu-only thumbnail.
    struct Thumbnail
    {
        float x, y, z, diameter;
        float rightX, rightY;
    };

    struct View
    {
        float x, y, z;   // world-space focus
        float azimuth;   // radians from +X toward +Y, looking in
        float width;     // visible width at focus, in metres
        bool marker;     // optional interactive point in the scene
        float markerX, markerY, markerZ;
        void (*placeThumbnail)(void* root, unsigned index, const Thumbnail& target) noexcept {};
    };

    struct Input
    {
        float value{}, orbit{}, zoom{ 1.F };
        bool expanded{};
        int command{};   // provider-defined button ID, 0 for no button
        float dx{}, dy{}; // marker drag in viewport widths, +right and +up
        int failedImage{}; // choice command whose DDS failed to load, or zero
    };

    struct Control
    {
        char label[112]{}, value[96]{};
        int primary{}, secondary{}; // button, or decrement/increment when secondary is set
        bool enabled{};
    };

    struct Choice
    {
        char label[192]{};
        int command{};
        bool selected{}, ready{}, failed{};
    };

    struct Picker
    {
        // The first control becomes a thumbnail selector when present.
        bool present{}, open{};
        int activeTab{}, page{}, pages{}, previous{}, next{}, close{};
        Control tabs[2]{};
        Choice choices[12]{};
    };

    struct Panel
    {
        char subject[192]{}, detail[192]{}, status[224]{}, help[160]{};
        Control controls[8]{};
        Picker picker{};
        // Optional Data-relative DDS paths, indexed like picker.choices.
        char images[12][257]{};
        // Optional action above the grid. Its value is a short status line.
        // While busy only the action and Back remain available.
        Control pickerAction{};
        bool pickerBusy{};
    };

    // Shared 1920x1080 stage geometry for the movie, camera and tile captures.
    // Keep pages aligned as the player scrolls. A single short list can use
    // the full area without reserving empty slots for later pages.
    struct GridLayout
    {
        unsigned columns{4}, rows{3};
        float left{124.F}, top{184.F}, scale{1.F};

        float CenterX(unsigned i) const { return left + (204.5F + 421.F*(i%columns))*scale; }
        float CenterY(unsigned i) const { return top + (94.F + 249.F*(i/columns))*scale; }
    };

    inline GridLayout Layout(const Panel& panel)
    {
        const auto& picker = panel.picker;
        if (!picker.open || picker.pages != 1 || *picker.tabs[0].label || *panel.pickerAction.label) return {};
        unsigned count = 0;
        for (const auto& item : picker.choices) if (*item.label) ++count;
        if (!count || count > 9) return {};
        const unsigned columns = count <= 3 ? count : count == 4 ? 2 : count <= 6 || count == 9 ? 3 : 4;
        const unsigned rows = (count + columns - 1) / columns;
        const float scale = count <= 2 ? 1.6F : count == 4 ? 1.4F : count <= 6 ? 1.25F : 1.F;
        return {columns, rows, 960.F - (421.F*columns - 12.F)*scale*0.5F,
            553.F - (249.F*rows - 9.F)*scale*0.5F, scale};
    }

    // Runs on menu ticks. Only attach owned objects to the private actor root.
    // A null root ends the session before the actor is released.
    using Frame = bool (*)(void* root, const char* key, const Input* input, View* view, Panel* panel) noexcept;

    struct Provider
    {
        Frame frame{};
        std::uint32_t apparelMask{};
        // Null title leaves the existing float inline. Otherwise display a
        // single expandable action in place of the listed setting rows.
        const char* title{};
        const char* hint{};
    };
    using Register = bool (*)(const char* mod, const char* const* keys, std::uint32_t count, const Provider* provider) noexcept;
    inline constexpr char Export[] = "OSFSettings_RegisterPlayerPreview5";
}
