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
        float orbit{}, zoom{ 1.F };
        bool expanded{};
        int command{};   // provider-defined button ID, 0 for no button
        float dx{}, dy{}; // marker drag in viewport widths, +right and +up
        int failedImage{}; // choice command whose DDS failed to load, or zero
    };

    // The host compares Panel bytewise. Keep alignment gaps initialized.
    struct Control
    {
        char label[112]{}, value[96]{};
        int primary{}, secondary{}; // button, or decrement/increment when secondary is set
        bool enabled{};
        std::uint8_t reserved[3]{};
    };

    struct Choice
    {
        char label[192]{};
        char image[257]{}; // Optional Data-relative DDS path.
        std::uint8_t reserved[3]{};
        int command{};
        bool selected{}, ready{}, failed{};
        std::uint8_t tail{};
    };

    struct Picker
    {
        bool open{}, busy{};
        std::uint8_t reserved[2]{};
        int page{}, pages{}, previous{}, next{}, close{};
        Choice choices[12]{};

        // An empty grid still shows rebuild status. A closed picker needs a selected card.
        bool Visible() const { return open || choices[0].label[0]; }
    };

    struct Panel
    {
        char subject[192]{}, detail[192]{}, status[224]{}, help[160]{};
        Control controls[8]{};
        Picker picker{};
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
        if (!picker.open || picker.pages != 1) return {};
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
    using Frame = bool (*)(void* root, const Input* input, View* view, Panel* panel) noexcept;

    struct Provider
    {
        Frame frame{};
        std::uint32_t apparelMask{};
        // A title groups settings into one expandable row. Omit it for a standalone action.
        const char* title{};
        const char* hint{};
    };
    using Register = bool (*)(const char* mod, const char* const* keys, std::uint32_t count, const Provider* provider) noexcept;
    inline constexpr char Export[] = "OSFSettings_RegisterPlayerPreview";
}
