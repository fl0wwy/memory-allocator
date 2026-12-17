"""
Analyze a single allocator benchmark dataset and generate performance figures.

The input CSV must contain results produced by the benchmark collection
script under a single benchmark configuration.

Generated figures are saved in a directory named after the input CSV.
"""

import argparse
import re
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

FIGURES_DIR = Path(__file__).resolve().parent / "results" / "figures"

REQUIRED_COLUMNS = [
    "allocator",
    "experiment",
    "allocation_size",
    "allocation_count",
    "operations_count",
    "reserve_size",
    "commit_granularity",
    "warmups",
    "measurements",
    "min_ns",
    "max_ns",
    "mean_ns",
    "median_ns",
    "stddev_ns",
    "ns_per_op",
    "ops_per_sec",
    "platform"
]

NUMERIC_COLUMNS = [
    "allocation_size",
    "allocation_count",
    "operations_count",
    "warmups",
    "measurements",
    "min_ns",
    "max_ns",
    "mean_ns",
    "median_ns",
    "stddev_ns",
    "ns_per_op",
    "ops_per_sec"
]

CONFIGURATION_COLUMNS = [
    "allocation_size",
    "allocation_count",
    "warmups",
    "measurements",
    "platform"
]


def load_results(path):
    """
    Load and validate a single benchmark CSV dataset.

    Returns the validated DataFrame on success, or None if the file
    cannot be loaded or does not satisfy the expected structure.

    Reserve size and commit granularity may be absent for malloc,
    as these parameters do not apply to the system allocator.
    """
    try:
        df = pd.read_csv(path)

    except FileNotFoundError:
        print("Failed: The file does not exist.")
        return None

    except pd.errors.EmptyDataError:
        print("Failed: The file is completely empty (0 bytes).")
        return None

    except pd.errors.ParserError:
        print("Failed: The CSV is malformed or has inconsistent columns.")
        return None

    except (OSError, UnicodeError) as e:
        print(f"Failed: {e}")
        return None

    if df.empty:
        print("Failed: The CSV contains no rows.")
        return None

    # Verify that all expected columns exist.
    missing = set(REQUIRED_COLUMNS) - set(df.columns)

    if missing:
        print(f"Failed: Missing columns: {', '.join(sorted(missing))}")
        return None

    # Validate textual identifiers.
    for column in ["allocator", "experiment", "platform"]:
        if df[column].isna().any() or df[column].astype(str).str.strip().eq("").any():
            print(f"Failed: Invalid values in '{column}'.")
            return None

    # Validate numerical measurements and configuration parameters.
    for column in NUMERIC_COLUMNS:
        df[column] = pd.to_numeric(df[column], errors="coerce")

        if not np.isfinite(df[column]).all():
            print(f"Failed: Invalid numerical values in '{column}'.")
            return None

        if (df[column] < 0).any():
            print(f"Failed: Negative values in '{column}'.")
            return None

    # Validate parameters that must contain integer values.
    integer_columns = [
        "allocation_size",
        "allocation_count",
        "operations_count",
        "warmups",
        "measurements"
    ]

    for column in integer_columns:
        if (df[column] % 1 != 0).any():
            print(f"Failed: Non-integer values in '{column}'.")
            return None

    # These parameters and derived measurements must be positive.
    positive_columns = [
        "allocation_size",
        "allocation_count",
        "operations_count",
        "measurements",
        "mean_ns",
        "median_ns",
        "ns_per_op",
        "ops_per_sec"
    ]

    for column in positive_columns:
        if (df[column] <= 0).any():
            print(f"Failed: Non-positive values in '{column}'.")
            return None

    # Validate the ordering of timing statistics.
    if (
        (df["min_ns"] > df["median_ns"]) |
        (df["median_ns"] > df["max_ns"]) |
        (df["min_ns"] > df["mean_ns"]) |
        (df["mean_ns"] > df["max_ns"])
    ).any():
        print("Failed: Inconsistent timing statistics.")
        return None

    # All experiments must share the same benchmark configuration.
    for column in CONFIGURATION_COLUMNS:
        if df[column].nunique() != 1:
            print(f"Failed: Inconsistent configuration in '{column}'.")
            return None

    # Virtual memory parameters apply only to custom allocators.
    custom = df["allocator"] != "malloc"

    for column in ["reserve_size", "commit_granularity"]:
        df[column] = pd.to_numeric(df[column], errors="coerce")
        values = df.loc[custom, column]

        if (
            not np.isfinite(values).all() or
            (values <= 0).any() or
            (values % 1 != 0).any()
        ):
            print(f"Failed: Invalid values in '{column}'.")
            return None

        if values.nunique() > 1:
            print(f"Failed: Inconsistent configuration in '{column}'.")
            return None

    # Each allocator must have at most one result per experiment.
    if df.duplicated(subset=["allocator", "experiment"]).any():
        print("Failed: Duplicate allocator/experiment combinations.")
        return None

    return df


