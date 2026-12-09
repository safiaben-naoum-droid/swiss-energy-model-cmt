# Data preprocessing for the Swiss electricity system model
import pandas as pd
from pathlib import Path

# Define input and output file paths
project_dir = Path(__file__).resolve().parent.parent
data_dir = project_dir / "data"

swissgrid_file = data_dir / "swissgrid_electricity_2025.xlsx"
energycharts_file = data_dir / "energycharts_electricity_generation_2025.csv"

output_file = data_dir / "hourly_data_2025.csv"

# Import relevant columns from Swissgrid
swissgrid = pd.read_excel(
    swissgrid_file,
    sheet_name="Zeitreihen0h15",
    usecols="A,C,D",
    skiprows=2,
    header=None,
    names=["timestamp", "production_kWh", "consumption_kWh"]
)

# Check for missing values in the original Swissgrid data
if swissgrid.isna().any().any():
    raise ValueError("Missing values in Swissgrid data.")

# Convert timestamps from strings to datetime objects
swissgrid["timestamp"] = pd.to_datetime(
    swissgrid["timestamp"],
    format="%d.%m.%Y %H:%M"
)

# Handle daylight saving time and convert timestamps to UTC
swissgrid["timestamp"] = swissgrid["timestamp"].dt.tz_localize(
    "Europe/Zurich",
    ambiguous="infer"
)

swissgrid["timestamp"] = swissgrid["timestamp"].dt.tz_convert("UTC")

# Check that each hour contains four 15-minute intervals
intervals_per_hour = swissgrid.resample("1h", on="timestamp").size()

if (intervals_per_hour != 4).any():
    raise ValueError("Incorrect number of intervals in Swissgrid data.")

# Sum the four 15-minute energy values for each hour
swissgrid_hourly = swissgrid.resample("1h", on="timestamp").sum().reset_index()

# Convert hourly energy (kWh) into average power (MW)
# P = E / (1000 * dt), with dt = 1 hour
swissgrid_hourly["production_MW"] = swissgrid_hourly["production_kWh"] / 1000
swissgrid_hourly["consumption_MW"] = swissgrid_hourly["consumption_kWh"] / 1000

# Check the number of hourly observations
if len(swissgrid_hourly) != 8760:
    raise ValueError("Expected 8760 hourly rows in Swissgrid data.") 

# Import electricity generation data from Energy-Charts
energycharts = pd.read_csv(
    energycharts_file,
    skiprows=2,
    header=None,
    names=["timestamp", "nuclear_MW", "hydro_river_MW",
       "hydro_reservoir_MW", "hydro_pumped_MW",
       "other_MW", "wind_MW", "solar_MW", "consumption_MW"]
)

# Check for missing values in the original Energy-Charts data
if energycharts.isna().any().any():
    raise ValueError("Missing values in Energy-Charts data.") 

# Convert timestamps to datetime objects in UTC
energycharts["timestamp"] = pd.to_datetime(
    energycharts["timestamp"],
    utc=True
)

# Check the number of hourly observations
if len(energycharts) != 8760:
    raise ValueError("Expected 8760 hourly rows in Energy-Charts data.") 

# Group hydropower generation technologies
energycharts["hydro_MW"] = (
    energycharts["hydro_river_MW"]
    + energycharts["hydro_reservoir_MW"]
    + energycharts["hydro_pumped_MW"]
)

# Group remaining electricity generation technologies
energycharts["additional_MW"] = (
    energycharts["wind_MW"]
    + energycharts["other_MW"]
)

# Calculate total electricity generation
energycharts["production_MW"] = (
    energycharts["nuclear_MW"]
    + energycharts["solar_MW"]
    + energycharts["hydro_MW"]
    + energycharts["additional_MW"]
)

# Merge Swissgrid and Energy-Charts using their UTC timestamps
hourly_data = pd.merge(
    swissgrid_hourly,
    energycharts,
    on="timestamp",
    how="outer",
    suffixes=("_swissgrid", "_energycharts"),
    validate="one_to_one"
)

# Validate the merged dataset
if len(hourly_data) != 8760:
    raise ValueError("Expected 8760 hourly rows after merging.")

if hourly_data.isna().any().any():
    raise ValueError("Missing values after merging.") 

# Check hourly timestamp continuity
if (hourly_data["timestamp"].diff().dropna() != pd.Timedelta(hours=1)).any():
    raise ValueError("Non-consecutive hourly timestamps.")

# Select and reorder relevant columns
hourly_data = hourly_data[[
    "timestamp",
    "consumption_MW_swissgrid",
    "consumption_MW_energycharts",
    "production_MW_swissgrid",
    "production_MW_energycharts",
    "nuclear_MW",
    "solar_MW",
    "hydro_MW",
    "additional_MW"
]]

# Data consistency analysis
# Compare annual generation and consumption across both datasets

# Calculate annual electricity generation in TWh
annual_production_swissgrid = (
    hourly_data["production_MW_swissgrid"].sum() / 1e6
)

annual_production_energycharts = (
    hourly_data["production_MW_energycharts"].sum() / 1e6
)

# Calculate annual electricity consumption in TWh
annual_consumption_swissgrid = (
    hourly_data["consumption_MW_swissgrid"].sum() / 1e6
)

annual_consumption_energycharts = (
    hourly_data["consumption_MW_energycharts"].sum() / 1e6
)

# Calculate relative differences using Swissgrid as reference
production_difference_pct = (
    (annual_production_energycharts - annual_production_swissgrid)
    / annual_production_swissgrid * 100
)

consumption_difference_pct = (
    (annual_consumption_energycharts - annual_consumption_swissgrid)
    / annual_consumption_swissgrid * 100
)

# Display data consistency analysis results
print("Annual electricity generation (TWh):")
print("Swissgrid:", annual_production_swissgrid)
print("Energy-Charts:", annual_production_energycharts)
print("Relative difference (%):", production_difference_pct)

print("\nAnnual electricity consumption (TWh):")
print("Swissgrid:", annual_consumption_swissgrid)
print("Energy-Charts:", annual_consumption_energycharts)
print("Relative difference (%):", consumption_difference_pct)

# Select the input variables for the electricity system model
model_data = hourly_data[[
    "timestamp",
    "consumption_MW_energycharts",
    "nuclear_MW",
    "solar_MW",
    "hydro_MW",
    "additional_MW"
]].copy()

# Rename the consumption column
model_data = model_data.rename(columns={
    "consumption_MW_energycharts": "consumption_MW"
})

# Export the hourly input data for the C model
model_data.to_csv(output_file, index=False) 