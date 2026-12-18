const test = require("node:test");
const assert = require("node:assert");
const ModeRules = require("../mode_rules.js");

const { SKIP, BACK, IDLE, tabMode } = ModeRules;

// A watch page with a video and history to go back to: the plain "back" case.
// Each test overrides only the fact it is about.
const watching = {
  skipVisible: false,
  adShowing: false,
  path: "/watch",
  hasVideo: true,
  historyLength: 2,
};

test("a visible Skip button is skip", () => {
  assert.strictEqual(tabMode({ ...watching, skipVisible: true }), SKIP);
});

test("an ad with no Skip button yet is idle, not back", () => {
  assert.strictEqual(tabMode({ ...watching, adShowing: true }), IDLE);
});

// skip > Shorts > ad-showing, pinned from both sides.
test("a Skip button wins even when the player has no ad-showing class", () => {
  assert.strictEqual(tabMode({ ...watching, skipVisible: true, adShowing: false }), SKIP);
});

test("a sponsored Short is still a Short: back, not idle", () => {
  const short = { ...watching, path: "/shorts/abc", historyLength: 1 };
  assert.strictEqual(tabMode({ ...short, adShowing: true }), BACK);
});

test("off a watch page is idle", () => {
  assert.strictEqual(tabMode({ ...watching, path: "/" }), IDLE);
  assert.strictEqual(tabMode({ ...watching, path: "/results" }), IDLE);
});

test("a watch page with no video element is idle", () => {
  assert.strictEqual(tabMode({ ...watching, hasVideo: false }), IDLE);
});

test("a tab opened directly on the video has nothing to go back to: idle", () => {
  assert.strictEqual(tabMode({ ...watching, historyLength: 1 }), IDLE);
  assert.strictEqual(tabMode(watching), BACK);
});

test("a /shorts/ path with no video yet is not a Short", () => {
  assert.strictEqual(tabMode({ ...watching, path: "/shorts/abc", hasVideo: false }), IDLE);
});

const { boardMode } = ModeRules;

test("the board shows skip if any tab can skip: skip wins over back", () => {
  const tabs = new Map([[1, BACK], [2, SKIP], [3, BACK]]);
  assert.strictEqual(boardMode(tabs), SKIP);
});

test("the board shows back with only back tabs, idle with none", () => {
  assert.strictEqual(boardMode(new Map([[1, BACK]])), BACK);
  assert.strictEqual(boardMode(new Map()), IDLE);
});

const { pressTarget } = ModeRules;

test("a press goes to the skip tab even when another tab is focused", () => {
  const tabs = new Map([[1, BACK], [2, SKIP]]);
  assert.deepStrictEqual(pressTarget(tabs, 1), { tabId: 2, mode: SKIP });
});

test("back goes to the focused tab", () => {
  const tabs = new Map([[1, BACK], [2, BACK]]);
  assert.deepStrictEqual(pressTarget(tabs, 2), { tabId: 2, mode: BACK });
});

// Navigating a background tab you cannot see is worse than nothing.
test("back with the focused tab unarmed, or no focused window, is dropped", () => {
  const tabs = new Map([[1, BACK]]);
  assert.strictEqual(pressTarget(tabs, 2), null);
  assert.strictEqual(pressTarget(tabs, null), null);
  assert.strictEqual(pressTarget(new Map(), null), null);
});
