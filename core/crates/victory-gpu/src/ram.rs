//! The PC's own memory on a ladder: the layer's caches go back by age as it gets short, and the
//! files mapped into the process are taken out of its working set.
//!
//! The Core's caches are kept for speed, not because anything needs them: upload chunks and copy
//! sources it did not have to make again (`host::free_spares`), and the host copies of title
//! textures (the sweep in `resource::let_go_idle`). The sweep's own bound is commit-based — it
//! looks at how much of the pagefile is left, not at how much RAM is free — and commit was never
//! the whole story on a 32 GB PC running a title that commits 35 GB. This adds the other half, on
//! dmtr's ladder (DMTR-1337/dmtr-emulator 47c9318, `src/render/src/host.rs` 406-425) as the
//! legacy Core keeps it (`mem_sweep.rs`):
//!
//! | free physical RAM | how long memory may go unused before it goes |
//! | --- | --- |
//! | 12 GiB or more | 300 s |
//! | 4 GiB or more | 10 s |
//! | 2 to 4 GiB | 5 s |
//! | under 2 GiB | 2 s |
//!
//! If you free by age alone you free what a slow frame will use next: at the 1-2 fps the world
//! starts at, "2 s unused" can be the frame being recorded now. So the bound is applied to host
//! copies by the sweep's own test, which also wants frames (four, and the copy held by nothing),
//! and to the scratch caches by `EVERY` alone, which nothing else refers to.
//!
//! The trims are the other half of the same story, and free nothing: every page stays mapped and
//! committed.
//!
//! * `VICTORY_RAM_TRIM=1`: the files mapped into the process (the driver's shader cache above all)
//!   are taken out of its working set (`VirtualUnlock` over every mapped file region) every second
//!   while the PC has less than 6 GiB available. Those pages count as available memory until
//!   they are trimmed out, so a process holding gigabytes of them reads as a machine with that
//!   much less RAM; walking the address space costs more than it frees when there is nothing to
//!   take, so a walk that frees less than 128 MiB is not repeated for 10 s.
//! * `VICTORY_WORKING_SET_TRIM_S=<seconds>` (unset or 0: off): every that many seconds Windows is
//!   asked to trim this process's working set (`SetProcessWorkingSetSizeEx(…, usize::MAX,
//!   usize::MAX, 0)`). What it costs is the fault when a trimmed page is touched again; that is
//!   why the interval is not shorter, and why a run with it on is read for frames as well as for
//!   the RAM floor.
//!
//! `VICTORY_RAM_LADDER=1` turns the ladder on. Every switch here is read once, and all are off by
//! default: a run that does not set them behaves exactly as it did.

use std::sync::atomic::{AtomicU64, Ordering::Relaxed};
use std::sync::{Once, OnceLock};
use std::time::{Duration, Instant};

const GIB: u64 = 1 << 30;

/// The ladder's rungs, in milliseconds (dmtr's `KEPT_MS`, `NORMAL_MS`, `MODERATE_MS`, `HIGH_MS`).
const KEPT_MS: u64 = 300_000;
const NORMAL_MS: u64 = 10_000;
const MODERATE_MS: u64 = 5_000;
const HIGH_MS: u64 = 2_000;

/// Below this much available the files mapped into the process are trimmed.
const TRIM_BELOW: u64 = 6 * GIB;
/// A walk of the address space that frees less than this is not repeated every step: a title's
/// address space is tens of GB of regions, and walking it costs more than it frees.
const TRIM_QUIET_MOST: u64 = 128 << 20;
/// How long such a walk is not repeated for.
const TRIM_QUIET: Duration = Duration::from_secs(10);
/// How often the thread steps.
const EVERY: Duration = Duration::from_secs(1);

/// `VICTORY_RAM_LADDER=1`: the ladder runs.
pub(crate) fn ladder_on() -> bool {
    crate::asked_for!("VICTORY_RAM_LADDER")
}

/// `VICTORY_RAM_TRIM=1`: the files mapped into the process are taken out of its working set while
/// the PC is short of memory.
fn trim_on() -> bool {
    crate::asked_for!("VICTORY_RAM_TRIM")
}

/// `VICTORY_WORKING_SET_TRIM_S` (0, unset: off): how often Windows is asked to trim this
/// process's working set. A value that is not a number reads as off, so a typo trims nothing
/// rather than everything.
fn working_set_every() -> Option<Duration> {
    static EVERY_S: OnceLock<Option<u64>> = OnceLock::new();
    (*EVERY_S.get_or_init(|| {
        std::env::var("VICTORY_WORKING_SET_TRIM_S").ok().and_then(|v| v.trim().parse().ok()).filter(|&s| s != 0)
    }))
    .map(Duration::from_secs)
}

fn on() -> bool {
    ladder_on() || trim_on() || working_set_every().is_some()
}

/// What this run freed and trimmed (`[scratch frees, scratch bytes, mapped-file trims, bytes the
/// mapped-file trims took out of the working set, working-set trims, the rung of the last look]`).
pub(crate) static STATS: [AtomicU64; 6] = [const { AtomicU64::new(0) }; 6];

