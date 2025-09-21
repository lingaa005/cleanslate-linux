# Get compiler and linker flags from pkg-config
CFLAGS := $(shell pkg-config --cflags gtk4)
LIBS := $(shell pkg-config --libs gtk4)

# Name of the final executable
TARGET := cleanslate_gtk

# Find all .c files in the src directory
SOURCES := $(wildcard src/*.c)
# Generate a list of corresponding .o object files
OBJECTS := $(SOURCES:.c=.o)

# Default target: build the executable
all: $(TARGET)

# Rule to link the object files into the final executable
$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) -o $(TARGET) $(LIBS)

# Rule to compile a .c source file into a .o object file
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Target to clean up build files
clean:
	rm -f src/*.o $(TARGET)

.PHONY: all clean
