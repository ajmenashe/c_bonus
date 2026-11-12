# Part A build rules, included by the top-level Makefile.
#   make binding  build only binding/libbus.so
# libbus.so is the one build output outside build/: bus_module.py loads it from this folder.
# Paths are relative to the repo root.

# Shared library from Ex2's sort and checker code (no main.c).
BINDING_SRC := ex2/sort_bus_lines.c ex2/test_bus_lines.c
BINDING_LIB := binding/libbus.so

ALL_TARGETS += $(BINDING_LIB)
PHONY       += binding
CLEAN_FILES += $(BINDING_LIB)

binding: $(BINDING_LIB)

$(BINDING_LIB): $(BINDING_SRC) $(EX2_HDR)
	$(CC) $(CFLAGS) -fPIC -shared $(BINDING_SRC) -o $@
