// Computational model of the Swiss electricity system
//
// Reads the hourly input data (data/hourly_data_2025.csv) and the scenario
// parameters (data/parameters.txt), simulates the hourly electricity balance
// with storage for every parameter combination, and writes the annual results
// to results/scenario_results.csv.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// Define model constants
#define N_HOURS 8760
#define DT 1.0
#define MAX_VALUES 32

// Define input and output file paths (relative to the project root)
#define DATA_FILE "data/hourly_data_2025.csv"
#define PARAMETER_FILE "data/parameters.txt"
#define OUTPUT_FILE "results/scenario_results.csv"

// Define the structure of hourly electricity data
typedef struct {
    char timestamp[32];
    double consumption_MW;
    double nuclear_MW;
    double solar_MW;
    double hydro_MW;
    double additional_MW;
} HourlyData;

// Define the model parameters for one simulation
typedef struct {
    double alpha;
    double beta;
    double gamma;
    double storage_capacity_MWh;
    double charge_efficiency;
    double discharge_efficiency;
    double storage_duration_h;
} ModelParameters;

// Define the results of one simulation
typedef struct {
    double total_demand_MWh;
    double unmet_demand_MWh;
    double unused_surplus_MWh;
    double demand_coverage;
    double final_storage_MWh;
} SimulationResults;

// Define the scenario grid read from the parameter file
typedef struct {
    double alpha;
    double beta[MAX_VALUES];
    size_t n_beta;
    double gamma[MAX_VALUES];
    size_t n_gamma;
    double storage_capacity_MWh[MAX_VALUES];
    size_t n_storage;
    double round_trip_efficiency;
    double storage_duration_h;
    int spin_up;
} ScenarioGrid;

// Simulate a given number of hours for a set of model parameters,
// starting from the stored energy initial_storage_MWh
SimulationResults simulate(const HourlyData hourly_data[],
                           ModelParameters parameters,
                           int n_hours,
                           double initial_storage_MWh) {

    SimulationResults results = {0};

    double stored_energy_MWh = initial_storage_MWh;

    // Maximum charging and discharging powers: P_max = E_max / tau
    double max_charge_power_MW =
        parameters.storage_capacity_MWh / parameters.storage_duration_h;

    double max_discharge_power_MW =
        parameters.storage_capacity_MWh / parameters.storage_duration_h;

    for (int t = 0; t < n_hours; t++) {

        // Apply scenario multipliers to the historical profiles
        double demand_MW =
            parameters.alpha * hourly_data[t].consumption_MW;

        double nuclear_MW =
            parameters.beta * hourly_data[t].nuclear_MW;

        double solar_MW =
            parameters.gamma * hourly_data[t].solar_MW;

        double total_production_MW =
            nuclear_MW + solar_MW
            + hourly_data[t].hydro_MW
            + hourly_data[t].additional_MW;

        // Electricity balance before storage
        double balance_MW = total_production_MW - demand_MW;

        double charge_power_MW = 0.0;
        double discharge_power_MW = 0.0;

        // Charge in case of surplus: the most restrictive of the three limits applies
        if (balance_MW > 0.0) {

            charge_power_MW = fmin(
                balance_MW,
                fmin(max_charge_power_MW,
                     (parameters.storage_capacity_MWh - stored_energy_MWh)
                     / (parameters.charge_efficiency * DT))
            );

        // Discharge in case of deficit: the most restrictive of the three limits applies
        } else if (balance_MW < 0.0) {

            discharge_power_MW = fmin(
                -balance_MW,
                fmin(max_discharge_power_MW,
                     parameters.discharge_efficiency * stored_energy_MWh / DT)
            );
        }

        // Update stored energy (losses applied on both charging and discharging)
        stored_energy_MWh = stored_energy_MWh
            + parameters.charge_efficiency * charge_power_MW * DT
            - discharge_power_MW * DT / parameters.discharge_efficiency;

        // Check physical storage energy bounds
        if (!isfinite(stored_energy_MWh) ||
            stored_energy_MWh < -1e-8 ||
            stored_energy_MWh > parameters.storage_capacity_MWh + 1e-8) {
            fprintf(stderr, "Error: Invalid stored energy at hour %d.\n", t);
            exit(EXIT_FAILURE);
        }

        // Enforce storage energy bounds against rounding errors
        stored_energy_MWh = fmax(0.0,
            fmin(parameters.storage_capacity_MWh, stored_energy_MWh));

        // Remaining unmet demand and unused surplus after storage
        double unmet_power_MW =
            fmax(0.0, -balance_MW - discharge_power_MW);

        double unused_surplus_MW =
            fmax(0.0, balance_MW - charge_power_MW);

        results.total_demand_MWh += demand_MW * DT;
        results.unmet_demand_MWh += unmet_power_MW * DT;
        results.unused_surplus_MWh += unused_surplus_MW * DT;
    }

    // Check the consistency of energy indicators
    if (!isfinite(results.total_demand_MWh) ||
        !isfinite(results.unmet_demand_MWh) ||
        !isfinite(results.unused_surplus_MWh) ||
        results.total_demand_MWh <= 0.0 ||
        results.unmet_demand_MWh < 0.0 ||
        results.unmet_demand_MWh > results.total_demand_MWh ||
        results.unused_surplus_MWh < 0.0) {
        fprintf(stderr, "Error: Invalid energy indicators.\n");
        exit(EXIT_FAILURE);
    }

    results.demand_coverage =
        1.0 - results.unmet_demand_MWh / results.total_demand_MWh;

    if (!isfinite(results.demand_coverage) ||
        results.demand_coverage < 0.0 ||
        results.demand_coverage > 1.0) {
        fprintf(stderr, "Error: Invalid demand coverage.\n");
        exit(EXIT_FAILURE);
    }

    results.final_storage_MWh = stored_energy_MWh;

    return results;
}

