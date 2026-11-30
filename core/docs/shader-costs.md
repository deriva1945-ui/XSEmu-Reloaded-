# Where a run's shader time went

Every run writes what its pipelines cost, per key, beside the pipeline
library: which of them the library had, and of the rest, how much was our
translator and how much the driver's compiler. Before this, a run said only
that a pipeline took over a second (`slow-pipelines.txt`) and the library's
trail said per pipeline whether it was loaded or made — in a ring in memory
that a crash ends. Neither split the second in two.

## Files, in the cache's `pipelines` folder

| File | What it holds |
|---|---|
| `pipeline-costs.txt` | one line per key: `key loaded translate_ms load_ms make_ms dxil_bytes`, where `loaded` is 1 when the library had it. Written whole, atomically, with each save of the library. A key compiled once stays until a run loads it quickly, and then its line changes to say so. |
| `pipeline-runs.txt` | the number of runs that have reached a pipeline, so a log says which run it is. |
| `slow-pipelines.txt` | unchanged: keys whose last build took over a second. |
| `early-pipelines.txt` | unchanged: keys an earlier run drew with. |

`translate_ms` is the part of the build spent in `victory-shader`; it is 0
when the translation came from the disk cache. `load_ms` is what the
library's lookup took (on a miss, the lookup that failed). `make_ms` is the
driver's `CreateGraphicsPipelineState`/`CreateComputePipelineState`.
`dxil_bytes` is what the pipeline's stages hold after translation.

## The run's line

At every save and at the end of the run:

```
shader run 4: 1903 loaded, 0 made, 2 translated (0 ms of it outside a build),
  41 ms loading, 0 ms making, 0 ms waited, 0 draws dropped
```

`translated` counts translations the translator actually made — a cache
miss, and the linked mesh and pixel variants, which are cached apart — not
shaders read back from the disk cache. The part marked "outside a build" is
translation done on a title thread inside a frame: the first draw of a
shader that no pipeline had translated yet, which no wait budget covers. It
should be 0 on a warm run; anything else is worth a look.

`waited` is the total milliseconds title threads spent waiting for a
pipeline, and `drops` the draws dropped because their pipeline was not made
in time (`make.rs`'s budgets).

## `VICTORY_SHADER_GATE=1`: a two-run check

With the switch set, the end of a run says one of:

```
SHADER GATE: PASS, nothing compiled this run
SHADER GATE: FAIL, a run that should have compiled nothing compiled 17 pipelines (worst 4412 ms, 2da2697fafe329e8664b71590f2d5efc)
SHADER GATE: INCOMPLETE, 3 builds were still running at the end of the run; nothing they compiled is counted
```

`INCOMPLETE` is not a pass: the run ends without joining its pipeline
workers, so a build still in flight may compile after the gate read the
counters. A run that ends `INCOMPLETE` says nothing about whether it
compiled; quit it again, or read the next run.

The **second** run of a build on a warm cache must PASS. Run it twice, on the
same build, with the same cache folder, and read the second run's line. On
the first run the gate fails by design: the cache is cold.

`VICTORY_LOG=info VICTORY_LOG_FILE=<path>` keeps the lines.

## What a check on a PC captures

1. Run 1: launch, reach the world, play for two minutes, quit normally.
2. Run 2: the same, with `VICTORY_SHADER_GATE=1`.
3. From run 2's log: `shader run`, `SHADER GATE`, `host pipeline library
   loaded` (or `rejected`/`no host pipeline library yet`), `host pipeline
   library saved`, `shader translated` lines (each has `dxil=` bytes), and
   the `frame times` lines.

Run 2 compiling anything means the library did not serve it: the summary's
`made` count and the `pipeline-costs.txt` lines say which pipelines and how
long each of them took.
