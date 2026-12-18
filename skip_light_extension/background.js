// Virtual LED (extension badge), all ESP32 HTTP (through board_link.js), and
// the trusted click.
//
// The ESP32 fetches live here, not in content.js, because YouTube is served
// over HTTPS and Chrome blocks plain-HTTP requests from a content script on an
// HTTPS page as mixed content. A service worker is not an HTTPS document, so
// it can talk to http://skipbutton.local freely (host_permissions covers CORS).

// A classic (non-module) service worker, so dependencies load this way. The
// mode rules and the board link are plain modules with no chrome.* in them;
// this file is the adapter between them and Chrome: listeners, tab
// bookkeeping, the badge, and the trusted click.
importScripts("mode_rules.js", "board_link.js");

const { SKIP, BACK, IDLE } = ModeRules;

// BoardLink takes fetch as a seam (the node tests pass a fake board); this is
// the real one. The board list, and why it is IPs, lives in board_link.js.
const boards = BoardLink.create({
  urls: BoardLink.URLS,
  fetch: fetch.bind(globalThis),
  mode: IDLE,
});

// tabId -> "skip" | "back", for every YouTube tab currently armed. Idle tabs are
// deleted rather than stored, so the map doubles as the set of live candidates.
//
// This map is the whole reason press routing lives here. /poll is read-once on
// the board, so exactly one tab may act on a press — but every armed tab polls,
// and the one that happens to collect it is not necessarily the one you were
// looking at. Only the worker can see all the tabs, so only the worker can
// choose correctly.
const tabModes = new Map();

// A tab that navigates away or closes must not stay a candidate; otherwise a
// press could be routed into a dead tab and silently lost.
chrome.tabs.onRemoved.addListener((tabId) => tabModes.delete(tabId));

// Which tab a press belongs to — see ModeRules.pressTarget for the rule. If the
// focused tab is not armed for back, a press is dropped rather than guessed at.
async function pickPressTarget() {
  let activeTabId = null;
  try {
    const [active] = await chrome.tabs.query({ active: true, lastFocusedWindow: true });
    activeTabId = active?.id ?? null;
  } catch {
    /* no focused window (all minimized, or Chrome in the background) */
  }
  return ModeRules.pressTarget(tabModes, activeTabId);
}

async function routePress() {
  const target = await pickPressTarget();
  if (!target) {
    console.log("[skip-light] press with no eligible tab — dropped");
    return;
  }
  try {
    await chrome.tabs.sendMessage(target.tabId, { type: "doPress", mode: target.mode });
  } catch (err) {
    // Orphaned content script, or the tab went away between the poll and now.
    console.warn("[skip-light] press routing failed —", err?.message);
  }
}

// Each board is polled once; a board that came back from a reboot, or whose
// light is out of step, gets the mode re-sent inside boards.poll().
async function pollEsp32() {
  const pressed = await boards.poll();
  if (pressed) routePress();

  const count = boards.onlineCount();
  return { online: count > 0, pressed, count };
}

// Record one tab's mode, then push the aggregate to the board if it changed.
// Idempotent, so it is safe to call on every poll as well as on mode changes.
function applyTabMode(tabId, mode) {
  if (tabId != null) {
    if (mode === IDLE) {
      tabModes.delete(tabId);
    } else {
      tabModes.set(tabId, mode);
    }
  }
  setBadge(tabId, mode);

  // Only a change goes out; setMode drops repeats.
  boards.setMode(ModeRules.boardMode(tabModes));
}

function setBadge(tabId, mode) {
  if (tabId == null) return;
  if (mode === SKIP) {
    chrome.action.setBadgeBackgroundColor({ tabId, color: "#22c55e" });
    chrome.action.setBadgeText({ tabId, text: "SKIP" });
  } else if (mode === BACK) {
    chrome.action.setBadgeBackgroundColor({ tabId, color: "#64748b" });
    chrome.action.setBadgeText({ tabId, text: "BACK" });
  } else {
    chrome.action.setBadgeText({ tabId, text: "" });
  }
}

// A real, OS-level mouse click at (x, y) in the tab's viewport.
//
// YouTube's Skip button checks event.isTrusted, which no dispatched JavaScript
// event can satisfy. Input.dispatchMouseEvent over CDP produces input that
// enters the browser the same way your mouse does, so it passes.
//
// We attach and detach around each click rather than holding the debugger open,
// so Chrome's "is debugging this browser" banner appears only for a moment.
async function trustedClick(tabId, x, y) {
  const target = { tabId };

  try {
    await chrome.debugger.attach(target, "1.3");
  } catch (err) {
    // Most common cause: DevTools is open on this tab. Only one debugger client
    // may attach at a time, and DevTools wins.
    console.warn("[skip-light] debugger attach failed —", err?.message);
    return false;
  }

  const base = { x, y, button: "left", clickCount: 1 };
  try {
    await chrome.debugger.sendCommand(target, "Input.dispatchMouseEvent", {
      ...base, type: "mouseMoved", buttons: 0,
    });
    await chrome.debugger.sendCommand(target, "Input.dispatchMouseEvent", {
      ...base, type: "mousePressed", buttons: 1,
    });
    await chrome.debugger.sendCommand(target, "Input.dispatchMouseEvent", {
      ...base, type: "mouseReleased", buttons: 0,
    });
    return true;
  } catch (err) {
    console.warn("[skip-light] trusted click failed —", err?.message);
    return false;
  } finally {
    try {
      await chrome.debugger.detach(target);
    } catch {
      /* tab closed mid-click; nothing to clean up */
    }
  }
}

chrome.runtime.onMessage.addListener((msg, sender, sendResponse) => {
  // Report the outcome back. The ESP32 clears pressPending the moment it hands
  // the press over, so a click that fails here is the end of the road for that
  // press unless the caller learns it failed and tries again.
  if (msg.type === "trustedClick") {
    const tabId = sender.tab?.id;
    if (tabId == null) {
      sendResponse({ ok: false });
      return false;
    }
    trustedClick(tabId, msg.x, msg.y).then((ok) => sendResponse({ ok }));
    return true; // response is async
  }

  if (msg.type === "modeState") {
    applyTabMode(sender.tab?.id, msg.mode);
    return false;
  }

  if (msg.type === "esp32Poll") {
    // Every poll carries the tab's current mode. A tab only sends modeState
    // when its mode CHANGES, so if Chrome restarts this worker (idle shutdown,
    // extension reload) tabModes comes back empty while the tab — and the
    // board's light — still say back. Presses would then be dropped as "no
    // eligible tab" with the board showing BACK. Re-applying the mode here
    // rebuilds the map within one tick of the restart.
    if (msg.mode) applyTabMode(sender.tab?.id, msg.mode);
    pollEsp32().then(sendResponse);
    return true; // response is async
  }

  if (msg.type === "esp32Status") {
    const count = boards.onlineCount();
    sendResponse({ esp32Online: count > 0, count });
    return false;
  }

  return false;
});
