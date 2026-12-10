# Analysis and visualization of the Swiss electricity model results

import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path

# Define file paths
project_dir = Path(__file__).resolve().parent.parent
results_dir = project_dir / "results"
input_file = results_dir / "scenario_results.csv"

# Import simulation results
results = pd.read_csv(input_file)

# Check for missing values
if results.isna().any().any():
    raise ValueError("Missing values in simulation results.")

# Check for duplicate parameter combinations
if results.duplicated(
    subset=["beta", "gamma", "storage_capacity_MWh"]
).any():
    raise ValueError("Duplicate simulation scenarios.") 

# Convert energy quantities for visualization
results["storage_capacity_GWh"] = results["storage_capacity_MWh"] / 1000
results["unmet_demand_TWh"] = results["unmet_demand_MWh"] / 1e6
results["unused_surplus_TWh"] = results["unused_surplus_MWh"] / 1e6
results["demand_coverage_pct"] = results["demand_coverage"] * 100 

# Create a set of heatmaps showing demand coverage for each nuclear generation scenario
beta_values = sorted(results["beta"].unique(), reverse=True)

fig, axes = plt.subplots(
    1, len(beta_values),
    figsize=(15, 5),
    sharey=True,
    constrained_layout=True
)

# Define a common color scale
vmin = results["demand_coverage_pct"].min()
vmax = 100

# Generate heatmaps for each nuclear scenario
for ax, beta in zip(axes, beta_values):

    # Select the results for the current nuclear scenario
    scenario = results[results["beta"] == beta]

    # Reshape the results into a heatmap matrix
    heatmap_data = scenario.pivot(
        index="storage_capacity_GWh",
        columns="gamma",
        values="demand_coverage_pct"
    )

    # Display the heatmap
    image = ax.imshow(
        heatmap_data,
        origin="lower",
        aspect="auto",
        cmap="viridis",
        vmin=vmin,
        vmax=vmax
    )

    # Set graduation positions and numerical labels on the x-axis
    ax.set_xticks(range(len(heatmap_data.columns)))
    ax.set_xticklabels(heatmap_data.columns)

    # Set graduation positions and numerical labels on the y-axis
    ax.set_yticks(range(len(heatmap_data.index)))
    ax.set_yticklabels(heatmap_data.index)

    # Set horizontal axis name and subplot title
    ax.set_xlabel("Photovoltaic multiplier γ")
    ax.set_title(f"Nuclear generation: {beta:.0%}")

# Set the shared vertical axis name
axes[0].set_ylabel("Additional storage capacity (GWh)")

# Add a common colorbar for the three heatmaps
fig.colorbar(
    image,
    ax=axes,
    label="Demand coverage (%)"
)

# Save the figure
fig.savefig(
    results_dir / "demand_coverage_heatmaps.png",
    dpi=300
)

# Close the figure
plt.close(fig)

# Analyze the influence of storage capacity on demand coverage
gamma_selected = [1, 3, 5]

# Create one subplot for each nuclear generation scenario
fig, axes = plt.subplots(
    1, len(beta_values),
    figsize=(15, 5),
    sharex=True,
    sharey=True,
    constrained_layout=True
)

# Generate curves for each nuclear scenario
gamma_colors = {
    1: "#4C6EF5",
    3: "#9C36B5",
    5: "#2F9E8F"
}

for ax, beta in zip(axes, beta_values):

    # Select the current nuclear scenario
    scenario = results[results["beta"] == beta]

    # Generate one curve for each selected PV multiplier
    for gamma in gamma_selected:

        # Select and sort results by storage capacity
        curve_data = scenario[scenario["gamma"] == gamma]
        curve_data = curve_data.sort_values("storage_capacity_GWh")

        # Plot demand coverage as a function of storage capacity
        ax.plot(
            curve_data["storage_capacity_GWh"],
            curve_data["demand_coverage_pct"],
            marker="o",
            color=gamma_colors[gamma],
            label=f"γ = {gamma}"
        )

    # Set horizontal axis name and subplot title
    ax.set_xlabel("Additional storage capacity (GWh)")
    ax.set_title(f"Nuclear generation: {beta:.0%}")

    # Add a legend and a grid
    ax.legend()
    ax.grid(alpha=0.3)

# Set the shared vertical axis name
axes[0].set_ylabel("Demand coverage (%)")

# Set common axis limits
axes[0].set_xlim(0, 80)
axes[0].set_ylim(vmin, 100)

# Save the figure
fig.savefig(
    results_dir / "storage_sensitivity.png",
    dpi=300
)

# Close the figure
plt.close(fig)

# Create a new set of heatmaps showing unused electricity surplus for each nuclear generation scenario
fig, axes = plt.subplots(
    1, len(beta_values),
    figsize=(15, 5),
    sharex=True,
    sharey=True,
    constrained_layout=True
)

# Define a common color scale for unused surplus
surplus_vmin = 0
surplus_vmax = results["unused_surplus_TWh"].max()

# Generate unused surplus heatmaps for each nuclear scenario
for ax, beta in zip(axes, beta_values):

    # Select the results for the current nuclear scenario
    scenario = results[results["beta"] == beta]

    # Reshape the results into a heatmap matrix
    heatmap_data = scenario.pivot(
        index="storage_capacity_GWh",
        columns="gamma",
        values="unused_surplus_TWh"
    )

    # Display the heatmap
    image = ax.imshow(
        heatmap_data,
        origin="lower",
        aspect="auto",
        cmap="magma",
        vmin=surplus_vmin,
        vmax=surplus_vmax
    )

    # Set graduation positions and numerical labels on the x-axis
    ax.set_xticks(range(len(heatmap_data.columns)))
    ax.set_xticklabels(heatmap_data.columns)

    # Set graduation positions and numerical labels on the y-axis
    ax.set_yticks(range(len(heatmap_data.index)))
    ax.set_yticklabels(heatmap_data.index)

    # Set horizontal axis name and subplot title
    ax.set_xlabel("Photovoltaic multiplier γ")
    ax.set_title(f"Nuclear generation: {beta:.0%}")

# Set the shared vertical axis name
axes[0].set_ylabel("Additional storage capacity (GWh)")

# Add a common colorbar for the three heatmaps
fig.colorbar(
    image,
    ax=axes,
    label="Unused electricity surplus (TWh)"
)

# Save the figure
fig.savefig(
    results_dir / "unused_surplus_heatmaps.png",
    dpi=300
)

# Close the figure
plt.close(fig)

# Identify the best-performing scenario in terms of demand coverage
# for each nuclear generation level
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

# Select the reference scenario without additional storage
reference_scenario = results[
    (results["beta"] == 1) &
    (results["gamma"] == 1) &
    (results["storage_capacity_GWh"] == 0)
]

# Combine the reference scenario and the best-performing scenarios
summary = pd.concat(
    [reference_scenario, best_scenarios],
    ignore_index=True
)

# Select the relevant columns for the summary table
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

# Export the summary table
summary.to_csv(
    results_dir / "summary_results.csv",
    index=False
)