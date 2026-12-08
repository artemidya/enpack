# Анализ всех форков Deepnest + Deepnest-rs + DeepNest-AutoCAD

Дата: 2026-12-08. Ветка `arena/4cf01c57-enpack` (d8c69fb).

## 1. Что проверено

| Репо | Статус | Коммитов ahead | Последний | Язык | Суть |
|------|--------|----------------|-----------|------|------|
| **Jack000/Deepnest** оригинал (не в списке, но базовый) | архив 2018 | 0 | 2018-08-26 remove auth0 | JS 78%, C++ 1.5% (minkowski.cc) | Electron + SVGNest + C++ Minkowski (Boost.Polygon integer). 1 поток, 4 угла, gap/border, population/mutation. |
| **ramonxxl/Deepnest** | актуален | 1 | 2026-11-09 Fix SVG/DXF export locally correct sizes | JS 78% | +1 фикс экспорта — генерит файлы локально с правильными размерами. Остальное 2018. |
| **MFFHartmann/Deepnest** | CI-фик | 1 | 2026-11-03 Create makefile.yml failure | JS | Только CI `makefile.yml`, без логики. + preserve path colors (2018). |
| **devianpctek/Deepnest-fr** | локализация | 0 (up-to-date) | 2018-08-26 | JS | Французский, 10 коммитов, 2 тега, без функц. отличий. |
| **tiandiyiqi/Deepnest** | китайский живой | 16 | 2024-03-26 electron-config v2 + renovate.json | JS | + renovate, обновлён electron-config v2, 26 коммитов. Косметика, логика та же. |
| **zendzo/Deepnest-ZOM** | **самый полезный JS-форк** | 2 | 2026-11-09 browser mode + NC1 + part marks + profiling | JS 77%, PowerShell | + browser-server.js (без сборки аддона), NC1/DSTV импорт, экспорт марок, мультифайл batch, профилирование импорта. `node tools/browser-server.js`, `test-importers.js`, `run-browser-tests.ps1`, `AGENTS.md`. |
| **jackjsmith88/DeepnestReact** | мёртв | 0 | 2018-08-26 | JS | React-обёртка, 10 коммитов, без изменений ядра. |
| **capret/Deepnest-rs** | **единственный живой движок** | 8 ahead / 10 behind Jack000 | 2026-10-19 add language (EN/ZH) | Rust 100% (Iced 0.14) | Полный порт на Rust: `crates/nest` (CPU optimizer) отделён от `crates/app` (Iced). 1–32 ротации (16 контролов), NFP-кэш reuse, 8 parallel workers CPU, Quick 16 / Balanced 64 / Deep 256 бюджеты, SVG/DXF workflows, DXF units, rough approx, curve/endpoint tolerances, shared-line cutting при gap=0, validation, `cargo test 55`, `Clippy`, `cargo run --benchmark` JSON (coverage/sheets/utilization/fitness/timing/hits/misses), benchmark до GPU стадий, Obsidian dark canvas + Time spring 0.20s/0.25 bounce, localization. MIT. |
| **ieew/Deepnest-AutoCAD-Plugin DeepNest.Core** (упоминался ранее) | .NET 2025-26 | — | 2026 | C# | Чистый Core без AutoCAD: геометрия/NFP/GA/greedy, 27 тестов. Фиксы: JoinChains open-end counting, IsTrustworthy point-in-contour, LWPOLYLINE bulge порядок пар, Matrix3d A*B = B then A, mirror x->-x, gap via OuterNfp expand gap/2 + hole shrink, utilization сортировка 500 результатов, ContourBuilder/TessellatedPath/ArcTessellation. |

## 2. Что уже есть в NestEnpack (наши наработки, сохраняем)

