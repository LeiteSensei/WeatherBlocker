#include "UI.h"

#include "Blocker.h"
#include "RegionDB.h"
#include "Settings.h"
#include "WeatherDB.h"

#include "SKSEMenuFramework.h"

namespace ImGui = ImGuiMCP;

namespace WB::UI
{
    namespace
    {
        Config      s_edit;               // copia editavel (so a thread de render mexe aqui)
        bool        s_loaded = false;
        bool        s_dirty = false;
        char        s_filter[128]{};
        int         s_selected = -1;      // indice em WeatherDB::All()
        bool        s_addTimed = false;
        std::string s_status;
        char        s_regionFilter[128]{};
        int         s_regionSelected = -1;   // indice em RegionDB::All()
        bool        s_regionOnlyWeather = true;
        bool        s_regionOnlySnowy = false;

        std::string ToLower(std::string s)
        {
            std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        std::string TimeStr(int minutes)
        {
            minutes = std::clamp(minutes, 0, 1439);
            return std::format("{:02}:{:02}", minutes / 60, minutes % 60);
        }

        void AddOrUpdateRule(const WeatherInfo& w, bool timed)
        {
            for (auto& r : s_edit.rules) {
                if (r.localID == w.localID && r.plugin == w.plugin) {
                    r.enabled = true;
                    r.allDay = !timed;
                    if (timed && r.windows.empty()) {
                        r.windows.push_back({});
                    }
                    s_dirty = true;
                    return;
                }
            }

            Rule r;
            r.plugin = w.plugin;
            r.localID = w.localID;
            r.label = w.label;
            r.enabled = true;
            r.allDay = !timed;
            if (timed) {
                r.windows.push_back({});
            }
            s_edit.rules.push_back(std::move(r));
            s_dirty = true;
        }

        // bits: 0 = Morning Star (jan) ... 11 = Evening Star (dez). Hemisferio norte, 3 meses por estacao.
        constexpr std::uint16_t kWinter = (1u << 11) | (1u << 0) | (1u << 1);
        constexpr std::uint16_t kSpring = (1u << 2) | (1u << 3) | (1u << 4);
        constexpr std::uint16_t kSummer = (1u << 5) | (1u << 6) | (1u << 7);
        constexpr std::uint16_t kAutumn = (1u << 8) | (1u << 9) | (1u << 10);

        constexpr const char* kMonthNames[12] = {
            "Morning Star (Jan)", "Sun's Dawn (Feb)", "First Seed (Mar)", "Rain's Hand (Apr)",
            "Second Seed (May)", "Midyear (Jun)", "Sun's Height (Jul)", "Last Seed (Aug)",
            "Hearthfire (Sep)", "Frostfall (Oct)", "Sun's Dusk (Nov)", "Evening Star (Dec)"
        };

        void DrawMonthEditor(Rule& r)
        {
            struct Preset { const char* name; std::uint16_t mask; };
            const Preset presets[] = { { "Winter", kWinter }, { "Spring", kSpring }, { "Summer", kSummer }, { "Autumn", kAutumn } };

            ImGui::TextDisabled("%s", "Season presets (tick/untick the 3 months of a season):");
            for (int p = 0; p < 4; ++p) {
                ImGui::PushID(100 + p);
                bool all = (r.monthMask & presets[p].mask) == presets[p].mask;
                if (ImGui::Checkbox(presets[p].name, &all)) {
                    r.monthMask = static_cast<std::uint16_t>(all ? (r.monthMask | presets[p].mask) : (r.monthMask & ~presets[p].mask));
                    s_dirty = true;
                }
                ImGui::PopID();
                if (p < 3) {
                    ImGui::SameLine();
                }
            }

            ImGui::TextDisabled("%s", "Months:");
            for (int m = 0; m < 12; ++m) {
                ImGui::PushID(m);
                bool on = ((r.monthMask >> m) & 1) != 0;
                if (ImGui::Checkbox(kMonthNames[m], &on)) {
                    r.monthMask = static_cast<std::uint16_t>(on ? (r.monthMask | (1u << m)) : (r.monthMask & ~(1u << m)));
                    s_dirty = true;
                }
                ImGui::PopID();
                if (m % 4 != 3) {
                    ImGui::SameLine(0.0f, 20.0f);
                }
            }

            if (r.monthMask == 0) {
                ImGui::TextColored(ImGui::ImVec4{ 1.0f, 0.7f, 0.2f, 1.0f }, "%s", "No month selected: this rule never blocks anything.");
            }
        }

        void AddRegionToRule(Rule& r, const RegionRef& ref)
        {
            for (const auto& g : r.regions) {
                if (g.localID == ref.localID && g.plugin == ref.plugin) {
                    return;
                }
            }
            r.regions.push_back(ref);
            s_dirty = true;
        }

        void DrawRegionEditor(Rule& r)
        {
            ImGui::PushID("regionEditor");

            RegionRef current;
            const bool hasCurrent = Blocker::GetCurrentRegion(current);
            std::string locationText;
            const bool hasLocation = Blocker::GetCurrentLocationText(locationText);

            if (hasCurrent) {
                ImGui::Text("Current region: %s", current.label.c_str());
                if (hasLocation) {
                    ImGui::TextDisabled("Near: %s", locationText.c_str());
                }
                if (const auto* info = RegionDB::Find(current.plugin, current.localID); info && !info->summary.empty()) {
                    ImGui::TextDisabled("Weathers here: %s", info->summary.c_str());
                }
            } else {
                ImGui::TextDisabled("%s", "Current region: (unknown - be outdoors in game)");
            }
            ImGui::BeginDisabled(!hasCurrent);
            if (ImGui::Button("Add current region")) {
                RegionRef ref = current;
                if (hasLocation) {
                    ref.label = locationText;  // apelido sugerido: o local onde voce esta (pode editar depois)
                }
                AddRegionToRule(r, ref);
            }
            ImGui::EndDisabled();

            // regioes ja adicionadas
            int removeRegion = -1;
            if (!r.regions.empty()) {
                ImGui::TextDisabled("%s", "Regions (type a name you will recognise, e.g. 'Winterhold snow'):");
            }
            for (std::size_t k = 0; k < r.regions.size(); ++k) {
                auto& g = r.regions[k];
                ImGui::PushID(1000 + static_cast<int>(k));

                // apelido editavel: o jogo nao guarda nomes de regioes, entao de um nome que voce reconheca
                char nameBuf[128];
                std::snprintf(nameBuf, sizeof(nameBuf), "%s", g.label.c_str());
                ImGui::SetNextItemWidth(280.0f);
                if (ImGui::InputText("##regionName", nameBuf, sizeof(nameBuf))) {
                    g.label = nameBuf;
                    s_dirty = true;
                }
                ImGui::SameLine();
                if (RegionDB::Find(g.plugin, g.localID)) {
                    ImGui::TextDisabled("[%s | %06X]", g.plugin.c_str(), g.localID);
                } else {
                    ImGui::TextDisabled("[%s | %06X]  not in current load order", g.plugin.c_str(), g.localID);
                }
                ImGui::SameLine();
                if (ImGui::Button("X")) {
                    removeRegion = static_cast<int>(k);
                }
                if (const auto* info = RegionDB::Find(g.plugin, g.localID); info && !info->summary.empty()) {
                    ImGui::TextDisabled("    weathers: %s", info->summary.c_str());
                }
                ImGui::PopID();
            }
            if (removeRegion >= 0) {
                r.regions.erase(r.regions.begin() + removeRegion);
                s_dirty = true;
            }
            if (r.regions.empty()) {
                ImGui::TextColored(ImGui::ImVec4{ 1.0f, 0.7f, 0.2f, 1.0f }, "%s", "No region added: this rule never blocks anything.");
            }

            // seletor de regioes
            const auto& all = RegionDB::All();
            ImGui::SetNextItemWidth(260.0f);
            ImGui::InputText("Region filter", s_regionFilter, sizeof(s_regionFilter));
            ImGui::Checkbox("Only regions with weather data", &s_regionOnlyWeather);
            ImGui::Checkbox("Only snowy regions", &s_regionOnlySnowy);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", "Regions that have at least one snow weather in their list.");
            }
            ImGui::TextDisabled("%s", "Tip: the filter also searches the weather names, e.g. type 'snow'.");
            const std::string filter = ToLower(s_regionFilter);

            if (ImGui::BeginListBox("##regions", ImGui::ImVec2{ -FLT_MIN, 140.0f })) {
                int shown = 0;
                for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                    if (s_regionOnlyWeather && !all[i].hasWeather) {
                        continue;
                    }
                    if (s_regionOnlySnowy && !all[i].hasSnow) {
                        continue;
                    }
                    if (!filter.empty() && all[i].labelLower.find(filter) == std::string::npos) {
                        continue;
                    }
                    if (shown++ >= 300) {
                        ImGui::TextDisabled("%s", "... type in the filter to narrow the list");
                        break;
                    }
                    ImGui::PushID(i);
                    const std::string entry = all[i].summary.empty() ? all[i].label : all[i].label + "  -  " + all[i].summary;
                    if (ImGui::Selectable(entry.c_str(), s_regionSelected == i)) {
                        s_regionSelected = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndListBox();
            }

            const bool hasSelection = s_regionSelected >= 0 && s_regionSelected < static_cast<int>(all.size());
            ImGui::BeginDisabled(!hasSelection);
            if (ImGui::Button("Add selected region")) {
                RegionRef ref;
                ref.plugin = all[s_regionSelected].plugin;
                ref.localID = all[s_regionSelected].localID;
                ref.label = all[s_regionSelected].label;
                AddRegionToRule(r, ref);
            }
            ImGui::EndDisabled();

            ImGui::SameLine();
            if (ImGui::Button("Add all snowy regions")) {
                for (const auto& info : all) {
                    if (info.hasSnow) {
                        RegionRef ref;
                        ref.plugin = info.plugin;
                        ref.localID = info.localID;
                        ref.label = info.label;
                        AddRegionToRule(r, ref);
                    }
                }
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", "Adds every region that has a snow weather. Handy for 'no rain in snowy areas'.");
            }

            ImGui::PopID();
        }

        void DrawWindowEditor(Rule& r)
        {
            int removeWindow = -1;

            for (std::size_t j = 0; j < r.windows.size(); ++j) {
                auto& w = r.windows[j];
                ImGui::PushID(static_cast<int>(j));

                int sh = w.startMin / 60, sm = w.startMin % 60;
                int eh = w.endMin / 60, em = w.endMin % 60;
                bool changed = false;

                ImGui::Text("From");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                changed |= ImGui::SliderInt("##sh", &sh, 0, 23, "%02d h");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                changed |= ImGui::SliderInt("##sm", &sm, 0, 59, "%02d m");
                ImGui::SameLine();
                ImGui::Text("to");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                changed |= ImGui::SliderInt("##eh", &eh, 0, 23, "%02d h");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f);
                changed |= ImGui::SliderInt("##em", &em, 0, 59, "%02d m");
                ImGui::SameLine();
                if (ImGui::Button("X")) {
                    removeWindow = static_cast<int>(j);
                }

                if (changed) {
                    w.startMin = sh * 60 + sm;
                    w.endMin = eh * 60 + em;
                    s_dirty = true;
                }

                ImGui::TextDisabled("    = %s -> %s%s", TimeStr(w.startMin).c_str(), TimeStr(w.endMin).c_str(),
                    w.startMin > w.endMin ? "  (crosses midnight)" : (w.startMin == w.endMin ? "  (whole day)" : ""));

                ImGui::PopID();
            }

            if (removeWindow >= 0) {
                r.windows.erase(r.windows.begin() + removeWindow);
                s_dirty = true;
            }

            if (r.windows.empty()) {
                ImGui::TextColored(ImGui::ImVec4{ 1.0f, 0.7f, 0.2f, 1.0f }, "%s", "No time window: this rule never blocks anything.");
            }

            if (ImGui::Button("+ Add time window")) {
                r.windows.push_back({});
                s_dirty = true;
            }
        }

