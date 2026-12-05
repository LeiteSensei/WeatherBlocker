#include "RegionDB.h"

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
            const std::string name = editorID.empty() ? "(no EditorID)"s : editorID;
            return std::format("{}  [{} | {:06X}]", name, plugin, localID);
        }

        bool HasWeatherData(const RE::TESRegion* region)
        {
            if (!region->dataList) {
                return false;
            }
            for (auto* data : region->dataList->regionDataList) {
                if (data && data->GetType() == RE::TESRegionData::Type::kWeather) {
                    return true;
                }
            }
            return false;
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
            info.hasWeather = HasWeatherData(region);
            info.label = BuildLabel(info.editorID, info.plugin, info.localID);
            info.labelLower = ToLower(info.label);
            g_all.push_back(std::move(info));
        }

        std::ranges::sort(g_all, [](const RegionInfo& a, const RegionInfo& b) { return a.labelLower < b.labelLower; });

        const auto withWeather = std::ranges::count_if(g_all, [](const RegionInfo& r) { return r.hasWeather; });
        logger::info("Scanned {} regions ({} with weather data)", g_all.size(), withWeather);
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
