export function eventStreamEnabled(search = globalThis.location?.search): boolean {
  return !!search && new URLSearchParams(search).get("events") === "1";
}

/** Each live tab gets one panel read alongside its persistent event stream. */
export function createPanelFetch(
  transport: typeof fetch,
  location: Pick<Location, "search" | "origin"> = globalThis.location,
): typeof fetch {
  if (!location || !eventStreamEnabled(location.search)) return transport;

  let idle = Promise.resolve();
  return async (input, init) => {
    const method = init?.method ?? (input instanceof Request ? input.method : "GET");
    const url = input instanceof Request ? input.url : input;
    if (method.toUpperCase() !== "GET" || new URL(url, location.origin).origin !== location.origin) {
      return transport(input, init);
    }

    const result = idle.then(() => transport(input, init));
    // Fetch resolves at headers. Drain a clone so the socket is reusable before
    // the next read, even when the caller ignores an error response's body.
    // Only the queue recovers from failures. The caller sees the original result.
    idle = result.then(async response => { await response.clone().arrayBuffer(); }).catch(() => {});
    return result;
  };
}
