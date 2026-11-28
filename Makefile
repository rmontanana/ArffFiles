SHELL := /bin/bash
.DEFAULT_GOAL := help
.PHONY: help build test clean coverage conan-create conan-build conan-upload

f_debug = build_debug
test_targets = unit_tests_arffFiles
n_procs = -j 16
# The unbalanced parenthesis of "project(ArffFiles" would break make's own paren
# matching inside $(shell ...), so the pattern is anchored on "project" instead.
version := $(shell grep -A2 "^project" CMakeLists.txt | sed -n 's/.*VERSION \([0-9.]*\).*/\1/p' | head -1)

define ClearTests
	@for t in $(test_targets); do \
		if [ -f $(f_debug)/tests/$$t ]; then \
			echo ">>> Cleaning $$t..." ; \
			rm -f $(f_debug)/tests/$$t ; \
		fi ; \
	done
	@nfiles="$(find . -name "*.gcda" -print0)" ; \
	if test "${nfiles}" != "" ; then \
		find . -name "*.gcda" -print0 | xargs -0 rm 2>/dev/null ;\
	fi ; 
endef

clean: ## Clean the tests info
	@echo ">>> Cleaning Debug ArffFiles tests...";
	$(call ClearTests)
	@echo ">>> Done";

build: ## Build a debug version of the project
	@echo ">>> Building Debug ArffFiles...";
	@if [ -d $(f_debug) ]; then rm -rf $(f_debug); fi
	@mkdir $(f_debug); 
	conan install . -of $(f_debug) -s build_type=Debug -b missing 
	cmake -B $(f_debug) -S . -DCMAKE_BUILD_TYPE=Debug -DCMAKE_TOOLCHAIN_FILE=$(f_debug)/conan_toolchain.cmake -DENABLE_TESTING=ON
	cmake --build $(f_debug) -t $(test_targets) $(n_procs)
	@echo ">>> Done";

opt = ""
test: ## Run tests (opt="-s") to verbose output the tests
	@echo ">>> Running ArffFiles tests...";
	@$(MAKE) clean
	@cmake --build $(f_debug) -t $(test_targets) $(n_procs)
	@for t in $(test_targets); do \
		if [ -f $(f_debug)/tests/$$t ]; then \
			cd $(f_debug)/tests ; \
			./$$t $(opt) ; \
		fi ; \
	done
	@echo ">>> Done";

conan-create: ## Create the conan package (header-only, one package for Release and Debug)
	@echo ">>> Creating the conan package...";
	@# -b missing: catch2 is a test_requires, so it is part of the graph even
	@# though packaging never compiles the tests. ConanCenter has no binary for
	@# every compiler/build_type combination a default profile may name (GCC 15,
	@# for instance), and without this flag conan create aborts on the missing
	@# binary instead of building it from source, as `make build` already does.
	@conan create . --profile default -b missing
	@echo ">>> Done";

conan-build: conan-create ## Former name of conan-create

conan-upload: ## Upload the created package to the Cimmeria remote
	@if [ -z "$(version)" ]; then echo ">>> Could not read the version from CMakeLists.txt"; exit 1; fi; \
	if ! conan remote list | grep -q "Cimmeria"; then \
		echo ">>> Remote 'Cimmeria' is not configured. To set it up:"; \
		echo "    conan remote add Cimmeria https://conan.rmontanana.es/artifactory/api/conan/Cimmeria"; \
		echo "    conan remote login Cimmeria <username>"; \
		exit 1; \
	fi; \
	echo ">>> Uploading arff-files/$(version) to Cimmeria..."; \
	conan upload arff-files/$(version) --remote=Cimmeria; \
	echo ">>> Done"

