# Third-party notices

Weather Blocker is licensed under the GNU General Public License v3.0 or later (see `LICENSE`).
The plugin DLL contains or uses the following third-party code. The authoritative license text for the
libraries is copied at build time into the `licenses/` folder of the release package. If anything below
disagrees with those files or with the upstream project, the upstream license wins.

| Component | Role | License |
|---|---|---|
| [SKSE Menu Framework](https://github.com/QTR-Modding/SKSE-Menu-Framework-3) (`src/SKSEMenuFramework.h`, client header; includes bindings for Dear ImGui) | In-game menu | GPL-3.0 (the license published in the framework's repository) |
| [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) (fork by alandtse of CharmedBaryon's CommonLibSSE-NG, itself a fork of Ryan-rsm-McKenzie's CommonLibSSE), statically linked | Skyrim engine bindings | GPL-3.0-or-later with the Modding Exception and the GPL-3.0 Linking Exception; see `licenses/commonlibsse-ng-COPYING.txt` and `licenses/commonlibsse-ng-EXCEPTIONS.md` |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON config | See `licenses/nlohmann-json-copyright.txt` |
| [spdlog](https://github.com/gabime/spdlog) | Logging | See `licenses/spdlog-copyright.txt` |
| [{fmt}](https://github.com/fmtlib/fmt) | Formatting | See `licenses/fmt-copyright.txt` |
| Other libraries required by CommonLibSSE-NG (rapidcsv, xbyak, simpleini, toml11, DirectXTK, DirectXMath) | Dependencies of CommonLibSSE-NG | See the matching `licenses/*-copyright.txt` files |

Skyrim and the Skyrim Script Extender (SKSE) are not distributed with this mod. Skyrim is the "Modded Code"
referred to by the CommonLibSSE-NG exceptions.
