# Roadmap — NestEnpack «максимально круто» на Rust, сохраняя наработки (CorelDRAW 27 x64)

Статус: `arena/4cf01c57-enpack` d8c69fb, Zig 0.17.1 + CMake Ninja уже собирает 662K CPG. Rust крейт вендорирован `vendor/Deepnest-rs` (MIT). Сеть песочницы пока блокирует `static.rust-lang.org` и `deb.debian.org`, поэтому Rust toolchain ставим как только разблокируют, а C++ улучшаем сейчас.

## Фаза 0 — Анализ (done 2026-12-08)

- [x] Проверка 7 форков + Deepnest-rs + .NET Core — см. `docs/ANALYSIS-DEEPNEST-ALL.md`
- [x] Таблица Rust vs C++ vs .NET — `docs/TABLE-RUST-CPP-DOTNET.md` — Rust победил по архитектуре, C++ по доступности оффлайн
- [x] Вендоринг `vendor/Deepnest-rs` (depth 1, 144K, 8 ahead)

## Фаза 1 — C++ Hotfix «всё на Rust идеи в C++» (1–2 дня, без Rust, сохраняя наработки)

**Цель:** закрыть баг «копии в том же положении» и поднять качество на 80% теми же средствами Zig.

1. **Welding ladder + trustworthy** (из .NET `JoinChains`/`IsTrustworthy`):
   - `TryExtractTruePoly`: пробовать `GetPolyline(0)` flatten, затем `GetCurveInfo` SafeArray; если разомкнут — сварка допусками `2,5,10,20` (расстояние между последней и первой точкой < tol -> замкнуть), удаление дубликатов <0.05мм.
   - `IsTrustworthy`: площадь >100, `PointInPolygon` проверка (центроид внутри), не путать внутреннюю дырку с деталью. Логи в `C:\Temp\NestEnpack.log`.

2. **Правильный gap/hole** (из .NET `OuterNfp`/`InnerNfp` + Rust `Poly.children`):
   - В `NestBottomLeft`: `rotExpanded = OffsetPaths64({rotPoly}, cfg.gap/2)`, `placedAbs = OffsetPaths64({absPoly}, gap/2)`. Для дырок: детектить `IsPositive` (outer ccw), `children` = holes, при коллизии проверять `PointInPolygon(outer)` и `outside holes`.

3. **NFP-кэш** (из Rust `NfpCache`):
   - `struct NfpCache { unordered_map<string, Paths64> outer; mutex; atomic hits/misses; }` — ключ `A{id}B{id}Arot{}Brot{}`, хранить `MinkowskiSum(pa, Reverse(pb), true)`. Переиспользовать между поколениями и между запусками диалога.

4. **1–32 угла + воркеры** (из Rust settings):
   - Расширить `TConfig`: `vector<double> allowedAngles` (вычисляется из 4 чекбоксов + опционально `IDC_ROT_CUSTOM` 1–32), `int workers=4` (1–8), `double mutationRate=0.1`, `double cuttingWeight`, `double tolerance`, `bool sharedCuts` (gap==0).
   - `RunGenetic`: инициализация area-sorted + reversed + shuffled (как в Rust), tournament 3, elite 2, OX + rotate mutation, 8 workers через `std::async`/`thread_pool` с fallback на 1.

5. **Матрицы + ApplyPlacements фикс** (из .NET `Matrix3d`):
   - Порядок: `Duplicate(0,0)` -> `Set_RotationAngle` (вокруг центра, с `ReferencePoint 5` BottomLeft) -> `SetPositionEx(5, x,y)` -> лог hrP/hrR. Проверить `GetIDsOfNames` для `SetPositionEx`/`SetPosition`/`RotationAngle`. Добавить `IsRectangular` быстрый путь (AABB без NFP).

6. **Валидация + лог** (из Rust `validation`):
   - Перед publish: проверить clearance, duplicate instances, copy limits, sheet count, placedArea. После genetic — сортировка результатов по `placed > sheets > fitness` (как в Rust), топ-500.

7. **Диалог** оставить 540×300, добавить поля `workers`, `mutation`, `tolerance` скрытые (по умолчанию 4,0.1,1e-9) — не ломает UI.

**Критерий готовности:** `cmake -S src/nesting -B /tmp/build_nest -G Ninja -DCMAKE_TOOLCHAIN_FILE=.tools/windows.cmake && cmake --build` -> `NestEnpackx64.cpg` 680–720K, pe `0x8664`, `AttachPlugin` export, лог показывает `hr=0` и `x/y` совпадают с `pl.x/pl.y`.

