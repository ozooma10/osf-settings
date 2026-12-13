#include "Menu/PlayerPreview.h"

#undef near
#undef far
#include "RE/A/Actor.h"
#include "RE/A/AIProcess.h"
#include "RE/B/BSInputEventUser.h"
#include "RE/I/IMenu.h"
#include "RE/U/UI.h"
#include "RE/M/MemoryManager.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiCamera.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiUpdateData.h"
#include "RE/P/PlayerCharacter.h"
#include "SFSE/Version.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace OSFSettings
{
    namespace
    {
        bool supported{};
        std::map<std::pair<std::string, std::string>, Preview::Row> rows;

        // MenuPaperDoll / BSMenu3D layouts from Xenobiology's CreatureStage (Steam 1.16.244).
        // Leave CreateMenuActor and CopyPlayerInventory entirely to the game.
        struct Scene
        {
            std::byte pad00[0x18];
            RE::NiCamera* camera;
            std::byte pad20[0x14];
            std::uint8_t composite;
        };
        struct SceneDesc
        {
            float scale{ 1.0F }, fov{};
            const void* name{}; // pooled BSFixedString entry, not the character buffer
            std::uint32_t color{ 0xFFFFFF }, flags{};
        };
        static_assert(sizeof(SceneDesc) == 0x18 && offsetof(Scene, composite) == 0x34);

        std::uintptr_t Scenes(RE::IMenu& menu)
        {
            return reinterpret_cast<std::uintptr_t>(&menu) + 0x98;
        }

        // Sample the menu actor before the provider adds any props. A skeleton
        // alone was enough to display a floating helmet in the first prototype.
        void LogApparel(RE::NiAVObject* root, const Preview::MenuApparel& apparel)
        {
            std::vector<RE::NiAVObject*> objects{ root };
            unsigned meshes{};
            std::string sample;
            for (std::size_t i = 0; i < objects.size(); ++i) {
                auto* object = objects[i];
                if (auto* node = object->GetAsNiNode()) {
                    for (std::uint16_t j = 0; j < node->childrenSize; ++j) {
                        if (auto* child = node->children[j]) objects.push_back(child);
                    }
                } else if (object->GetAsBSGeometry()) {
                    ++meshes;
                    if (sample.size() < 320 && object->name.c_str()) {
                        if (!sample.empty()) sample += ", ";
                        sample += object->name.c_str();
                    }
                }
            }
            REX::INFO("[PlayerPreview] apparel={:#x} requested={:#x} actor meshes={} [{}]",
                apparel.visible, apparel.requested, meshes, sample);
        }

        bool FrameCamera(Scene& scene, RE::NiAVObject* root, const Preview::View& view, const Preview::Input& input, Preview::Result& result)
        {
            auto& camera = *scene.camera;
            const auto& f = camera.viewFrustum;
            const float tx = (f.right - f.left) * 0.5F, ty = (f.top - f.bottom) * 0.5F;
            if (!(tx > 0 && ty > 0 && view.width > 0)) return false;
            // Match the opening in the ShowAll 1920x1080 movie.
            const float unit = std::min(tx / 960.F, ty / 540.F);
            const auto& picker = result.panel.picker;
            const bool grid = input.expanded && picker.present && picker.open;
            const float width = input.expanded ? 920.F : 464.F;
            const float centerX = grid ? 960.F : input.expanded ? 1336.F : 1656.F;
            const float centerY = grid ? 540.F : input.expanded ? 528.F : 643.F;
            const float distance = std::clamp(grid ? 0.92F / (1920.F * unit) : view.width / (width * unit * input.zoom), 0.45F, 10.F);
            const float az = view.azimuth + (grid ? 0.F : input.orbit);
            const RE::NiPoint3 forward{ -std::cos(az), -std::sin(az), 0 };
            const RE::NiPoint3 up{ 0, 0, 1 };
            const RE::NiPoint3 right{ forward.y, -forward.x, 0 };
            // Stay in the doll's lighting at torso height, just beside its silhouette.
            RE::NiPoint3 focus{ view.x, view.y, view.z };
            if (grid) focus = focus - right * 0.94F + up * 0.24F;
            const auto pos = focus - (forward + right * ((centerX - 960.F) * unit) - up * ((centerY - 540.F) * unit)) * distance;
            if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) return false;
            if (input.expanded && picker.present && view.placeThumbnail) {
                // Match the transparent apertures in PlayerViewPanel and PlayerViewPicker.
                // Keep the small selector in front of the doll even at high zoom.
                const auto layout = Preview::Layout(result.panel);
                const float depth = grid ? distance : std::min(0.55F, distance * 0.45F);
                for (unsigned i = 0; i < (grid ? 12u : 1u); ++i) {
                    if (!picker.choices[i].ready || result.panel.images[i][0]) continue;
                    const float x = grid ? layout.CenterX(i) : 192.F;
                    const float y = grid ? layout.CenterY(i) : 178.F;
                    const auto center = pos + (forward + right * ((x - 960.F) * unit) - up * ((y - 540.F) * unit)) * depth;
                    // Match each tile's sight line, including the off-axis selector.
                    const float horizontal = (x - 960.F) * unit;
                    const auto tileRight = (right - forward * horizontal) * (1.F / std::sqrt(1.F + horizontal * horizontal));
                    view.placeThumbnail(root, i, {center.x, center.y, center.z,
                        (grid ? 188.F * layout.scale : 113.F) * depth * unit, tileRight.x, tileRight.y});
                }
            }
            if (input.expanded && !grid && view.marker) {
                const auto d = RE::NiPoint3{ view.markerX, view.markerY, view.markerZ } - pos;
                const float depth = d.x * forward.x + d.y * forward.y;
                if (depth > 0.05F) {
                    result.markerX = 960.F + (d.x * right.x + d.y * right.y) / (depth * unit);
                    result.markerY = 540.F - d.z / (depth * unit);
                }
            }
            camera.viewFrustum.near = 0.05F;
            camera.local.rotate[0] = { forward.x, forward.y, forward.z, 0.F };
            camera.local.rotate[1] = { up.x, up.y, up.z, 0.F };
            camera.local.rotate[2] = { right.x, right.y, right.z, 0.F };
            camera.local.translate = pos;
            camera.local.scale = 1.F;
            alignas(16) RE::NiUpdateData data{};
            static_assert(sizeof(data) == 0x60 && offsetof(RE::NiUpdateData, flags) == 0x38);
            auto* cam = &camera;
            std::memcpy(reinterpret_cast<std::byte*>(&data) + 8, &cam, sizeof(cam));
            data.flags = 1;
            camera.UpdateWorldData(&data);
            camera.Update(&data);
            static REL::Relocation<void (*)(Scene*)> refresh{ REL::ID(130596) };
            refresh(&scene);
            return true;
        }
    }

    struct PlayerPreview::Doll
    {
        std::byte pad00[0x60];
        Scene* scene;
        std::byte pad68[0x48];
        RE::Actor* actor;
        std::byte padB8[0xC];
        std::uint8_t state;
        std::byte padC5[0xEB];
    };

    void PlayerPreview::EnableForRuntime(const REL::Version& version)
    {
        supported = version == SFSE::RUNTIME_SF_1_16_244;
    }

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview2(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept
    {
        if (!supported || !mod || !*mod || !keys || !count || count > 32 || !provider ||
            !provider->frame || provider->apparelMask > 31) return false;
        try {
            decltype(rows) additions;
            for (std::uint32_t i = 0; i < count; ++i) {
                if (!keys[i] || !*keys[i] || PlayerPreview::Find(mod, keys[i])) return false;
                Preview::Row row{ provider->frame, provider->apparelMask, provider->title ? provider->title : "",
                    provider->hint ? provider->hint : "" };
                row.folded = i && !row.title.empty();
                if (!additions.emplace(std::make_pair(mod, keys[i]), std::move(row)).second) return false;
            }
            rows.merge(additions);
            return true;
        } catch (...) {
            return false;
        }
    }

    // v3 appends fields to the host-owned View and Panel. The v2 registration
    // stays valid for providers that only write the original prefix.
    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview3(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept
    {
        return OSFSettings_RegisterPlayerPreview2(mod, keys, count, provider);
    }

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview4(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept
    {
        return OSFSettings_RegisterPlayerPreview2(mod, keys, count, provider);
    }

    extern "C" __declspec(dllexport) bool OSFSettings_RegisterPlayerPreview5(
        const char* mod, const char* const* keys, std::uint32_t count, const Preview::Provider* provider) noexcept
    {
        return OSFSettings_RegisterPlayerPreview2(mod, keys, count, provider);
    }

    const Preview::Row* PlayerPreview::Find(const std::string& mod, const std::string& key)
    {
        const auto row = rows.find({ mod, key });
        return row == rows.end() ? nullptr : &row->second;
    }

    bool Preview::PanelInput::Observe(const RE::InputEvent& event, bool canMove, Clock::time_point now)
    {
        using Device = RE::InputEvent::DeviceType;
        using Type = RE::InputEvent::EventType;
        const bool pad = event.deviceType == Device::kGamepad;
        if (pad && event.eventType == Type::kThumbstick) {
            const auto& stick = static_cast<const RE::ThumbstickEvent&>(event);
            constexpr int rightStick = 0x0C;
            constexpr float deadZone = 0.22F;
            const float length = std::hypot(stick.x, stick.y);
            const bool active = std::isfinite(length) && length > deadZone;
            if (active) m_gamepad = true;
            if (stick.idCode != rightStick) return false;
            m_x = m_y = 0;
            if (active && canMove) {
                const float amount = (std::min(length, 1.F) - deadZone) / (1.F - deadZone);
                // Slow near the centre for fine placement. Full tilt crosses a third of the view per second.
                const float speed = amount * amount / (3.F * length);
                m_x = stick.x * speed;
                m_y = stick.y * speed;
                m_sample = now;
            }
            return canMove;
        }
        if (pad && event.eventType == Type::kDeviceConnect) {
            m_gamepad = false;
        } else if (event.eventType == Type::kButton) {
            const auto& button = static_cast<const RE::ButtonEvent&>(event);
            if (button.value <= 0.15F || button.heldDownSecs > 0) return false;
            if (pad || event.deviceType == Device::kKeyboard || event.deviceType == Device::kMouse)
                m_gamepad = pad;
        } else if (event.deviceType == Device::kMouse && event.eventType == Type::kMouseMove) {
            const auto& mouse = static_cast<const RE::MouseMoveEvent&>(event);
            if (mouse.deltaX || mouse.deltaY) m_gamepad = false;
        }
        if (!m_gamepad) m_x = m_y = 0;
        return false;
    }

    void Preview::PanelInput::Move(Input& input, bool canMove, Clock::time_point now)
    {
        const float dt = std::chrono::duration<float>(now - m_frame).count();
        m_frame = now;
        if (!canMove || !input.expanded || now - m_sample > std::chrono::milliseconds(100)) {
            m_x = m_y = 0;
            return;
        }
        if (input.command || input.dx || input.dy) return;
        const float seconds = std::clamp(dt, 0.F, 0.05F);
        input.dx = m_x * seconds;
        input.dy = m_y * seconds;
    }

    bool PlayerPreview::ObserveInput(const RE::InputEvent& event)
    {
        std::scoped_lock lock(m_selectionLock);
        return m_controls.Observe(event, m_result.marker, Preview::PanelInput::Clock::now());
    }

    Preview::Result PlayerPreview::Select(std::string mod, std::string key, Preview::Input input)
    {
        const auto* row = Find(mod, key);
        std::scoped_lock lock(m_selectionLock);
        if (row != m_selection.row || input.expanded != m_selection.input.expanded) {
            ++m_selection.generation;
            m_events.clear();
            m_result = {};
        }
        input.zoom = std::clamp(input.zoom, 0.5F, 2.F);
        if (row && input.expanded && (input.command || input.dx || input.dy) && m_result.ready) {
            if (!input.command && !m_events.empty() && !m_events.back().command) {
                m_events.back().dx += input.dx;
                m_events.back().dy += input.dy;
            } else if (m_events.size() < 64) {
                m_events.push_back(input);
            }
            m_result.busy = true;
        }
        input.command = 0;
        input.dx = input.dy = 0;
        m_selection = { row, std::move(key), input, m_selection.generation };
        auto result = m_result;
        result.gamepad = m_controls.Gamepad();
        m_result.changed = false;
        return result;
    }

    void PlayerPreview::Release(RE::IMenu& menu)
    {
        if (m_active) m_active(nullptr, nullptr, nullptr, nullptr, nullptr);
        if (m_attached) {
            static REL::Relocation<void (*)(std::uintptr_t)> clear{ REL::ID(91357) };
            clear(Scenes(menu));
        }
        if (m_doll) {
            // Engine scalar deleting destructor drops the cell, actor and scene.
            using Destroy = void* (*)(Doll*, std::uint32_t);
            (*reinterpret_cast<Destroy**>(m_doll))[0](m_doll, 1);
            REX::INFO("[PlayerPreview] released");
        }
        m_active = nullptr;
        m_doll = nullptr;
        m_attached = false;
        m_wait = 0;
        m_readyFrames = 0;
    }

    void PlayerPreview::Close(RE::IMenu& menu)
    {
        {
            std::scoped_lock lock(m_selectionLock);
            m_selection = {};
            m_result = {};
            m_controls = {};
            m_events.clear();
        }
        Release(menu);
    }

    void PlayerPreview::Fail(RE::IMenu& menu, const char* reason)
    {
        REX::WARN("[PlayerPreview] {} (state {})", reason, m_doll ? int(m_doll->state) : -1);
        m_failed = true;
        Release(menu);
        std::scoped_lock lock(m_selectionLock);
        if (m_generation == m_selection.generation) m_result = { false, true };
    }

    void PlayerPreview::Tick(RE::IMenu& menu)
    {
        Selection selection;
        {
            std::scoped_lock lock(m_selectionLock);
            selection = m_selection;
        }
        if (m_generation != selection.generation) {
            m_generation = selection.generation;
            m_failed = false;
        }
        if (m_active && (!selection.row || m_active != selection.row->frame)) Release(menu);
        if (!selection.row || m_failed) return;
        auto* ui = RE::UI::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->parentCell || !ui || ui->IsMenuOpen("MainMenu") || ui->IsMenuOpen("LoadingMenu"))
            return Fail(menu, "requires loaded player");
        if (!m_doll) {
            static_assert(sizeof(Doll) == 0x1B0 && offsetof(Doll, actor) == 0xB0 && offsetof(Doll, state) == 0xC4);
            const auto record = REL::ID(909458).address();
            const auto* cell = *reinterpret_cast<RE::TESForm**>(record + 0x48);
            if (!cell || cell->GetFormType() != RE::FormType::kCELL) return Fail(menu, "missing render cell");
            auto* manager = RE::MemoryManager::GetSingleton();
            auto* memory = manager ? manager->Allocate(sizeof(Doll), 16, false) : nullptr;
            if (!memory) return Fail(menu, "allocation failed");
            m_name = "OSFSettingsPlayerPreview";
            SceneDesc desc{};
            std::memcpy(&desc.name, &m_name, sizeof(desc.name));
            std::memset(memory, 0, sizeof(Doll));
            static REL::Relocation<void* (*)(void*, std::uintptr_t, void*, SceneDesc*, std::uint8_t)> create{ REL::ID(91208) };
            create(memory, record, nullptr, &desc, std::uint8_t{});
            m_doll = static_cast<Doll*>(memory);
            m_active = selection.row->frame;
            REX::INFO("[PlayerPreview] started for {}", selection.key);
        }
        static REL::Relocation<void (*)(Doll*)> update{ REL::ID(91213) };
        update(m_doll);
        auto* actor = m_doll->actor;
        auto* scene = m_doll->scene;
        // Primary vfptr installed by CreateMenuActor (91215), not an Actor
        // or PlayerCharacter. Check before touching any menu-only fields.
        static const auto menuActorTable = REL::ID(442273).address();
        if (actor && (actor == player || *reinterpret_cast<const std::uintptr_t*>(actor) != menuActorTable))
            return Fail(menu, "expected a separate menu actor");
        RE::NiPointer<RE::NiAVObject> root;
        if (actor && m_doll->state >= 2) {
            const auto loaded = actor->loadedData.LockRead();
            if (*loaded) root = (*loaded)->data3D;
        }
        if (m_doll->state != 3 || !actor || !scene || !scene->camera) {
            ++m_wait;
            if (actor && m_doll->state == 2) {
                static_assert(offsetof(RE::Actor, actorState2) == 0xFC);
                const auto load = actor->actorState2 & 7u;
                if (m_wait == 15 || m_wait == 120 || m_wait == 360) {
                    REX::INFO("[PlayerPreview] frame={} load={} root={} scene={} camera={}",
                        m_wait, load, bool(root), bool(scene), bool(scene && scene->camera));
                }
                // On reopening, the worker can leave the actor at 2 even with
                // a complete skeleton. Advance only our private doll, never the
                // actor's shared load flags. The native update already ran above.
                if (Preview::SkeletonReady(load, root && root->GetObjectByName(RE::BSFixedString("C_Hips")), m_readyFrames)) {
                    REX::INFO("[PlayerPreview] completing private doll with skeleton, load={}", load);
                    m_doll->state = 3;
                }
            }
            if (m_wait > 600) Fail(menu, "load timed out");
            return;
        }
        if (!root) return Fail(menu, "missing menu skeleton");
        if (!m_attached) {
            // MenuPaperDoll::Update (91213) compares MenuActor::GetMask
            // (91206) to the requested mask, updates the private process and
            // calls ApplyApparelVisibility. Let it do that on the next tick.
            if (!actor->currentProcess || !actor->currentProcess->middleHigh)
                return Fail(menu, "missing menu actor process");
            auto& apparel = *reinterpret_cast<Preview::MenuApparel*>(actor);
            if (!apparel.Request(selection.row->apparelMask)) {
                if (++m_wait > 600) Fail(menu, "apparel visibility timed out");
                return;
            }
            LogApparel(root.get(), apparel);
        }
        Preview::View view{};
        Preview::Result result{};
        {
            std::scoped_lock lock(m_selectionLock);
            if (m_selection.generation != selection.generation) return;
            if (!m_events.empty()) {
                selection.input = m_events.front();
                m_events.pop_front();
            }
            m_controls.Move(selection.input, m_result.marker, Preview::PanelInput::Clock::now());
        }
        if (!m_active(root.get(), selection.key.c_str(), &selection.input, &view, &result.panel))
            return Fail(menu, "provider unavailable");
        if (!m_attached) {
            static REL::Relocation<void (*)(std::uintptr_t, Scene**)> push{ REL::ID(44195) };
            static REL::Relocation<void (*)(Doll*)> clearColor{ REL::ID(91212) };
            push(Scenes(menu), &m_doll->scene);
            clearColor(m_doll);
            scene->composite = 1;
            m_attached = true;
            REX::INFO("[PlayerPreview] menu actor ready, {} frames", m_wait);
        }
        if (!FrameCamera(*scene, root.get(), view, selection.input, result)) return Fail(menu, "invalid camera");
        result.ready = true;
        result.marker = selection.input.expanded && view.marker && !result.panel.picker.open;
        std::scoped_lock lock(m_selectionLock);
        if (m_selection.generation == selection.generation) {
            result.busy = !m_events.empty();
            result.changed = !m_result.ready || m_result.changed ||
                std::memcmp(&result.panel, &m_result.panel, sizeof(result.panel)) != 0;
            m_result = result;
        }
    }
}