// Simulate one year; with spin-up, the year is first simulated once
// to obtain the initial stored energy, and only the second pass is kept
SimulationResults simulate_year(const HourlyData hourly_data[],
                                ModelParameters parameters,
                                int spin_up) {

    double initial_storage_MWh = 0.0;

    if (spin_up) {
        SimulationResults spin_up_results =
            simulate(hourly_data, parameters, N_HOURS, 0.0);
        initial_storage_MWh = spin_up_results.final_storage_MWh;
    }

    return simulate(hourly_data, parameters, N_HOURS, initial_storage_MWh);
}

// Verify the implementation against the hand-calculated example
// of the conceptual model (500 MWh battery, 100% efficiencies)
void verify_energy_model(void) {

    // Synthetic data giving the balances +200, +400, -300, -350 MW
    HourlyData verification_data[4] = {
        {"Hour 0", 500.0, 0.0, 700.0, 0.0, 0.0},
        {"Hour 1", 500.0, 0.0, 900.0, 0.0, 0.0},
        {"Hour 2", 500.0, 0.0, 200.0, 0.0, 0.0},
        {"Hour 3", 500.0, 0.0, 150.0, 0.0, 0.0}
    };

    ModelParameters verification_parameters = {0};

    verification_parameters.alpha = 1.0;
    verification_parameters.beta = 1.0;
    verification_parameters.gamma = 1.0;
    verification_parameters.storage_capacity_MWh = 500.0;
    verification_parameters.charge_efficiency = 1.0;
    verification_parameters.discharge_efficiency = 1.0;
    verification_parameters.storage_duration_h = 1.0;

    // With storage: expected E_U = 150 MWh and E_exc = 100 MWh
    SimulationResults verification_results =
        simulate(verification_data, verification_parameters, 4, 0.0);

    if (fabs(verification_results.total_demand_MWh - 2000.0) > 1e-8 ||
        fabs(verification_results.unmet_demand_MWh - 150.0) > 1e-8 ||
        fabs(verification_results.unused_surplus_MWh - 100.0) > 1e-8 ||
        fabs(verification_results.demand_coverage - 0.925) > 1e-8) {
        fprintf(stderr, "Error: Verification with storage failed.\n");
        exit(EXIT_FAILURE);
    }

    // Without storage: expected E_U = 650 MWh and E_exc = 600 MWh
    verification_parameters.storage_capacity_MWh = 0.0;

    verification_results =
        simulate(verification_data, verification_parameters, 4, 0.0);

    if (fabs(verification_results.total_demand_MWh - 2000.0) > 1e-8 ||
        fabs(verification_results.unmet_demand_MWh - 650.0) > 1e-8 ||
        fabs(verification_results.unused_surplus_MWh - 600.0) > 1e-8 ||
        fabs(verification_results.demand_coverage - 0.675) > 1e-8) {
        fprintf(stderr, "Error: Verification without storage failed.\n");
        exit(EXIT_FAILURE);
    }

    printf("Model verification against the hand-calculated example passed.\n");
}

