"""Print the 10th Fibonacci number, computed in C through fib_module.

Build the library first (from the repo root): make fib
Run: python3 fib/main.py
"""
from fib_module import fib


def main():
    print(fib(10))


if __name__ == "__main__":
    main()
