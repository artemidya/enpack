# DirectEnpack — полный разбор, чтобы докрутить фигурный нестинг

Дата: 2026-12-09. Ветка `arena/4cf01c57-enpack`. Баг: «ничего кроме копий» + «вылет если габарит < выделения».

## 1. Что делает DirectEnpack (прямоугольный)

Исходник: `upstream/x64/DirectEnpackx64.asm` (FASM PE64 CPG, ~928 строк) + `upstream/x64/CorelDraw.inc` (COM интерфейсы).

**Идея:** упаковка **прямоугольников** (не фигур!) на прямоугольный лист с зазором, на основе статьи *Greedy Algorithm with Forward-Looking Strategy* (researchgate). Многопоток (до 256 потоков, `MAX_THREADS`), `GetSystemInfo` → `dwNumberOfProcessors`.

### Структуры

- `TConfiguration` — состояние упаковки одного потока:
  `BestPackCount/BestPack`, `PackedRectsCount/PackedRects`, `UnpackedRectsCount/UnpackedRects`, `MaxArea/Area`, `CandidateRectsCount/CandidateRects`, `ConcaveCornersCount/ConcaveCorners`, `ConvexCornersCount/ConvexCorners`, `PackHeight/BestHeight`
- `TCorner {x,y,type}` — concave/convex углы, тип 16 вариантов (`case` таблица)
- `TSize {Width,Height,Angle,ShapeIndex}` — прямоугольник + поворот 0/90° (`Angle` 0 или 90, два `TSize` на один `Shape`)
- `TCandidate {Left,Bottom,Right,Top,Shape,HalfPerimeter,Angle,UnpackedRectIndex}` — кандидат на постановку

### Поток

1. **COM старт:** `AttachPlugin` → `IPluginVMT {OnLoad,StartSession,StopSession,OnUnload,Invoke}`. `Invoke` ловит `SelectionChange=0x11` (обновляет `Enabled` по `ActiveSelectionRange.Count`), `OnPluginCommand=0x14` (сверяет `CommandID=="DirectEnpack"`), `OnUpdatePluginCommand=0x15` (пишет `Enabled` в `rgvarg[1]`). `StartSession` создаёт `MAX_THREADS` событий/потоков `Search`, регистрирует `AddPluginCommand`, кнопку `Standard.Controls.AddCustomButton` с иконкой `.ico` (или `.bmp` для <17.4).

2. **Диалог:** `OnPluginCommand` → `ActiveDocument.BeginCommandGroup`/`Unit=cdrMillimeter`/`ReferencePoint=cdrBottomLeft`, `ActiveWindow.Handle` → `DialogBoxIndirectParamW(MainDlg,DialogFunc)`. `DialogFunc` читает `Width/Height` (поля 1,2), `Span` (поле 3, зазор), чекбоксы «Перемешать» и «Рамка», `BreakPacking` флаг. Кнопка OK → `CreateThread(Pack)`.

