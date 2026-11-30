# The XSEmu Core's memory: what it pages out, and what spills

The XSEmu Core (VIctory-NVIDIA) holds a host copy of every title texture a frame uses, and a
committed host copy takes the card's memory from the moment it is made. The title believes it has
more than the card has — its budget is patched up to the console's 13 312 MiB against a 10 GB card
— so Windows pages memory out on its own when the total passes what the card has: it picks the
victim, at a moment of its own choosing, and the frame that wanted the memory is the one that
waits.

`core/crates/victory-gpu/src/vram.rs` gives that decision to the layer. D3D12 keeps what it pages
out, so paging a texture back costs a `MakeResident` (or a fault), never another upload.

## Switches

Off by default; both are read once, at the first host texture.

| Variable | What it does |
|---|---|
| `VICTORY_VRAM_EVICT=1` | Pages out the coldest host copies for an allocation that needs room, and again when the card refuses one (`E_OUTOFMEMORY`). A creation that still does not fit is made in the PC's shared memory instead (`D3D12_HEAP_TYPE_CUSTOM`, `D3D12_MEMORY_POOL_L0`). |
| `VICTORY_VRAM_BUDGET=1` | A pass over the card's budget once a second, whether or not anything is allocated. Three passes in a row that are undone stand it down for 15 s. |
| `VICTORY_VRAM_HIGH_PCT` (90) | Where a pass starts, as a whole percent of the card's budget. Also the share above which an allocation is not made on the card when the card cannot take it. |
| `VICTORY_VRAM_LOW_PCT` | Where a pass stops: 85 for the once-a-second pass, 80 for the pass an allocation asks for. A value that is not 1 to 100, or a low that is not below the high, is refused and the defaults are used. |
| `VICTORY_VRAM_BUDGET_MB` | Caps the budget both measure against, as before (it was already read by `Host::video_memory`). |

What is paged out is a host copy of a title texture that nothing asked for in a frame and a
quarter of a second (an allocation asking for room) or four frames and one and a half seconds (the
pass), plain textures before render targets, depth textures and unordered-access ones, the bigger
before the smaller. Heaps and buffers the layer makes for itself are not tracked, so a run under
pressure relieves the texture half.

## What a run says

Every line a run needs is already in its log; these are this module's:

- `card memory: paged out host copies nothing asked for; N MB of the card's own in use of a budget
  of M MB` — one round that moved memory (at most one every 5 s, the first at once). `pass=true`
  for the once-a-second pass.
- `card memory: the card would not take memory, which is made in the PC's shared memory instead
  (VICTORY_VRAM_EVICT)` — a spill, with its size, the first four only.
- `card memory pass: the card's own memory is over its high water mark and nothing was cold enough
  to page out` — the pass is pressed and has nothing to take (at most one every 15 s).
- `card memory pass: less than 80% of what the last pass paged out is still out (a submission
  makes resident what it uses); no pass for a while` — the pass is not helping; it stands down 15 s.
- `card memory under the layer's own budget (VICTORY_VRAM_EVICT, VICTORY_VRAM_BUDGET), since the
  start: N host copies paged out (X MB), M paged in, S creations in shared memory (Y MB), P passes
  that moved memory, U undone, R refused back on the card` — with the rest of the run's memory
  line (`memory now: committed … MB, the card's own … MB in use of a budget of … MB, the PC's
  shared with the card … MB in use`).

## What to compare

A run with the switches on is compared with the same run without them:

- peak of the card's own memory in use, and of the PC's shared memory, against their budgets
  (`memory now` and `video memory as the system counts it`);
- process committed and resident bytes;
- frames: median, p95 and the slowest frames, and whether the world is reached at the same time;
- how many host copies were paged out and paged in, and whether any creation spilled.

A pass whose memory comes back every time is a pass on what the title still uses: the counters
show it (`passes undone`, `refused back on the card`), and the switches can be turned down
(`VICTORY_VRAM_LOW_PCT`) rather than off.