// Read all numbers following a parameter name into an array;
// returns the number of values read
size_t parse_values(const char *text, double values[], size_t max_values) {

    size_t n_values = 0;
    char *end;
    double value = strtod(text, &end);

    while (end != text && n_values < max_values) {
        values[n_values++] = value;
        text = end;
        value = strtod(text, &end);
    }

    return n_values;
}

// Read the scenario grid from the parameter file; returns 0 on success
int read_parameters(const char *filename, ScenarioGrid *grid) {

    FILE *file = fopen(filename, "r");

    if (file == NULL) {
        fprintf(stderr, "Unable to open the parameter file %s.\n", filename);
        return 1;
    }

    // Invalid default values, used to detect parameters missing from the file
    grid->alpha = -1.0;
    grid->n_beta = grid->n_gamma = grid->n_storage = 0;
    grid->round_trip_efficiency = -1.0;
    grid->storage_duration_h = -1.0;
    grid->spin_up = -1;

    char line[512];
    char name[64];
    int offset;
    double values[MAX_VALUES];

    while (fgets(line, sizeof(line), file) != NULL) {

        // Skip comments and empty lines
        if (line[0] == '#' || sscanf(line, "%63s%n", name, &offset) != 1) {
            continue;
        }

        size_t n_values = parse_values(line + offset, values, MAX_VALUES);

        if (n_values == 0) {
            fprintf(stderr, "No value given for parameter %s.\n", name);
            fclose(file);
            return 1;
        }

        if (strcmp(name, "alpha") == 0) {
            grid->alpha = values[0];
        } else if (strcmp(name, "beta") == 0) {
            memcpy(grid->beta, values, n_values * sizeof(double));
            grid->n_beta = n_values;
        } else if (strcmp(name, "gamma") == 0) {
            memcpy(grid->gamma, values, n_values * sizeof(double));
            grid->n_gamma = n_values;
        } else if (strcmp(name, "storage_capacity_MWh") == 0) {
            memcpy(grid->storage_capacity_MWh, values, n_values * sizeof(double));
            grid->n_storage = n_values;
        } else if (strcmp(name, "round_trip_efficiency") == 0) {
            grid->round_trip_efficiency = values[0];
        } else if (strcmp(name, "storage_duration_h") == 0) {
            grid->storage_duration_h = values[0];
        } else if (strcmp(name, "spin_up") == 0) {
            grid->spin_up = (int) values[0];
        } else {
            fprintf(stderr, "Unknown parameter %s.\n", name);
            fclose(file);
            return 1;
        }
    }

    fclose(file);

    if (grid->alpha <= 0.0 || grid->n_beta == 0 || grid->n_gamma == 0 ||
        grid->n_storage == 0 ||
        grid->round_trip_efficiency <= 0.0 || grid->round_trip_efficiency > 1.0 ||
        grid->storage_duration_h <= 0.0 ||
        (grid->spin_up != 0 && grid->spin_up != 1)) {
        fprintf(stderr, "Missing or invalid parameters in %s.\n", filename);
        return 1;
    }

    return 0;
}

