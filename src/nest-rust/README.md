# nest-enpack (Rust)

CorelDRAW Technical Suite 27 x64 CPG на Rust — обвязка `vendor/Deepnest-rs/crates/nest` (NFP кэш, 1–32 угла, 8 воркеров) + `windows-rs` COM (`IDispatch`, `SafeArray`).

Пока offline (песочница блокирует `static.rust-lang.org`) — это скелет, собирается когда `rustc 1.88+` появится. C++ `src/nesting/NestEnpack.cpp` остаётся рабочим.

Сборка когда Rust доступен:

```bash
cargo build --release --target x86_64-pc-windows-gnu -p nest-enpack
cp target/x86_64-pc-windows-gnu/release/nest_enpack.dll deliverables/NestEnpackx64-Rust.cpg
```

См. `../../docs/ROADMAP-RUST-MAX.md` фаза 2-3.
