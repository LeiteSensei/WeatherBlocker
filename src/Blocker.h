#pragma once

#include "Settings.h"

namespace WB::Blocker
{
    // Regiao atual do ceu (a ultima vista em exterior). Retorna false se ainda desconhecida.
    bool GetCurrentRegion(RegionRef& out);

    // Nome do local onde o jogador esta (ex.: "Whiterun Stables (Whiterun Hold)"), vazio se desconhecido
    bool GetCurrentLocationText(std::string& out);

    // Clima que esta ativo agora (ultimo visto em exterior)
    struct CurrentWeather
    {
        std::string   plugin;
        std::uint32_t localID = 0;
        std::string   label;
    };
    bool GetCurrentWeather(CurrentWeather& out);

    // Inicia a thread de verificacao periodica (chamar depois de kDataLoaded)
    void Start();
}
