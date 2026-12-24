#!/usr/bin/env python3
"""Convert a KONECT wikipedia_link_* edge list (plain TSV, "from\\tto" per
line, '%'-prefixed comment lines skipped) into a .gexf, keeping only the
top --top-n nodes by total degree (in + out) and the edges between them.

Two passes over the TSV: the first sizes up every node's degree, the second
streams out only the edges whose endpoints both survived the cut. Node ids
in the output are dense and reassigned (highest degree first), independent
of the original KONECT ids.
"""

import argparse
import array
import heapq
import sys
import time

HEADER = """<?xml version="1.0" encoding="UTF-8"?>
<gexf xmlns:viz="http://www.gexf.net/1.3/viz" version="1.3">
  <graph defaultedgetype="directed">
    <nodes>
"""

NODES_END_EDGES_START = """    </nodes>
    <edges>
"""

FOOTER = """    </edges>
  </graph>
</gexf>
"""

COLOR_LOW = (70, 110, 220)
COLOR_HIGH = (230, 60, 40)


def log(msg):
    print(f"[{time.strftime('%H:%M:%S')}] {msg}", file=sys.stderr, flush=True)


def iter_edges(path):
    with open(path, "r", buffering=1 << 20) as f:
        for line in f:
            if not line or line[0] == "%":
                continue
            parts = line.split()
            if len(parts) < 2:
                continue
            yield int(parts[0]), int(parts[1])


def compute_degrees(path, initial_capacity):
    degree = array.array("I", bytes(4 * initial_capacity))
    max_id = 0
    count = 0
    for u, v in iter_edges(path):
        hi = u if u > v else v
        if hi >= len(degree):
            degree.extend(bytes(4 * (hi - len(degree) + 1)))
        degree[u] += 1
        degree[v] += 1
        if hi > max_id:
            max_id = hi
        count += 1
        if count % 50_000_000 == 0:
            log(f"pass 1: {count:,} edges scanned")
    log(f"pass 1 done: {count:,} edges, {max_id:,} max node id")
    return degree


def pack_color(r, g, b, a=255):
    return (r << 24) | (g << 16) | (b << 8) | a


def lerp_color(t):
    r = round(COLOR_LOW[0] + (COLOR_HIGH[0] - COLOR_LOW[0]) * t)
    g = round(COLOR_LOW[1] + (COLOR_HIGH[1] - COLOR_LOW[1]) * t)
    b = round(COLOR_LOW[2] + (COLOR_HIGH[2] - COLOR_LOW[2]) * t)
    return pack_color(r, g, b)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("input", help="path to the extracted KONECT out.* TSV file")
    ap.add_argument("output", help="path to write the .gexf to")
    ap.add_argument("--top-n", type=int, default=100_000,
                    help="keep this many highest-degree nodes (default: 100000)")
    ap.add_argument("--min-radius", type=float, default=4.0)
    ap.add_argument("--max-radius", type=float, default=40.0)
    ap.add_argument("--initial-capacity", type=int, default=13_700_000,
                    help="pre-sized degree array; grows automatically if exceeded")
    args = ap.parse_args()

    degree = compute_degrees(args.input, args.initial_capacity)

    log(f"selecting top {args.top_n:,} nodes by degree")
    top_ids = heapq.nlargest(args.top_n, range(len(degree)), key=degree.__getitem__)
    top_ids = [i for i in top_ids if degree[i] > 0]
    id_map = {orig: dense for dense, orig in enumerate(top_ids)}
    log(f"selected {len(id_map):,} nodes")

    degrees_selected = [degree[i] for i in top_ids]
    min_deg = min(degrees_selected)
    max_deg = max(degrees_selected)
    span = max_deg - min_deg or 1
    log(f"degree range among selected nodes: {min_deg:,} .. {max_deg:,}")

    import math

    def norm(d):
        return math.log1p(d - min_deg) / math.log1p(span)

    with open(args.output, "w", buffering=1 << 20) as out:
        out.write(HEADER)
        for dense_id, orig_id in enumerate(top_ids):
            d = degree[orig_id]
            t = norm(d)
            radius = args.min_radius + (args.max_radius - args.min_radius) * t
            color = lerp_color(t)
            out.write(
                f'      <node id="{dense_id}" label="{orig_id}">\n'
                f'        <viz:color r="{(color >> 24) & 0xFF}" '
                f'g="{(color >> 16) & 0xFF}" b="{(color >> 8) & 0xFF}" a="1.0"/>\n'
                f'        <viz:size value="{radius:.3f}"/>\n'
                f'      </node>\n'
            )
        out.write(NODES_END_EDGES_START)

        kept = 0
        scanned = 0
        edge_id = 0
        for u, v in iter_edges(args.input):
            scanned += 1
            if scanned % 50_000_000 == 0:
                log(f"pass 2: {scanned:,} edges scanned, {kept:,} kept")
            du = id_map.get(u)
            if du is None:
                continue
            dv = id_map.get(v)
            if dv is None:
                continue
            out.write(f'      <edge id="{edge_id}" source="{du}" target="{dv}"/>\n')
            edge_id += 1
            kept += 1
        out.write(FOOTER)
        log(f"pass 2 done: {kept:,} edges kept out of {scanned:,}")

    log(f"wrote {args.output}")


if __name__ == "__main__":
    main()
