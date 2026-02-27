# Дополнительные улучшения ядра fast-wfc-cpp

Детальный анализ после выполнения пунктов из CORE_IMPROVEMENTS.md.

---

## Уже реализовано (CORE_IMPROVEMENTS)

1. **Min-heap** — Wave использует `entropy_heap_` с ленивой очисткой устаревших записей.
2. **Observe один проход** — допустимые паттерны собираются в `vector<pair<size_t,double>>` за один проход.
3. **Переиспользование при рестартах** — `GraphWFC::reset()`, `Wave::reset()`, `GraphPropagator::reset()`; `run_wfc` создаёт один WFC и переиспользует.
4. **value_or** — `WFCRunResult::value_or(WFCResult)`.
5. **Документация детерминизма** — в `run_wfc.hpp`.
6. **validate_graph_consistency** — проверка `vertex_offset` и `edge_target`.
7. **Единый стиль циклов** — `size_t`, `++i` в wave.cpp.
8. **Примеры** — комментарий в `run_wfc.hpp`, `examples/basic_usage.cpp.example`.

---

## Опциональный uint32_t в GraphPropagator (отложено)

**Суть:** Сейчас `compatible` имеет тип `vector<uint16_t>`, лимит 65535 паттернов на слот.

**Варианты реализации:**
- `template<typename CompatCount = uint16_t> class GraphPropagator` — меняет ABI, нужны `GraphPropagator<uint16_t>` / `GraphPropagator<uint32_t>`.
- Отдельный класс `GraphPropagator32` — дублирование кода.
- Policy-based: `GraphPropagator<CompatPolicy>` — наибольшая гибкость.

**Рекомендация:** Внедрять при реальной необходимости (>65535 паттернов). Сейчас достаточно проверки и assert.

---

## VertexId / PatternId в ядре ✓ (реализовано)

**Сделано:**
- `InitialConstraint` использует `VertexId`, `PatternId`
- `GraphWFCCallbacks::on_collapse(VertexId, PatternId)`
- `Graph::degree(VertexId)` (+ overload `degree(int)`)
- `Wave::get/set(VertexId cell, PatternId pattern)`, `is_decided(VertexId)`
- `GraphPropagator::add_to_propagator(VertexId, PatternId)`

Внутреннее хранение (edge_target, vertex_offset, compatible) остаётся на `int`/`unsigned` ради производительности.

---

## Backtracking

**Суть:** Возврат к последнему выбору при противоречии вместо полного рестарта.

**immer подключена** (vcpkg) для персистентных структур. Детали в [BACKTRACKING_IMMER.md](BACKTRACKING_IMMER.md).

**Идеи:**
- Immutable Wave на `immer::vector` / `immer::flex_vector` — «сохранение» = O(1) структурное разделение.
- Стек снапшотов (гибрид) — хранить `WaveState` перед observe.
- Ленивое восстановление из журнала операций.
- Ограничение глубины backtracking для управления памятью.

**Оценка:** Отдельный крупный модуль, см. BACKTRACKING_IMMER.md для плана.

---

## Параллельный observe

**Суть:** Параллельный поиск кандидатов с минимальной энтропией.

**Сложности:**
- Текущий min-heap модифицируется при `Wave::set` — гонки при параллелизме.
- Корректный выбор одного клетки при равной энтропии требует синхронизации.
- Границы выгоды: на маленьких графах накладные расходы превысят выигрыш.

**Рекомендация:** Рассматривать для очень больших графов (>10^5 вершин) с профилированием.

---

## Дополнительные идеи

### Память и аллокации
- Пул для `std::vector<unsigned>` в `allowed` (observe) — уменьшить alloc/free в горячем цикле.
- `reserve` для `entropy_heap_` при первом заполнении по оценке числа нерешённых ячеек.

### Отладка и профилирование
- Счётчики: количество observe, propagate, collapse, restarts.
- Опциональный логирующий callback с деталями (entropy, chosen pattern и т.п.).

### API
- `run_wfc` с `std::span` вместо `vector` для `pattern_freq`, где применимо.
- Отдельный метод `WFCRunResult::or_else(Func)` для обработки ошибки.

### Корректность
- `validate_graph_consistency` вызывать в Debug при каждом `run_wfc`.
- Проверка `pattern_freq.size() == propagator.size()` в `run_wfc`.

### Тесты
- Регрессионные тесты на фиксированных seed (сверка с эталонными результатами).
- Тесты на больших графах и стресс по памяти.
