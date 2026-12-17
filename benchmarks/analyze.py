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

BASE_DIR = Path(__file__).resolve().parent
FIGURES_DIR = BASE_DIR / "results" / "figures"

# Apply the shared visual style to all generated figures.
plt.style.use(BASE_DIR / "benchmark.mplstyle")

# Consistent colors for allocator comparisons and memory-state series.
ALLOCATOR_COLORS = {
    "arena": "#477b9e",
    "stack": "#5a9e88",
    "pool": "#8878b0",
    "freelist": "#d49a55",
    "buddy": "#bf7373",
    "malloc": "#94a3b8"
}

STATE_COLORS = {
    "Cold": "#477b9e",
    "Warm": "#d49a55",
    "Pretouched": "#5a9e88"
}

# CSV schema shared with the benchmark collection script.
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

# Parameters that must remain constant within a single benchmark run.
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


def create_bar_chart(x, y, title, ylabel, colors=None, log=False, fmt="%.2f"):
    """
    Create a horizontal bar chart with optional colors and logarithmic scaling.

    Figure height scales with the number of categories. The formatter
    controls bar labels; callable formatters require Matplotlib 3.7+.
    Returns an unsaved Matplotlib figure.
    """
    fig, ax = plt.subplots(figsize=(11, max(4, len(x) * 0.42 + 1.8)))

    bars = ax.barh(x, y, color=colors, height=0.65)

    ax.invert_yaxis()
    ax.set_xlabel(ylabel)
    ax.set_title(title)

    ax.grid(False, axis="y")
    ax.grid(True, axis="x")

    if log:
        ax.set_xscale("log")

    ax.bar_label(bars, fmt=fmt, padding=6, fontsize=10, color="#334155")
    ax.margins(x=0.15)

    fig.tight_layout()

    return fig

def create_grouped_chart(data, title, ylabel, reference=None):
    """
    Plot grouped bars from a DataFrame indexed by allocator and workload.

    Columns represent memory preparation states. An optional reference
    value adds a horizontal comparison line. Returns an unsaved figure.
    """
    data = data.copy()

    data.index = [
        f"{allocator.capitalize()}\n{workload.capitalize()}"
        for allocator, workload in data.index
    ]

    colors = [STATE_COLORS[state] for state in data.columns]

    ax = data.plot(
        kind="bar",
        figsize=(max(10, len(data) * 1.6), 6),
        color=colors,
        width=0.75,
        rot=0
    )

    ax.set_title(title)
    ax.set_ylabel(ylabel)
    ax.set_xlabel("")
    ax.legend(title="Memory state")

    for container in ax.containers:
        ax.bar_label(container, fmt="%.2f", padding=4, fontsize=9)

    if reference is not None:
        ax.axhline(reference, linestyle="--", color="#64748b", linewidth=1.2)

    ax.margins(y=0.18)

    fig = ax.get_figure()
    fig.tight_layout()

    return fig

def format_duration(ns):
    """Format a duration in nanoseconds using an appropriate time unit."""
    if ns >= 1e9:
        return f"{ns / 1e9:.2f} s"
    if ns >= 1e6:
        return f"{ns / 1e6:.2f} ms"
    if ns >= 1e3:
        return f"{ns / 1e3:.2f} µs"

    return f"{ns:.2f} ns"

def add_configuration(fig, data):
    """
    Annotate a figure with the shared benchmark configuration.

    Uses the first row of the validated single-run dataset and reserves
    space below the axes for the configuration footer.
    """
    config = data.iloc[0]

    subtitle = (
        f"{config['platform']}  ·  "
        f"{config['allocation_size']:,} B per allocation  ·  "
        f"{config['allocation_count']:,} allocations  ·  "
        f"{config['measurements']} measurements"
    )

    fig.text(
        0.02, 0.01, subtitle,
        fontsize=9,
        color="#64748b"
    )

    fig.tight_layout(rect=(0, 0.045, 1, 1))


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

    x = filtered["allocator"].str.capitalize() + " · " + filtered["experiment"]
    y = filtered["ns_per_op"]

    colors = filtered["allocator"].map(ALLOCATOR_COLORS)

    return create_bar_chart(x, y, "Sequential allocation performance", "Nanoseconds per operation", colors=colors)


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

    return create_grouped_chart(pivoted, "Impact of memory preparation", "Nanoseconds per operation")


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

    return create_grouped_chart(pivoted, "Relative speedup against malloc", "Speedup (×)", reference=1)


def plot_reclamation(data):
    """
    Compare median batch durations for bulk reclamation.

    Uses total duration rather than per-operation latency because
    allocators may require different numbers of operations to reclaim
    the same collection. Displays durations on a logarithmic axis.
    """
    filtered = data[data["experiment"].str.contains("Bulk reclamation", case=False)]

    if filtered.empty:
        return None

    x = filtered["allocator"].str.capitalize()
    y = filtered["median_ns"]

    colors = filtered["allocator"].map(ALLOCATOR_COLORS)

    return create_bar_chart(
        x, y,
        "Bulk reclamation performance",
        "Median batch duration (ns)",
        colors=colors,
        log=True,
        fmt=format_duration
    )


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

    x = filtered["allocator"].str.capitalize() + " · " + filtered["experiment"]
    y = filtered["cv"]

    colors = filtered["allocator"].map(ALLOCATOR_COLORS)

    return create_bar_chart(x, y, "Benchmark variability", "Coefficient of variation (%)", colors=colors)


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

        add_configuration(fig, data)

        fig.savefig(save_dir / f"{name}.png")
        fig.savefig(save_dir / f"{name}.svg")

        plt.close(fig)

    print(f"Figures saved to {save_dir}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