def create_bar_chart(x, y, title, ylabel):
    """
    Create a labeled bar chart with a consistent visual style.

    Returns the Matplotlib figure without displaying or saving it.
    """
    fig, ax = plt.subplots(figsize=(12, 6))

    bars = ax.bar(x, y)
    ax.bar_label(bars, fmt="%.2f", padding=3)

    ax.set_ylabel(ylabel)
    ax.set_title(title)
    ax.grid(axis="y", alpha=0.3)
    ax.set_axisbelow(True)

    plt.setp(ax.get_xticklabels(), rotation=30, ha="right")
    ax.margins(y=0.1)

    fig.tight_layout()

    return fig


def plot_allocation_latency(data):
    """
    Compare sequential allocation latency across allocators and
    memory preparation states.

    Performance is expressed in nanoseconds per operation, using
    the median batch duration normalized by the operation count.
    """
    filtered = data[
        data["experiment"].str.contains("sequential allocation", case=False) &
        ~data["experiment"].str.contains("zeroed", case=False)
    ]

    if filtered.empty:
        return None

    x = filtered["allocator"] + "\n" + filtered["experiment"]
    y = filtered["ns_per_op"]

    return create_bar_chart(x, y, "Sequential allocation performance", "Nanoseconds per operation")


def plot_memory_states(data):
    """
    Compare allocation latency under cold, warm and pretouched
    memory preparation states.

    Results are grouped by allocator and workload. Allocators
    without these preparation states are excluded.
    """
    filtered = data[data["experiment"].str.contains(r"^(?:Cold|Warm|Pretouched)\s", case=False)].copy()

    if filtered.empty:
        return None

    # Separate memory preparation state from the workload name.
    filtered[["state", "workload"]] = filtered["experiment"].str.split(" ", n=1, expand=True)
    filtered["state"] = filtered["state"].str.capitalize()

    # Organize memory states into separate bar series.
    pivoted = filtered.pivot(index=["allocator", "workload"], columns="state", values="ns_per_op")

    pivoted = pivoted.reindex(columns=["Cold", "Warm", "Pretouched"])

    ax = pivoted.plot(kind="bar", figsize=(12, 6))

    ax.set_title("Impact of memory preparation")
    ax.set_ylabel("Nanoseconds per operation")
    ax.set_xlabel("Allocator and workload")
    ax.grid(axis="y", alpha=0.3)
    ax.set_axisbelow(True)
    ax.legend(title="Memory state")

    plt.setp(ax.get_xticklabels(), rotation=30, ha="right")

    fig = ax.get_figure()
    fig.tight_layout()

    return fig


