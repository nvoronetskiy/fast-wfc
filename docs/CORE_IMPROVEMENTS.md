# Возможные улучшения ядра fast-wfc-cpp

Документ фиксирует идеи для дальнейшего развития ядра WFC.

## Статус: выполнено ✓

- **1. Min-heap** — реализовано в Wave (entropy_heap_).
- **2. Observe один проход** — реализовано (allowed vector).
- **3. Переиспользование при рестартах** — reset() в Wave, GraphPropagator, GraphWFC.
- **6. value_or** — WFCRunResult::value_or().
- **7. Документация детерминизма** — в run_wfc.hpp.
- **8. vertex_offset** — проверка в validate_graph_consistency.
- **9. Единый стиль циклов** — size_t, ++i.
- **10. Примеры** — в run_wfc.hpp, examples/basic_usage.cpp.example.

## Отложено / детали в ADDITIONAL_IMPROVEMENTS.md

- **4. uint32_t в GraphPropagator** — template при необходимости.
- **5. VertexId/PatternId в ядре** — поэтапное внедрение.
- **11. Backtracking** — отдельная большая задача.
- **12. Параллельный observe** — для очень больших графов.
