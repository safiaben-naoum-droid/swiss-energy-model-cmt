# Analysis and visualization of the Swiss electricity model results
#
# Reads results/scenario_results.csv (written by src/energy_model.c) and
# generates the figures and the summary table used in the report.

import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

# Large fonts so that the figures remain readable in the report
plt.rcParams["font.size"] = 14

# Define file paths
project_dir = Path(__file__).resolve().parent.parent
results_dir = project_dir / "results"
input_file = results_dir / "scenario_results.csv"

# Storage capacities above this threshold are seasonal-scale (GWh)
BATTERY_LIMIT_GWH = 80

# PV multipliers shown in the storage sensitivity figure
GAMMA_SELECTED = [1, 3, 5]
GAMMA_COLORS = {1: "#4C6EF5", 3: "#9C36B5", 5: "#2F9E8F"}


def plot_heatmaps(results, beta_values, variable, cmap, label, vmin, vmax, filename):
    """Plot one heatmap per nuclear scenario (PV multiplier vs. storage capacity).

    Parameters
    ----------
    results : DataFrame with one row per simulation.
    beta_values : nuclear scenarios, one panel each.
    variable : column of `results` shown by the colour scale.
    cmap : matplotlib colour map name.
    label : colour bar label.
    vmin, vmax : limits of the common colour scale.
    filename : name of the figure saved in results/.
    """
    fig, axes = plt.subplots(
        1, len(beta_values),
        figsize=(16, 6),
        sharey=True,
        constrained_layout=True
    )

    for ax, beta in zip(axes, beta_values):

        scenario = results[results["beta"] == beta]

        heatmap_data = scenario.pivot(
            index="storage_capacity_GWh",
            columns="gamma",
            values=variable
        )

        image = ax.imshow(
            heatmap_data,
            origin="lower",
            aspect="auto",
            cmap=cmap,
            vmin=vmin,
            vmax=vmax
        )

        ax.set_xticks(range(len(heatmap_data.columns)))
        ax.set_xticklabels([f"{g:g}" for g in heatmap_data.columns], rotation=90)
        ax.set_yticks(range(len(heatmap_data.index)))
        ax.set_yticklabels([f"{e:g}" for e in heatmap_data.index])

        # Separate battery-scale from seasonal-scale storage capacities
        n_battery = (heatmap_data.index <= BATTERY_LIMIT_GWH).sum()
        ax.axhline(n_battery - 0.5, color="white", linewidth=2, linestyle="--")

        ax.set_xlabel("Photovoltaic multiplier γ")
        ax.set_title(f"Nuclear generation: {beta:.0%}")

    axes[0].set_ylabel("Additional storage capacity (GWh)")

    fig.colorbar(image, ax=axes, label=label)
    fig.savefig(results_dir / filename, dpi=300)
    plt.close(fig)


def plot_storage_sensitivity(results, beta_values, filename):
    """Plot demand coverage as a function of storage capacity for selected PV multipliers."""
    fig, axes = plt.subplots(
        1, len(beta_values),
        figsize=(16, 6),
        sharex=True,
        sharey=True,
        constrained_layout=True
    )

    for ax, beta in zip(axes, beta_values):

        scenario = results[results["beta"] == beta]

        for gamma in GAMMA_SELECTED:

            curve_data = scenario[scenario["gamma"] == gamma]
            curve_data = curve_data.sort_values("storage_capacity_GWh")

            ax.plot(
                curve_data["storage_capacity_GWh"],
                curve_data["demand_coverage_pct"],
                marker="o",
                color=GAMMA_COLORS[gamma],
                label=f"γ = {gamma}"
            )

        # Symmetric log scale: shows 0 GWh as well as capacities up to 10 TWh
        ax.set_xscale("symlog", linthresh=1)
        ax.axvline(BATTERY_LIMIT_GWH, color="grey", linestyle="--", linewidth=1)

        ax.set_xlabel("Additional storage capacity (GWh)")
        ax.set_title(f"Nuclear generation: {beta:.0%}")
        ax.legend()
        ax.grid(alpha=0.3)

    axes[0].set_ylabel("Demand coverage (%)")
    axes[0].set_ylim(results["demand_coverage_pct"].min(), 100.5)

    fig.savefig(results_dir / filename, dpi=300)
    plt.close(fig)


# Import and check simulation results
results = pd.read_csv(input_file)

if results.isna().any().any():
    raise ValueError("Missing values in simulation results.")

if results.duplicated(
    subset=["beta", "gamma", "storage_capacity_MWh"]
).any():
    raise ValueError("Duplicate simulation scenarios.")

# Convert energy quantities to the units used in the figures
results["storage_capacity_GWh"] = results["storage_capacity_MWh"] / 1000
results["unmet_demand_TWh"] = results["unmet_demand_MWh"] / 1e6
results["unused_surplus_TWh"] = results["unused_surplus_MWh"] / 1e6
results["demand_coverage_pct"] = results["demand_coverage"] * 100

beta_values = sorted(results["beta"].unique(), reverse=True)

# Figures
plot_heatmaps(
    results, beta_values,
    variable="demand_coverage_pct",
    cmap="viridis",
    label="Demand coverage (%)",
    vmin=results["demand_coverage_pct"].min(),
    vmax=100,
    filename="demand_coverage_heatmaps.png"
)

plot_heatmaps(
    results, beta_values,
    variable="unused_surplus_TWh",
    cmap="magma",
    label="Unused electricity surplus (TWh)",
    vmin=0,
    vmax=results["unused_surplus_TWh"].max(),
    filename="unused_surplus_heatmaps.png"
)

plot_storage_sensitivity(results, beta_values, "storage_sensitivity.png")

# Summary table: best-performing scenario for each nuclear level
# (lowest unmet demand, then lowest unused surplus, then smallest installations)
best_scenarios = results.sort_values(
    by=[
        "beta",
        "unmet_demand_MWh",
        "unused_surplus_MWh",
        "storage_capacity_GWh",
        "gamma"
    ],
    ascending=[False, True, True, True, True]
).groupby("beta", sort=False).head(1)

# Reference scenario: 2025 system without additional storage
reference_scenario = results[
    (results["beta"] == 1) &
    (results["gamma"] == 1) &
    (results["storage_capacity_GWh"] == 0)
]

summary = pd.concat(
    [reference_scenario, best_scenarios],
    ignore_index=True
)

summary = summary[
    [
        "beta",
        "gamma",
        "storage_capacity_GWh",
        "demand_coverage_pct",
        "unmet_demand_TWh",
        "unused_surplus_TWh"
    ]
]

summary.to_csv(results_dir / "summary_results.csv", index=False)
