const test = require("node:test");
const assert = require("node:assert");
const BoardLink = require("../board_link.js");

const A = "http://board-a";
const B = "http://board-b";

// Fake boards behind a fake fetch: the firmware's HTTP protocol, no network.
// /mode?m=X sets and returns the mode; /poll returns "1" once per queued
// press, else "0"; a board that is down rejects like a dead socket.
function fakeNet(urls) {
  const boards = {};
  for (const url of urls) boards[url] = { up: true, mode: "idle", presses: 0, calls: [] };

  async function fetch(href, opts) {
    const u = new URL(href);
    const b = boards[u.origin];
    b.calls.push({ path: u.pathname, signal: opts?.signal });
    if (!b.up) throw new TypeError("Failed to fetch");
    let body = "";
    if (u.pathname === "/mode") {
      b.mode = u.searchParams.get("m");
      body = b.mode;
    } else if (u.pathname === "/poll") {
      body = b.presses > 0 ? (b.presses--, "1") : "0";
    }
    return { text: async () => `${body}\n` };
  }

  // A reboot: the board comes back showing idle, with its press queue empty.
  function reboot(url) {
    Object.assign(boards[url], { up: true, mode: "idle", presses: 0 });
  }

  return { boards, fetch, reboot };
}

function paths(board, path) {
  return board.calls.filter((c) => c.path === path).length;
}

test("setMode sends the mode to every board", async () => {
  const net = fakeNet([A, B]);
  const link = BoardLink.create({ urls: [A, B], fetch: net.fetch, mode: "idle" });
  await link.setMode("back");
  assert.strictEqual(net.boards[A].mode, "back");
  assert.strictEqual(net.boards[B].mode, "back");
});

test("an offline board does not throw, and does not stop the others", async () => {
  const net = fakeNet([A, B]);
  net.boards[A].up = false;
  const link = BoardLink.create({ urls: [A, B], fetch: net.fetch, mode: "idle" });
  await link.setMode("skip");
  assert.strictEqual(net.boards[B].mode, "skip");
  assert.strictEqual(await link.poll(), false);
  assert.strictEqual(link.onlineCount(), 1);
});

test("a press on any board is reported, and read exactly once", async () => {
  const net = fakeNet([A, B]);
  const link = BoardLink.create({ urls: [A, B], fetch: net.fetch, mode: "idle" });
  net.boards[B].presses = 1;
  assert.strictEqual(await link.poll(), true);
  assert.strictEqual(await link.poll(), false);
});

// The bug this module exists for: a single online count only resynced when ALL
// boards had been offline, so a board that rebooted beside a live one stayed
// idle — and the firmware drops presses while idle.
test("a board that reboots while another stays online gets the mode back", async () => {
  const net = fakeNet([A, B]);
  const link = BoardLink.create({ urls: [A, B], fetch: net.fetch, mode: "idle" });
  await link.setMode("back");

  net.boards[A].up = false;
  await link.poll(); // A seen offline, B still online
  net.reboot(A);
  await link.poll(); // A back, showing idle
  await settle();

  assert.strictEqual(net.boards[A].mode, "back");
  assert.strictEqual(paths(net.boards[B], "/mode"), 1); // only THAT board
});

// Resyncs are fire-and-forget from poll(), so let them land.
function settle() {
  return new Promise((done) => setImmediate(done));
}

test("a resync goes to /mode only: each poll() asks each board's /poll once", async () => {
  const net = fakeNet([A, B]);
  const link = BoardLink.create({ urls: [A, B], fetch: net.fetch, mode: "back" });
  net.boards[A].presses = 2;

  assert.strictEqual(await link.poll(), true); // first sight of both: resync
  await settle();
  assert.strictEqual(paths(net.boards[A], "/poll"), 1);
  assert.strictEqual(net.boards[A].presses, 1); // second press still queued
  assert.strictEqual(net.boards[A].mode, "back");
  assert.strictEqual(net.boards[B].mode, "back");
});

test("a board that acknowledged the mode is not sent it again", async () => {
  const net = fakeNet([A]);
  const link = BoardLink.create({ urls: [A], fetch: net.fetch, mode: "idle" });
  await link.setMode("skip");
  await link.poll();
  await link.poll();
  await settle();
  assert.strictEqual(paths(net.boards[A], "/mode"), 1);
});

test("setMode with the mode already wanted sends nothing", async () => {
  const net = fakeNet([A]);
  const link = BoardLink.create({ urls: [A], fetch: net.fetch, mode: "idle" });
  await link.setMode("back");
  await link.setMode("back");
  assert.strictEqual(paths(net.boards[A], "/mode"), 1);
});

test("every request carries a timeout signal", async () => {
  const net = fakeNet([A]);
  const link = BoardLink.create({ urls: [A], fetch: net.fetch, mode: "idle" });
  await link.setMode("back");
  await link.poll();
  for (const c of net.boards[A].calls) assert.ok(c.signal instanceof AbortSignal, c.path);
});
