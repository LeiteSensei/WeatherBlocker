#include "Blocker.h"

#include "RegionDB.h"
#include "Settings.h"
#include "WeatherDB.h"

namespace WB::Blocker
{
    namespace
    {
        std::atomic_bool g_running{ false };
        std::atomic_bool g_pending{ false };
        std::atomic_int  g_pollMs{ 100 };

        // Estado usado so pela thread principal (dentro das tasks)
        std::uint64_t                s_version = ~0ull;
        Config                       s_cfg;
        std::vector<RE::TESWeather*> s_resolved;  // paralelo a s_cfg.rules
        RE::TESWeather*              s_fallback = nullptr;
        RE::TESWeather*              s_lastGood = nullptr;
        std::chrono::steady_clock::time_point s_lastAction{};
        bool                         s_loggedFirstRead = false;
        std::vector<std::vector<RE::TESRegion*>> s_resolvedRegions;  // paralelo a s_cfg.rules
        RE::TESRegion*               s_lastRegion = nullptr;

        RE::TESWeather* s_lastTrackedWeather = nullptr;
        std::mutex      g_weatherMutex;
        CurrentWeather  g_currentWeather;
        bool            g_hasWeather = false;

        const RE::BGSLocation* s_lastLocation = nullptr;
        std::string            g_locationText;

        std::mutex  g_regionMutex;
        RegionRef   g_currentRegion;
        bool        g_hasRegion = false;

        // A biblioteca nova nao traz mais RE::DebugNotification, entao chamamos a mesma funcao do jogo
        // (a que o Papyrus Debug.Notification usa) pelo Address Library: ID 52050 (SE) / 52933 (AE).
        void ShowNotification(const char* text)
        {
            using func_t = void (*)(const char*, const char*, bool);
            static REL::Relocation<func_t> func{ RELOCATION_ID(52050, 52933) };
            func(text, nullptr, true);
        }

        void RefreshConfig()
        {
            const auto version = Settings::Version();
            if (version == s_version) {
                return;
            }
            s_version = version;
            s_cfg = Settings::GetActive();
            g_pollMs = std::clamp(s_cfg.pollMs, 50, 1000);

            auto* dataHandler = RE::TESDataHandler::GetSingleton();

            s_resolved.assign(s_cfg.rules.size(), nullptr);
            s_resolvedRegions.assign(s_cfg.rules.size(), std::vector<RE::TESRegion*>{});
            s_fallback = nullptr;
            if (!dataHandler) {
                return;
            }

            for (std::size_t i = 0; i < s_cfg.rules.size(); ++i) {
                const auto& r = s_cfg.rules[i];
                s_resolved[i] = dataHandler->LookupForm<RE::TESWeather>(r.localID, r.plugin);
                for (const auto& g : r.regions) {
                    if (auto* region = dataHandler->LookupForm<RE::TESRegion>(g.localID, g.plugin)) {
                        s_resolvedRegions[i].push_back(region);
                    } else {
                        logger::warn("Region '{}' ({}|{:06X}) not found in current load order", g.label, g.plugin, g.localID);
                    }
                }
                if (!s_resolved[i]) {
                    logger::warn("Rule '{}' ({}|{:06X}) not found in current load order", r.label, r.plugin, r.localID);
                }
            }

            if (s_cfg.fallbackMode == 1 && !s_cfg.fallbackPlugin.empty()) {
                s_fallback = dataHandler->LookupForm<RE::TESWeather>(s_cfg.fallbackLocalID, s_cfg.fallbackPlugin);
            }

            logger::info("Config applied: {} rules, enabled={}", s_cfg.rules.size(), s_cfg.modEnabled);
        }

        int CurrentMonth(const RE::Calendar* calendar)
        {
            if (!calendar || !calendar->gameMonth) {
                return -1;
            }
            const int m = static_cast<int>(calendar->gameMonth->value);  // 0 = Morning Star
            return (m >= 0 && m < 12) ? m : -1;
        }

