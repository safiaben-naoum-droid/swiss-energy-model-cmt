// Computational model of the Swiss electricity system

#include <stdio.h>
#include <stdlib.h>
#include <math.h>

// Define model constants
#define N_HOURS 8760
#define DT 1.0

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
} SimulationResults;

// Simulate a given number of hours for a set of model parameters
SimulationResults simulate(const HourlyData hourly_data[],
                           ModelParameters parameters,
                           int n_hours) {

    // Initialize simulation results
    SimulationResults results = {0};

    // Initialize stored energy
    double stored_energy_MWh = 0.0;

    // Calculate maximum charging and discharging powers
    double max_charge_power_MW =
        parameters.storage_capacity_MWh / parameters.storage_duration_h;

    double max_discharge_power_MW =
        parameters.storage_capacity_MWh / parameters.storage_duration_h;

    // Simulate each hour of the selected time period
    for (int t = 0; t < n_hours; t++) {

        // Calculate electricity demand
        double demand_MW =
            parameters.alpha * hourly_data[t].consumption_MW;

        // Calculate nuclear and photovoltaic generation
        double nuclear_MW =
            parameters.beta * hourly_data[t].nuclear_MW;

        double solar_MW =
            parameters.gamma * hourly_data[t].solar_MW;

        // Calculate total electricity generation
        double total_production_MW =
            nuclear_MW + solar_MW
            + hourly_data[t].hydro_MW
            + hourly_data[t].additional_MW;

        // Calculate electricity balance before storage
        double balance_MW = total_production_MW - demand_MW;
        
        // Initialize charging and discharging powers
        double charge_power_MW = 0.0;
        double discharge_power_MW = 0.0;

        // Charge the battery in case of surplus
        if (balance_MW > 0.0) {

            charge_power_MW = fmin(
                balance_MW,
                fmin(max_charge_power_MW,
                     (parameters.storage_capacity_MWh - stored_energy_MWh)
                     / (parameters.charge_efficiency * DT))
            );

        // Discharge the battery in case of deficit
        } else if (balance_MW < 0.0) {

            discharge_power_MW = fmin(
                -balance_MW,
                fmin(max_discharge_power_MW,
                     parameters.discharge_efficiency * stored_energy_MWh / DT)
            );
        }
        
        // Update stored energy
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

        // Calculate remaining unmet demand and unused surplus
        double unmet_power_MW =
            fmax(0.0, -balance_MW - discharge_power_MW);

        double unused_surplus_MW =
            fmax(0.0, balance_MW - charge_power_MW);
        
        // Accumulate energy totals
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

    // Calculate demand coverage
    results.demand_coverage =
        1.0 - results.unmet_demand_MWh / results.total_demand_MWh;

    // Check demand coverage bounds
    if (!isfinite(results.demand_coverage) ||
        results.demand_coverage < 0.0 ||
        results.demand_coverage > 1.0) {
        fprintf(stderr, "Error: Invalid demand coverage.\n");
        exit(EXIT_FAILURE);
    }

    return results;
}

// Verify the numerical implementation of the energy model
void test_energy_model(void) {

    // Define synthetic hourly electricity data
    HourlyData test_data[4] = {
        {"Hour 0", 500.0, 0.0, 700.0, 0.0, 0.0},
        {"Hour 1", 500.0, 0.0, 900.0, 0.0, 0.0},
        {"Hour 2", 500.0, 0.0, 200.0, 0.0, 0.0},
        {"Hour 3", 500.0, 0.0, 150.0, 0.0, 0.0}
    };

    // Define model parameters for the numerical test
    ModelParameters test_parameters = {0};

    test_parameters.alpha = 1.0;
    test_parameters.beta = 1.0;
    test_parameters.gamma = 1.0;
    test_parameters.storage_capacity_MWh = 500.0;
    test_parameters.charge_efficiency = 1.0;
    test_parameters.discharge_efficiency = 1.0;
    test_parameters.storage_duration_h = 1.0;

    // Reproduce the conceptual model example with a 500 MWh battery
    SimulationResults test_results =
        simulate(test_data, test_parameters, 4);

    // Compare numerical results with theoretical values
    if (fabs(test_results.total_demand_MWh - 2000.0) > 1e-8 ||
        fabs(test_results.unmet_demand_MWh - 150.0) > 1e-8 ||
        fabs(test_results.unused_surplus_MWh - 100.0) > 1e-8 ||
        fabs(test_results.demand_coverage - 0.925) > 1e-8) {
        fprintf(stderr, "Error: Numerical test with storage failed.\n");
        exit(EXIT_FAILURE);
    }

    // Repeat the numerical test without energy storage
    test_parameters.storage_capacity_MWh = 0.0;

    test_results = simulate(test_data, test_parameters, 4);

    // Compare numerical results with theoretical values
    if (fabs(test_results.total_demand_MWh - 2000.0) > 1e-8 ||
        fabs(test_results.unmet_demand_MWh - 650.0) > 1e-8 ||
        fabs(test_results.unused_surplus_MWh - 600.0) > 1e-8 ||
        fabs(test_results.demand_coverage - 0.675) > 1e-8) {
        fprintf(stderr, "Error: Numerical test without storage failed.\n");
        exit(EXIT_FAILURE);
    }

    printf("All numerical tests passed successfully.\n");
}

// Main program: import data, define scenarios, run simulations and export results
int main(void) {

    // Verify the model before running annual simulations
    test_energy_model();

    // Allocate memory for the hourly electricity data
    HourlyData hourly_data[N_HOURS];

    // Open the hourly electricity data file
    FILE *input_file = fopen("data/hourly_data_2025.csv", "r");

    if (input_file == NULL) {
        fprintf(stderr, "Unable to open the input CSV file.\n");
        return 1;
    }

    // Skip the CSV header
    char line[256];

    if (fgets(line, sizeof(line), input_file) == NULL) {
        fprintf(stderr, "Unable to read the CSV header.\n");
        fclose(input_file);
        return 1;
    }

    // Read hourly electricity data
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

    // Close the input file
    fclose(input_file);

    // Confirm successful data import
    printf("Successfully loaded %d hourly observations.\n", N_HOURS);

    // Initialize model parameters
    ModelParameters parameters = {0};

    // Define the electricity demand multiplier
    parameters.alpha = 1.0;

    // Define nuclear generation scenarios
    double beta_values[] = {1.0, 0.5, 0.0};

    // Define photovoltaic generation scenarios
    double gamma_values[] = {1.0, 1.5, 2.0, 2.5, 3.0,
                             3.5, 4.0, 4.5, 5.0};

    // Define additional storage capacity scenarios in MWh
    double storage_capacity_values[] = {
        0.0, 1000.0, 2000.0, 5000.0,
        10000.0, 20000.0, 40000.0, 80000.0
    };

    // Define charging and discharging efficiencies
    parameters.charge_efficiency = sqrt(0.85);
    parameters.discharge_efficiency = sqrt(0.85);

    // Define the nominal storage duration in hours
    parameters.storage_duration_h = 4.0;

    // Determine the number of values for each variable parameter
    size_t n_beta = sizeof(beta_values) / sizeof(beta_values[0]);

    size_t n_gamma = sizeof(gamma_values) / sizeof(gamma_values[0]);

    size_t n_storage = sizeof(storage_capacity_values)
        / sizeof(storage_capacity_values[0]);
    
    // Open the output CSV file
    FILE *output_file = fopen("results/scenario_results.csv", "w");

    if (output_file == NULL) {
        fprintf(stderr, "Unable to open the output CSV file.\n");
        return 1;
    }

    // Write the CSV header
    fprintf(output_file,
        "beta,gamma,storage_capacity_MWh,"
        "total_demand_MWh,unmet_demand_MWh,"
        "unused_surplus_MWh,demand_coverage\n");

    // Iterate over all nuclear generation scenarios
    for (size_t i = 0; i < n_beta; i++) {

        parameters.beta = beta_values[i];

        // Iterate over all photovoltaic generation scenarios
        for (size_t j = 0; j < n_gamma; j++) {

            parameters.gamma = gamma_values[j];

            // Iterate over all storage capacity scenarios
            for (size_t k = 0; k < n_storage; k++) {

                parameters.storage_capacity_MWh = storage_capacity_values[k];

                // Run the annual simulation
                SimulationResults results = simulate(hourly_data, parameters, N_HOURS);

                // Write simulation parameters and results to the CSV file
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
    
    // Close the output CSV file
    if (fclose(output_file) != 0) {
        fprintf(stderr, "Unable to close the output CSV file.\n");
        return 1;
    }

    // Confirm successful completion of the simulations
    printf("Successfully completed %zu simulations.\n",
        n_beta * n_gamma * n_storage);

    printf("Results saved to results/scenario_results.csv.\n");

    return 0;
}
