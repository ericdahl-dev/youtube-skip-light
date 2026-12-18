// What the button means, as pure decisions over plain facts.
//
// No DOM, no chrome.*, no fetch: the callers measure, this module decides. That
// is what lets the ordering rules below be pinned by node tests instead of
// living only in comments.
//
// One file, three hosts, no build step: a content script (listed before
// content.js in the manifest), the service worker (importScripts), and node
// (require) for the tests.
(function (root) {
  // The single JS source for the mode names. They are also the wire format:
  // the board's /mode?m= takes and returns exactly these strings.
  const SKIP = "skip";
  const BACK = "back";
  const IDLE = "idle";

  // What a press should do in one tab right now. The facts, all measured by
  // content.js at the same moment:
  //
  //   skipVisible    a Skip button is on screen (any detection tier)
  //   adShowing      the player carries the ad-showing class
  //   path           location.pathname
  //   hasVideo       the page has a <video> element
  //   historyLength  history.length
  //
  // The order of the checks IS the rule: skip > Shorts > ad-showing > watch
  // page. Paused counts as back — the distinction that matters is ad vs no-ad,
  // not playing vs paused.
  function tabMode(f) {
    // A visible Skip button wins outright, and is checked FIRST.
    //
    // Do not be tempted to gate this on adShowing. Detection is deliberately
    // permissive: tier 1 searches the whole document WITHOUT the ad-showing
    // guard, precisely because YouTube does not always set that class when a
    // Skip button is up. Checking ad-showing first therefore reports "back"
    // while a live Skip button sits on screen — and a press in that state calls
    // history.back() and navigates away from the video instead of skipping.
    if (f.skipVisible) return SKIP;

    // Shorts: back means "out of Shorts, to the home page", not the previous
    // Short. The button is an exit for a kid who scrolled in, so it must not
    // become a faster way to keep swiping. Checked before the ad guard on
    // purpose: a sponsored Short is still a Short, and the exit should work
    // there too.
    if (onShorts(f)) return BACK;

    // An ad is up but has no Skip button yet: the countdown, or an unskippable
    // one. Deliberately idle rather than back — a press here is almost
    // certainly a mistimed skip, and answering it by navigating away mid-ad is
    // a nasty surprise.
    if (f.adShowing) return IDLE;

    // Only a watch page. On the home page or a search results list there is no
    // "previous video" that a press would sensibly return to.
    if (!f.path.startsWith("/watch")) return IDLE;
    if (!f.hasVideo) return IDLE;

    // Nothing to go back TO: this tab was opened directly on the video, so
    // history.back() would do nothing and the light would be lying.
    if (f.historyLength <= 1) return IDLE;

    return BACK;
  }

  // Needs only path and hasVideo, so content.js's goBack can ask it too.
  function onShorts(f) {
    return f.path.startsWith("/shorts/") && f.hasVideo;
  }

  // What the board shows, given every armed tab (tabId -> mode). Skip wins over
  // back: an ad is time-limited and the reason you reach for the button,
  // whereas back is available for as long as the video is.
  function boardMode(tabModes) {
    let sawBack = false;
    for (const m of tabModes.values()) {
      if (m === SKIP) return SKIP;
      if (m === BACK) sawBack = true;
    }
    return sawBack ? BACK : IDLE;
  }

  // Which tab a press belongs to, or null to drop it. activeTabId is the tab in
  // the focused window, or null when there is none.
  //
  // A skip is unambiguous — an ad is on screen and it is the only thing you
  // could mean, so it wins wherever it is. Back is ambiguous whenever two videos
  // are open, and the only sane reading of "go back" is the tab you are
  // actually looking at.
  function pressTarget(tabModes, activeTabId) {
    for (const [tabId, m] of tabModes) {
      if (m === SKIP) return { tabId, mode: SKIP };
    }
    if (tabModes.get(activeTabId) === BACK) return { tabId: activeTabId, mode: BACK };
    return null;
  }

  const api = { SKIP, BACK, IDLE, tabMode, onShorts, boardMode, pressTarget };
  if (typeof module !== "undefined") module.exports = api;
  else root.ModeRules = api;
})(globalThis);
