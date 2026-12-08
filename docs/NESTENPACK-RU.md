# NestEnpack — фигурный нестинг для CorelDRAW 27 x64

Кнопка CPG как DirectEnpack. Прямоугольный лист, векторный контур реза, генетика 40×50, Bottom-Left Lowest-Gravity.

**Статус:** рабочий прототип 2 — AABB + генетика, фикс мерцания курсора (Invoke 0x11/0x14/0x15). Укладывает выделенные векторы на лист с учётом зазора/отступа и поворотов 0/90/180/270. Геометрия — bbox (SizeWidth/Height), не точный Minkowski NFP.

## Что исправили после репорта

- Плагин ловил **каждый** `Invoke` (смена выделения `0x11` → диалог на каждый клик) → курсор дрыгался `указатель/загрузка`, кнопки не было. Теперь фильтр:
  - `0x11 SelectionChange` → только `g_enabled = ActiveSelectionRange.Count>0`
  - `0x15 OnUpdatePluginCommand` → пишет `VARIANT_TRUE/FALSE` в `rgvarg[1]` если `CommandID=="NestEnpack"`
  - `0x14 OnPluginCommand` → проверяет `CommandID`, делает `BeginCommandGroup/Set_Unit/Set_ReferencePoint` → `DialogBoxIndirectParamW(owner)` → `EndCommandGroup/Refresh`
- `StartSession` использует `GetModuleHandleEx PIN` + `AddPluginCommand` + `CommandBars.Item(Standard).Controls.AddCustomButton` как оригинал.

Сборка: `CMake 3.20 + Zig 0.13.0 Clang 18.1.6` кросс `x86_64-windows-gnu`, `Clipper2 STATIC` (engine/offset/rectclip) + `NestEnpack SHARED .cpg /MT`.

## Установка (проверена после сброса)

Ты сбросил настройки → всё пропало. Делай так:

1. **Закрой все CorelDRAW 27**. Проверь `Ctrl+Shift+Esc → Подробности → CorelDRW.exe → Открыть расположение файла` — это твой `Programs64` (Graphics Suite vs Technical Suite).
2. Скопируй **только CPG**:
   ```
   deliverables/NestEnpackx64.cpg 446K 7a5c69f3…
   ```
   в
   ```
   C:\Program Files\Corel\CorelDRAW Graphics Suite 2023\Draw\GMS
   ```
   или `Programs64\Addons` рядом с твоим `CorelDRW.exe` (не оставляй два CPG с разными именами).
   Для быстрой проверки можно также кинуть остальные: `Bleedsx64.cpg`, `WEBP4CDRx64.cpg`, `SC_x64.8bf` — но тестируй по одному.

3. **Рабочее пространство с кнопкой** (после сброса):
   ```
   deliverables/New_export-DirectEnpack-SmartDepart-Bleeds-NestEnpack.cdws 559K 6560075a…
   ```
   Это `New_export-DirectEnpack-SmartDepart-Bleeds` + кнопка NestEnpack на `Standard` (`c2b44f69…`):
   - `item guidRef="fbe4ee41-d732-5c8e-b0c8-b873c6ce4b7e"` в `</toolbar>`
   - `itemData guid="fbe4ee41…" dynamicCommand="NestEnpack" dynamicCategory="ab489730-8791-45d2-a825-b78bbe0d6a5d" userCaption="Фигурный нестинг" icon="guid://2f884719…"`
   - иконка `content/icons/2f884719-fb6f-50d3-8cb8-5c98ab42a5c3.ico` 16×16 (N-диагональ)

   **Импорт:** `Окно → Рабочее пространство → Импорт рабочего пространства → Обзор → выбери этот .cdws → Импорт` (не заменяй единственную копию без бэкапа; выбери `Новое рабочее пространство`). Стандарт включена в экспорт.

   Если лень импортировать CDWS: `Настройка → Настройка → Команды → слева Плагины → перетащи "Фигурный нестинг" на Standard`.

4. Запусти Corel → выдели 2 прямоугольника → кнопка должна стать активной (до выделения серая) → клик → диалог `W/H/GAP/BORDER/GEN/POP` + чекбоксы `0/90/180/270` + `Старт/Стоп`.

Файл для установки: `deliverables/NestEnpackx64.cpg` 446K SHA256 `7a5c69f3bb0c2c53c61689bd7e77ee28e89d326fda0d4064889b6181fc1b4343` PE64 DLL `AttachPlugin` (x64).

## Проверка без Corel

```bash
cmake -S src/nesting -B build/nesting -G Ninja -DCMAKE_TOOLCHAIN_FILE=.tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/nesting
python3 -c "import pefile; pe=pefile.PE('build/nesting/NestEnpack.cpg'); print([s.name for s in pe.DIRECTORY_ENTRY_EXPORT.symbols])"
```

Должен показать `b'AttachPlugin'`, `0x8664`.

## Что правильно установлено — чек-лист

- [ ] `NestEnpackx64.cpg` в `Programs64\Addons` или `Draw\GMS` рядом с твоим `CorelDRW.exe` (один файл)
- [ ] Импортирован `...Bleeds-NestEnpack.cdws` → панель `Стандарт` содержит 4 кнопки (DirectEnpack, SmartDepart, Bleeds, NestEnpack)
- [ ] Без выделения кнопка серая, с выделением — кликабельна, без мерцания
- [ ] Диалог открывается, `Старт` → `Размещено 2 из 2`

Следующие шаги: `Get_Curve.GetCurveInfo → MinkowskiSum(A,-B) + IFP` для true-shape NFP.