- CPG PE64 DLL для CorelDRAW 27 x64 (AttachPlugin 0xb0580005, Events 0xb05800c5, SelectionChange 0x11 / OnPluginCommand 0x14 / OnUpdatePluginCommand 0x15, CommandID DirectEnpack)
- TryExtractTruePoly: `IVGShape.GetCurve -> IVGCurve.GetPolyline(0)` flatten + `GetCurveInfo` SafeArray 32B CurveElement (x,y,type,node,flags) -> Path64, с фолбэком на BBox если <3 точек
- Clipper2 1.3.0 STATIC (engine/offset/rectclip), scale 1000 (мм*1000 = int64), MinkowskiSum + Reverse(B) для NFP, Offset gap/2 для зазора, BooleanOp Intersections для коллизий
- Bottom-Left + NFP-кандидаты (вершины NFP) + lowest-gravity (y,x), генетика 40/50 elite 2, tournament 3, OX кроссовер, swap 10% + rotate 10%
- ApplyPlacements: Duplicate(0,0) + RotationAngle/ Set_RotationAngle + SetPositionEx(BottomLeft 5) / SetPosition / PositionX/Y fallback + лог C:\Temp\NestEnpack.log
- Диалог 540×300 Segoe UI -13 clean grid (а не 320×220), UseReferencePoint 5, Set_RotationAngle
- Zig 0.17.1 wrappers + windows.cmake, CMake Ninja, build/nesting -> deliverables/NestEnpackx64.cpg 662K (x86_64-windows-gnu)
- Баг-репорт 2026-12-04 «копии в том же положении» — диагностировали, что PositionX/Y не двигал, заменили на SetPosition; теперь hr логируются

## 3. Чего не хватает (пробелы vs лучшие идеи)

| Пробел | Откуда брать | Приоритет |
|--------|--------------|-----------|
| Нет NFP-кэша (каждый раз MinkowskiSum) | Deepnest-rs `NfpCache` Mutex<HashMap<String,Poly>> hits/misses, reuse 8 воркеров | P0 |
| Нет дырок/children (игла в дырку) | DeepNest.Core `children` + `isTrustworthy`, Deepnest-rs `Poly.children` | P0 |
| Сварка разомкнутых контуров (треугольники) | DeepNest.Core `JoinChains` + адаптивная сварка 2/5/10/20 + IsTrustworthy | P0 |
| Bulge/LWPOLYLINE парность | DeepNest.Core `ArcTessellation` | P1 |
| 1–32 угла, а у нас 4 чекбокса | Deepnest-rs 1–32, placement strategies | P1 |
| 1 поток, нет 8 воркеров | Deepnest-rs Rayon/Mutex, Deepnest background.js workers | P1 |
| Нет rough approx, curve/endpoint tolerances | Deepnest-rs settings 16 контролов | P1 |
| Gap неверно (просто Offset) | DeepNest.Core OuterNfp+gap/2, hole-gap/2 | P0 |
| Нет shared-line при gap=0 | Deepnest-rs + оригинал merges common lines | P2 |
| Порядок матриц Duplicate+Rotate+Translate ошибочен | DeepNest.Core Matrix3d A*B = B then A | P0 |
| Нет сортировок area-sorted/reversed/shuffled init | Deepnest-rs genetic roadmap | P1 |
| Нет валидации (дубли, лимиты копий, sheet count) | Deepnest-rs validation before publish/export | P1 |
| Нет benchmark JSON, покрытий | Deepnest-rs `cargo run -- --benchmark` | P2 |
| Нет NC1/DSTV, марок, профилирования импорта | ZOM fork (опционально для цеха) | P3 |

## 4. Вывод для Corel

- JS-форки (ramonxxl, MFFHartmann, fr, tiandiyiqi, React, ZOM) — **не пригодны для CPG**: требуют Node/Electron, 1 поток, нет кэша/дырок, 2018 ядро. ZOM полезен только идеями NC1/марок, но не движком.
- .NET Core (ieew) — **ценен идеями** (сварка, trustworthy, gap/2, mirror), но не запускается из Corel (нужен CLR). Берём паттерны в C++.
- **Rust Deepnest-rs — победитель по архитектуре**: отделённый `crates/nest`, тесты, кэш, 8 воркеров, 32 угла, валидация, benchmark. При этом MIT, собирается в `cdylib` без Node. Единственный путь «максимально круто» чтобы встроиться в Corel как DLL.