// Read the hourly input data; returns 0 on success
int read_hourly_data(const char *filename, HourlyData hourly_data[]) {

    FILE *input_file = fopen(filename, "r");

    if (input_file == NULL) {
        fprintf(stderr, "Unable to open the input CSV file %s.\n", filename);
        return 1;
    }

    char line[256];

    // Skip the CSV header
    if (fgets(line, sizeof(line), input_file) == NULL) {
        fprintf(stderr, "Unable to read the CSV header.\n");
        fclose(input_file);
        return 1;
    }

    for (int t = 0; t < N_HOURS; t++) {

        if (fgets(line, sizeof(line), input_file) == NULL) {
            fprintf(stderr, "Missing hourly data.\n");
            fclose(input_file);
            return 1;
        }

        int fields_read = sscanf(line, "%31[^,],%lf,%lf,%lf,%lf,%lf",
            hourly_data[t].timestamp,
            &hourly_data[t].consumption_MW,
            &hourly_data[t].nuclear_MW,
            &hourly_data[t].solar_MW,
            &hourly_data[t].hydro_MW,
            &hourly_data[t].additional_MW
        );

        if (fields_read != 6) {
            fprintf(stderr, "Invalid hourly data.\n");
            fclose(input_file);
            return 1;
        }
    }

    // Check for unexpected additional rows
    if (fgets(line, sizeof(line), input_file) != NULL) {
        fprintf(stderr, "Unexpected additional rows in the CSV file.\n");
        fclose(input_file);
        return 1;
    }

    fclose(input_file);

    return 0;
}

// Main program: import data and parameters, run all scenarios, export results
int main(void) {

    verify_energy_model();

    // Static storage avoids placing the 8760-hour array on the stack
    static HourlyData hourly_data[N_HOURS];

    if (read_hourly_data(DATA_FILE, hourly_data) != 0) {
        return 1;
    }

    printf("Successfully loaded %d hourly observations.\n", N_HOURS);

    ScenarioGrid grid;

    if (read_parameters(PARAMETER_FILE, &grid) != 0) {
        return 1;
    }

    // Parameters fixed across all simulations;
    // the round-trip efficiency is split equally between charging and discharging
    ModelParameters parameters = {0};
    parameters.alpha = grid.alpha;
    parameters.charge_efficiency = sqrt(grid.round_trip_efficiency);
    parameters.discharge_efficiency = sqrt(grid.round_trip_efficiency);
    parameters.storage_duration_h = grid.storage_duration_h;

    FILE *output_file = fopen(OUTPUT_FILE, "w");

    if (output_file == NULL) {
        fprintf(stderr, "Unable to open the output CSV file.\n");
        return 1;
    }

    fprintf(output_file,
        "beta,gamma,storage_capacity_MWh,"
        "total_demand_MWh,unmet_demand_MWh,"
        "unused_surplus_MWh,demand_coverage\n");

    // Nested loops over nuclear, photovoltaic and storage scenarios
    for (size_t i = 0; i < grid.n_beta; i++) {

        parameters.beta = grid.beta[i];

        for (size_t j = 0; j < grid.n_gamma; j++) {

            parameters.gamma = grid.gamma[j];

            for (size_t k = 0; k < grid.n_storage; k++) {

                parameters.storage_capacity_MWh = grid.storage_capacity_MWh[k];

                SimulationResults results =
                    simulate_year(hourly_data, parameters, grid.spin_up);

                fprintf(output_file,
                    "%.2f,%.2f,%.2f,%.6f,%.6f,%.6f,%.10f\n",
                    parameters.beta,
                    parameters.gamma,
                    parameters.storage_capacity_MWh,
                    results.total_demand_MWh,
                    results.unmet_demand_MWh,
                    results.unused_surplus_MWh,
                    results.demand_coverage);
            }
        }
    }

    if (fclose(output_file) != 0) {
        fprintf(stderr, "Unable to close the output CSV file.\n");
        return 1;
    }

    printf("Successfully completed %zu simulations (spin-up: %s).\n",
        grid.n_beta * grid.n_gamma * grid.n_storage,
        grid.spin_up ? "yes" : "no");

    printf("Results saved to %s.\n", OUTPUT_FILE);

    return 0;
}
