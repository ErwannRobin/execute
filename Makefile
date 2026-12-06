# Use pnpm from PATH, or through mise when the toolchain isn't activated in the shell.
PNPM ?= $(if $(shell command -v pnpm),pnpm,mise exec -- pnpm)
LIB  := --filter @disjukr/execute

.DEFAULT_GOAL := help

.PHONY: help setup tools submodules install dev dev-lib build build-lib check test test-desktop preview clean distclean

help: ## Show available targets
	@awk 'BEGIN {FS = ":.*## "} /^[a-zA-Z_-]+:.*## / {printf "  \033[36m%-14s\033[0m %s\n", $$1, $$2}' $(MAKEFILE_LIST)

setup: tools submodules install ## Install toolchain, submodules and dependencies

tools: ## Install pinned toolchain (node, pnpm, zig, binaryen, wabt) via mise
	@command -v mise >/dev/null || { \
		echo "error: mise not found. Install it with 'brew install mise' (or 'curl https://mise.run | sh'), then re-run 'make setup'." >&2; \
		exit 1; }
	mise trust
	mise install

submodules: ## Init/update git submodules (vendor/wine)
	git submodule update --init --recursive

install: ## Install pnpm dependencies
	$(PNPM) install --frozen-lockfile

dev: ## Build runtime and start the site dev server
	$(PNPM) dev

dev-lib: ## Start the library file-picker demo
	$(PNPM) $(LIB) dev

build: ## Build runtime, type-check and build the site
	$(PNPM) build

build-lib: ## Build the @disjukr/execute library only
	$(PNPM) $(LIB) build

check: ## Type-check site and library
	$(PNPM) check
	$(PNPM) $(LIB) check

test: ## Build and run Windows tests
	$(PNPM) $(LIB) test

test-desktop: ## Run desktop tests
	$(PNPM) $(LIB) test:desktop

preview: ## Preview the production site build
	$(PNPM) preview

clean: ## Remove build outputs
	rm -rf build dist lib/dist

distclean: clean ## Also remove node_modules
	rm -rf node_modules lib/node_modules
