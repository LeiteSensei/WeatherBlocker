#include "RegionDB.h"

#include "WeatherDB.h"

namespace WB::RegionDB
{
    namespace
    {
        std::vector<RegionInfo> g_all;

        std::string ToLower(std::string s)
        {
            std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        std::string BuildLabel(const std::string& editorID, const std::string& plugin, std::uint32_t localID)
        {
            if (editorID.empty()) {
                // o jogo normalmente nao guarda o EditorID de regioes na memoria
                return std::format("Region {:06X}  [{}]", localID, plugin);
            }
            return std::format("{}  [{} | {:06X}]", editorID, plugin, localID);
        }

        // Le a lista de climas da regiao: marca hasWeather/hasSnow/hasRain e monta um resumo legivel
        void AnalyzeWeather(const RE::TESRegion* region, RegionInfo& info)
        {
            if (!region->dataList) {
                return;
            }

            for (auto* data : region->dataList->regionDataList) {
                if (!data || data->GetType() != RE::TESRegionData::Type::kWeather) {
                    continue;
                }

                info.hasWeather = true;
                auto* weatherData = static_cast<RE::TESRegionDataWeather*>(data);

                struct Entry
                {
                    std::string   name;
                    std::uint32_t chance;
                };
                std::vector<Entry> entries;

                for (auto* type : weatherData->weatherTypes) {
                    if (!type || !type->weather) {
                        continue;
                    }
                    const auto* weather = type->weather;
                    if (type->chance > 0) {
                        info.hasSnow = info.hasSnow || weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow);
                        info.hasRain = info.hasRain || weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy);
                    }
                    entries.push_back({ WeatherDB::ShortName(weather), type->chance });
                }

                std::ranges::sort(entries, [](const Entry& a, const Entry& b) { return a.chance > b.chance; });

                constexpr std::size_t kMaxShown = 4;
                for (std::size_t i = 0; i < entries.size() && i < kMaxShown; ++i) {
                    if (!info.summary.empty()) {
                        info.summary += ", ";
                    }
                    info.summary += std::format("{}({})", entries[i].name, entries[i].chance);
                }
                if (entries.size() > kMaxShown) {
                    info.summary += std::format(", +{} more", entries.size() - kMaxShown);
                }
                break;  // uma regiao tem um bloco de clima
            }
        }
    }

    bool Describe(const RE::TESRegion* region, std::string& plugin, std::uint32_t& localID)
    {
        if (!region) {
            return false;
        }
        plugin.clear();
        localID = 0;

        // Forms criados em runtime (FormID 0xFFxxxxxx) nao tem plugin de origem.
        // Chamar GetLocalFormID() neles desreferencia um ponteiro nulo e derruba o jogo.
        const auto* file = region->GetFile(0);
        if (!file) {
            return false;
        }
        plugin = std::string(file->GetFilename());
        localID = region->GetLocalFormID();
        return true;
    }

    std::string LabelOf(const RE::TESRegion* region)
    {
        if (!region) {
            return "(none)";
        }
        std::string plugin;
        std::uint32_t local = 0;
        Describe(region, plugin, local);
        const char* edid = region->GetFormEditorID();
        return BuildLabel(edid ? edid : "", plugin, local);
    }

    void Scan()
    {
        g_all.clear();

        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            logger::error("TESDataHandler not available, cannot scan regions");
            return;
        }

        for (auto* region : dataHandler->GetFormArray<RE::TESRegion>()) {
            if (!region) {
                continue;
            }

            RegionInfo info;
            if (!Describe(region, info.plugin, info.localID)) {
                continue;
            }
            const char* edid = region->GetFormEditorID();
            info.editorID = edid ? edid : "";
            AnalyzeWeather(region, info);
            info.label = BuildLabel(info.editorID, info.plugin, info.localID);
            info.labelLower = ToLower(info.label + " " + info.summary);
            g_all.push_back(std::move(info));
        }

        std::ranges::sort(g_all, [](const RegionInfo& a, const RegionInfo& b) { return a.labelLower < b.labelLower; });

        const auto withWeather = std::ranges::count_if(g_all, [](const RegionInfo& r) { return r.hasWeather; });
        const auto snowy = std::ranges::count_if(g_all, [](const RegionInfo& r) { return r.hasSnow; });
        logger::info("Scanned {} regions ({} with weather data, {} snowy)", g_all.size(), withWeather, snowy);
    }

    const std::vector<RegionInfo>& All()
    {
        return g_all;
    }

    const RegionInfo* Find(const std::string& plugin, std::uint32_t localID)
    {
        for (const auto& r : g_all) {
            if (r.localID == localID && r.plugin == plugin) {
                return &r;
            }
        }
        return nullptr;
    }
}
