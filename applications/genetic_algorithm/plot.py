"""py applications/genetic_algorithm/plot.py [file.csv ...]"""

import csv
import sys
from pathlib import Path
from statistics import median

import matplotlib.pyplot as plt


def plot(path, output):
    with path.open(encoding="utf-8-sig", newline="") as file:
        rows = list(csv.DictReader(file))
    if not rows:
        raise ValueError(f"Нет данных в {path}")

    fig, ax = plt.subplots(figsize=(10, 5), layout="constrained")
    if "seconds" in rows[0]:
        times = {}
        for row in rows:
            times.setdefault(int(row["group"]), []).append(float(row["seconds"]))
        groups = sorted(times)
        seconds = [median(times[p]) for p in groups]
        ax.plot(list(map(str, groups)), seconds, "o-", color="#2159ac", lw=2)
        for i, value in enumerate(seconds):
            ax.annotate(f"{value:.3f}", (i, value), xytext=(0, 9),
                        textcoords="offset points", ha="center")
        ax.set_ylim(0, max(seconds) * 1.15)
        ax.set(title="Время выполнения T(p)", xlabel="Потоков в группе, p",
               ylabel="Медиана времени, с")
    else:
        t = [int(row["generation"]) for row in rows]
        mean = [float(row["mean"]) for row in rows]
        best = [float(row["best"]) for row in rows]
        title = "Сходимость генетического алгоритма"
        if path.stem.startswith("p") and path.stem[1:].isdigit():
            title += f" при p = {path.stem[1:]}"
        ax.plot(t, mean, label="Среднее по популяции", color="#2159ac", lw=1.5)
        ax.plot(t, best, label="Минимум поколения", color="#008572", lw=0.9)
        if min(best) > 0:
            ax.set_yscale("log")
        ax.set(title=title, xlabel="Поколение, t", ylabel="Значение функции f(x)")
        ax.legend()

    ax.grid(alpha=0.25)
    target = output / (path.stem + ".png")
    fig.savefig(target, dpi=180)
    plt.close(fig)
    print(target)


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[2]
    output = root / "results" / "plots"
    output.mkdir(parents=True, exist_ok=True)
    files = [Path(arg) for arg in sys.argv[1:]]
    if not files:
        data = root / "results" / "variant06" / "data"
        files = [root / "build" / "ga_06_seed42.csv", *data.glob("p*.csv"), data / "timing.csv"]
        files = [path for path in files if path.exists()]
    if not files:
        sys.exit("Укажите путь к CSV после plot.py")
    for path in files:
        plot(path, output)
