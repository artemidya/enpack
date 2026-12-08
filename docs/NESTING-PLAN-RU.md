# Фигурный нестинг на базе DirectEnpack — план

## Исходники
- DirectEnpack (855 строк FASM) — упаковка прямоугольников по Bottom-Left с учётом вогнутых углов, многопоток, прогресс-бар.
- DeepNest-next — JS, NFP через Minkowski sum + генетика
- CorelNestler v12 — C++ Clipper2, Compact Cluster Engine, coarse-to-fine сетка 10мм → 0.5мм, 40-50 поколений, THREAD_PRIORITY_LOWEST
- ReproScripts — трассировка растра в контур + отступ (bleed) + лист до заполнения

## Цель пользователя
- Только векторный контур реза
- Прямоугольный лист (Ш×В)
- Кнопка CPG как DirectEnpack (выделил → нажал)
- Сразу с генетикой

## Архитектура нового CPG NestEnpack
- Язык: C++17, статика /MT, Clipper2 1.3.0 (уже в CorelNestler/libs)
- Lifecycle как в DirectEnpack — Startup27.inc → C++ AttachPlugin, AddRef/AdviseEvents/Invoke
- Потоковая модель — как Search/Pack в DirectEnpack: главный поток UI, рабочие потоки Search

### Геометрия Corel → Clipper
1. IVGShape.Get_Curve → IVGCurve.GetPolyline(precision) → GetCurveInfo PSafeArray → точки
2. Для каждой кривой: Flatten Bezier с tolerance 0.5px → PathD
3. Clipper2: Simplify, MakeValid, ориентация — внешняя clockwise, дырки counter
4. Масштаб: 1 corel unit = 1000 int (Clipper int64)

### Лист и зазоры
- Sheet = Rect(0,0,W,H)
- Gap = отступ между деталями + отступ от края (Border)
- Offset через ClipperOffset: деталь += gap/2, лист -= border

### NFP
- NFP(A,B) = MinkowskiSum(A, -B) — по Clipper2 MinkowskiSum
- IFP (внутренний) = Sheet erode деталь

### Размещение
- Для каждой новой детали: собрать NFP со всеми уже уложенными + IFP
- Кандидаты: вершины всех NFP + (0,0)
- Фильтр: внутри IFP и вне всех NFP (PointInPolygon + InterSection = empty)
- Выбор: Lowest-Gravity-Center: min Y, потом min X (как в статье 2006), альтернатива Min-Area как в CorelNestler v12
- Поворот: перебор из списка (0,90,180,270 или шаг 15°)

### Генетика
- Хромосома = порядок деталей + угол каждой
- Популяция 40, поколений 50
- Фитнес = высота занятой зоны (или площадь bbox) → min
- Селекция: турнир 3, кроссовер OX, мутация swap + rotate 10%
- Elitism 2

### UI (как DirectEnpack)
- Поля: Ширина/Высота листа, Зазор, Отступ края, Углы (чекбоксы 0/90/180/270 + шаг), Поколений, Популяция
- Кнопки: Начать, Стоп и применить (атомарно), Закрыть
- Прогресс: PBM_SETRANGE32 по поколениям

### Поток
- Pack() → собрать полигоны выделенных → запустить Search потоки
- Search() → цикл поколений → лучший BestPack в shared
- UI поток обновляет прогресс Sleep(0)

### Вывод
- Для каждой детали в BestPack: Duplicate с (x,y) + Rotate(angle) → MoveToLayer(ActiveLayer)
- Undo через Corel BeginCommandGroup/EndCommandGroup

## Этапы
1. Скелет CPG + Clipper2 + диалог (1 день)
2. Извлечение полигонов + NFP Bottom-Left без генетики (2 дня)
3. Генетика + повороты (2 дня)
4. Тесты на 2 документах как с WEBP, сборка Release (1 день)
