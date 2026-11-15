# Fibonacci warm-up build rules, included by the top-level Makefile.
#   make fib  build only fib/libfib.so
# libfib.so is built in fib/, outside build/, so a Python wrapper can load it
# from next to fib.c (same exception as binding/libbus.so).
# Paths are relative to the repo root.

FIB_SRC := fib/fib.c
FIB_HDR := fib/fib.h
FIB_LIB := fib/libfib.so

ALL_TARGETS += $(FIB_LIB)
PHONY       += fib
CLEAN_FILES += $(FIB_LIB)

fib: $(FIB_LIB)

$(FIB_LIB): $(FIB_SRC) $(FIB_HDR)
	$(CC) $(CFLAGS) -fPIC -shared $(FIB_SRC) -o $@