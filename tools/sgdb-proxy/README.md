# SteamGridDB proxy

Lets the XSEmu launcher download game art from [SteamGridDB](https://www.steamgriddb.com) without
anyone entering an API key. The proxy holds one SteamGridDB key in its environment
(`SGDB_API_KEY`); the key is never in this repository or in the launcher.

It runs as a container on **Unkey Compute**:

| | |
| --- | --- |
| Project | `xsemu-sgdb` |
| App | `sgdb` (connected to this repository, root directory `tools/sgdb-proxy`, Dockerfile `Dockerfile`) |
| Production | `https://xsemu-sgdb-zortos.unkey.app` |
| Health | `GET /healthz` |

Unkey builds the image on every push to `main` and deploys it to production. The launcher's
default (`CoverArtService::kProxyBase`) points at the production domain; `XSEMU_SGDB_PROXY`
overrides it, for example for a self-hosted copy.

The Cloudflare Worker this replaced (`https://xsemu-sgdb.zortosgames293.workers.dev`) still runs:
launcher builds up to v0.2.3 hard-code it. Nothing here deploys to it any more; its two Cloudflare
namespaces are named in the git history.

## What it serves

Only `GET`, and only these read-only SteamGridDB API v2 paths, under the same paths, so the
launcher's code is the same with the proxy or with a personal key:

| Path | Upstream | Cached |
| --- | --- | --- |
| `/api/v2/search/autocomplete/<term>` | the same | 7 days |
| `/api/v2/{grids,heroes,logos,icons}/game/<id>` | the same | 3 days |

- The search term is normalised (Unicode NFKC, lower case, single spaces) and limited to 128
  characters; art queries keep only `styles`, `dimensions`, `mimes`, `types`, `nsfw`, `humor`,
  `epilepsy` and `page` with plain values.
- Answers live in an in-process LRU cache (4096 entries, 48 MiB) with one TTL per entry, and, when
  the environment has ephemeral disk, in `<disk>/sgdb-cache` so a restart keeps them. `x-cache`
  says `HIT` or `MISS`. A SteamGridDB 404 is cached for a day; errors are not cached.
- Each client gets 120 requests a minute, counted per client address in process. Over that it
  answers 429 with `Retry-After`, and the launcher pauses its queue.
- The client address comes from `X-Forwarded-For`, which Unkey's gateway sets to the caller's
  address and replaces any value the caller sent. `x-real-ip` is the fallback for a self-hosted
  reverse proxy.
- Upstream auth errors come back as 502 and upstream rate limits as 503, never with SteamGridDB's
  body. Without `SGDB_API_KEY` a proxied path that is not cached answers 503 (a cached answer is
  still served), and `/healthz` reports `"key":"missing"`.
- Images are not proxied: the launcher downloads them from SteamGridDB's CDN.

`GET /` answers a small JSON description; `GET /healthz` answers
`{"ok":true,"uptimeS":N,"key":"configured"|"missing"}` and never calls SteamGridDB.

## Configuration

| Variable | |
| --- | --- |
| `SGDB_API_KEY` | The SteamGridDB key. Sensitive (`writeonly`) in the Unkey environment. |
| `PORT` | Set by Unkey; the container listens there, 8080 by default. |
| `CACHE_DIR` | Optional. Overrides where the disk cache goes. Default: `$UNKEY_EPHEMERAL_DISK_PATH/sgdb-cache` when the environment has ephemeral disk, otherwise no disk cache. |

Get a SteamGridDB key at steamgriddb.com, Preferences, API.

## Develop, test, run

```sh
npm ci
npm run typecheck
npm test

docker build -t xsemu-sgdb .
docker run -d --rm --name sgdb -p 8080:8080 -e SGDB_API_KEY=... xsemu-sgdb
curl -sS localhost:8080/healthz
curl -sS 'localhost:8080/api/v2/search/autocomplete/Signal%20Garden'
docker rm -f sgdb
```

`src/app.ts` is a plain request handler (no framework), `src/server.ts` is the Bun entry point,
and `src/store.ts` holds the cache and the rate limiter. The tests drive the handler directly,
so they need no server and no key.

## Deploy

A push to `main` that touches this directory is built and deployed by Unkey. To deploy by hand, or
when the image has to come from somewhere else, use the Unkey CLI:

```sh
unkey deployments create --project=xsemu-sgdb --app=sgdb --environment=production
unkey deployments get --deployment-id=d_... --output json
```

Changing `SGDB_API_KEY` applies from the next deployment, so redeploy after a change. Verify a
deployment with `curl -sS https://xsemu-sgdb-zortos.unkey.app/healthz` and a search.

Art on SteamGridDB is made by its community; the launcher credits SteamGridDB on its About page and
names each image's artist on the game's details page.