3. **Pack (главный поток):**
   - `GetSystemInfo` → `ThreadCount = min(MAX_THREADS, dwNumberOfProcessors)`
   - `CorelApp.ActiveSelectionRange` → `Selection`, `Origin`=`Selection.GetPosition`, `ShapesCount`, прогрессбар `PBM_SETRANGE32`
   - Масштаб: `SCALE_FACTOR=0.0762` (из `dbl_00762`), `RCP_SCALE_FACTOR=1/0.0762`. `Width/Height` (из диалога) умножаются на `SCALE_FACTOR` → int (0.0762 мм на единицу). `Span` добавляется к каждому `SizeWidth/SizeHeight` (`addpd xmm0,dqword[buf]`), потом `* SCALE_FACTOR` → int. Так зазор входит в размер прямоугольника.
   - **Память:** на каждый поток `VirtualAlloc` блок: `PackedRects = ShapesCount²*8*sizeof.TCandidate`, `BestPack`, `Concave/Convex`, `UnpackedRects`, `CandidateRects`. `Cxx` — массив `MAX_THREADS` конфигураций.
   - **Извлечение:** для каждого `IVGShape` (`Selection.Item[varInt]`), `Set_RotationAngle 0`, `Get_SizeWidth/Height` → `buf`, `+Span` → `*SCALE_FACTOR` → `TSize.Width/Height`, `Angle=0` и копия с `Angle=90` (переставлены Width/Height). `ShapeIndex` — индекс в массиве `Shapes` (выделен на стеке `rsp` с `framebytes`).
   - **Перемешка:** если чекбокс, `rdtsc` → `mul edx` → `div ShapesCount` → swap `TSize` парами.
   - **Упаковка:** `ConcaveCorners={0,0,type=1}` один угол слева-снизу, `FindCandidates` → `C.CandidateRects`, `C.MaxArea=0`. Цикл `RectPack`:
     - Рассылает `InThreadEvents` всем потокам, `WaitForMultipleObjects(OutThreadEvents)`.
     - `FindBest` — выбирает поток с `max(Area+BestHeight)`.
     - Если найден: **сначала сдвигает все фигуры вправо** за лист: `Width+UNPACKED_OFFSET` → `SetPosition(Origin.x + scaled, Origin.y)` — чтобы очистить лист. Затем **ставит BestPack**: для каждого `Candidate` в `BestPack` → `Set_RotationAngle(Angle)` + `SetPosition(Origin + Left*RCP_SCALE_FACTOR, Origin + Bottom*RCP_SCALE_FACTOR)`. `Set_Unit`/`ReferencePoint` уже выставлены. Прогрессбар `PBM_STEPIT`, `COREL_REFRESH` → `CorelApp.Refresh`, `WM_SETTEXT` с `wsprintfW "%d из %d, высота %d"`.
     - `PlaceRect` — фиксирует `BestPack` в `C.PackedRects`, обновляет `Concave/Convex`, `FindCandidates` для следующей итерации.
     - Если не найдено — `NotFound`.
   - Выход когда `CandidateRectsCount==0`.
   - **Рамки:** если `DrawFrames`, для каждого `BestPack` → `Layer.CreateRectangle(Left,Top,Right,Bottom...)` → `Outline.Set_Width 0.0762` (сверхтонкий).
   - **Освобождение:** `Release` всех `Shapes`, `VirtualFree` всех конфигов, `PostMessage WM_CLOSE`.

### Алгоритм упаковки (детально)

- `AddCorner(xmm0 x,y, rsi C)`: по координатам `x,y` проверяет коллизию с `PackedRects` и границами `C.size[0/1]`, классифицирует в `concave` (7 вариантов) или `convex` (3) или игнор.
- `PlaceRect(rcx Candidate, rsi C)`: добавляет кандидата в `PackedRects`, увеличивает `Area` (`(Right-Left)*(Top-Bottom)`), уменьшает `UnpackedRectsCount` на 2 (удаляет обе ориентации одного Shape), обновляет `PackHeight`, сбрасывает `Concave/Convex` и пересоздаёт их из всех углов `PackedRects`.
- `FindCandidates(rsi C)`: для каждого `ConcaveCorner` и каждого `UnpackedRect` считает `Candidate.Left=Corner.x * mult.x`, `Bottom=Corner.y * mult.y` (mult зависит от `type` — 4 варианта ориентации), `Right=Left+Width`, `Top=Bottom+Height`, проверяет границы `Left>=0 && Right<=C.Width` и пересечения с `PackedRects`; если свободно — добавляет в `CandidateRects` (`HalfPerimeter`, `UnpackedRectIndex`, `Shape`, `Angle`).
- `Search(ThreadIndex)`: делит `C.CandidateRects` на кванты по `ThreadCount`, копирует `Packed/Unpacked` из `C` в свой `Cxx[i]`, затем для каждого кандидата в кванте строит полную конфигурацию жадно: пока `CandidateRectsCount>0` — оценивает каждый кандидат по `score = (concave+convex)*?? + HalfPerimeter` с `maxrate`, выбирает лучший (`min score / HalfPerimeter`), `PlaceRect`, повтор. Сравнивает `Area+PackHeight` с `MaxArea+BestHeight`, сохраняет лучшее.

## 2. Почему NestEnpack сейчас «только копии»

Наш `src/nesting/NestEnpack.cpp` (1263 строки, Zig 0.17.1, Clipper2) **отличается**:

- **Дублирует вместо перемещения:** `ApplyPlacements` делает `Duplicate(0,0)` → `SetPositionEx` на новом месте, но **не трогает оригиналы**. DirectEnpack **перемещает оригиналы** (`SetPosition` без `Duplicate`). Поэтому оригиналы остаются на месте, а дубли видны как «копии в том же положении» если `SetPositionEx` падает (hr != S_OK) — они остаются в 0,0 рядом с оригиналами.
- **Нет Origin:** DirectEnpack берёт `Origin = Selection.GetPosition` и все координаты считает как `Origin + scaled`. Мы ставим `pl.x/pl.y` как документ-координаты, но лист в Corel — это не (0,0), а позиция выделения. Без `Origin` фигуры улетают за документ (не видно) или на 0,0.
- **Нет UNPACKED_OFFSET:** DirectEnpack сначала уводит все фигуры за лист (`Width+UNPACKED_OFFSET`), чтобы лист был чист. Мы этого не делаем — unpacked остаются на листе, мешая визуально.
- **Нет Unit/ReferencePoint до диалога:** DirectEnpack ставит `Unit=cdrMillimeter, ReferencePoint=cdrBottomLeft` в `OnPluginCommand` до `DialogBox`. Мы ставим только внутри `NestWndProc` перед `ApplyPlacements`, но `ExtractPolygons` уже читает `SizeWidth/Height` в текущих единицах (могут быть дюймы, не мм) — получаем неверные размеры. Прямоугольный оригинал читает уже после `Set_Unit`.