        bool RegionMatches(std::size_t ruleIndex, const RE::TESRegion* region)
        {
            if (!s_cfg.rules[ruleIndex].useRegions) {
                return true;
            }
            if (!region) {
                return false;
            }
            const auto& list = s_resolvedRegions[ruleIndex];
            return std::ranges::find(list, region) != list.end();
        }

        void TrackRegion(const RE::Sky* sky)
        {
            auto* region = sky->region;
            if (region == s_lastRegion) {
                return;
            }
            s_lastRegion = region;

            std::scoped_lock lock(g_regionMutex);
            if (!region) {
                g_hasRegion = false;
                return;
            }

            RegionRef ref;
            RegionDB::Describe(region, ref.plugin, ref.localID);
            ref.label = RegionDB::LabelOf(region);
            g_hasRegion = !ref.plugin.empty();
            g_currentRegion = ref;
            logger::info("Current region: {}", ref.label);
        }

        // Monta um nome legivel a partir da cadeia de locais do jogador:
        // o local mais especifico com nome e, entre parenteses, o mais geral (normalmente o hold)
        std::string BuildLocationText(const RE::BGSLocation* location)
        {
            std::string inner;
            std::string outer;
            int depth = 0;
            for (const auto* loc = location; loc && depth < 16; loc = loc->parentLoc, ++depth) {
                const char* name = loc->GetName();
                if (name && *name) {
                    if (inner.empty()) {
                        inner = name;
                    }
                    outer = name;
                }
            }
            if (inner.empty()) {
                return {};
            }
            if (outer == inner) {
                return inner;
            }
            return std::format("{} ({})", inner, outer);
        }

        void TrackLocation(const RE::PlayerCharacter* player)
        {
            const RE::BGSLocation* location = player->GetCurrentLocation();
            if (location == s_lastLocation) {
                return;
            }
            s_lastLocation = location;

            auto text = BuildLocationText(location);
            std::scoped_lock lock(g_regionMutex);
            g_locationText = std::move(text);
        }

        void TrackWeather(const RE::Sky* sky)
        {
            auto* weather = sky->currentWeather;
            if (weather == s_lastTrackedWeather) {
                return;
            }
            s_lastTrackedWeather = weather;

            std::scoped_lock lock(g_weatherMutex);
            if (!weather) {
                g_hasWeather = false;
                return;
            }

            CurrentWeather cw;
            WeatherDB::Describe(weather, cw.plugin, cw.localID);
            cw.label = WeatherDB::LabelOf(weather);
            g_hasWeather = !cw.plugin.empty();
            g_currentWeather = std::move(cw);
        }

        bool IsBlocked(const RE::TESWeather* weather, int nowMin, int month, const RE::TESRegion* region)
        {
            if (!weather) {
                return false;
            }
            for (std::size_t i = 0; i < s_cfg.rules.size(); ++i) {
                if (s_resolved[i] == weather && Settings::RuleActiveAt(s_cfg.rules[i], nowMin, month) && RegionMatches(i, region)) {
                    return true;
                }
            }
            return false;
        }

        RE::TESWeather* PickReplacement(const RE::Sky* sky, const RE::TESWeather* current, int nowMin, int month)
        {
            const auto usable = [&](RE::TESWeather* w) { return w && w != current && !IsBlocked(w, nowMin, month, sky->region); };

            if (s_cfg.fallbackMode == 1 && usable(s_fallback)) {
                return s_fallback;
            }
            if (usable(sky->lastWeather)) {
                return sky->lastWeather;
            }
            if (usable(s_lastGood)) {
                return s_lastGood;
            }
            if (usable(sky->defaultWeather)) {
                return sky->defaultWeather;
            }
            return nullptr;
        }

