# Sensor Unit Contract

A read-only C++17 preflight for measurement exports. Check a batch before importing it into a dashboard, time-series database, or CSV/TSV reporting pipeline. Each sensor declares an inclusive range in its own canonical unit; the tool converts compatible readings before comparing them. It also flags sensors whose valid, convertible rows mix unit labels in a single export, even when all individual values are in range.

## Try it

Requires a C++17 compiler and Make (Python 3 for the CLI tests).

```sh
make
./sensor-unit-contract examples/units.tsv examples/sensors.tsv examples/readings.tsv
make test
```

In the synthetic batch, a 280.15 K cold-room reading is flagged as 7 C against the 0–5 C contract. A 50 cm tank reading is accepted at the 0.5 m lower bound, but a pressure reading for the same sensor is rejected. The report also finds an undeclared unit, an unknown sensor, and a sensor exporting both C and K. The demo deliberately exits 1 with 7 rows, 3 passing the individual checks, and 5 findings (one is batch-level).

## Input files

Use tab separators, case-sensitive identifiers and exact headers on the first line. Empty lines after the header are ignored. Quoted fields and embedded tabs are not supported. Use finite decimal numbers (scientific notation is accepted).

| File | Columns, in order | Meaning |
|---|---|---|
| Units | `unit dimension scale offset` | To a shared reference for the named dimension: `reference = value * scale + offset`. Scale must be positive. Assign offset 0 for multiplicative units. |
| Sensors | `sensor canonical_unit min max` | Allowed interval expressed in the canonical unit, which must be declared. |
| Readings | `sensor unit value` | One measurement per row. The input order is retained for row findings. |

A reading from unit A to canonical unit B is evaluated as `(value * scaleA + offsetA - offsetB) / scaleB`. The unit table is the source of truth: there are no automatic aliases, inferred dimensions, or hardcoded conversions. Comparisons use long double and a small relative tolerance for floating-point roundoff. If contractual cutoffs require exact decimal arithmetic, this CLI is not intended for that use.

Output is TSV: status, original input line (or dash for batch findings), sensor ID, and detail. The final line summarizes total readings, individually passing readings and findings. `MIXED_UNITS` lists only valid, compatible, convertible units (including out-of-range rows) and does not subtract rows from the accepted count.

Exit codes: **0** no findings; **1** audit findings; **2** file, format, contract, or invocation error. For malformed input use stderr; the tool never prints a partial audit or modifies a file.

MIT licensed.
