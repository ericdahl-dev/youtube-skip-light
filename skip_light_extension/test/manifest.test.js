const test = require("node:test");
const assert = require("node:assert");
const fs = require("node:fs");
const path = require("node:path");
const BoardLink = require("../board_link.js");

const manifest = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "manifest.json"), "utf8"));

// Without a host permission the service worker's fetch to a board fails CORS,
// and the board just looks permanently offline.
test("every board URL has a matching host_permissions entry", () => {
  assert.ok(BoardLink.URLS.length > 0);
  for (const url of BoardLink.URLS) {
    const pattern = `${new URL(url).origin}/*`;
    assert.ok(manifest.host_permissions.includes(pattern), `${pattern} missing from manifest.json`);
  }
});

test("mode_rules.js loads before content.js", () => {
  const js = manifest.content_scripts[0].js;
  assert.ok(js.indexOf("mode_rules.js") >= 0 && js.indexOf("mode_rules.js") < js.indexOf("content.js"));
});
