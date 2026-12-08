"""Writes the fuzz seed inputs into fuzz/seeds/. Plan: docs/plans/fuzzing.md

Run from anywhere: python3 fuzz/make_seeds.py
Each seed is stops.csv, a line "----SEGMENTS----", then segments.csv (see
fuzz/fuzz_graph.c). Most are valid; a few sit just past one rule, so the
fuzzer starts close to every limit. `make fuzz-replay` prints each one's status.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SEEDS = ROOT / "fuzz" / "seeds"
SEP = b"----SEGMENTS----\n"
STOPS_HEADER = b"stop_id,name,lat,lon\n"
SEGS_HEADER = b"line,direction,from_stop_id,to_stop_id,distance_m,duration_s,frequency_min\n"


def seed(stops_rows, seg_rows, newline=b"\n", final_newline=True):
    def block(header, rows, end):
        lines = [header.rstrip(b"\n")] + [r.encode() if isinstance(r, str) else r for r in rows]
        return newline.join(lines) + (newline if end else b"")
    # stops.csv always ends in a line end: the separator must start a line.
    return (block(STOPS_HEADER, stops_rows, True) + SEP
            + block(SEGS_HEADER, seg_rows, final_newline))


def main():
    SEEDS.mkdir(parents=True, exist_ok=True)
    two = ["0,A,31.7,35.2", "1,B,31.8,35.3"]
    one_seg = ["x,0,0,1,500,60,15"]
    seeds = {
        "real_data": (ROOT / "data" / "stops.csv").read_bytes() + SEP
                     + (ROOT / "data" / "segments.csv").read_bytes(),
        "min_valid": seed(two, one_seg),
        "crlf": seed(two, one_seg, newline=b"\r\n"),
        "no_final_newline": seed(two, one_seg, final_newline=False),
        "both_directions": seed(two + ["2,C,31.9,35.4"],
                                ["x,0,0,1,500,60,15", "x,0,1,2,500,60,15",
                                 "x,1,2,1,500,60,15", "x,1,1,0,500,60,15"]),
        "loop_line": seed(two + ["2,C,31.9,35.4"],
                          ["x,0,0,1,1,1,1", "x,0,1,2,1,1,1", "x,0,2,0,1,1,1",
                           "x,0,0,1,1,1,1"]),
        "limits": seed(["0," + "N" * 64 + ",-90,-180", "1,b,90.0000,180", "002,c,0,0"],
                       ["abcdefghijklmnopqrst,1,0,1,100000,7200,1440",
                        "y,0,2,1,0,1,1", "y,0,1,000,0,1,1"]),
        "long_line": seed(["0,A,31." + "7" * 500 + ",35.2", "1,B,31.8,35.3"], one_seg),
        "names": seed(["0,Safra Campus/University Entry Terminal,31.7,35.2",
                       "1,a b-c.d(e)&f;g:h!,31.8,35.3"], one_seg),
        "empty_segments": seed(two, []).replace(SEGS_HEADER, b""),
        "stops_only": STOPS_HEADER + b"\n".join(s.encode() for s in two) + b"\n",
        "not_contiguous": seed(two, ["x,0,0,1,1,1,1", "y,0,1,0,1,1,1", "x,0,1,0,1,1,1"]),
        "broken_chain": seed(two + ["2,C,31.9,35.4"], ["x,0,0,1,1,1,1", "x,0,2,1,1,1,1"]),
        "frequency_change": seed(two, ["x,0,0,1,1,1,1", "x,0,1,0,1,1,2"]),
    }
    for name, data in seeds.items():
        (SEEDS / name).write_bytes(data)
    print(f"wrote {len(seeds)} seeds to {SEEDS.relative_to(ROOT)}/")


if __name__ == "__main__":
    main()
