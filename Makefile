# Build the C model: run `make` from the project root before `bash run.sh`
CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -O2
LIBS = -lm

TARGET = bin/energy_model
SRC = src/energy_model.c

$(TARGET): $(SRC)
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

clean:
	rm -f $(TARGET)
