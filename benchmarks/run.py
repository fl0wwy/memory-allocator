"""
Build and execute allocator benchmarks, parse their output, and export
the results to timestamped CSV files for subsequent performance analysis.

All selected allocators are benchmarked using the same configuration.
"""

import csv
import platform
import subprocess
from datetime import datetime
from pathlib import Path

SAVE_DIR = Path(__file__).resolve().parent / "results" / "data"

# CSV schema, matching the order of parsed experiment values.
fields = [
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

# Default benchmark configuration, corresponding to the C CLI options.
parameters = {
    "bytes": 64,
    "count": 100_000,
    "reserve": 1024 ** 3,
    "commit": 64 * 1024,
    "warmups": 5,
    "measurements": 30
}

allocators = ["arena", "malloc"]


def get_platform() -> str:
    """Identify the host platform, distinguishing WSL from native Linux."""
    system = platform.system()

    if system == "Linux" and "microsoft" in platform.release().lower():
        return "WSL"

    return system


def parse_output(output: str, allocator: str, parameters: dict) -> list[list]:
    """
    Parse benchmark output into CSV rows, one per experiment.

    Assumes experiments are separated by blank lines and their statistics
    appear in the same order as the CSV schema.
    """
    ret = []

    blocks = output.strip().split("\n\n")

    # Skip the benchmark suite header.
    for block in blocks[1:]:
        lines = block.splitlines()

        _, _, operations = lines[1].partition(":")

        # Virtual memory configuration does not apply to malloc.
        new_line = [
            allocator,
            lines[0].strip(),
            parameters["bytes"],
            parameters["count"],
            int(operations.strip()),
            parameters["reserve"] if allocator != "malloc" else "",
            parameters["commit"] if allocator != "malloc" else "",
            parameters["warmups"],
            parameters["measurements"]
        ]

        # Extract numerical statistics, discarding labels and units.
        for line in lines[2:]:
            _, _, value = line.partition(":")
            new_line.append(float(value.strip().split()[0]))

        new_line.append(get_platform())

        if len(new_line) != len(fields):
            raise ValueError(f"Invalid experiment format: {lines[0]}")

        ret.append(new_line)

    return ret


rows = [fields]


def main():
    """Build, configure, execute, and export the benchmark results."""

    # Build the benchmark executable without running it.
    try:
        subprocess.run(["make", "bench-build"], check=True)

    except subprocess.CalledProcessError as e:
        print(f"Command failed with code {e.returncode}: {e.stderr}")
        return 1

    SAVE_DIR.mkdir(parents=True, exist_ok=True)

    # Prompt for configuration overrides, retaining defaults on empty input.
    for key, value in parameters.items():
        value = input(f"{key} [{value}]: ").strip()

        if value:
            try:
                parameters[key] = int(value)

            except ValueError:
                print(f"Field {key} accepts integers input only")
                return 1

    # Execute each allocator independently using the shared configuration.
    for a in allocators:
        print(f"Running {a} benchmarks...", flush=True)

        command = ["./build/benchmark", "--allocator", a]

        for key, value in parameters.items():
            command.extend([f"--{key}", str(value)])

        try:
            output = subprocess.run(command, capture_output=True, text=True, check=True)

        except subprocess.CalledProcessError as e:
            print(f"Command failed with code {e.returncode}: {e.stderr}")
            continue

        new_lines = parse_output(output.stdout, a, parameters)

        rows.extend(new_lines)

    # Export all collected experiments to a timestamped CSV file.
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    path = SAVE_DIR / f"results_{timestamp}.csv"

    with path.open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerows(rows)

    print(f"Saved {len(rows) - 1} experiments to {path}")


if __name__ == "__main__":
    raise SystemExit(main())
