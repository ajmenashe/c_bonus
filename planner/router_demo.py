"""Best route and alternatives from Givat Ram to Mount Scopus, through the C router.

Run from the repo root after `make router-lib` (Linux / WSL):
    python3 planner/router_demo.py
"""

from pathlib import Path

from router import Router

DATA_DIR = Path(__file__).resolve().parent.parent / "data"
FROM_NAME = "Safra Campus/University Entry Terminal"        # Givat Ram campus
TO_NAME = "Hebrew University Mount Scopus/Martin Buber"     # Mount Scopus campus


def stop_id(router, name):
    for stop in router.stops():
        if stop.name == name:
            return stop.id
    raise SystemExit(f"stop {name!r} not found in {DATA_DIR / 'stops.csv'}")


def main():
    with Router(DATA_DIR) as router:
        src, dst = stop_id(router, FROM_NAME), stop_id(router, TO_NAME)
        routes = router.route(src, dst)
        print(f"{FROM_NAME} -> {TO_NAME}")
        if not routes:
            print("No route.")
            return
        for i, route in enumerate(routes):
            label = "Best" if i == 0 else f"Alternative {i}"
            print(f"\n{label}: {route.travel_min:.1f} min, {route.transfers} transfer(s), "
                  f"cost {route.cost_s} s")
            for leg in route.legs:
                print(f"  line {leg.line} dir {leg.direction}: board at {leg.board_name}, "
                      f"wait {leg.wait_min:.1f} min, ride {leg.ride_min:.1f} min "
                      f"to {leg.alight_name}")


if __name__ == "__main__":
    main()
