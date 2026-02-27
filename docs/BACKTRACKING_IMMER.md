# Backtracking в WFC с использованием immer

Документ рассматривает применение библиотеки [immer](https://sinusoid.es/immer/) для реализации backtracking в алгоритме WFC.

## immer подключена через vcpkg

- `vcpkg.json`: зависимость `"immer"`
- `src/CMakeLists.txt`: `find_package(Immer CONFIG REQUIRED)`, `target_link_libraries(fastwfc PUBLIC immer)`

---

## Что даёт immer

immer — библиотека **персистентных** (persistent) и **иммутабельных** структур данных:

- **Структурное разделение** — при изменении копируются только затронутые узлы, старые версии остаются валидными.
- **Дешёвое «сохранение»** — присваивание `v2 = v1.set(i, x)` не копирует весь вектор.
- **Удобный API** — `push_back`, `set`, `take`, `append` возвращают новую версию.

Подходящие контейнеры:

- `immer::vector<T>` — persistent вектор, `set(i, x)` за O(log n).
- `immer::flex_vector<T>` — persistent вектор с эффективным `concat`, `take`, `drop`.

---

## Состояние, которое нужно восстанавливать при backtracking

### Wave

```cpp
std::vector<CellEntropyState> cells_;   // size = num_vertices
std::vector<bool> data;                 // size = num_vertices * nb_patterns
bool is_impossible;
// entropy_heap_ можно пересоздать из cells_
```

### GraphPropagator

```cpp
std::vector<uint16_t> compatible;       // size = V * P * D
std::vector<pair<int,unsigned>> propagating;  // очередь распространения
```

При backtracking нужно вернуть Wave и совместимые счётчики (compatible + propagating) к состоянию до последнего observe.

---

## Варианты реализации

### 1. Immutable Wave на immer::vector

Перевести Wave на иммутабельное хранение:

```cpp
#include <immer/vector.hpp>

class WavePersistent {
  immer::vector<CellEntropyState> cells_;
  immer::flex_vector<bool> data_;  // или vector, если flex не нужен
  // ...
  
  WavePersistent set(VertexId cell, PatternId pattern, bool value) const {
    auto idx = ...;
    return WavePersistent{
      cells_,
      data_.set(idx, value),
      /* пересчитать cells_[cell] */
    };
  }
};
```

- Плюсы: каждая операция даёт новую версию, «сохранение» = хранение ссылки на старую версию.
- Минусы: нужен заметный рефакторинг; propagate делает много `set`, возможен оверхед.

### 2. Стек снапшотов (гибридный подход)

Оставить текущий mutable Wave, но перед каждым observe сохранять snapshot на стек:

```cpp
struct WaveSnapshot {
  std::vector<CellEntropyState> cells;
  std::vector<bool> data;
  bool is_impossible;
  // compatible, propagating — при необходимости
};

std::vector<WaveSnapshot> backtrack_stack_;

void before_observe() {
  backtrack_stack_.push_back(wave.to_snapshot());
}

void on_contradiction() {
  wave.restore(backtrack_stack_.back());
  backtrack_stack_.pop_back();
}
```

immer здесь не обязательна, но с ней snapshot можно сделать дешёвым:

```cpp
// Wave хранит immer::vector внутри
immer::vector<CellEntropyState> cells_;
immer::flex_vector<bool> data_;

WaveSnapshot to_snapshot() const {
  return {cells_, data_, is_impossible};  // копирование — O(1) структурное разделение
}
```

### 3. Ленивое восстановление из журнала

Вместо полного snapshot хранить журнал операций:

```cpp
struct Op { enum { SET } tag; VertexId cell; PatternId pattern; bool value; };
std::vector<std::vector<Op>> backtrack_stack_;  // журнал на каждый уровень
```

При backtracking «откатывать» операции в обратном порядке. Это экономно по памяти, но требует обратимости операций и более сложной логики.

---

## Рекомендуемый путь: immer + снапшоты

1. Ввести **WavePersistent** с хранением в `immer::vector` / `immer::flex_vector`.
2. Реализовать `observe` так, чтобы он возвращал не только результат, но и «ветку» выбора (выбранный паттерн).
3. При противоречии восстанавливать Wave из сохранённой версии и пробовать следующий паттерн.

Пример скелета:

```cpp
#include <immer/vector.hpp>
#include <immer/flex_vector.hpp>

struct WaveState {
  immer::vector<CellEntropyState> cells;
  immer::flex_vector<bool> data;
  bool is_impossible;
  
  WaveState set(size_t idx, bool value) const;
  static WaveState initial(unsigned nv, unsigned np, const std::vector<double>& freq);
};

std::optional<std::vector<unsigned>> run_wfc_backtrack(
  const Graph& g, ...,
  size_t max_backtrack_depth = 100
) {
  std::vector<WaveState> stack;
  stack.push_back(WaveState::initial(...));
  
  while (!stack.empty()) {
    auto wave = stack.back();
    int cell = get_min_entropy(wave);
    if (cell == WAVE_ALL_DECIDED) return to_result(wave);
    if (cell == WAVE_CONTRADICTION) {
      stack.pop_back();
      // попробовать другой выбор на верхнем уровне
      continue;
    }
    
    auto allowed = collect_allowed(wave, cell);
    for (PatternId p : allowed) {
      auto next = wave.collapse(cell, p);
      if (!next.is_impossible) {
        stack.push_back(next);
        break;
      }
    }
  }
  return std::nullopt;
}
```

---

## Затраты памяти

- `immer::vector`: O(log n) на операцию изменения при структурном разделении.
- Стек снапшотов: глубина backtracking × размер Wave.
- Рекомендация: ограничить `max_backtrack_depth` (например, 100–1000).

---

## План внедрения

1. Добавить `WavePersistent` (или аналогичный тип) с immer-контейнерами.
2. Реализовать `GraphPropagatorPersistent` или использовать ленивый propagate при восстановлении.
3. Добавить `run_wfc_backtrack` с ограничением глубины.
4. Сделать бенчмарки: backtracking vs полный рестарт на сложных графах.
5. Опционально: комбинировать backtracking и restarts (сначала backtrack, при исчерпании — restart).