coverage: ## Run tests with code coverage report
	@echo ">>> Building with code coverage...";
	@if [ -d $(f_debug) ]; then rm -rf $(f_debug); fi
	@mkdir $(f_debug); 
	conan install . -of $(f_debug) -s build_type=Debug -b missing 
	cmake -B $(f_debug) -S . -DCMAKE_BUILD_TYPE=Debug -DCMAKE_TOOLCHAIN_FILE=$(f_debug)/conan_toolchain.cmake -DENABLE_TESTING=ON -DCODE_COVERAGE=ON
	cmake --build $(f_debug) -t $(test_targets) $(n_procs)
	@echo ">>> Running tests for coverage...";
	@cd $(f_debug)/tests && ./$(test_targets)
	@echo ">>> Generating coverage data...";
	@which lcov >/dev/null || (echo ">>> Please install lcov"; exit 1)
	@# lcov 2.x turns into errors what used to be warnings, and AppleClang's gcov
	@# emulation trips several of them on the Catch2 headers (inconsistent,
	@# unsupported) and on the test file itself (format). They are all about
	@# files the --remove step discards anyway, so ignoring them is safe.
	@# stdout is silenced but stderr is not: a real failure has to be visible.
	@# --filter brace drops lines holding nothing but a closing brace. Clang
	@# attributes the exception landing pad of a function to its final '}', and
	@# no test can execute that block, so without the filter those lines would
	@# sit permanently uncovered.
	@# 'region' has to be listed too: lcov drops it from the defaults as soon as
	@# --filter is given, and it is the filter that honours LCOV_EXCL_* markers.
	@cd $(f_debug) && lcov --capture --directory . --demangle-cpp --filter brace,region \
		--ignore-errors inconsistent,inconsistent \
		--ignore-errors mismatch,mismatch \
		--ignore-errors gcov,gcov \
		--ignore-errors unsupported,unsupported \
		--ignore-errors format,format \
		--output-file coverage.info >/dev/null
	@cd $(f_debug) && lcov --remove coverage.info '*/tests/*' '$(HOME)/.conan2/*' '/usr/*' --output-file coverage_filtered.info --ignore-errors unused,unused >/dev/null
	@echo ""
	@echo ">>> Library Files Coverage:"
	@# Compute rates straight from the .info (LH=lines hit, LF=lines found).
	@# lcov 2.0's --list miscomputes these columns, so we don't rely on it.
	@# LC_ALL=C so printf's %f uses a dot, not the locale's decimal comma.
	@cd $(f_debug) && LC_ALL=C awk -F: ' \
		/^SF:/   { sf=$$2; sub(/.*\//,"",sf); if(!(sf in seen)){seen[sf]=1; order[++n]=sf} } \
		/^LF:/   { lf[sf]+=$$2 } \
		/^LH:/   { lh[sf]+=$$2 } \
		END { \
			printf "  %-22s %7s  %s\n", "File", "Lines", "Covered/Total"; \
			printf "  %-22s %7s  %s\n", "----", "-----", "-------------"; \
			for(i=1;i<=n;i++){ s=order[i]; r=(lf[s]?100*lh[s]/lf[s]:0); th+=lh[s]; tf+=lf[s]; \
				printf "  %-22s %6.1f%%  %d/%d\n", s, r, lh[s], lf[s] } \
			printf "  %-22s %6.1f%%  %d/%d\n", "TOTAL", (tf?100*th/tf:0), th, tf }' coverage_filtered.info
	@echo ">>> Done";

help: ## Show help message
	@IFS=$$'\n' ; \
	help_lines=(`grep -hE '^[a-zA-Z_-]+:.*##' $(MAKEFILE_LIST) | sed -e 's/\\$$//' | sed -e 's/##/:/'`); \
	printf "%s\n" "ArffFiles library v$(version)"; \
	printf "%s\n\n" "Header-only library to read ARFF files into STL vectors"; \
	printf "%s\n\n" "Usage: make [task]"; \
	printf "%-20s %s\n" "task" "help" ; \
	printf "%-20s %s\n" "------" "----" ; \
	for help_line in $${help_lines[@]}; do \
		IFS=$$':' ; \
		help_split=($$help_line) ; \
		help_command=`echo $${help_split[0]} | sed -e 's/^ *//' -e 's/ *$$//'` ; \
		help_info=`echo $${help_split[2]} | sed -e 's/^ *//' -e 's/ *$$//'` ; \
		printf '\033[36m'; \
		printf "%-20s %s" $$help_command ; \
		printf '\033[0m'; \
		printf "%s\n" $$help_info; \
	done
