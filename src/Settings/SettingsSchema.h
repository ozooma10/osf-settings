#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <vector>

#include "SettingValue.h"
#include "SettingsVersion.h"

namespace OSFSettings
{
    struct PreviewImage
    {
        static constexpr std::size_t MaxImages = 32;
        std::string path;
        std::string label;
    };

    struct BoolDefinition
    {
        bool defaultValue{};
        std::vector<PreviewImage> previewFalse;
        std::vector<PreviewImage> previewTrue;
    };

    struct IntDefinition
    {
        std::int64_t defaultValue{};
        std::optional<std::int64_t> minimum;
        std::optional<std::int64_t> maximum;
    };

    struct FloatDefinition
    {
        double defaultValue{};
        std::optional<double> minimum;
        std::optional<double> maximum;
        double step{ 0.1 }; // Editor increment; stored values need not lie on this grid.
    };

    struct EnumOption
    {
        std::string value;
        std::string label;
        std::vector<PreviewImage> preview;
    };

    struct EnumDefinition
    {
        EnumValue defaultValue;
        std::vector<EnumOption> options;
    };

    struct KeyDefinition
    {
        KeyBinding defaultValue;
        bool allowUnbound{ true };
        bool allowMouse{};
        std::string contextualAction;
        bool gamepad{};
        bool alternate{};
        std::string contextLabel;
    };

    struct StringDefinition
    {
        static constexpr std::uint32_t DefaultMaxLength = 256;
        static constexpr std::uint32_t MaxLength = 4096;
        std::string defaultValue;
        std::uint32_t maxLength{ DefaultMaxLength }; // UTF-8 bytes, excluding NUL.
    };

    struct HotkeyDefinition
    {
        std::string id;
        std::string label;
        std::optional<std::string> defaultKey; // Native key name; omitted means unbound.
        std::optional<std::string> menu; // Registered native menu name to show on release.
        std::string group; // Resolved display group; omitted declarations use the first group.
        // Contextual hotkeys only: the player-facing context name, and the key settings holding
        // the keyboard/mouse primary and alternate slots (controller slots add ".gamepad").
        std::string context;
        std::string bindingKey;
        std::string alternateKey;
        bool allowInDialogue{}; // Regular callback hotkeys only: remain active during DialogueMenu / ShipDialogueMenu.
    };

    struct ExternalMatcher;

    struct SettingCondition
    {
        std::string key;
        std::vector<SettingValue> values; // Empty only for an unavailable external reference.
        bool negate{};
        std::string comparison; // gt, gte, lt, lte. Empty for equality or membership.
        std::size_t branch{};   // Common predicates first (0), then consecutive anyOf alternatives.
        std::shared_ptr<const ExternalMatcher> external; // Original operand for provider changes.

        const char* ExternalMod() const;
        bool operator==(const SettingCondition&) const = default;
    };
    using Conditions = std::vector<SettingCondition>;

    struct ActionDefinition
    {
        std::string id;
        std::string label;
        std::string hint;
        std::string confirmation; // Empty means invoke without a confirmation dialog.
        std::string button;       // Verb on the row's button. Empty means the localized "Run".
        Conditions visibleWhen;
        Conditions enabledWhen;
        std::string disabledHint;
    };

    struct MenuDefinition
    {
        std::string id;
        std::string title;
        std::string description;
        std::string menu; // Registered native menu name; shown in the Launcher tab.
    };

    struct SettingDefinition
    {
        std::string key;
        std::string label;
        std::string hint;
        bool requiresRestart{};
        std::variant<BoolDefinition, IntDefinition, FloatDefinition, EnumDefinition, KeyDefinition, StringDefinition> definition;
        std::vector<PreviewImage> preview;
        Conditions visibleWhen;
        Conditions enabledWhen;
        std::string disabledHint;

        SettingValue DefaultValue() const;
    };

    bool IsValidModId(std::string_view id);
    // Validates and normalizes a Data-relative .dds preview path under textures/ or interface/.
    std::optional<std::string> NormalizePreviewPath(std::string_view path);
    // Non-empty ASCII letters, digits, underscores, or hyphens (action, hotkey, and language ids).
    bool IsValidIdentifier(std::string_view id);
    // Lowercases ASCII letters only, for case-insensitive identifier comparison.
    std::string FoldAscii(std::string_view text);
    // The controller setting that pairs with a contextual hotkey's keyboard/mouse setting.
    inline std::string GamepadKey(std::string_view key) { return std::string(key) + ".gamepad"; }
    bool IsValidString(std::string_view text, std::uint32_t maxLength);
    bool IsValidValue(const SettingDefinition& setting, const SettingValue& value);