        void DrawRules()
        {
            if (s_edit.rules.empty()) {
                ImGui::TextDisabled("%s", "No rules yet. Pick a weather above and add one.");
                return;
            }

            int removeRule = -1;

            for (std::size_t i = 0; i < s_edit.rules.size(); ++i) {
                auto& r = s_edit.rules[i];
                ImGui::PushID(static_cast<int>(i));

                const bool missing = WeatherDB::Find(r.plugin, r.localID) == nullptr;

                s_dirty |= ImGui::Checkbox("##enabled", &r.enabled);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", "Checked = this weather is blocked. Uncheck to allow it again (rule is kept).");
                }
                ImGui::SameLine();
                if (missing) {
                    ImGui::TextDisabled("%s  [not in current load order]", r.label.c_str());
                } else {
                    ImGui::Text("%s", r.label.c_str());
                }
                ImGui::SameLine();
                if (ImGui::Button("Remove")) {
                    removeRule = static_cast<int>(i);
                }

                ImGui::Indent();
                s_dirty |= ImGui::Checkbox("Block all day", &r.allDay);
                if (!r.allDay) {
                    DrawWindowEditor(r);
                }
                s_dirty |= ImGui::Checkbox("Only in certain months", &r.useMonths);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", "Combine with the time settings above: the rule applies only on the ticked months (in-game calendar).");
                }
                if (r.useMonths) {
                    DrawMonthEditor(r);
                }

