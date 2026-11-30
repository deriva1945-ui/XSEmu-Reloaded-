// The SteamGridDB proxy as a plain request handler: no framework, only Request and Response, so the
// same code runs in the container (src/server.ts) and in the tests. It serves the SteamGridDB API v2
// paths the launcher uses, caches every answer in process with a TTL, and rate limits per client IP.

export const UPSTREAM = "https://www.steamgriddb.com/api/v2";
export const ART_PARAMS = ["styles", "dimensions", "mimes", "types", "nsfw", "humor", "epilepsy", "page"];
export const SEARCH_TTL_S = 7 * 24 * 3600;
export const ART_TTL_S = 3 * 24 * 3600;
export const NOT_FOUND_TTL_S = 24 * 3600;
export const MAX_TERM = 128;
export const RATE_LIMIT = 120;
export const RATE_WINDOW_S = 60;

type Route = { cacheKey: string; upstream: string; ttl: number };

export interface CacheEntry {
  status: number;
  body: string;
  expiresAt: number; // epoch ms
}

export interface Store {
  get(key: string): CacheEntry | undefined;
  set(key: string, entry: CacheEntry): void;
}

export interface DiskStore {
  get(key: string): Promise<CacheEntry | undefined>;
  set(key: string, entry: CacheEntry): Promise<void>;
}

export interface Limiter {
  take(key: string): { ok: boolean; retryAfterS: number };
}

export interface AppOptions {
  apiKey?: string;
  store?: Store;
  disk?: DiskStore;
  limiter?: Limiter;
  fetchImpl?: (input: string, init: RequestInit) => Promise<Response>;
  now?: () => number;
}

function json(status: number, body: unknown, headers: Record<string, string> = {}): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { "content-type": "application/json; charset=utf-8", ...headers },
  });
}

function fail(status: number, message: string, headers: Record<string, string> = {}): Response {
  return json(status, { success: false, errors: [message] }, headers);
}

// A 404 is held for a day whatever the route's own TTL is, so downstream caches must be told that.
function cacheHeaders(status: number, ttl: number): Record<string, string> {
  return { "cache-control": `public, max-age=${status === 404 ? NOT_FOUND_TTL_S : ttl}` };
}

export function normalizeTerm(term: string): string {
  return term.normalize("NFKC").toLowerCase().replace(/\s+/g, " ").trim();
}

// The SteamGridDB API v2 paths the proxy serves, mapped to their upstream URL and cache key; null for anything else.
export function route(url: URL): Route | null {
  const path = url.pathname.replace(/\/+$/, "");
  const search = /^\/api\/v2\/search\/autocomplete\/([^/]+)$/.exec(path);
  if (search) {
    let term: string;
    try {
      term = normalizeTerm(decodeURIComponent(search[1]));
    } catch {
      return null;
    }
    if (!term || term.length > MAX_TERM) return null;
    const encoded = encodeURIComponent(term);
    return { cacheKey: `search/${encoded}`, upstream: `${UPSTREAM}/search/autocomplete/${encoded}`, ttl: SEARCH_TTL_S };
  }
  const art = /^\/api\/v2\/(grids|heroes|logos|icons)\/game\/(\d{1,10})$/.exec(path);
  if (!art) return null;
  const query = new URLSearchParams();
  for (const name of ART_PARAMS) {
    const value = url.searchParams.get(name);
    if (value !== null && /^[\w,.-]{1,64}$/.test(value)) query.set(name, value);
  }
  query.sort();
  const qs = query.toString();
  const tail = `${art[1]}/game/${Number(art[2])}${qs ? `?${qs}` : ""}`;
  return { cacheKey: tail, upstream: `${UPSTREAM}/${tail}`, ttl: ART_TTL_S };
}