## Фаза 2 — Rust скелет (параллельно, не ломает C++)

**Цель:** подготовить «всё на Rust» чтобы как разблокируют сеть — 1 команда сборки.

1. Создать `src/nest-rust/Cargo.toml`:

```toml
[package]
name = "nest-enpack"
version = "0.2.0"
edition = "2021"
rust-version = "1.88"

[lib]
name = "nest_enpack"
crate-type = ["cdylib"]

[dependencies]
nest = { path = "../../vendor/Deepnest-rs/crates/nest" }
windows = { version = "0.58", features = ["Win32_System_Com","Win32_UI_WindowsAndMessaging","Win32_Graphics_Gdi","Win32_System_Ole"] }
```

2. `src/nest-rust/src/lib.rs` — `#[no_mangle] pub extern "C" fn AttachPlugin(out: *mut *mut c_void) -> i32` реализует `VGPlugin` (IID b0580005...), `OnLoad(IDispatch*)`, `StartSession`, `StopSession`, `OnUnload`, обработчики 0x11/0x14/0x15, вызывает `nest::place_parts` (через `nest::Config` + `NfpCache`).

3. `src/nest-rust/src/corel.rs` — `TryExtractTruePoly` на `windows-rs`: `GetIDsOfNames("Curve")` -> `GetPolyline(0)` -> `GetCurveInfo` -> SafeArray (VT_ARRAY|VT_VARIANT, byref) -> `Vec<CurveElement>` 32B (x,y,type,node,flags), welding ladder, IsTrustworthy.

4. `src/nest-rust/src/placements.rs` — `ApplyPlacements`: `Duplicate(0,0.0)` -> `RotationAngle` PUT -> `SetPositionEx(5)` -> `SetPosition` fallback, логи `%TEMP%\NestEnpack-Rust.log`.

5. `src/nest-rust/build.rs` — если `target==windows-gnu` — линк `ole32 oleaut32 uuid`.

6. Интеграция: `src/nesting/CMakeLists.txt` остаётся fallback; новая цель `cargo build --release --target x86_64-pc-windows-gnu -p nest-enpack` -> `target/.../nest_enpack.dll` -> переименовать в `deliverables/NestEnpackx64-Rust.cpg`. CI шаг пробует cargo, если нет rustc — пропускает, но C++ артефакт уже есть.

## Фаза 3 — Полный перенос (когда Rust toolchain доступен)

- Удалить `libs/CPP/Clipper2` из сборки, заменить на `nest::clip::{union,difference}` (geo 0.31).
- Удалить `NestEnpack.cpp` генетику, оставить только `VM`-обвязку или вообще удалить — Rust `genetic.rs` делает всё.
- Диалог переписать на `crates/app` Iced или оставить `CreateWindowExW` из Rust (windows-rs) 540×300.
- `cargo test --workspace` 55 тестов + `cargo run -p deepnest-app -- --benchmark job.deepnest` JSON.
- Подписать CPG, обновить `deliverables/NestEnpackx64.cpg` (Rust 1.2–2MB, stripped).

## Фаза 4 — Фичи «круто» (опционально, из ZOM + Deepnest-rs)

- NC1/DSTV импорт (ZOM), part marks экспорт
- Rough approximation для сложных частей (SVG scale, DXF units)
- Occupancy masks, top-K, overlap-minimization, irregular sheets (roadmap stage 3-5)
- Benchmark корпус + profiling NFP/placement/memory

## Как проверить (каждый раз пока не заработает)

```bash
pip install cmake ninja ziglang --break-system-packages
cmake -S src/nesting -B /tmp/build_nest -G Ninja -DCMAKE_TOOLCHAIN_FILE=$PWD/.tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/build_nest -j4
ls -lh /tmp/build_nest/NestEnpack.cpg && file /tmp/build_nest/NestEnpack.cpg
# когда Rust доступен:
cargo --version # 1.88+
cargo test --workspace
cargo run -p deepnest-app -- --benchmark
cargo build --release --target x86_64-pc-windows-gnu -p nest-enpack
cp target/x86_64-pc-windows-gnu/release/nest_enpack.dll deliverables/NestEnpackx64.cpg
```

Повторять `cmake --build` до зелёного, коммитить `git add src/nesting/NestEnpack.cpp src/nest-rust vendor/Deepnest-rs docs/* deliverables/NestEnpackx64.cpg && git commit -m "NestEnpack: фаза1+2..."`.

