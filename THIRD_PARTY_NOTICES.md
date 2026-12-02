# Third-party notices

Weather Blocker is licensed under the GNU General Public License v3.0 or later (see `LICENSE`).
The plugin DLL contains or uses the following third-party code. The authoritative license text for the
libraries built through vcpkg is copied at build time into the `licenses/` folder of the release package
(`<library>-copyright.txt`). If anything below disagrees with those files or with the upstream project,
the upstream license wins.

| Component | Role | License |
|---|---|---|
| [SKSE Menu Framework](https://github.com/QTR-Modding/SKSE-Menu-Framework-3) (`src/SKSEMenuFramework.h`, client header; includes bindings for Dear ImGui) | In-game menu | GPL-3.0 (the license published in the framework's repository) |
| CommonLibSSE-NG (original CommonLibSSE by Ryan-rsm-McKenzie; NG work by CharmedBaryon and contributors) | Skyrim engine bindings, statically linked | Depends on the version; see `licenses/commonlibsse-ng-copyright.txt` in the release package. Many versions are GPL-3.0-or-later with a Modding Exception and a Linking Exception |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON config | See `licenses/nlohmann-json-copyright.txt` |
| [spdlog](https://github.com/gabime/spdlog) | Logging | See `licenses/spdlog-copyright.txt` |
| [{fmt}](https://github.com/fmtlib/fmt) | Formatting (dependency of spdlog / CommonLib) | See `licenses/fmt-copyright.txt` |
| [rapidcsv](https://github.com/d99kris/rapidcsv) | Dependency of CommonLibSSE-NG | See `licenses/rapidcsv-copyright.txt` |
| [xbyak](https://github.com/herumi/xbyak) | Dependency of CommonLibSSE-NG | See `licenses/xbyak-copyright.txt` |

Skyrim and the Skyrim Script Extender (SKSE) are not distributed with this mod. Skyrim is the "Modded Code"
referred to by the CommonLibSSE-NG exceptions.
