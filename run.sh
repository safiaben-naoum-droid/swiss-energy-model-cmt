#!/bin/bash

# Automated computational workflow for the Swiss electricity model

# Stop execution if a command fails
set -e

# Move to the project root directory
cd "$(dirname "$0")"

# Ensure that output directories exist
mkdir -p bin results

# Preprocess hourly electricity data
echo "Step 1: Data preprocessing"
python3 src/preprocess_data.py

# Compile the computational model
echo "Step 2: C model compilation"
gcc -Wall -Wextra -Wpedantic src/energy_model.c -o bin/energy_model -lm

# Run numerical tests and annual simulations
echo "Step 3: Numerical tests and scenario simulations"
./bin/energy_model

# Analyze simulation results and generate figures
echo "Step 4: Results analysis and visualization"
python3 src/analyze_results.py

# Confirm successful completion
echo "Computational workflow completed successfully."