def plot_speedup(data):
    """
    Compare custom allocator performance against malloc.

    Speedup is calculated as malloc latency divided by custom
    allocator latency for the corresponding workload.

    Cold allocations use standard malloc as their baseline.
    Warm and pretouched allocations use malloc after reuse.

    These preparation states are comparison conventions rather
    than strictly equivalent memory conditions.

    Values above 1 indicate better performance than malloc.
    """
    filtered = data.copy()

    # Extract workload categories from experiment names.
    filtered["workload"] = filtered["experiment"].str.extract(
        r"\b(sequential|zeroed|touch)\b", flags=re.IGNORECASE
    )
    filtered = filtered.dropna(subset=["workload"])
    filtered["workload"] = filtered["workload"].str.lower()

    # Extract memory preparation states.
    filtered["state"] = filtered["experiment"].str.extract(
        r"^(Cold|Warm|Pretouched|Standard)\b", flags=re.IGNORECASE
    )
    filtered["state"] = filtered["state"].str.capitalize()
    filtered.loc[filtered["experiment"].str.contains("after reuse", case=False), "state"] = "Reuse"
    filtered = filtered.dropna(subset=["state"])

    baseline = filtered[filtered["allocator"] == "malloc"].copy()
    custom = filtered[filtered["allocator"] != "malloc"].copy()

    if baseline.empty or custom.empty:
        return None

    # Associate custom allocator states with malloc baselines.
    custom["baseline_state"] = custom["state"].map({
        "Cold": "Standard",
        "Warm": "Reuse",
        "Pretouched": "Reuse"
    })

    merged = custom.merge(
        baseline[["workload", "state", "ns_per_op"]],
        left_on=["workload", "baseline_state"],
        right_on=["workload", "state"],
        suffixes=("", "_malloc"),
        validate="many_to_one",
        how="left"
    )

    # Exclude experiments without a corresponding malloc baseline.
    missing = merged["ns_per_op_malloc"].isna()

    if missing.any():
        print(f"Warning: {missing.sum()} experiments have no malloc baseline.")

    merged = merged.loc[~missing].copy()

    if merged.empty:
        return None

    merged["speedup"] = merged["ns_per_op_malloc"] / merged["ns_per_op"]

    pivoted = merged.pivot(index=["allocator", "workload"], columns="state", values="speedup")

    pivoted = pivoted.reindex(columns=["Cold", "Warm", "Pretouched"])

    ax = pivoted.plot(kind="bar", figsize=(12, 6))

    # Reference line representing equivalent malloc performance.
    ax.axhline(1, linestyle="--", color="gray")

    ax.set_title("Relative speedup against malloc")
    ax.set_ylabel("Speedup (x)")
    ax.set_xlabel("Allocator and workload")
    ax.grid(axis="y", alpha=0.3)
    ax.set_axisbelow(True)
    ax.legend(title="Memory state")

    plt.setp(ax.get_xticklabels(), rotation=30, ha="right")

    fig = ax.get_figure()
    fig.tight_layout()

    return fig


def plot_reclamation(data):
    """
    Compare the total time required to reclaim all allocations.

    Median batch duration is used instead of per-operation latency
    because allocators may require different numbers of operations
    to reclaim the same collection of allocations.

    A logarithmic scale accommodates large performance differences.
    """
    filtered = data[data["experiment"].str.contains("Bulk reclamation", case=False)]

    if filtered.empty:
        return None

    x = filtered["allocator"]
    y = filtered["median_ns"]

    fig = create_bar_chart(x, y, "Bulk reclamation performance", "Median batch duration (ns)")

    fig.axes[0].set_yscale("log")
    fig.tight_layout()

    return fig


def plot_variability(data):
    """
    Compare benchmark repeatability using the coefficient of variation.

    The coefficient of variation is the standard deviation divided
    by the arithmetic mean, expressed as a percentage.

    This measures variability between measured batches, not between
    individual allocation operations within a batch.
    """
    filtered = data[data["mean_ns"] > 0].copy()

    if filtered.empty:
        return None

    filtered["cv"] = (filtered["stddev_ns"] / filtered["mean_ns"]) * 100

    x = filtered["allocator"] + "\n" + filtered["experiment"]
    y = filtered["cv"]

    return create_bar_chart(x, y, "Benchmark variability", "Coefficient of variation (%)")


def main():
    """
    Parse command-line arguments, load a benchmark dataset and
    generate all applicable performance figures.

    Returns zero on success or a nonzero exit code on failure.
    """
    plots = {
        "allocation_latency": plot_allocation_latency,
        "memory_states": plot_memory_states,
        "speedup": plot_speedup,
        "reclamation": plot_reclamation,
        "variability": plot_variability
    }

    parser = argparse.ArgumentParser(description="Analyze allocator benchmark results.")

    parser.add_argument("--filename", type=Path, required=True, help="CSV file to analyze")

    args = parser.parse_args()

    data = load_results(args.filename)

    if data is None:
        return 1

    save_dir = FIGURES_DIR / args.filename.stem
    save_dir.mkdir(parents=True, exist_ok=True)

    # Generate and save each applicable visualization.
    for name, plot in plots.items():
        fig = plot(data)

        if fig is None:
            print(f"Skipping {name}: No applicable experiments.")
            continue

        fig.savefig(save_dir / f"{name}.png", dpi=150)
        plt.close(fig)

    print(f"Figures saved to {save_dir}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
