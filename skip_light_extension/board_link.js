// The link to the ESP32 boards: every board's HTTP, and what each one is
// believed to be showing.
//
// fetch is injected, so this module never touches the network on its own.
// background.js passes the real one; the node tests pass a fake board.
//
// Same three-host pattern as mode_rules.js: importScripts in the service
// worker, require in node.
(function (root) {
  // Every board is lit, and a press from ANY of them counts.
  //
  // IPs, not .local names. mDNS resolution from macOS proved unreliable in
  // practice: measured 0/6 lookups of skipbutton.local completing (getaddrinfo
  // hung past 5 s) while that same board answered its IP in 12-35 ms, 6/6.
  //
  // UNREACHABLE ENTRIES ARE NOT FREE. Both fan-outs below are Promise.all, so
  // they wait for the slowest URL — a name that won't resolve costs the full
  // TIMEOUT_MS on every single poll. Two dead entries plus a 300 ms tick
  // stacked polls ~7 deep, and 7 concurrent connections measurably stall the
  // board's single-threaded WebServer for ~1 s. During that stall loop() sits
  // in server.handleClient() and never samples the touch panel, so taps on the
  // glass are silently dropped and you have to tap again.
  //
  // So: list only boards that actually exist, and give each a DHCP reservation
  // so its address stays put. manifest.json host_permissions must have a
  // matching "<origin>/*" entry for each (test/manifest.test.js checks). Each
  // board still needs its own -DDEVICE_INDEX=N for mDNS/OTA.
  const URLS = [
    "http://192.168.0.82", // Waveshare Touch LCD 1.47
  ];

  // The board answers in tens of milliseconds on a LAN; a second is ~30x
  // headroom. Kept short deliberately, so a board that drops off stalls one
  // tick, not seven.
  const TIMEOUT_MS = 1000;

  // urls: board base URLs. fetch: the fetch implementation. mode: what the
  // boards should show until setMode says otherwise.
  function create({ urls, fetch, mode }) {
    let wanted = mode;
    // Per board: reachable at the last request, the mode it last answered
    // /mode with (null = unknown), and a mode send still in flight.
    const boards = urls.map((url) => ({ url, online: false, acked: null, sending: null }));

    // Any failure — refused, timed out, unresolvable — just marks the board
    // offline. A missing board is normal, not an error.
    async function get(board, path) {
      try {
        const res = await fetch(`${board.url}${path}`, {
          signal: AbortSignal.timeout(TIMEOUT_MS),
        });
        const text = (await res.text()).trim();
        // Offline -> online is usually a reboot, and a rebooted board shows
        // idle whatever it acknowledged before.
        if (!board.online) board.acked = null;
        board.online = true;
        return text;
      } catch {
        board.online = false;
        board.acked = null;
        return null;
      }
    }

    // The board answers /mode with the name of the mode it is now showing.
    // Resync depends on that echo: if the firmware ever answered anything else,
    // acked would never match and every poll would re-send /mode.
    async function sendMode(board, m) {
      board.sending = m;
      const text = await get(board, `/mode?m=${encodeURIComponent(m)}`);
      if (text !== null) board.acked = text;
      if (board.sending === m) board.sending = null;
    }

    // Safe to call on every tick: only a change goes out. A board that missed
    // it is caught by the resync in poll().
    async function setMode(m) {
      if (m === wanted) return;
      wanted = m;
      await Promise.all(boards.map((b) => sendMode(b, m)));
    }

    // Each board's /poll is read exactly once per call: the press is gone from
    // the board the moment it answers "1", so the answer is never thrown away
    // or re-asked. Resyncs go to /mode only, after the polls are in, and are
    // not awaited, so a press is reported without waiting on them.
    async function poll() {
      const texts = await Promise.all(boards.map((b) => get(b, "/poll")));
      for (const b of boards) {
        if (b.online && b.acked !== wanted && b.sending !== wanted) sendMode(b, wanted);
      }
      return texts.some((t) => t === "1");
    }

    function onlineCount() {
      return boards.filter((b) => b.online).length;
    }

    return { setMode, poll, onlineCount };
  }

  const api = { URLS, create };
  if (typeof module !== "undefined") module.exports = api;
  else root.BoardLink = api;
})(globalThis);
