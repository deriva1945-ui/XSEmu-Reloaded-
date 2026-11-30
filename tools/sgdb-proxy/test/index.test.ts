import { mkdtemp, readdir, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";

import { afterEach, describe, expect, it, vi } from "vitest";

import { createApp, clientIp, normalizeTerm, route, type AppOptions, type CacheEntry } from "../src/app.ts";
import { DiskCache, MemoryCache, RateLimiter } from "../src/store.ts";

const BASE = "https://xsemu-sgdb.example.unkey.app";

function makeApp(options: AppOptions = {}) {
  const store = new MemoryCache(100, 1 << 20);
  const calls: string[] = [];
  const upstream = vi.fn(async (url: string, _init?: RequestInit) => {
    calls.push(url);
    return new Response('{"success":true,"data":[{"id":38,"name":"Signal Garden"}]}', { status: 200 });
  });
  const app = createApp({ apiKey: "test-key", store, limiter: new RateLimiter(120, 60), fetchImpl: upstream, ...options });
  return { app, store, upstream, calls };
}

function get(path: string, headers: Record<string, string> = {}, method = "GET") {
  return new Request(BASE + path, { method, headers });
}

describe("routes", () => {
  it("maps a search term to its upstream URL and cache key", () => {
    expect(route(new URL(`${BASE}/api/v2/search/autocomplete/Signal%20Garden`))).toEqual({
      cacheKey: "search/signal%20garden",
      upstream: "https://www.steamgriddb.com/api/v2/search/autocomplete/signal%20garden",
      ttl: 7 * 24 * 3600,
    });
  });

  it("keeps only the art query parameters the launcher sends, sorted", () => {
    const r = route(new URL(`${BASE}/api/v2/grids/game/1234?types=static&dimensions=600x900`));
    expect(r?.cacheKey).toBe("grids/game/1234?dimensions=600x900&types=static");
    expect(r?.upstream).toBe("https://www.steamgriddb.com/api/v2/grids/game/1234?dimensions=600x900&types=static");
    expect(r?.ttl).toBe(3 * 24 * 3600);
  });

  it("refuses paths it does not proxy", () => {
    for (const path of ["/api/v2/games/id/1", "/api/v2/search/autocomplete/", "/api/v2/grids/game/12a", "/api/v2/grids/game/12345678901", "/healthz/x"]) {
      expect(route(new URL(BASE + path)), path).toBeNull();
    }
    expect(route(new URL(`${BASE}/api/v2/search/autocomplete/${"a".repeat(129)}`))).toBeNull();
  });

  it("drops query values that are not plain tokens", () => {
    expect(route(new URL(`${BASE}/api/v2/heroes/game/1?styles=a%26b`))?.cacheKey).toBe("heroes/game/1");
  });

  it("normalizes terms", () => {
    expect(normalizeTerm("  HALO\u00A0Infinite ")).toBe("halo infinite");
  });
});

describe("client address", () => {
  it("takes the address Unkey's gateway wrote, not what the client sent", () => {
    expect(clientIp(get("/api/v2/grids/game/1", { "x-forwarded-for": "203.0.113.7" }))).toBe("203.0.113.7");
    expect(clientIp(get("/api/v2/grids/game/1", { "x-forwarded-for": "198.51.100.9, 10.0.0.1" }))).toBe("198.51.100.9");
    expect(clientIp(get("/api/v2/grids/game/1", { "x-real-ip": "192.0.2.4" }))).toBe("192.0.2.4");
    expect(clientIp(get("/api/v2/grids/game/1"))).toBe("unknown");
  });
});

describe("handler", () => {
  it("allows only GET", async () => {
    const { app } = makeApp();
    const res = await app(get("/api/v2/grids/game/1", {}, "POST"));
    expect(res.status).toBe(405);
    expect(res.headers.get("allow")).toBe("GET");
  });

  it("describes itself at the root", async () => {
    const { app } = makeApp();
    const res = await app(get("/"));
    expect(res.status).toBe(200);
    expect(await res.json()).toMatchObject({ service: "XSEmu SteamGridDB proxy" });
  });

  it("answers the health check without touching SteamGridDB", async () => {
    const { app, upstream } = makeApp();
    const res = await app(get("/healthz"));
    expect(res.status).toBe(200);
    expect(await res.json()).toMatchObject({ ok: true, key: "configured" });
    expect(upstream).not.toHaveBeenCalled();
    expect(await (await makeApp({ apiKey: undefined }).app(get("/healthz"))).json()).toMatchObject({ key: "missing" });
  });

  it("proxies with the secret key, then serves from the cache", async () => {
    const { app, store, upstream } = makeApp();
    const first = await app(get("/api/v2/search/autocomplete/Signal%20Garden", { "x-forwarded-for": "203.0.113.7" }));
    expect(first.status).toBe(200);
    expect(first.headers.get("x-cache")).toBe("MISS");
    expect(first.headers.get("cache-control")).toBe(`public, max-age=${7 * 24 * 3600}`);
    expect(await first.json()).toMatchObject({ success: true, data: [{ id: 38 }] });
    expect(upstream).toHaveBeenCalledTimes(1);
    expect(upstream.mock.calls[0][0]).toBe("https://www.steamgriddb.com/api/v2/search/autocomplete/signal%20garden");
    expect((upstream.mock.calls[0][1]?.headers as Record<string, string>)).toMatchObject({
      authorization: "Bearer test-key",
    });
    expect(store.get("search/signal%20garden")?.status).toBe(200);

    const second = await app(get("/api/v2/search/autocomplete/Signal%20Garden"));
    expect(second.headers.get("x-cache")).toBe("HIT");
    expect(await second.text()).toContain("Signal Garden");
    expect(upstream).toHaveBeenCalledTimes(1);
  });

  it("never returns the key or upstream auth errors verbatim", async () => {
    const { app, store } = makeApp({ fetchImpl: async () => new Response('{"success":false,"errors":["bad key test-key"]}', { status: 401 }) });
    const res = await app(get("/api/v2/grids/game/1"));
    expect(res.status).toBe(502);
    expect(await res.text()).not.toContain("test-key");
    expect(store.size).toBe(0);
  });

  it("turns an upstream rate limit into 503 with a retry", async () => {
    const { app } = makeApp({ fetchImpl: async () => new Response("{}", { status: 429 }) });
    const res = await app(get("/api/v2/grids/game/1"));
    expect(res.status).toBe(503);
    expect(res.headers.get("retry-after")).toBe("60");
  });

  it("caches a 404 for unknown games, for a day", async () => {
    const now = 1_700_000_000_000;
    const store = new MemoryCache(100, 1 << 20, () => now);
    const { app } = makeApp({ store, fetchImpl: async () => new Response('{"success":false,"errors":["Game not found"]}', { status: 404 }), now: () => now });
    const res = await app(get("/api/v2/logos/game/999999"));
    expect(res.status).toBe(404);
    expect(res.headers.get("cache-control")).toBe(`public, max-age=${24 * 3600}`);
    expect(store.get("logos/game/999999")).toMatchObject({ status: 404, expiresAt: now + 24 * 3600 * 1000 });
  });

  it("rate limits per client address", async () => {
    const { app, upstream } = makeApp({ limiter: new RateLimiter(2, 60) });
    const call = (ip: string) => app(get("/api/v2/grids/game/1", { "x-forwarded-for": ip }));
    expect((await call("203.0.113.7")).status).toBe(200);
    expect((await call("203.0.113.7")).headers.get("x-cache")).toBe("HIT");
    const limited = await call("203.0.113.7");
    expect(limited.status).toBe(429);
    expect(limited.headers.get("retry-after")).toBe("60");
    expect((await call("198.51.100.9")).status).toBe(200);
    expect(upstream).toHaveBeenCalledTimes(1);
  });

  it("says so when no key is configured", async () => {
    const { app } = makeApp({ apiKey: undefined });
    expect((await app(get("/api/v2/icons/game/1"))).status).toBe(503);
  });

  it("does not rate limit or proxy unknown paths", async () => {
    const limiter = new RateLimiter(1, 60);
    const spy = vi.spyOn(limiter, "take");
    const { app } = makeApp({ limiter });
    expect((await app(get("/api/v2/games/id/1"))).status).toBe(404);
    expect(spy).not.toHaveBeenCalled();
  });
});

describe("caches", () => {
  it("serves from the disk cache after a restart, without calling upstream", async () => {
    const dir = await mkdtemp(join(tmpdir(), "sgdb-cache-"));
    try {
      const first = makeApp({ disk: new DiskCache(dir) });
      expect((await first.app(get("/api/v2/grids/game/1"))).headers.get("x-cache")).toBe("MISS");
      for (let i = 0; i < 100 && !(await new DiskCache(dir).get("grids/game/1")); i++) await new Promise((resolve) => setTimeout(resolve, 20)); // the write is fire and forget

      const second = makeApp({ disk: new DiskCache(dir) });
      const res = await second.app(get("/api/v2/grids/game/1"));
      expect(res.headers.get("x-cache")).toBe("HIT");
      expect(second.upstream).not.toHaveBeenCalled();
      expect((await readdir(dir)).length).toBe(1);
    } finally {
      await rm(dir, { recursive: true, force: true });
    }
  });

  it("drops expired entries and the least recently used first", () => {
    let now = 1_000;
    const cache = new MemoryCache(2, 1 << 20, () => now);
    const entry = (body: string): CacheEntry => ({ status: 200, body, expiresAt: now + 60_000 });
    cache.set("a", entry("a"));
    cache.set("b", entry("b"));
    expect(cache.get("a")?.body).toBe("a"); // a is now the newest
    cache.set("c", entry("c"));
    expect(cache.get("b")).toBeUndefined();
    expect(cache.get("a")?.body).toBe("a");
    now += 61_000;
    expect(cache.get("a")).toBeUndefined();
  });

  it("lets a rate limit window start over", () => {
    let now = 1_000;
    const limiter = new RateLimiter(1, 60, () => now);
    expect(limiter.take("ip").ok).toBe(true);
    expect(limiter.take("ip")).toMatchObject({ ok: false, retryAfterS: 60 });
    now += 60_000;
    expect(limiter.take("ip").ok).toBe(true);
  });
});