## 3. Почему вылет если габарит < выделения

- **Нет проверки «слишком большая деталь»:** DirectEnpack в `FindCandidates` отсекает кандидата если `Right > C.Width` — деталь просто остаётся в `Unpacked`, не ставится, цикл продолжается. Наша `NestBottomLeft` делает `if(x+w > sheetW-border) continue` — похоже, но мы ещё делаем `OffsetPaths64(gap/2)` и `MinkowskiSum` для всех `placedAbs` даже если `w/h > sheet`. Если `w > sheetW-2*border`, `Offset` с `gap/2` может дать пустой `Paths64`, затем `MinkowskiSum` с пустым `rev` кидает исключение или даёт огромный NFP, который мы не ловим (catch(...) пустой, но `cand` может вырасти до миллионов точек → OOM/stack overflow → вылет Corel (закрытие без сообщения)).
- **Нет лимита памяти:** DirectEnpack выделяет `ShapesCount²*8` кандидатов заранее. Мы в `cand` делаем `for(x:xs) for(y:ys)` + `NFP vertices` → при 50 деталях `xs/ys` до 50, `cand` до 2500 + NFP до 10k, `uniq` дедуп O(n²) → может взорваться.
- **Не освобождаем `shape` при раннем выходе:** в `NestWndProc` при `best.empty()` мы показываем MessageBox и возвращаем, но не `Release` все `parts[i].shape` — утечка COM, плюс `g_app` остаётся в неверном состоянии.
- **Валидация `TConfig.validate` не ловит:** она проверяет `sheetW <=2*border+10` но не `max(w,h) > sheetW-2*border`. Поэтому пользователь ставит 200×200 лист для 300×200 деталей — алгоритм пытается втиснуть, но `TryExtractTruePoly` даёт `w=300`, `candidate.x=5, x+w=305>195` → skip, но мы всё равно входим в `Population 40×50 gens` с `n=10`, каждый `NestBottomLeft` перебирает 10 деталей и делает `MinkowskiSum` для всех пар — 10*10*2* Offset = 200 вызовов Clipper2, каждый с большими полигонами → долго, блокирует UI, пользователь жмёт «Стоп» но `g_break` проверяется только между поколениями, а внутри `NestBottomLeft` нет проверки — кажется зависанием, затем вылет по таймауту Corel (watchdog).

## 4. Что надо докрутить (минимально для фигурного)

1. **Повторить DirectEnpack поток:** `Origin` + `ScaleFactor 1000` (наш) → `Unit/ReferencePoint` в `OnPluginCommand` до извлечения; `Pack` как главный поток с прогрессбаром `PBM_STEPIT`; сначала увести все фигуры за лист, потом ставить `BestPack`; `Unpacked` — вправо.
2. **Заменить прямоугольный `TSize` на `Path64 poly` + `NFP`:** вместо `Candidate.Right/Top` проверять `PointInPolygon` + `MinkowskiSum` (как уже делаем) но с отсечением «слишком большого».
3. **Добавить защиту от мелкого листа:** в `TConfig.validate` добавить `if(any part w/h > sheetW-2*border) warning` или просто позволить частичный packing (как DirectEnpack). В `NestBottomLeft` early-out: `if(w > sheetW-2*border+1e-6 || h > sheetH-2*border+1e-6) continue` (не пытаться ставить, не делать NFP).
4. **Починить ApplyPlacements:** убрать `Duplicate`, делать `SetPosition` оригиналов (как DirectEnpack) + `Set_RotationAngle`; для отладки оставить `Duplicate` под флагом, но по умолчанию — перемещать. Использовать `Origin` + `SetPosition(Origin.x + pl.x, Origin.y + pl.y)`.
5. **Освобождение и Break:** проверять `g_break` внутри `NestBottomLeft` и `FindCandidates`, освобождать `shape` при любом выходе, ловить исключения Clipper2.