    struct SettingsGroup
    {
        std::string id;
        std::string label;
        std::vector<std::variant<SettingDefinition, ActionDefinition>> controls;
        Conditions visibleWhen;
    };

    struct DependencyRequirement
    {
        std::optional<SettingsVersion> minimum; // Empty: any installed version satisfies it.
        bool optional{}; // Check the minimum only when the provider is installed.
        std::uint32_t nexusModId{}; // The consumer's link to the provider, used when the provider supplies none.
    };
    using DependencyVersions = std::map<std::string, DependencyRequirement>;

    struct ModSchema
    {
        std::string id;
        std::string title;
        std::string description;
        std::vector<SettingsGroup> groups;
        std::vector<HotkeyDefinition> hotkeys;
        std::vector<MenuDefinition> menus;
        std::optional<SettingsVersion> version; // This mod's own release; omitted means unknown.
        std::uint32_t nexusModId{};
        DependencyVersions dependencies; // Minimum versions keyed by settings mod id.
        std::string extends; // Settings mod id whose page shows this mod's controls; empty means its own.
        bool extendsOptional{}; // The host may be absent; this mod is then hidden instead of reported.
        std::string page; // Resolved page owner; equals id unless extends resolved to another mod.
        bool hidden{}; // Resolved: an optional extension whose host is not installed shows nowhere.
        bool hasExternalConditions{};
        std::vector<std::string> conditionWarnings;
        SettingDefinition* FindSetting(std::string_view key);
        const SettingDefinition* FindSetting(std::string_view key) const;
        ActionDefinition* FindAction(std::string_view actionId);
        const ActionDefinition* FindAction(std::string_view actionId) const;
        SettingValues DefaultValues() const;
    };

    // Owned by the store alongside a registered schema. Rebuild after replacing its groups.
    class SettingKeyIndex
    {
    public:
        void Build(const ModSchema& schema);
        std::size_t Size() const noexcept { return m_exact.size(); }
        const SettingDefinition* Find(const ModSchema& schema, std::string_view key) const;
        const SettingDefinition* FindFolded(const ModSchema& schema, std::string_view foldedKey, bool& ambiguous) const;
    private:
        struct Position
        {
            std::size_t group, control;
            const SettingDefinition& Get(const ModSchema& schema) const
            {
                return std::get<SettingDefinition>(schema.groups[group].controls[control]);
            }
        };
        std::vector<Position> m_exact;
        struct FoldedKey { std::string key; Position position; };
        std::vector<FoldedKey> m_folded;
    };

    struct GroupContribution
    {
        std::size_t modIndex;
        const SettingsGroup* group;
    };
    struct PageGroup
    {
        const ModSchema* page;
        std::string label;
        std::string source; // Set only when one contributor supplies the entire group.
        std::vector<GroupContribution> contributions;
    };
    // Each visible heading occurs once. Contributions borrow groups from the input snapshot.
    std::vector<PageGroup> BuildPageGroups(std::span<const ModSchema* const> schemas);
    // Points each schema's page at its extends host when that host is installed, visible and shows its own page
    // (its own extends is empty, or names a mod that is missing or hidden). Otherwise the schema keeps its own page.
    // A missing host is a dependency issue; a host that joins another mod's page is an extension issue.
    // An optional extension whose host is missing is hidden instead, and nothing is reported.
    void ResolvePages(std::span<ModSchema* const> schemas);
    // Indexes into schemas in load order, with each page owner followed by its contributors, so a page's own groups always come before the ones another mod added to it. 
    // Hidden schemas are left out.
    std::vector<std::size_t> PageOrder(std::span<const ModSchema* const> schemas);

    struct ModSettings
    {
        ModSchema schema;
        // File-backed records contain only saved choices. Service snapshots and runtime providers contain complete effective values.
        SettingValues values;
        std::optional<SettingValue> GetValue(std::string_view key) const;
        SettingValues ResolvedValues() const;
    };

    struct SettingsLoadError
    {
        std::filesystem::path file;
        std::string message;
        bool schema{}; // The schema file or directory failed, so the mod has no page.
        DependencyVersions dependencies; // Valid metadata survives unsupported controls/formats.
    };
}