                s_dirty |= ImGui::Checkbox("Only in certain regions", &r.useRegions);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", "The rule applies only while you are in one of the listed regions.\nTip: stand in the area you mean and press 'Add current region'.");
                }
                if (r.useRegions) {
                    DrawRegionEditor(r);
                }
                ImGui::Unindent();

                ImGui::Separator();
                ImGui::PopID();
            }

            if (removeRule >= 0) {
                s_edit.rules.erase(s_edit.rules.begin() + removeRule);
                s_dirty = true;
            }
        }

        void __stdcall Render()
        {
            if (!s_loaded) {
                s_edit = Settings::GetActive();
                s_loaded = true;
            }

            const auto& all = WeatherDB::All();

            // ---------------------------------------------------------------- General
            ImGui::SeparatorText("General");
            s_dirty |= ImGui::Checkbox("Enable Weather Blocker", &s_edit.modEnabled);
            s_dirty |= ImGui::Checkbox("Respect weather forced by quests / scripts / console", &s_edit.respectOverrides);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", "When ticked, nothing is changed while a script or quest holds the weather.\nUntick it to test with console commands.");
            }
            s_dirty |= ImGui::Checkbox("Instant switch (no fade from the blocked weather)", &s_edit.instantSwitch);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", "Unticked = uses the engine's accelerated transition instead.");
            }
            s_dirty |= ImGui::Checkbox("Show a notification when a weather is blocked", &s_edit.showNotification);
            ImGui::SetNextItemWidth(200.0f);
            s_dirty |= ImGui::SliderInt("Check interval (ms)", &s_edit.pollMs, 50, 1000);

            // ---------------------------------------------------------------- Add rule
            ImGui::SeparatorText("Add a weather rule");
            ImGui::Text("%d weathers found in the load order", static_cast<int>(all.size()));

            Blocker::CurrentWeather currentWeather;
            const bool hasCurrentWeather = Blocker::GetCurrentWeather(currentWeather);
            if (hasCurrentWeather) {
                ImGui::Text("Current weather: %s", currentWeather.label.c_str());
            } else {
                ImGui::TextDisabled("%s", "Current weather: (unknown - be outdoors in game)");
            }
            ImGui::BeginDisabled(!hasCurrentWeather);
            if (ImGui::Button("Select current weather in the list")) {
                if (const auto* info = WeatherDB::Find(currentWeather.plugin, currentWeather.localID)) {
                    s_selected = static_cast<int>(info - all.data());
                    std::snprintf(s_filter, sizeof(s_filter), "%s", info->editorID.c_str());
                }
            }
            ImGui::EndDisabled();

            ImGui::SetNextItemWidth(300.0f);
            ImGui::InputText("Filter", s_filter, sizeof(s_filter));
            const std::string filter = ToLower(s_filter);

            if (ImGui::BeginListBox("##weathers", ImGui::ImVec2{ -FLT_MIN, 200.0f })) {
                int shown = 0;
                for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                    if (!filter.empty() && all[i].labelLower.find(filter) == std::string::npos) {
                        continue;
                    }
                    if (shown++ >= 300) {
                        ImGui::TextDisabled("%s", "... type in the filter to narrow the list");
                        break;
                    }
                    ImGui::PushID(i);
                    if (ImGui::Selectable(all[i].label.c_str(), s_selected == i)) {
                        s_selected = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndListBox();
            }

            const bool hasSelection = s_selected >= 0 && s_selected < static_cast<int>(all.size());
            if (hasSelection) {
                ImGui::Text("Selected: %s", all[s_selected].label.c_str());
            } else {
                ImGui::TextDisabled("%s", "Selected: (none)");
            }

            ImGui::Checkbox("Only during a time window", &s_addTimed);

            ImGui::BeginDisabled(!hasSelection);
            if (ImGui::Button("Block selected weather")) {
                AddOrUpdateRule(all[s_selected], s_addTimed);
            }
            ImGui::SameLine();
            if (ImGui::Button("Use selected as fallback weather")) {
                s_edit.fallbackMode = 1;
                s_edit.fallbackPlugin = all[s_selected].plugin;
                s_edit.fallbackLocalID = all[s_selected].localID;
                s_edit.fallbackLabel = all[s_selected].label;
                s_dirty = true;
            }
            ImGui::EndDisabled();

            // ---------------------------------------------------------------- Rules
            ImGui::SeparatorText("Rules");
            DrawRules();

            // ---------------------------------------------------------------- Fallback
            ImGui::SeparatorText("Replacement weather");
            ImGui::TextWrapped("%s", "What to switch to when a blocked weather starts.");
            s_dirty |= ImGui::RadioButton("Automatic (previous weather, then default)", &s_edit.fallbackMode, 0);
            s_dirty |= ImGui::RadioButton("Always use this weather:", &s_edit.fallbackMode, 1);
            ImGui::SameLine();
            if (s_edit.fallbackLabel.empty()) {
                ImGui::TextDisabled("%s", "(none chosen)");
            } else {
                ImGui::Text("%s", s_edit.fallbackLabel.c_str());
            }

            // ---------------------------------------------------------------- Save
            ImGui::SeparatorText("Save");
            if (ImGui::Button("Save all")) {
                const bool ok = Settings::Apply(s_edit);
                s_status = ok ? "Saved and applied: " + Settings::Path().string()
                              : "Applied in memory, but writing the file FAILED (see WeatherBlocker.log)";
                s_dirty = false;
            }
            ImGui::SameLine();
            if (ImGui::Button("Reload from file")) {
                Settings::Init();
                s_edit = Settings::GetActive();
                s_status = "Reloaded from file";
                s_dirty = false;
            }
            if (s_dirty) {
                ImGui::SameLine();
                ImGui::TextColored(ImGui::ImVec4{ 1.0f, 0.8f, 0.2f, 1.0f }, "%s", "Unsaved changes");
            }
            if (!s_status.empty()) {
                ImGui::TextWrapped("%s", s_status.c_str());
            }
        }
    }

    void Register()
    {
        if (!GetMenuFrameworkModule()) {
            logger::warn("SKSE Menu Framework not found - the in-game menu is disabled (rules still load from the JSON file)");
            return;
        }

        SKSEMenuFramework::SetSection("Weather Blocker");
        SKSEMenuFramework::AddSectionItem("Settings", Render);
        logger::info("Menu registered in SKSE Menu Framework");
    }
}