// Unkey's gateway writes the caller's address to X-Forwarded-For and replaces any value the client
// sent, so the first entry is the client. x-real-ip covers a self-hosted reverse proxy.
export function clientIp(request: Request): string {
  const forwarded = request.headers.get("x-forwarded-for");
  if (forwarded) {
    const first = forwarded.split(",")[0].trim();
    if (first) return first;
  }
  return request.headers.get("x-real-ip")?.trim() || "unknown";
}

export function createApp(options: AppOptions = {}): (request: Request) => Promise<Response> {
  const apiKey = options.apiKey;
  const store = options.store;
  const disk = options.disk;
  const limiter = options.limiter;
  const doFetch = options.fetchImpl ?? ((input: string, init: RequestInit) => fetch(input, init));
  const now = options.now ?? (() => Date.now());
  const startedAt = now();

  async function cached(key: string): Promise<CacheEntry | undefined> {
    const hit = store?.get(key);
    if (hit) return hit;
    if (!disk) return undefined;
    const onDisk = await disk.get(key);
    if (!onDisk || onDisk.expiresAt <= now()) return undefined;
    store?.set(key, onDisk);
    return onDisk;
  }

  function remember(key: string, entry: CacheEntry): void {
    store?.set(key, entry);
    if (disk) void disk.set(key, entry).catch(() => {});
  }

  async function upstreamGet(url: string): Promise<Response> {
    let res: Response;
    let body: string;
    try {
      res = await doFetch(url, {
        headers: { authorization: `Bearer ${apiKey}`, accept: "application/json", "user-agent": "xsemu-sgdb-proxy" },
        signal: AbortSignal.timeout(15_000),
      });
      body = await res.text();
    } catch {
      return fail(502, "SteamGridDB did not answer in time.");
    }
    if (res.status === 401 || res.status === 403) return fail(502, "SteamGridDB refused the proxy's key.");
    if (res.status === 429) return fail(503, "SteamGridDB is rate limiting the proxy; try again later.", { "retry-after": "60" });
    if (res.status !== 200 && res.status !== 404) return fail(502, `SteamGridDB answered ${res.status}.`);
    return new Response(body, { status: res.status, headers: { "content-type": "application/json; charset=utf-8" } });
  }

  return async function handle(request: Request): Promise<Response> {
    if (request.method !== "GET") return fail(405, "Only GET is allowed.", { allow: "GET" });
    const url = new URL(request.url);
    const path = url.pathname;
    if (path === "/healthz") {
      return json(200, { ok: true, uptimeS: Math.max(0, Math.round((now() - startedAt) / 1000)), key: apiKey ? "configured" : "missing" });
    }
    if (path === "/" || path === "") {
      return json(200, {
        service: "XSEmu SteamGridDB proxy",
        source: "https://github.com/zortos293/xsemu/tree/main/tools/sgdb-proxy",
        attribution: "Artwork and data from SteamGridDB (https://www.steamgriddb.com), made by its community.",
      });
    }
    const r = route(url);
    if (!r) return fail(404, "Not a proxied SteamGridDB endpoint.");

    if (limiter) {
      const verdict = limiter.take(clientIp(request));
      if (!verdict.ok) return fail(429, "Too many requests; slow down.", { "retry-after": String(verdict.retryAfterS) });
    }

    const hit = await cached(r.cacheKey);
    if (hit) {
      return new Response(hit.body, {
        status: hit.status,
        headers: { "content-type": "application/json; charset=utf-8", "x-cache": "HIT", ...cacheHeaders(hit.status, r.ttl) },
      });
    }

    if (!apiKey) return fail(503, "The proxy has no SteamGridDB key configured.");
    const res = await upstreamGet(r.upstream);
    if (res.status !== 200 && res.status !== 404) return res;
    const body = await res.text();
    remember(r.cacheKey, { status: res.status, body, expiresAt: now() + (res.status === 200 ? r.ttl : NOT_FOUND_TTL_S) * 1000 });
    return new Response(body, {
      status: res.status,
      headers: { "content-type": "application/json; charset=utf-8", "x-cache": "MISS", ...cacheHeaders(res.status, r.ttl) },
    });
  };
}
