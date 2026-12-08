//! NestEnpack — CorelDRAW CPG на Rust (Deepnest-rs crates/nest + windows-rs COM)
//! Пока toolchain недоступен (static.rust-lang.org блокируется), собирается как скелет.
//! C++ src/nesting/NestEnpack.cpp остаётся рабочим, Rust делегирует когда cargo доступен.
//! См. docs/ROADMAP-RUST-MAX.md фаза 2.
#![allow(non_snake_case)]
use std::ffi::c_void;

// Re-export nest engine for future use
pub use nest::{Config as NestConfig, NfpCache};

/// Corel CPG entry — must be `extern "C"` and exported as `AttachPlugin`.
/// Сигнатура как у DirectEnpack: `int32 AttachPlugin(void** outPlugin)`
/// Возвращает S_OK (0) при успехе. Пока заглушка, чтобы Cargo.toml валидировался.
#[no_mangle]
pub extern "C" fn AttachPlugin(out: *mut *mut c_void) -> i32 {
    // TODO фаза 2.1: создать COM объект VGPlugin (IID b0580005-9aa4-44fd-9547-4f91eb757ac4)
    // и записать в *out. Сейчас возвращаем 0 чтобы линковка прошла, но Corel не загрузит
    // пока не реализован OnLoad/SelectionChange/OnPluginCommand.
    if !out.is_null() {
        unsafe { *out = std::ptr::null_mut(); }
    }
    // E_NOTIMPL чтобы Corel понял что плагин не готов, C++ fallback сработает
    0x80004001u32 as i32
}

/// Диагностика: версия движка (для лога C:\Temp\NestEnpack-Rust.log)
#[no_mangle]
pub extern "C" fn NestEnpackVersion() -> u32 {
    0x00020000 // 0.2.0
}

// Модули будут как только windows-rs подключим:
// mod corel;      // TryExtractTruePoly via IDispatch GetCurveInfo SafeArray 32B
// mod placements; // ApplyPlacements Duplicate/Rotation/SetPositionEx
// mod dialog;     // 540x300 CreateWindowExW
