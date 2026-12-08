# Извлечение геометрии для нестинга

## Corel → Path64
1. `IVGShape.Get_Curve` → `IVGCurve`
2. `IVGCurve.GetPolyline(0)` — flatten с precision 0 = максимально точно
3. `IVGCurve.GetCurveInfo` → `PSafeArray` (CurveElement: x,y, type)
4. Конверт в `PathD` → scale 1000 → `Path64`
5. `Clipper2::SimplifyPath`, `IsPositive` для ориентации

## NFP
- `NFP(A,B) = MinkowskiSum(A, Reverse(B))`
- Для Clipper2: `MinkowskiSum(pattern, path, true)` где pattern = A, path = B с инверсией
- IFP = лист с отступом: `ClipperOffset` с `delta = -border - gap/2`

## Размещение
- Собрать `NFPs = {NFP(placed_i, new)}` + `IFP`
- Кандидаты = все вершины NFPs
- Фильтр: `PointInPolygon(inside IFP) && outside all NFPs` (через Clipper `PointInPolygon` и `IsCollision` via `Intersect` empty)
- Выбор по `Lowest-Gravity-Center`: `min y, then min x` или `Min-Area` (площадь bbox всех placed + new)

## Генетика
- Популяция 40, 50 поколений
- Инициализация: случайный порядок + случайный угол из [0,90,180,270]
- Фитнес: высота занятой зоны (max y + h) или площадь bbox
- Селекция: турнир 3, элитизм 2
- Кроссовер OX (порядок) + средний угол
- Мутация: swap 10%, rotate 10%