/// The ladder's rung: how long memory may go unused, with `free` bytes of physical RAM available.
fn rung_ms(free: u64) -> u64 {
    if free >= 12 * GIB {
        KEPT_MS
    } else if free >= 4 * GIB {
        NORMAL_MS
    } else if free >= 2 * GIB {
        MODERATE_MS
    } else {
        HIGH_MS
    }
}

/// How long a host copy may go unused before the sweep may let it go, by the free RAM of the
/// moment: `None` when the ladder is off (the sweep then uses its own, commit-based bound).
pub(crate) fn idle_ms() -> Option<u64> {
    if !ladder_on() {
        return None;
    }
    let free = crate::host::available_physical_ram()?;
    let rung = rung_ms(free);
    STATS[5].store(rung, Relaxed);
    Some(rung)
}

/// Starts this module's thread (`victory-ram`): the ladder's scratch frees, the mapped-file trims
/// and the working-set trims, once a second. A no-op when no switch is set, and started once.
pub(crate) fn start() {
    static STARTED: Once = Once::new();
    if !on() {
        return;
    }
    STARTED.call_once(|| {
        let spawned = std::thread::Builder::new().name("victory-ram".into()).spawn(|| {
            let mut trimmed = Trimmed::default();
            loop {
                std::thread::sleep(EVERY);
                step(&mut trimmed);
            }
        });
        if let Err(e) = spawned {
            tracing::warn!(error = %e, "no thread for the memory ladder and trims (VICTORY_RAM_LADDER, VICTORY_RAM_TRIM)");
        }
    });
}

/// What the trims have done so far, for their own clocks.
#[derive(Default)]
struct Trimmed {
    mapped: Option<(Instant, Duration)>,
    working_set: Option<Instant>,
}

fn step(trimmed: &mut Trimmed) {
    if ladder_on() {
        ladder_step();
    }
    if trim_on() {
        trim_mapped_files(trimmed);
    }
    if let Some(every) = working_set_every() {
        trim_working_set(trimmed, every);
    }
}

/// One step of the ladder: short of RAM, the scratch caches go. Host copies are the sweep's own
/// business (`resource::let_go_idle` takes [`idle_ms`] as its bound), and it runs from the submit
/// path where a frame is, not here.
fn ladder_step() {
    let Some(free) = crate::host::available_physical_ram() else { return };
    let rung = rung_ms(free);
    STATS[5].store(rung, Relaxed);
    // Scratch that is let go is made again by the next frame that needs it: freeing it every
    // second only churns (a run freed 4 GB in two minutes and made it all again). It goes once
    // per rung's bound, and only once the PC is under 4 GiB free.
    static LAST_MS: AtomicU64 = AtomicU64::new(0);
    let now = crate::host::coarse_ms();
    if rung > MODERATE_MS || now.saturating_sub(LAST_MS.load(Relaxed)) < rung {
        return;
    }
    LAST_MS.store(now, Relaxed);
    let freed = crate::host::free_spares();
    if freed == 0 {
        return;
    }
    let frees = STATS[0].fetch_add(1, Relaxed) + 1;
    STATS[1].fetch_add(freed, Relaxed);
    if frees == 1 || frees.is_multiple_of(10) {
        tracing::info!(
            free_mb = free >> 20,
            freed_mb = freed >> 20,
            idle_s = rung / 1000,
            "memory ladder (VICTORY_RAM_LADDER): {} MB of scratch upload buffers let go; {} MB of RAM free, so memory unused for {} s may go",
            freed >> 20,
            free >> 20,
            rung / 1000
        );
    }
}

