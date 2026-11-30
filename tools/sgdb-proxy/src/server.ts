// The container entry point. Unkey Compute sends traffic and health checks to $PORT (8080 unless the
// environment sets another), so that is what the server listens on.

import { createApp, RATE_LIMIT, RATE_WINDOW_S } from "./app.ts";
import { DiskCache, MemoryCache, RateLimiter } from "./store.ts";

const port = Number(process.env.PORT ?? 8080);
const diskDir =
  process.env.CACHE_DIR ??
  (process.env.UNKEY_EPHEMERAL_DISK_PATH ? `${process.env.UNKEY_EPHEMERAL_DISK_PATH}/sgdb-cache` : undefined);

const app = createApp({
  apiKey: process.env.SGDB_API_KEY,
  store: new MemoryCache(4096, 48 * 1024 * 1024),
  disk: diskDir ? new DiskCache(diskDir) : undefined,
  limiter: new RateLimiter(RATE_LIMIT, RATE_WINDOW_S),
});

const server = Bun.serve({ port, fetch: app, idleTimeout: 30 });
console.log(`xsemu-sgdb listening on :${server.port}${diskDir ? `, disk cache in ${diskDir}` : ""}`);
