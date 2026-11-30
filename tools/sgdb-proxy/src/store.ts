// The in-process stores the proxy keeps between requests: an LRU cache with a TTL per entry, the
// per-IP fixed-window rate limiter, and an optional on-disk copy of the cache that survives a restart
// while the platform's ephemeral disk is still there.

import { createHash } from "node:crypto";
import { mkdir, readFile, readdir, stat, unlink, writeFile } from "node:fs/promises";
import { join } from "node:path";

import type { CacheEntry, DiskStore, Limiter, Store } from "./app.ts";

const ENTRY_OVERHEAD = 64; // the key and the record's own fields, roughly

function entryBytes(key: string, entry: CacheEntry): number {
  return key.length * 2 + entry.body.length * 2 + ENTRY_OVERHEAD;
}

export class MemoryCache implements Store {
  private entries = new Map<string, CacheEntry>();
  private bytes = 0;

  constructor(
    private readonly maxEntries = 4096,
    private readonly maxBytes = 48 * 1024 * 1024,
    private readonly now: () => number = () => Date.now(),
  ) {}

  get(key: string): CacheEntry | undefined {
    const entry = this.entries.get(key);
    if (!entry) return undefined;
    if (entry.expiresAt <= this.now()) {
      this.drop(key, entry);
      return undefined;
    }
    this.entries.delete(key); // re-insert: the oldest key is the first to go
    this.entries.set(key, entry);
    return entry;
  }

  set(key: string, entry: CacheEntry): void {
    const had = this.entries.get(key);
    if (had) this.drop(key, had);
    this.entries.set(key, entry);
    this.bytes += entryBytes(key, entry);
    for (const [oldKey, oldEntry] of this.entries) {
      if (this.entries.size <= this.maxEntries && this.bytes <= this.maxBytes) break;
      if (oldKey === key) continue;
      this.drop(oldKey, oldEntry);
    }
  }

  get size(): number {
    return this.entries.size;
  }

  private drop(key: string, entry: CacheEntry): void {
    this.entries.delete(key);
    this.bytes -= entryBytes(key, entry);
  }
}

export class RateLimiter implements Limiter {
  private windows = new Map<string, { count: number; resetAt: number }>();

  constructor(
    private readonly limit = 120,
    private readonly windowS = 60,
    private readonly now: () => number = () => Date.now(),
  ) {}

  take(key: string): { ok: boolean; retryAfterS: number } {
    const now = this.now();
    const window = this.windows.get(key);
    if (!window || window.resetAt <= now) {
      this.sweep(now);
      this.windows.set(key, { count: 1, resetAt: now + this.windowS * 1000 });
      return { ok: true, retryAfterS: this.windowS };
    }
    const retryAfterS = Math.max(1, Math.ceil((window.resetAt - now) / 1000));
    if (window.count >= this.limit) return { ok: false, retryAfterS };
    window.count += 1;
    return { ok: true, retryAfterS };
  }

  private sweep(now: number): void {
    if (this.windows.size < 20_000) return;
    for (const [key, window] of this.windows) if (window.resetAt <= now) this.windows.delete(key);
  }
}

export class DiskCache implements DiskStore {
  private written = 0;
  private full = false;
  private counted: Promise<void> | null = null;

  constructor(
    private readonly dir: string,
    private readonly maxBytes = 256 * 1024 * 1024,
  ) {}

  async get(key: string): Promise<CacheEntry | undefined> {
    try {
      const entry = JSON.parse(await readFile(this.file(key), "utf8")) as CacheEntry;
      if (typeof entry?.status !== "number" || typeof entry?.body !== "string" || !Number.isFinite(entry?.expiresAt)) return undefined;
      return entry;
    } catch {
      return undefined;
    }
  }

  async set(key: string, entry: CacheEntry): Promise<void> {
    await (this.counted ??= this.countRetained());
    const data = JSON.stringify(entry);
    const bytes = Buffer.byteLength(data);
    if (this.full || this.written + bytes > this.maxBytes) {
      this.full = true;
      return;
    }
    try {
      await mkdir(this.dir, { recursive: true });
      await writeFile(this.file(key), data);
      this.written += bytes;
    } catch {
      // A read-only or full disk only costs a cache miss, never a request.
    }
  }

  // A restart keeps the directory, so the budget starts from what is already on it and expired
  // entries are dropped before anything new is written.
  private async countRetained(): Promise<void> {
    let names: string[];
    try {
      names = await readdir(this.dir);
    } catch {
      return;
    }
    const now = Date.now();
    for (const name of names) {
      if (!name.endsWith(".json")) continue;
      const path = join(this.dir, name);
      try {
        const entry = JSON.parse(await readFile(path, "utf8")) as CacheEntry;
        if (!Number.isFinite(entry?.expiresAt) || entry.expiresAt <= now) {
          await unlink(path);
          continue;
        }
        this.written += (await stat(path)).size;
      } catch {
        // A torn or unreadable file is dropped with the next write's budget, never counted.
      }
    }
    if (this.written > this.maxBytes) this.full = true;
  }

  private file(key: string): string {
    return join(this.dir, `${createHash("sha256").update(key).digest("hex")}.json`);
  }
}
