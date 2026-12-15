#!/bin/bash

# Automated computational workflow for the Swiss electricity model
# Build the C model first with `make` (see README.md).

# Stop execution if a command fails
set -e

# Move to the project root directory
cd "$(dirname "$0")"

if [ ! -x bin/energy_model ]; then
    echo "Error: bin/energy_model not found. Compile it first with 'make'."
    exit 1
fi

mkdir -p results

echo "Step 1: Data preprocessing"
python3 src/preprocess_data.py

echo "Step 2: Model verification and scenario simulations"
./bin/energy_model

echo "Step 3: Results analysis and visualization"
python3 src/analyze_results.py

echo "Computational workflow completed successfully."
