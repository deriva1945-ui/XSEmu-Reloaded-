# The SteamGridDB proxy on Unkey Compute: Bun runs the TypeScript directly, so the image holds only
# the source. Unkey sends traffic to $PORT, which it also sets in the container.
FROM oven/bun:1.4.4

WORKDIR /app
COPY src ./src

ENV PORT=8080
EXPOSE 8080

# Root, because the platform mounts the ephemeral disk at /data with its own ownership and the cache
# there is the only writable state this image needs.
CMD ["bun", "run", "/app/src/server.ts"]