        void Tick()
        {
            RefreshConfig();

            // Acompanha a regiao atual (usada pelo botao "Add current region" do menu)
            if (auto* skyForRegion = RE::Sky::GetSingleton(); skyForRegion && skyForRegion->mode.get() == RE::Sky::Mode::kFull) {
                TrackRegion(skyForRegion);
                TrackWeather(skyForRegion);
                if (const auto* playerForLocation = RE::PlayerCharacter::GetSingleton()) {
                    TrackLocation(playerForLocation);
                }
            }

            if (!s_cfg.modEnabled || s_cfg.rules.empty()) {
                return;
            }

            auto* sky = RE::Sky::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* calendar = RE::Calendar::GetSingleton();
            if (!sky || !player || !calendar || !player->Is3DLoaded()) {
                return;
            }

            // So em exterior com ceu completo
            if (sky->mode.get() != RE::Sky::Mode::kFull) {
                return;
            }

            // Respeita clima forcado por quest/script
            if (s_cfg.respectOverrides && sky->overrideWeather) {
                return;
            }

            auto* current = sky->currentWeather;
            if (!current) {
                return;
            }

            const int nowMin = static_cast<int>(calendar->GetHour() * 60.0f) % 1440;

            // Diagnostico (util para testar em VR): registra a primeira leitura valida do ceu
            if (!s_loggedFirstRead) {
                s_loggedFirstRead = true;
                logger::info("First sky read OK: weather={} hour={:02}:{:02}", WeatherDB::LabelOf(current), nowMin / 60, nowMin % 60);
            }

            const int month = CurrentMonth(calendar);

            if (!IsBlocked(current, nowMin, month, sky->region)) {
                s_lastGood = current;
                return;
            }

            // Evita repetir a acao a cada tick se o motor demorar a aplicar
            const auto now = std::chrono::steady_clock::now();
            if (now - s_lastAction < 1500ms) {
                return;
            }
            s_lastAction = now;

            auto* replacement = PickReplacement(sky, current, nowMin, month);
            if (!replacement) {
                logger::warn("Weather {} is blocked but no replacement was found", WeatherDB::LabelOf(current));
                return;
            }

            logger::info("Blocked {} at {:02}:{:02} -> switching to {}",
                WeatherDB::LabelOf(current), nowMin / 60, nowMin % 60, WeatherDB::LabelOf(replacement));

            if (s_cfg.instantSwitch) {
                sky->ForceWeather(replacement, false);   // troca imediata
            } else {
                sky->SetWeather(replacement, false, true);  // transicao acelerada do motor
            }

            if (s_cfg.showNotification) {
                const auto text = std::format("Weather Blocker: {} blocked", WeatherDB::ShortName(current));
                ShowNotification(text.c_str());
            }
        }
    }

    bool GetCurrentWeather(CurrentWeather& out)
    {
        std::scoped_lock lock(g_weatherMutex);
        if (!g_hasWeather) {
            return false;
        }
        out = g_currentWeather;
        return true;
    }

    bool GetCurrentLocationText(std::string& out)
    {
        std::scoped_lock lock(g_regionMutex);
        if (g_locationText.empty()) {
            return false;
        }
        out = g_locationText;
        return true;
    }

    bool GetCurrentRegion(RegionRef& out)
    {
        std::scoped_lock lock(g_regionMutex);
        if (!g_hasRegion) {
            return false;
        }
        out = g_currentRegion;
        return true;
    }

    void Start()
    {
        if (g_running.exchange(true)) {
            return;
        }

        Settings::Init();

        std::thread([] {
            while (g_running.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(g_pollMs.load()));

                if (g_pending.exchange(true)) {
                    continue;  // tick anterior ainda nao rodou (ex.: loading screen)
                }

                SKSE::GetTaskInterface()->AddTask([] {
                    try {
                        Tick();
                    } catch (const std::exception& e) {
                        logger::error("Tick failed: {}", e.what());
                    }
                    g_pending = false;
                });
            }
        }).detach();

        logger::info("Blocker started");
    }
}