/// Takes the files mapped into the process out of its working set while the PC has less than
/// [`TRIM_BELOW`] available. Answers what the trim took out of it.
fn trim_mapped_files(trimmed: &mut Trimmed) -> u64 {
    use windows_sys::Win32::System::Memory::{MEM_COMMIT, MEM_MAPPED, MEMORY_BASIC_INFORMATION, VirtualQuery, VirtualUnlock};
    use windows_sys::Win32::System::ProcessStatus::K32GetMappedFileNameW;
    use windows_sys::Win32::System::Threading::GetCurrentProcess;
    let Some(free) = crate::host::available_physical_ram() else { return 0 };
    if free >= TRIM_BELOW {
        return 0;
    }
    // A walk that found nothing is not repeated every second: a title's address space is tens of
    // GB of regions, and walking it costs more than it frees. A walk that freed little waits that
    // long after it ran; one that freed much may run again next second.
    let wait = trimmed.mapped.map_or(EVERY, |(_, quiet)| EVERY.max(quiet));
    if trimmed.mapped.is_some_and(|(at, _)| at.elapsed() < wait) {
        return 0;
    }
    let before = free;
    let (mut at, mut regions) = (0usize, 0u64);
    loop {
        // SAFETY: a plain query that fills our structure; the region is the process's own.
        let mut m: MEMORY_BASIC_INFORMATION = unsafe { std::mem::zeroed() };
        // SAFETY: as above.
        if unsafe { VirtualQuery(at as *const core::ffi::c_void, &mut m, std::mem::size_of_val(&m)) } == 0 {
            break;
        }
        let mut name = [0u16; 8];
        // SAFETY: the region is committed and mapped, and the buffer is ours.
        if m.State == MEM_COMMIT
            && m.Type == MEM_MAPPED
            && unsafe { K32GetMappedFileNameW(GetCurrentProcess(), m.BaseAddress, name.as_mut_ptr(), name.len() as u32) } != 0
        {
            // SAFETY: taking a mapped file's pages out of the working set: nothing is unmapped,
            // nothing is freed, and the pages fault back in from the file.
            unsafe { VirtualUnlock(m.BaseAddress, m.RegionSize) };
            regions += 1;
        }
        let next = (m.BaseAddress as usize).saturating_add(m.RegionSize);
        if next <= at {
            break;
        }
        at = next;
    }
    let freed = crate::host::available_physical_ram().unwrap_or(before).saturating_sub(before);
    let quiet = if freed < TRIM_QUIET_MOST { TRIM_QUIET } else { Duration::ZERO };
    trimmed.mapped = Some((Instant::now(), quiet));
    STATS[2].fetch_add(1, Relaxed);
    STATS[3].fetch_add(freed, Relaxed);
    if freed >= TRIM_QUIET_MOST {
        tracing::info!(
            freed_mb = freed >> 20,
            views = regions,
            free_mb = crate::host::available_physical_ram().unwrap_or(before) >> 20,
            "memory trim (VICTORY_RAM_TRIM): {} MB of files mapped into the process taken out of its working set ({regions} mapped views, the driver's shader cache among them); {} MB available",
            freed >> 20,
            crate::host::available_physical_ram().unwrap_or(before) >> 20
        );
    }
    freed
}

/// Asks Windows to trim this process's working set, every `every`. Frees nothing: every page stays
/// mapped and committed, and the ones not in use go to the standby list or the page file.
fn trim_working_set(trimmed: &mut Trimmed, every: Duration) {
    if trimmed.working_set.is_some_and(|at| at.elapsed() < every) {
        return;
    }
    trimmed.working_set = Some(Instant::now());
    let before = crate::host::working_set_bytes();
    let free_before = crate::host::available_physical_ram().unwrap_or(0);
    // SAFETY: trimming the current process's working set is always safe. Nothing is freed, every
    // page stays mapped and faults back in; `usize::MAX` for both sizes with flags 0 is the
    // documented form that trims as much as it can now. The result is ignored: a process under a
    // hard working-set limit fails here and has nothing to give.
    unsafe {
        use windows_sys::Win32::System::Memory::SetProcessWorkingSetSizeEx;
        use windows_sys::Win32::System::Threading::GetCurrentProcess;
        SetProcessWorkingSetSizeEx(GetCurrentProcess(), usize::MAX, usize::MAX, 0);
    }
    let after = crate::host::working_set_bytes();
    let free_after = crate::host::available_physical_ram().unwrap_or(0);
    let trims = STATS[4].fetch_add(1, Relaxed) + 1;
    if trims == 1 || trims.is_multiple_of(30) {
        tracing::info!(
            working_set_mb = after >> 20,
            working_set_before_mb = before >> 20,
            free_mb = free_after >> 20,
            free_before_mb = free_before >> 20,
            "memory trim (VICTORY_WORKING_SET_TRIM_S): working set {} MB -> {} MB, available {} MB -> {} MB",
            before >> 20,
            after >> 20,
            free_before >> 20,
            free_after >> 20
        );
    }
}

/// What [`STATS`] holds, said with the rest of the run's memory (the frame-rate line).
pub(crate) fn line() {
    if !on() {
        return;
    }
    let [frees, freed, walks, taken, trims, rung] = STATS.each_ref().map(|a| a.load(Relaxed));
    if frees == 0 && walks == 0 && trims == 0 {
        return;
    }
    tracing::info!(
        scratch_frees = frees,
        scratch_mb = freed >> 20,
        mapped_walks = walks,
        mapped_taken_mb = taken >> 20,
        working_set_trims = trims,
        idle_bound_s = rung / 1000,
        "memory ladder and trims (VICTORY_RAM_LADDER, VICTORY_RAM_TRIM, VICTORY_WORKING_SET_TRIM_S), since the start: {frees} scratch frees ({} MB), {walks} walks of the mapped files that took {} MB out of the working set, {trims} working-set trims; memory unused for {} s may go now",
        freed >> 20,
        taken >> 20,
        rung / 1000
    );
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_ladder_shortens_as_ram_goes() {
        assert_eq!(rung_ms(32 * GIB), KEPT_MS);
        assert_eq!(rung_ms(12 * GIB), KEPT_MS);
        assert_eq!(rung_ms(12 * GIB - 1), NORMAL_MS);
        assert_eq!(rung_ms(4 * GIB), NORMAL_MS);
        assert_eq!(rung_ms(4 * GIB - 1), MODERATE_MS);
        assert_eq!(rung_ms(2 * GIB), MODERATE_MS);
        assert_eq!(rung_ms(2 * GIB - 1), HIGH_MS);
        assert_eq!(rung_ms(0), HIGH_MS);
    }
}
