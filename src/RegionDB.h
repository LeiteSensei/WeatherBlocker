#pragma once

namespace WB
{
    struct RegionInfo
    {
        std::string   plugin;
        std::uint32_t localID = 0;
        std::string   editorID;
        std::string   label;       // texto mostrado no menu
        std::string   labelLower;  // para o filtro
        bool          hasWeather = false;  // a regiao tem dados de clima
        bool          hasSnow = false;     // algum clima da regiao (com chance > 0) e de neve
        bool          hasRain = false;     // algum clima da regiao (com chance > 0) e de chuva
        std::string   summary;             // ex.: "SkyrimClearSnow(40), SkyrimOvercastSnow(30), +2 more"
    };

    namespace RegionDB
    {
        // Deve ser chamado depois de kDataLoaded (thread principal)
        void Scan();

        const std::vector<RegionInfo>& All();
        const RegionInfo* Find(const std::string& plugin, std::uint32_t localID);

        bool Describe(const RE::TESRegion* region, std::string& plugin, std::uint32_t& localID);
        std::string LabelOf(const RE::TESRegion* region);
    }
}
