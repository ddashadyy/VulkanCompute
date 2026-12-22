## Один шаг алгоритма

`N` — размер популяции, `D` — число генов, `L` — размер острова, `K` — число
мигрантов с острова, `M = (N / L) * K`. Используй равные острова, `N % L == 0`,
положительные размеры и `1 <= K <= L`. При отключённой миграции пропускай оба
её прохода. `W` — размер группы, степень двойки, например 256.

В таблице буферы перечислены в порядке binding. Параметры передаются подряд
как uint32_t, кроме вероятности и границ диапазона типа float. Между зависимыми
запусками вызывай `cmd.barrier()`.

| Ядро | Буферы | Push constants | count для dispatch |
|---|---|---|---|
| initialization | genes | seed, lowerBound, upperBound | N * D |
| fitness | genes, fitness | D | N * W |
| statistics | fitness, history, genes, record | generation | W |
| selection | currentFitness, parents | seed, generation, L | N |
| crossover | currentGenes, parents, nextGenes | seed, generation, D | N * D |
| mutation | nextGenes | seed, generation, probability, lowerBound, upperBound | N * D |
| migration_collect | genes, fitness, poolGenes, poolFitness | seed, generation, D, L, K | M * W |
| migration | poolGenes, poolFitness, genes, fitness | D, L, K | M * W |

Для t = 0 запусти initialization, fitness и statistics. Затем для каждого t от 1
до generations запусти selection, crossover, mutation и fitness для потомков.
На шагах миграции собери первые K особей каждого острова из поколения потомков
в перемешанный общий буфер и раздай их обратно в те же позиции. Затем запиши
statistics для потомков и поменяй поколения местами. Учитывай, что готовые
Bindings сохраняют физические буферы. Подготовь оба направления заранее.

Размеры дополнительных буферов в байтах для привязки целиком

- parents — 8 * N, два абсолютных индекса родителей на потомка.
- history — 8 * (generations + 1), пара mean и best текущего поколения.
- record — 4 * (D + 1), лучшее значение за весь запуск и координаты точки.
  Поколение 0 перезаписывает рекорд. Последующие поколения обновляют его при улучшении.
- poolGenes — 4 * M * D, poolFitness — ровно 4 * M. Шейдер берёт M из длины poolFitness.

Отбор использует два турнира по два кандидата с возвращением. Элитизм отсутствует.
Вероятность случайной замены гена задаётся на CPU, например 1.0f / D.
Трактовка K = L / fraction предварительная. Шейдер получает готовое K.
Перемешивание допускает возврат на исходный остров. Ранг ключа вычисляется
за O(M²) сравнений на весь обмен, что стоит учитывать при росте M.
