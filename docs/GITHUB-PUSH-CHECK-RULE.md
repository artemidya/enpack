# Правило: проверка заливки на GitHub после каждой правки

**Дата создания:** 2026-12-08. Ветка `arena/4cf01c57-enpack`. Причина: иногда агент забывает `git push`.

## Обязательные шаги после любой правки (до ответа пользователю)

Выполнить **3 прохода проверки**:

### Проход 1 — Git статус
```bash
git status --porcelain=v1
git log --oneline -3 --decorate
git branch --show-current  # должна быть arena/4cf01c57-enpack
```

### Проход 2 — Сравнение с origin
```bash
git fetch origin arena/4cf01c57-enpack
git rev-parse HEAD
git rev-parse origin/arena/4cf01c57-enpack
# Должно быть: HEAD == origin, иначе git push --force (если нужно переписать) или git push
git diff --name-only HEAD origin/arena/4cf01c57-enpack  # пусто = OK
```

### Проход 3 — Артефакты
```bash
ls -lh deliverables/NestEnpackx64.cpg
sha256sum deliverables/NestEnpackx64.cpg
git show HEAD:deliverables/NestEnpackx64.cpg | sha256sum  # должен совпасть с файлом на диске
git ls-tree -r HEAD --name-only | grep -E "NestEnpack.cpp|ROADMAP|TABLE|Deepnest-rs"
# Сборка перед запуском: минимум 3 раза
cmake -S src/nesting -B /tmp/verify1 -G Ninja -DCMAKE_TOOLCHAIN_FILE=.tools/windows.cmake && cmake --build /tmp/verify1
cmake -S src/nesting -B /tmp/verify2 -G Ninja ... && cmake --build /tmp/verify2
cmake -S src/nesting -B /tmp/verify3 -G Ninja ... && cmake --build /tmp/verify3
# Все 3 должны завершиться 6/6 Linking OK (хеши PE могут отличаться из-за timestamp — это нормально, важен размер 690-710K и AttachPlugin)
```

### Если забыл

- Проверить `git log origin/arena/4cf01c57-enpack --oneline -1` — там должен быть последний коммит.
- Проверить `git ls-remote origin arena/4cf01c57-enpack`.
- Если `git status` показывает `M` или `??` после коммита — `git add -A && git commit && git push`.

### Автоматизация

Добавить в CI `.github/workflows/validate.yml` шаг:
- `git diff --exit-code HEAD origin/arena/4cf01c57-enpack` — падает если не запушен.

Нарушение правила = баг, исправлять немедленно `git add + commit + push --force` с проверкой 3 прохода.

