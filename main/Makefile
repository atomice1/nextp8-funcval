# Main Functionality Tests Makefile (run from main/)

.PHONY: all lib clean model-all sim-all

# All test directories (relative to main/)
# Note: 00_menu is built separately (it includes all other test suites)
TEST_DIRS = 01_version_info \
            03_joystick \
            04_mouse \
            05a_built_in_keyboard \
            05b_external_keyboard \
            06_sdspi \
            07_i2c \
            08_advanced_screen_output \
            09_uart_esp \
            10_digital_audio \
            12_palette \
            13_p8audio \
            14_overlay \
            15_hid_inputs

all: lib
	@echo "Building all main functionality tests..."
	@for dir in $(TEST_DIRS); do \
		echo "Building $$dir..."; \
		$(MAKE) -C $$dir || exit 1; \
	done
	@echo "All tests built successfully!"

lib:
	@$(MAKE) -C ../common

clean:
	@echo "Cleaning all main functionality tests..."
	@for dir in $(TEST_DIRS); do \
		echo "Cleaning $$dir..."; \
		$(MAKE) -C $$dir clean; \
	done
	@echo "All tests cleaned!"
	@$(MAKE) -C ../common clean

model-all: all
	@echo "Running all tests on the model..."
	./run_all_tests.sh model

sim-all: all
	@echo "Running all tests in simulation..."
	./run_all_tests.sh sim
