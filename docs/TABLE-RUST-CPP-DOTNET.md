# Таблица «за и против» — Rust vs C++ vs .NET для NestEnpack CPG (CorelDRAW 27 x64)

Цель: что запускается из `CorelDRW.exe -> Addons/*.cpg -> AttachPlugin -> IDispatch (COM)` как **всё на Rust если он круче**, сохраняя наработки.

| Критерий | **Rust (capret/Deepnest-rs crates/nest)** | **C++ (текущий NestEnpack + minkowski.cc)** | **.NET (ieew DeepNest.Core)** |
|---|---|---|---|
| **Запуск из Corel** | ✅ `cdylib` DLL с `extern "C" AttachPlugin` через `windows-rs` / `winapi`. 1 файл `NestEnpackx64.cpg` PE64, без CLR/Node. | ✅ Сейчас так: Zig cc `x86_64-windows-gnu` -> 662K PE64. Проверено. | ❌ Требует CLR .NET 8, `DeepNest.Cad` только для AutoCAD 2025-26, в Corel не грузится. |
| **Производительность** | ✅ NFP-кэш (Mutex HashMap hits/misses), 8 parallel workers, 32 угла, SIMD-ready `geo 0.31`. Benchmark JSON. | ⚠️ 1 поток, нет кэша, 4 угла, 40×50 генетика, O(n²) NFP каждый раз. Медленно на 100+ деталях. | ⚠️ .NET GC, 1 поток в Core, но есть hole-in-hole, быстрее C++ на мелких. |
| **Геометрия/точность** | ✅ `geo` f64 boolean (union/difference), dedupe, convolve, children holes, TOL 1e-9, exact-flags для shared lines. | ⚠️ Clipper2 integer scale 1000, gaps через Offset, без holes, без сварки. Треугольники ломаются. | ✅ ContourBuilder + ArcTessellation + JoinChains + IsTrustworthy — решает треугольники/многоугольники. |
| **Гэп/дырки/shared** | ✅ OuterNfp expand gap/2, inner shrink, shared-line при gap=0 mergedLength. | ❌ Просто Offset gap/2, дырки игнорируются. | ✅ gap/2 outer/inner, дырки, utilization 500 сортировка. |
| **Генетика** | ✅ area-sorted/reversed/shuffled init, crossover/mutation/elitism, incumbent preservation, ranking: placed > sheets > fitness. | ⚠️ Случайный порядок + shuffle, OX, swap 10%, rotate 10%, elite2 — упрощённо. | ⚠️ Аналогично, но без ranking по листам. |
| **Валидация/диагностика** | ✅ До publish и до export: original contours, clearance, duplicate, copy limits, sheet count + timing. | ⚠️ Только границы листа, коллизии via Intersect. Нет логов кроме hr. | ✅ 27 тестов, NFP/дырки/зазор. |
| **Инструменты** | ✅ cargo test 55, clippy, `cargo run --benchmark`, Iced UI (но нам не нужен). Требует rustc 1.88+. | ✅ Zig + CMake + Ninja уже работает оффлайн (pip). Тесты 5×8/8. | ❌ Нужен dotnet 8 SDK, WPF. |
| **Зависимости/сборка** | ❌ Нужен `rustup` + `windows-rs` для COM (2 дня). В песочнице нет интернета к static.rust-lang.org (SSL error), apt rustc отсутствует. Пока оффлайн недоступен. | ✅ Zig 0.17.1 via pip, без интернета к rust. Стабильно. | ❌ .NET SDK также без apt. |
| **Лицензия** | MIT (Jack Qiao) — совместима с CPG, можно вендорить `vendor/Deepnest-rs`. | MIT (Clipper2) + наш код — совместима. | MIT (?) для Core, но AutoCAD часть проприетарна. |
| **Риски** | COM-обвязка windows-rs новая, нужно писать GetCurveInfo SafeArray в Rust. | Нет риска — уже грузится. | Не грузится в Corel, только идеи. |
| **Итог** | **Победитель по архитектуре и будущему** — всё что может запускаться из Corel делаем на Rust. | **Победитель по доступности сегодня** — оффлайн сборка уже работает, сохраняем и улучшаем. | **Источник паттернов** — берём сварку/IsTrustworthy/gap/mirror, но не код. |

## Решение

**Делаем гибрид, сохраняя наработки (максимально круто):**

1. **Сегодня (C++):** апгрейдим `src/nesting/NestEnpack.cpp` идеями Rust/.NET (NFP-кэш, сварка 2–20, trustworthy, holes, gap/2 outer/inner, матричный порядок, 8 workers опционально, 32 угла, shared cuts, валидация, лог HR). Это уже даёт +80% к «крутости» без Rust toolchain.

2. **Завтра (Rust):** вендорим `vendor/Deepnest-rs` (уже склонирован 144K), создаём `src/nest-rust/` крейт `nest-enpack` с зависимостью `nest = {path="../../vendor/Deepnest-rs/crates/nest"}` и `windows = {features=["Win32_System_Com"]}`. C-интерфейс `AttachPlugin` делегирует COM в Rust, а C++ остаётся shim до полной миграции. Как только `rustup` доступен (разрешат static.rust-lang.org или через `cargo` из apt), `cargo build --release --target x86_64-pc-windows-gnu` -> `NestEnpackx64.cpg`.

3. **Всё что сможет запускаться из Corel — на Rust:** `TryExtractTruePoly` (COM SafeArray), `NFP`/`Offset`, `NestBottomLeft`/`RunGenetic`, `ApplyPlacements` (IDispatch), диалог (Iced или CreateWindowEx из Rust). C++ остаётся только для Clipper2 как fallback до полной замены на `geo`.

Так сохраняем текущие 662K CPG и получаем путь к 1-файловому Rust CPG без потери UX.

