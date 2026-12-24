#!/usr/bin/env node
"use strict";

const assert = require("assert");
const fs = require("fs");
const os = require("os");
const path = require("path");
const { chromium, webkit } = require("playwright");
const { loadTypeScriptModule } = require("./load_typescript_module");
const { freshWebOutputDir } = require("./web_source");

const ROOT = path.resolve(__dirname, "..");
const {
  createPanelConfigBackupPayload,
  decodePanelConfigBackupPayload,
  decodePanelConfig,
  encodePanelConfig,
  activeCardColor,
  decodeConfigField,
} = loadTypeScriptModule(path.join(ROOT, "src", "webserver", "model", "index.ts"));
const { convertNativeV1ToV2, convertNativeV2ToV1, encodePanelPageDocument, decodePanelPageDocument, panelPageDocumentDepth } = loadTypeScriptModule(
  path.join(ROOT, "src", "webserver", "model", "panel_config_conversion.ts"),
);
const { createNativeConfigBackupPayload, decodeNativeConfigBackupPayload } = loadTypeScriptModule(
  path.join(ROOT,"src/webserver/model/native_config_backup.ts"),
);
const { readStoredZip } = loadTypeScriptModule(
  path.join(ROOT, "src", "webserver", "features", "backup_file_controller.ts"),
);
const MANIFEST_PATH = path.join(ROOT, "devices", "manifest.json");
const WEB_OUTPUT_DIR = freshWebOutputDir();
const FAILURE_DIR = path.join(ROOT, ".cache", "web-browser-smoke");

function readDownloadedBackup(filePath) {
  const entries = readStoredZip(new Uint8Array(fs.readFileSync(filePath)));
  return JSON.parse(Buffer.from(entries["backup.json"]).toString("utf8"));
}

function readManifest() {
  return JSON.parse(fs.readFileSync(MANIFEST_PATH, "utf8"));
}

function parseAspect(aspect) {
  const parts = String(aspect || "").split("/");
  assert.strictEqual(parts.length, 2, `invalid web screen aspect: ${aspect}`);
  const width = Number(parts[0]);
  const height = Number(parts[1]);
  assert(width > 0 && height > 0, `invalid web screen aspect: ${aspect}`);
  return { width, height, ratio: width / height };
}

function orientationFor(ratio) {
  if (Math.abs(ratio - 1) < 0.05) return "square";
  return ratio > 1 ? "landscape" : "portrait";
}

function viewportFor(ratio) {
  const orientation = orientationFor(ratio);
  if (orientation === "square") return { width: 1000, height: 900 };
  if (orientation === "portrait") return { width: 1100, height: 1000 };
  return { width: 1280, height: 900 };
}

function casesFromManifest() {
  const manifest = readManifest();
  const sharedFourInchSquareSlugs = new Set([
    "esp32-p4-86",
    "esp32-p4-86-v3",
    "guition-esp32-s3-4848s040",
  ]);
  return Object.entries(manifest.devices || {}).map(([slug, device]) => {
    const aspect = parseAspect(
      device.web && device.web.screen && device.web.screen.aspect,
    );
    const orientation = orientationFor(aspect.ratio);
    return {
      name: `${orientation}-${slug}`,
      slug,
      slots: device.slots,
      viewport: viewportFor(aspect.ratio),
      coverArtSquareOverlay: !!(device.web && device.web.coverArtSquareOverlay),
      mediaCoverArtSupported: !(
        device.web &&
        Array.isArray(device.web.disabledCardTypes) &&
        device.web.disabledCardTypes.includes("media_cover_art")
      ),
      minVisibleCards: device.web && device.web.infoOnly ? 1 : 4,
      exerciseInteractions: slug === "guition-esp32-p4-jc8012p4a1",
      exerciseDeviceMocks: sharedFourInchSquareSlugs.has(slug),
    };
  });
}

const CASES = casesFromManifest();
const ACTIVE_CASES = process.env.ESPCONTROL_BROWSER_PROFILE
  ? CASES.filter((testCase) => testCase.slug === process.env.ESPCONTROL_BROWSER_PROFILE)
  : CASES;
assert(
  ACTIVE_CASES.length > 0,
  `Unknown browser profile: ${process.env.ESPCONTROL_BROWSER_PROFILE || "(none)"}`,
);

const BUTTON_FIXTURES = [
  "light.kitchen;Kitchen;Lightbulb;Lightbulb",
  "sensor.energy;Energy;Gauge;Auto;sensor.energy;W;sensor;0",
  "climate.hall;Hall;Thermostat;Auto;;;climate;;",
  "media_player.living;Living Artwork;Auto;Auto;cover_art;;media;;cover_art_details",
  "cover.office_blind;Blind;Blinds Open;Blinds;modal;;cover;;cover_tabs=controls%7Cposition%7Ctilt",
  "alarm_control_panel.house;Alarm;Security;Auto;;;alarm;;",
];

function nativeConfigState(slug) {
  const buttons = {};
  BUTTON_FIXTURES.forEach((value, index) => { buttons[index + 1] = value; });
  buttons[3] = ";Rooms;Home;Auto;;;subpage";
  return {
    document: {
      deviceProfile: slug,
      buttons,
      subpages: {
        3: "~B,1|,light.kitchen,Kitchen,Lightbulb,Lightbulb",
      },
      settings: { button_order: "1,2,3w,4,5,6" },
    },
    generation: 1,
    preservesInactiveRecords: true,
    puts: [],
    requests: [],
  };
}

async function assertSubpageTitleTypography(page, label, nativeState) {
  await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
  await page.waitForSelector(".sp-clockbar-subpage-title");
  const typography = await page.evaluate(() => {
    const title = document.querySelector(".sp-clockbar-subpage-title");
    const cardLabel = document.querySelector(".sp-main .sp-btn-label");
    const titleStyle = getComputedStyle(title);
    const cardStyle = getComputedStyle(cardLabel);
    return {
      title: {
        fontFamily: titleStyle.fontFamily,
        fontSize: titleStyle.fontSize,
        fontWeight: titleStyle.fontWeight,
        lineHeight: titleStyle.lineHeight,
      },
      card: {
        fontFamily: cardStyle.fontFamily,
        fontSize: cardStyle.fontSize,
        fontWeight: cardStyle.fontWeight,
        lineHeight: cardStyle.lineHeight,
      },
    };
  });
  assert.deepStrictEqual(
    typography.title,
    typography.card,
    `${label}: subpage title uses the device card-label typography`,
  );
  const initialColor = await page.locator(".sp-back-btn").evaluate(el => getComputedStyle(el).backgroundColor);
  await page.locator(".sp-back-btn").click({ position: { x: (await page.locator(".sp-back-btn").boundingBox()).width - 12, y: 12 } });
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.getByRole("button", { name: "Custom Colours", exact: true }).click();
  await page.getByRole("button", { name: "Set colour to yellow", exact: true }).click();
  await page.waitForFunction(() => {
    const back = document.querySelector(".sp-back-btn");
    return getComputedStyle(back).backgroundColor === "rgb(238, 209, 70)" &&
      getComputedStyle(back.querySelector(".sp-btn-label")).color === "rgb(33, 33, 33)" &&
      getComputedStyle(back.querySelector(".sp-btn-icon")).color === "rgb(33, 33, 33)";
  });
  await waitForNativeState(nativeState,
    () => nativeState.document.subpages[3].includes("B=:EED146"), `${label}: save back colour`);
  await page.getByRole("button", { name: "Done", exact: true }).click();
  await page.locator(".sp-back-btn .sp-back-hit").click();
  await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
  assert.strictEqual(await page.locator(".sp-back-btn").evaluate(el => getComputedStyle(el).backgroundColor),
    "rgb(238, 209, 70)", `${label}: reopening subpage preserves its back colour`);
  await page.locator(".sp-back-btn").click({ position: { x: (await page.locator(".sp-back-btn").boundingBox()).width - 12, y: 12 } });
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.getByRole("button", { name: "Custom Colours", exact: true }).click();
  const custom = page.locator(".sp-settings-modal").getByLabel("Choose custom colour", { exact: true });
  await custom.evaluate(input => {
    input.value = "#123abc";
    input.dispatchEvent(new Event("change", { bubbles: true }));
  });
  await waitForNativeState(nativeState,
    () => nativeState.document.subpages[3].includes("B=:123ABC"), `${label}: save custom back colour`);
  await page.waitForFunction(() => getComputedStyle(document.querySelector(".sp-back-btn")).backgroundColor === "rgb(18, 58, 188)");
  await page.getByRole("button", { name: "Reset colours to defaults", exact: true }).click();
  await waitForNativeState(nativeState,
    () => !nativeState.document.subpages[3].includes("B=:"), `${label}: reset back colour`);
  assert.strictEqual(await page.locator(".sp-back-btn").evaluate(el => getComputedStyle(el).backgroundColor),
    initialColor, `${label}: reset restores the theme colour`);
  await page.getByRole("button", { name: "Done", exact: true }).click();
  await page.locator(".sp-back-btn .sp-back-hit").click();
  await page.waitForSelector(".sp-clockbar-subpage-title", { state: "detached" });
}

function htmlFor(slug, embeddedFallback = false) {
  const scripts = embeddedFallback
    ? [
        `<script src="/webserver/embedded/www.js?device=${slug}"></script>`,
        `<script src="/webserver/www.js?device=${slug}&v=v2.8.0"></script>`,
      ]
    : [`<script src="/webserver/www.js?device=${slug}"></script>`];
  return [
    "<!doctype html>",
    '<html lang="en">',
    "<head>",
    '<meta charset="utf-8">',
    `<title>${slug}</title>`,
    "</head>",
    "<body>",
    "<esp-app></esp-app>",
    ...scripts,
    "</body>",
    "</html>",
  ].join("");
}

function routeContentType(url) {
  const pathname = typeof url === "string" ? url : url.pathname;
  if (
    typeof url !== "string" &&
    url.hostname === "fonts.googleapis.com" &&
    pathname === "/css2"
  )
    return "text/css";
  if (/\.css(?:$|\?)/.test(pathname)) return "text/css";
  if (/\.(?:png|jpg|jpeg|gif|webp|svg)(?:$|\?)/.test(pathname))
    return "image/svg+xml";
  return "text/plain";
}

function publicFirmwareManifest(slug, native = true) {
  return {
    version: native ? "v1.13.0" : "v1.12.0",
    builds: [{
      ota: {
        path: native ? `versions/v1.13.0/${slug}.ota.bin` : `${slug}.ota.bin`,
        md5: "0123456789abcdef0123456789abcdef",
      },
    }],
  };
}

function publicFirmwareVersions(slug) {
  return {
    device: slug,
    versions: ["v1.13.0", "v1.12.0", "v1.11.0"].map(version => ({
      version,
      ota: {
        path: version === "v1.12.0" ? `${slug}.ota.bin` : `versions/${version}/${slug}.ota.bin`,
        md5: "0123456789abcdef0123456789abcdef",
      },
    })),
  };
}

async function installRoutes(context, slug, options = {}) {
  const nativeState = options.nativeState || null;
  const offlineFallback = options.offlineFallback === true;
  const legacyTextState = options.legacyTextState || {};
  const truncateLegacyText = options.truncateLegacyText || "";
  const scriptPath = path.join(WEB_OUTPUT_DIR, "www.js");
  const webAssetManifestPath = path.join(WEB_OUTPUT_DIR, "web-assets.json");
  assert(
    fs.existsSync(scriptPath),
    `${slug}: generated web UI does not exist at ${scriptPath}`,
  );
  const webAssetManifest = JSON.parse(fs.readFileSync(webAssetManifestPath, "utf8"));
  const immutableBundlePath = options.bundlePath || path.join(
    WEB_OUTPUT_DIR,
    webAssetManifest.bundles[0].path,
  );
  if (options.bundlePath) {
    const hash=require("crypto").createHash("sha256").update(fs.readFileSync(options.bundlePath)).digest("hex");
    for (const entry of webAssetManifest.bundles.filter(entry=>entry.firmwareVersions.includes("dev")))
      Object.assign(entry,{id:hash,sha256:hash,path:`bundles/${hash}/www.js`});
  }

  await context.route("**/*", async (route) => {
    const requestUrl = new URL(route.request().url());
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/v1/reset") {
      const reset = options.resetState;
      if (!reset) {
        await route.abort("connectionclosed");
        throw new Error("Legacy firmware must never receive a reset status request");
      }
      if (route.request().method() === "POST") {
        assert.strictEqual(route.request().headers()["x-espcontrol-request"], "reset");
        assert.strictEqual(route.request().headers()["x-espcontrol-epoch"], String(reset.epoch));
        reset.requests.push(JSON.parse(route.request().postData()));
        reset.pending = true;
        reset.epoch++;
        await route.fulfill({ status: 202, contentType: "application/json", body: '{"status":"restarting"}' });
      } else {
        await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify({ modes: ["customization", "factory"], epoch: reset.epoch, pending: reset.pending }) });
      }
      return;
    }
    const legacyTextMatch = requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname.match(/^\/text\/([^/]+)(?:\/set)?$/);
    if (legacyTextMatch) {
      const name = decodeURIComponent(legacyTextMatch[1]);
      const objectId = name.toLowerCase().replace(/[^a-z0-9]+/g, "_").replace(/^_|_$/g, "");
      if (route.request().method() === "POST") {
        const value = requestUrl.searchParams.get("value") || "";
        const storedValue = objectId === truncateLegacyText ? "" : value;
        legacyTextState[name] = storedValue;
        legacyTextState[objectId] = storedValue;
        await route.fulfill({ status: 200, contentType: "text/plain", body: "" });
        return;
      }
      if (route.request().method() === "GET") {
        const value = Object.prototype.hasOwnProperty.call(legacyTextState, name)
          ? legacyTextState[name]
          : legacyTextState[objectId];
        await route.fulfill({
          status: 200,
          contentType: "application/json",
          body: JSON.stringify({ value: value || "" }),
        });
        return;
      }
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/v1/clock-bar/preview") {
      const preview = options.clockBarState?.preview;
      await route.fulfill(preview
        ? { status: 200, contentType: "application/json", body: JSON.stringify(preview) }
        : { status: preview === null ? 204 : 404 });
      return;
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/v1/clock-bar") {
      const clockBar = options.clockBarState;
      if (!clockBar) { await route.fulfill({ status: 404, body: "Not found" }); return; }
      if (route.request().method() === "POST") {
        const value = route.request().postDataJSON();
        clockBar.posts.push(value);
        if (clockBar.failSave) { await route.fulfill({ status: 500, body: "Save failed" }); return; }
        clockBar.layout = value;
      }
      await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(clockBar.layout) }); return;
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/local_sensors" && options.clockBarState) {
      await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify([{ key: "room_temp", name: "Room temperature", unit: "°C", type: "numeric" }]) }); return;
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/card-images") {
      await route.fulfill({ status: 200, contentType: "application/json",
        body: JSON.stringify({ available: true, images: [] }) });
      return;
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/v1/identity") {
      const identity = options.identityState;
      if (!identity) {
        // Old firmware does not implement this endpoint. A plain 204 is not a
        // valid discovery response for a JSON endpoint.
        await route.fulfill({ status: 404, body: "Not found" });
        return;
      }
      if (route.request().method() === "GET" && identity.failLoad) {
        await route.fulfill({ status: 503, body: "Starting up" });
        return;
      }
      if (route.request().method() === "POST") {
        identity.posts.push(route.request().postDataJSON());
        if (identity.failSave) {
          await route.fulfill({ status: 500, body: "Save failed" });
          return;
        }
        identity.info.name = route.request().postDataJSON().name;
        identity.info.friendly_name = identity.info.name || "Original panel";
        identity.info.hostname = require("./load_typescript_module").loadTypeScriptModule(
          path.join(ROOT, "src/webserver/model/panel_identity.ts")
        ).panelHostname(identity.info.name, identity.info.mac_suffix);
        identity.info.restart_required = true;
      }
      await route.fulfill({ status: 200, contentType: "application/json", body: JSON.stringify(identity.info) });
      return;
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/v1/gpio-relays") {
      const gpio = options.gpioRelayState;
      if (!gpio) {
        // Panels without the opt-in package report this endpoint as unsupported.
        if (route.request().method() === "GET")
          options.expectedMissingReadUrls?.add(requestUrl.href);
        await route.fulfill({ status: 404, body: "Not found" });
        return;
      }
      if (route.request().method() === "POST") {
        if (gpio.failSave) { await route.fulfill({status: 500, body: "Save failed"}); return; }
        gpio.info = route.request().postDataJSON();
        gpio.posts.push(gpio.info);
      }
      await route.fulfill({status: 200, contentType: "application/json", body: JSON.stringify(gpio.info)});
      return;
    }
    if (requestUrl.hostname === "espcontrol.test" && requestUrl.pathname === "/api/v1/screensaver-pin") {
      const pin = options.screensaverPinState;
      if (!pin) { await route.fulfill({ status: 404, body: "Not found" }); return; }
      if (route.request().method() === "POST") {
        if (options.resetState && route.request().headers()["x-espcontrol-epoch"] !== String(options.resetState.epoch)) {
          await route.fulfill({ status: 428, contentType: "application/json", body: '{"error":"Reload the page before changing settings"}' });
          return;
        }
        const settings = route.request().postDataJSON();
        pin.posts.push(settings);
        if (pin.failSave) { await route.fulfill({ status: 500, body: "Failed" }); return; }
        pin.enabled = settings.enabled;
        if (typeof settings.pin === "string") pin.pin = settings.pin;
        if (typeof settings.randomize_keypad === "boolean") pin.randomize = settings.randomize_keypad;
        if (typeof settings.allow_cover_art_playback === "boolean") pin.allowPlayback = settings.allow_cover_art_playback;
      }
      await route.fulfill({ status: 200, contentType: "application/json",
        body: JSON.stringify({ enabled: pin.enabled, has_pin: !!pin.pin, pin_length: pin.pin.length,
          randomize_keypad: pin.randomize ?? true,
          ...(typeof pin.allowPlayback === "boolean" ? { allow_cover_art_playback: pin.allowPlayback } : {}) }) });
      return;
    }
    if (nativeState && requestUrl.pathname.startsWith("/api/v1/")) {
      const suppliedGeneration = route.request().headers()["if-match"];
      nativeState.requests.push(
        `${route.request().method()} ${requestUrl.pathname}` +
        (suppliedGeneration ? ` if-match=${suppliedGeneration}` : ""),
      );
    }
    if (
      nativeState &&
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === "/api/v1/capabilities"
    ) {
      await route.fulfill({
        status: 200,
        contentType: "application/json",
        body: JSON.stringify({
          api: { version: 1 },
          card_colors: { rules_version: 1, extended_rules: options.extendedSensorColours || undefined,
            action_rules: options.actionColours || undefined },
          reset: options.resetState ? { modes: ["customization", "factory"], status: "/api/v1/reset" } : undefined,
          identity: options.identityState ? { version: 1 } : undefined,
          clock_bar: options.clockBarState ? { version: 1, date: options.clockBarState.dateSupported,
            date_parts: options.clockBarState.datePartsSupported } : undefined,
          screensaver_pin: options.screensaverPinState ? { version: 1 } : undefined,
          configuration: { read: true, write: true, document_versions: nativeState.documentVersions || [1],
            preserves_inactive_records: nativeState.preservesInactiveRecords,
            max_record_body_bytes: nativeState.maxRecordBodyBytes, max_v2_document_bytes: 524288,
            max_durable_document_bytes: nativeState.maxDurableDocumentBytes,
            max_navigation_depth: nativeState.readDepth,
            writable_navigation_depth: nativeState.writeDepth,
            durable_document_version: nativeState.durableVersion },
          web_assets: { versions: [1] },
        }),
      });
      return;
    }
    if (
      !nativeState &&
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === "/api/v1/capabilities"
    ) {
      await route.fulfill({
        status: 200,
        contentType: "application/json",
        body: JSON.stringify({
          api: { version: 1 },
          reset: options.resetState ? { modes: ["customization", "factory"], status: "/api/v1/reset" } : undefined,
          identity: options.identityState ? { version: 1 } : undefined,
          clock_bar: options.clockBarState ? { version: 1, date: options.clockBarState.dateSupported,
            date_parts: options.clockBarState.datePartsSupported } : undefined,
          screensaver_pin: options.screensaverPinState ? { version: 1 } : undefined,
          configuration: { read: false, write: false, document_versions: [] },
        }),
      });
      return;
    }
    if (
      nativeState &&
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === "/api/v1/config"
    ) {
      const version = Number(route.request().headers()["x-panel-config-version"] || 1);
      const versions = nativeState.documentVersions || [1];
      if (!versions.includes(version)) {
        await route.fulfill({ status: route.request().method() === "PUT" ? 415 : 406, body: "unsupported version" });
        return;
      }
      const etag = () => `"${version === 2 ? "v2-" : ""}${nativeState.generation}"`;
      if (version === 1 && nativeState.readDepth === 2 && panelPageDocumentDepth(nativeState.document) > 1) {
        await route.fulfill({status:422,body:"nested document requires version two"});return;
      }
      if (route.request().method() === "PUT") {
        if (nativeState.rejectNextStatus) {
          const status = nativeState.rejectNextStatus; delete nativeState.rejectNextStatus;
          await route.fulfill({status,body:"configuration rejected"});return;
        }
        const expected = etag();
        const supplied = route.request().headers()["if-match"];
        if (supplied !== expected) {
          await route.fulfill({ status: 409, body: "generation conflict" });
          return;
        }
        const body = route.request().postDataBuffer();
        assert(body, `${slug}: native configuration PUT has a binary body`);
        const input = new Uint8Array(body);
        const candidate = version === 2 && nativeState.readDepth === 2
          ? decodePanelPageDocument(input) : decodePanelConfig(version === 2 ? convertNativeV2ToV1(input) : input);
        if (nativeState.beforeCommit) await nativeState.beforeCommit(candidate);
        nativeState.document = candidate;
        nativeState.generation += 1;
        nativeState.puts.push({
          generation: nativeState.generation,
          version,
          document: JSON.parse(JSON.stringify(nativeState.document)),
        });
        await route.fulfill({
          status: 204,
          headers: { ETag: etag(), "X-Panel-Config-Version": String(version) },
        });
        return;
      }
      if (nativeState.beforeRead) await nativeState.beforeRead();
      await route.fulfill({
        status: 200,
        contentType: "application/vnd.espcontrol.panel-config",
        headers: { ETag: etag(), "X-Panel-Config-Version": String(version) },
        body: Buffer.from(version === 2 && nativeState.readDepth === 2 ? encodePanelPageDocument(nativeState.document)
          : version === 2 ? convertNativeV1ToV2(encodePanelConfig(nativeState.document)) : encodePanelConfig(nativeState.document)),
      });
      return;
    }
    if (
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === `/${slug}`
    ) {
      await route.fulfill({
        status: 200,
        contentType: "text/html",
        body: htmlFor(slug, offlineFallback),
      });
      return;
    }
    if (
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === "/webserver/www.js"
    ) {
      await route.fulfill({
        status: 200,
        contentType: "application/javascript",
        body: fs.readFileSync(scriptPath, "utf8"),
      });
      return;
    }
    if (
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === "/webserver/embedded/www.js"
    ) {
      await route.fulfill({
        status: 200,
        contentType: "application/javascript",
        body: fs.readFileSync(path.join(WEB_OUTPUT_DIR, "embedded", "www.js"), "utf8"),
      });
      return;
    }
    if (
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === "/webserver/web-assets.json"
    ) {
      await route.fulfill({
        status: 200,
        contentType: "application/json",
        body: JSON.stringify(webAssetManifest),
      });
      return;
    }
    if (
      requestUrl.hostname === "espcontrol.test" &&
      requestUrl.pathname === `/webserver/${webAssetManifest.bundles[0].path}`
    ) {
      if (offlineFallback) {
        await route.abort("failed");
        return;
      }
      await route.fulfill({
        status: 200,
        contentType: "application/javascript",
        body: fs.readFileSync(immutableBundlePath, "utf8"),
      });
      return;
    }
    if (requestUrl.hostname === "espcontrol.test" && route.request().method() === "GET" &&
        /^\/(?:number|select|switch|sensor|text_sensor|light|button|update)\/[^/]+$/.test(requestUrl.pathname)) {
      // This SSE fixture does not expose these optional REST entities.
      // A missing entity is 404, not a successful empty JSON response.
      options.expectedMissingReadUrls?.add(requestUrl.href);
      await route.fulfill({ status: 404, body: "Not found" });
      return;
    }
    if (requestUrl.hostname === "espcontrol.test") {
      await route.fulfill({ status: 204, contentType: "text/plain", body: "" });
      return;
    }
    if (requestUrl.hostname === "jtenniswood.github.io") {
      if (/\/(native|manifest)\.json$/.test(requestUrl.pathname)) {
        await route.fulfill({
          status: 200,
          contentType: "application/json",
          headers: { "Access-Control-Allow-Origin": "*" },
          body: JSON.stringify(publicFirmwareManifest(slug, requestUrl.pathname.endsWith("/native.json"))),
        });
        return;
      }
      if (requestUrl.pathname.endsWith("/native-versions.json")) {
        await route.fulfill({
          status: 200,
          contentType: "application/json",
          headers: { "Access-Control-Allow-Origin": "*" },
          body: JSON.stringify(publicFirmwareVersions(slug)),
        });
        return;
      }
    }
    await route.fulfill({
      status: 200,
      contentType: routeContentType(requestUrl),
      body: "",
    });
  });
}

async function installFakeEventSource(page) {
  await page.addInitScript(() => {
    window.__eventSources = [];
    window.__seedEspState = function (events) {
      if (!window.__eventSources.length)
        throw new Error("No EventSource instance was created");
      var source = window.__eventSources[window.__eventSources.length - 1];
      events.forEach(function (event) {
        source.dispatch("state", { data: JSON.stringify(event) });
      });
    };
    window.__disconnectEsp = function () {
      if (!window.__eventSources.length)
        throw new Error("No EventSource instance was created");
      var source = window.__eventSources[window.__eventSources.length - 1];
      source.readyState = 2;
      source.dispatch("error", {});
    };
    window.__seedEspPing = function (payload) {
      if (!window.__eventSources.length)
        throw new Error("No EventSource instance was created");
      window.__eventSources[0].dispatch("ping", {
        data: typeof payload === "string" ? payload : JSON.stringify(payload),
      });
    };

    window.EventSource = class FakeEventSource {
      constructor(url) {
        this.url = url;
        this.readyState = 0;
        this.listeners = {};
        window.__eventSources.push(this);
        setTimeout(() => {
          this.readyState = 1;
          this.dispatch("open", {});
        }, 0);
      }

      addEventListener(type, listener) {
        if (!this.listeners[type]) this.listeners[type] = [];
        this.listeners[type].push(listener);
      }

      close() {
        this.readyState = 2;
      }

      dispatch(type, event) {
        (this.listeners[type] || []).forEach((listener) => listener(event));
      }
    };
  });
}

function seededEvents() {
  const events = [
    { id: "text-button_order", state: "1,2,3w,4,5,6" },
    { id: "text-button_on_color", state: "0073FF" },
    { id: "text-button_off_color", state: "CECECE" },
    { id: "text-sensor_card_color", state: "DEDEDE" },
    { id: "switch-screen__clock_bar", state: "ON", value: true },
    { id: "switch-screen__clock_bar_time", state: "ON", value: true },
    { id: "switch-screen__network_status_icon", state: "ON", value: true },
    { id: "switch-indoor_temp_enable", state: "ON", value: true },
    { id: "switch-outdoor_temp_enable", state: "ON", value: true },
    { id: "text-indoor_temp_entity", state: "sensor.indoor_temperature" },
    { id: "text-outdoor_temp_entity", state: "sensor.outdoor_temperature" },
    {
      id: "select-screen__temperature_unit",
      state: "Auto",
      value: "Auto",
      option: ["Auto", "°C", "°F"],
    },
    {
      id: "switch-screen__temperature_degree_symbol",
      state: "ON",
      value: true,
    },
    {
      id: "select-screen__timezone",
      state: "Europe/London (GMT+0)",
      value: "Europe/London (GMT+0)",
      option: ["Europe/London (GMT+0)", "America/New_York (GMT-5)"],
    },
    { id: "select-screen__language", state: "en", value: "en", option: ["en"] },
    {
      id: "select-home_assistant_artwork_endpoint_mode",
      state: "Automatic",
      value: "Automatic",
      option: ["Automatic", "Manual"],
    },
    {
      id: "text_sensor-home_assistant_artwork_endpoint_status",
      state: "Automatic — http://192.0.2.10",
    },
    {
      id: "select-home_assistant_artwork_protocol",
      state: "http",
      value: "http",
      option: ["http", "https"],
    },
    {
      id: "number-home_assistant_artwork_port",
      state: "8123",
      value: 8123,
      min: 1,
      max: 65535,
    },
    { id: "text-home_assistant_artwork_host", state: "" },
    { id: "switch-firmware__auto_update", state: "ON", value: true },
    { id: "text_sensor-firmware__version", state: "v1.12.0" },
    {
      id: "update-firmware__update",
      state: "UPDATE AVAILABLE",
      current_version: "v1.12.0",
      latest_version: "v1.13.0",
    },
    {
      id: "select-firmware__update_frequency",
      state: "Daily",
      value: "Daily",
      option: ["Hourly", "Daily", "Weekly", "Monthly"],
    },
    {
      id: "select-screen__clock_format",
      state: "24h",
      value: "24h",
      option: ["12h", "24h"],
    },
    {
      id: "select-screen__rotation",
      state: "0",
      value: "0",
      option: ["0", "90", "180", "270"],
    },
    {
      id: "number-screensaver_timeout",
      state: "300",
      value: 300,
      min: 10,
      max: 3600,
    },
    {
      id: "text-subpage_6_config",
      state: "1,B|media_player.living:Living:Speaker:Auto:play_pause::media",
    },
  ];
  BUTTON_FIXTURES.forEach((state, index) => {
    events.push({ id: `text-button_${index + 1}_config`, state });
  });
  return events;
}

function nativeDocumentEvents(document) {
  const events = seededEvents().filter((event) =>
    event.id !== "text-button_order" &&
    !/^text-(?:button|subpage)_\d+_config$/.test(event.id),
  );
  events.push({
    id: "text-button_order",
    state: document.settings.button_order || "",
  });
  Object.entries(document.buttons).forEach(([slot, state]) => {
    events.push({ id: `text-button_${slot}_config`, state });
  });
  Object.entries(document.subpages).forEach(([slot, state]) => {
    events.push({ id: `text-subpage_${slot}_config`, state });
  });
  return events;
}

function rotationStartupBaseEvents(includeRotation = true, fixtureCount = BUTTON_FIXTURES.length) {
  const events = [
    { id: "text-button_on_color", state: "0073FF" },
    { id: "text-button_off_color", state: "CECECE" },
    { id: "text-sensor_card_color", state: "DEDEDE" },
  ];
  if (includeRotation) {
    events.push({
      id: "select-screen__rotation",
      state: "90",
      value: "90",
      option: ["0", "90", "180", "270"],
    });
  }
  BUTTON_FIXTURES.slice(0, fixtureCount).forEach((state, index) => {
    events.push({ id: `text-button_${index + 1}_config`, state });
  });
  return events;
}

function assertNoLayoutBreaks(result, label, options = {}) {
  const minVisibleCards = options.minVisibleCards || BUTTON_FIXTURES.length;
  assert(result.appVisible, `${label}: #sp-app should be visible`);
  assert(result.screenVisible, `${label}: .sp-screen should be visible`);
  assert(result.mainVisible, `${label}: .sp-main should be visible`);
  assert(result.applyVisible, `${label}: apply controls should be visible`);
  assert(result.gridChildren > 0, `${label}: grid should render cells`);
  assert(
    result.visibleGridChildren > 0,
    `${label}: grid cells should have visible size`,
  );
  assert(
    result.visibleCards >= minVisibleCards,
    `${label}: seeded cards should render`,
  );
  assert.strictEqual(
    result.outsideGrid.length,
    0,
    `${label}: grid children overflowed the preview: ${result.outsideGrid.join(", ")}`,
  );
  assert.strictEqual(
    result.overlaps.length,
    0,
    `${label}: grid children overlapped: ${result.overlaps.join(", ")}`,
  );
  assert(
    result.documentScrollWidth <= result.documentClientWidth + 1,
    `${label}: page has horizontal overflow (${result.documentScrollWidth}px > ${result.documentClientWidth}px)`,
  );
}

async function measureCoreLayout(page) {
  return page.evaluate(() => {
    function rectFor(el) {
      if (!el) return null;
      var r = el.getBoundingClientRect();
      return {
        left: r.left,
        top: r.top,
        right: r.right,
        bottom: r.bottom,
        width: r.width,
        height: r.height,
      };
    }
    function visible(rect) {
      return !!rect && rect.width > 1 && rect.height > 1;
    }
    function overlap(a, b) {
      var width = Math.min(a.right, b.right) - Math.max(a.left, b.left);
      var height = Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top);
      return width > 1 && height > 1;
    }

    var app = document.querySelector("#sp-app");
    var screen = document.querySelector(".sp-screen");
    var main = document.querySelector(".sp-main");
    var apply = document.querySelector(".sp-apply-btn");
    var mainRect = rectFor(main);
    var children = Array.from(document.querySelectorAll(".sp-main > *")).map(
      function (el, index) {
        return { index: index, className: el.className, rect: rectFor(el) };
      },
    );
    var visibleChildren = children.filter(function (child) {
      return visible(child.rect);
    });
    var outsideGrid = visibleChildren
      .filter(function (child) {
        var r = child.rect;
        return (
          r.left < mainRect.left - 1 ||
          r.top < mainRect.top - 1 ||
          r.right > mainRect.right + 1 ||
          r.bottom > mainRect.bottom + 1
        );
      })
      .map(function (child) {
        return String(child.index);
      });
    var overlaps = [];
    for (var i = 0; i < visibleChildren.length; i++) {
      for (var j = i + 1; j < visibleChildren.length; j++) {
        if (overlap(visibleChildren[i].rect, visibleChildren[j].rect)) {
          overlaps.push(
            visibleChildren[i].index + "/" + visibleChildren[j].index,
          );
        }
      }
    }

    return {
      appVisible: visible(rectFor(app)),
      screenVisible: visible(rectFor(screen)),
      mainVisible: visible(mainRect),
      applyVisible: visible(rectFor(apply)),
      gridChildren: children.length,
      visibleGridChildren: visibleChildren.length,
      visibleCards: document.querySelectorAll(".sp-main > .sp-btn").length,
      outsideGrid: outsideGrid,
      overlaps: overlaps,
      documentClientWidth: document.documentElement.clientWidth,
      documentScrollWidth: document.documentElement.scrollWidth,
      windowWidth: window.innerWidth,
    };
  });
}

async function measureRotationStartupLayout(page) {
  return page.evaluate(() => {
    var screen = document.querySelector(".sp-screen");
    var main = document.querySelector(".sp-main");
    var screenRect = screen ? screen.getBoundingClientRect() : null;
    var style = main ? getComputedStyle(main) : null;
    return {
      loading: !!main && main.classList.contains("sp-grid-loading"),
      busy: main ? main.getAttribute("aria-busy") : null,
      gridHidden: !!style && style.visibility === "hidden",
      visibleCards: document.querySelectorAll(".sp-main > .sp-btn").length,
      screenWidth: screenRect ? screenRect.width : 0,
      screenHeight: screenRect ? screenRect.height : 0,
      gridTemplateColumns: style ? style.gridTemplateColumns : "",
      gridTemplateRows: style ? style.gridTemplateRows : "",
    };
  });
}

function gridTrackCount(value) {
  value = String(value || "").trim();
  if (!value) return 0;
  return value.split(/\s+/).length;
}

function assertPortraitGridLayout(result, label, options = {}) {
  assert(
    !result.loading,
    `${label}: grid should no longer be waiting for startup rotation`,
  );
  assert.strictEqual(
    result.busy,
    null,
    `${label}: grid should not remain aria-busy`,
  );
  assert.strictEqual(
    result.gridHidden,
    false,
    `${label}: grid should be visible after startup rotation is known`,
  );
  assert(
    result.visibleCards >= (options.minVisibleCards || BUTTON_FIXTURES.length),
    `${label}: saved cards should render`,
  );
  assert(
    result.screenHeight > result.screenWidth,
    `${label}: preview should end in portrait orientation`,
  );
  assert.strictEqual(
    gridTrackCount(result.gridTemplateColumns),
    3,
    `${label}: portrait grid should use 3 columns`,
  );
  assert.strictEqual(
    gridTrackCount(result.gridTemplateRows),
    5,
    `${label}: portrait grid should use 5 rows`,
  );
}

async function assertPageTitleEvents(browser) {
  const slug = "guition-esp32-p4-jc1060p470";
  const context = await browser.newContext({
    viewport: { width: 1100, height: 1000 },
  });
  await installRoutes(context, slug);
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );

    assert.strictEqual(
      await page.title(),
      "EspControl",
      "page should start with EspControl fallback title",
    );

    await page.evaluate(() =>
      window.__seedEspPing({ title: "EspControl 7inch P4" }),
    );
    assert.strictEqual(
      await page.title(),
      "EspControl 7inch P4",
      "ping title should set browser title",
    );

    await page.evaluate(() => window.__seedEspPing({ uptime: 12 }));
    assert.strictEqual(
      await page.title(),
      "EspControl 7inch P4",
      "keepalive ping should preserve browser title",
    );

    await page.evaluate(() => window.__seedEspPing({ title: "   " }));
    assert.strictEqual(
      await page.title(),
      "EspControl",
      "blank ping title should restore fallback title",
    );

    await page.evaluate(() =>
      window.__seedEspPing({ title: "EspControl 7inch P4" }),
    );
    await page.evaluate(() => window.__seedEspPing({}));
    assert.strictEqual(
      await page.title(),
      "EspControl 7inch P4",
      "missing ping title should preserve current title",
    );

    await page.evaluate(() => window.__seedEspPing("not-json"));
    assert.strictEqual(
      await page.title(),
      "EspControl",
      "malformed ping payload should not break title fallback",
    );
  } finally {
    await context.close();
  }

  const normalContext = await browser.newContext({
    viewport: { width: 1100, height: 1000 },
  });
  await installRoutes(normalContext, slug);
  const normalPage = await normalContext.newPage();
  await installFakeEventSource(normalPage);
  try {
    await normalPage.goto(`http://espcontrol.test/${slug}`, {
      waitUntil: "domcontentloaded",
    });
    await normalPage.waitForSelector("#sp-app");
    await normalPage.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await normalPage.evaluate(() =>
      window.__seedEspPing({ title: "EspControl 4inch S3" }),
    );
    assert.strictEqual(
      await normalPage.title(),
      "EspControl 4inch S3",
      "normal page should read title from one-shot event stream",
    );
    assert.strictEqual(
      await normalPage.evaluate(() => window.__eventSources[0].readyState),
      2,
      "normal page title probe should close event stream after title ping",
    );
  } finally {
    await normalContext.close();
  }
}

async function assertRotationStartupOrdering(browser) {
  const slug = "guition-esp32-p4-jc1060p470";
  const context = await browser.newContext({
    viewport: { width: 1100, height: 1000 },
  });
  await installRoutes(context, slug);
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );

    await page.evaluate(
      (events) => window.__seedEspState(events),
      [{ id: "text-button_order", state: "1,2,3w,4,5" }].concat(
        rotationStartupBaseEvents(false, 5),
      ),
    );
    let layout = await measureRotationStartupLayout(page);
    assert(
      layout.loading,
      "button_order before rotation: grid should stay in startup loading state",
    );
    assert.strictEqual(
      layout.busy,
      "true",
      "button_order before rotation: grid should be marked busy",
    );
    assert(
      layout.gridHidden,
      "button_order before rotation: grid should be hidden until rotation arrives",
    );
    assert.strictEqual(
      layout.visibleCards,
      0,
      "button_order before rotation: cards should not render in the default layout first",
    );

    await page.evaluate(() =>
      window.__seedEspState([
        {
          id: "select-screen__rotation",
          state: "90",
          value: "90",
          option: ["0", "90", "180", "270"],
        },
      ]),
    );
    await page.waitForSelector(".sp-main > .sp-btn");
    layout = await measureRotationStartupLayout(page);
    assertPortraitGridLayout(layout, "button_order before rotation", {
      minVisibleCards: 5,
    });
  } finally {
    await context.close();
  }

  const reverseContext = await browser.newContext({
    viewport: { width: 1100, height: 1000 },
  });
  await installRoutes(reverseContext, slug);
  const reversePage = await reverseContext.newPage();
  await installFakeEventSource(reversePage);
  try {
    await reversePage.goto(`http://espcontrol.test/${slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await reversePage.waitForSelector("#sp-app");
    await reversePage.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await reversePage.evaluate(
      (events) => window.__seedEspState(events),
      rotationStartupBaseEvents(true, 5).concat([
        { id: "text-button_order", state: "1,2,3w,4,5" },
      ]),
    );
    await reversePage.waitForSelector(".sp-main > .sp-btn");
    assertPortraitGridLayout(
      await measureRotationStartupLayout(reversePage),
      "rotation before button_order",
      { minVisibleCards: 5 },
    );
  } finally {
    await reverseContext.close();
  }

  const fallbackContext = await browser.newContext({
    viewport: { width: 1100, height: 1000 },
  });
  await installRoutes(fallbackContext, slug);
  const fallbackPage = await fallbackContext.newPage();
  const fallbackPosts = [];
  fallbackPage.on("request", (request) => {
    if (request.method() === "POST") fallbackPosts.push(request.url());
  });
  await installFakeEventSource(fallbackPage);
  try {
    const clockStart = new Date("2026-01-01T00:00:00Z");
    await fallbackPage.clock.install({ time: clockStart });
    await fallbackPage.clock.pauseAt(new Date(clockStart.getTime() + 10000));
    await fallbackPage.goto(`http://espcontrol.test/${slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await fallbackPage.waitForSelector("#sp-app");
    await fallbackPage.clock.runFor(1);
    await fallbackPage.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await fallbackPage.evaluate(
      (events) => window.__seedEspState(events),
      [{ id: "text-button_order", state: "1p,,,,,,,,,,,,2,3,4" }].concat(
        rotationStartupBaseEvents(false, 4),
      ),
    );
    let layout = await measureRotationStartupLayout(fallbackPage);
    assert(
      layout.loading,
      "rotation fallback: grid should wait briefly when rotation support exists but no value has arrived",
    );
    await fallbackPage.clock.runFor(1200);
    await fallbackPage.clock.resume();
    await fallbackPage.waitForFunction(
      () => {
        var main = document.querySelector(".sp-main");
        return (
          main &&
          !main.classList.contains("sp-grid-loading") &&
          document.querySelectorAll(".sp-main > .sp-btn").length >= 4
        );
      },
      null,
      { timeout: 3000 },
    );
    layout = await measureRotationStartupLayout(fallbackPage);
    assert(
      !layout.loading,
      "rotation fallback: grid should appear after fallback timeout",
    );
    assert.strictEqual(
      layout.gridHidden,
      false,
      "rotation fallback: grid should be visible after fallback timeout",
    );
    assert(
      layout.visibleCards >= 4,
      "rotation fallback: saved cards should render after fallback timeout",
    );

    await fallbackPage.evaluate(() =>
      window.__seedEspState([
        {
          id: "select-screen__rotation",
          state: "90",
          value: "90",
          option: ["0", "90", "180", "270"],
        },
      ]),
    );
    await fallbackPage.waitForFunction(() => {
      var main = document.querySelector(".sp-main");
      return main && getComputedStyle(main).gridTemplateColumns.split(" ").length === 3;
    });
    assertPortraitGridLayout(
      await measureRotationStartupLayout(fallbackPage),
      "rotation after fallback",
      { minVisibleCards: 4 },
    );
    assert.deepStrictEqual(
      fallbackPosts.filter((url) => /\/text\/button_order\//.test(url)),
      [],
      "rotation fallback: an unconfirmed startup orientation must not overwrite the saved layout",
    );
  } finally {
    await fallbackContext.close();
  }
}

async function assertConfiguratorEfficiency(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  try {
    await installRoutes(context, testCase.slug);
    const searches = [];
    const browseCursors = [];
    let finishBrowse;
    const browseAfterFirstPage = new Promise(resolve => { finishBrowse = resolve; });
    const lights = Array.from({ length: 91 }, (_, index) => ({
      entity_id: "light.fixture_" + index,
      name: "Fixture " + String(index).padStart(2, "0"),
      area_name: index === 90 ? null : index < 42 ? "Hall" : "Office",
      device_name: index === 89 ? "Reading corner" : null,
    }));
    let finishOldSearch;
    const oldSearch = new Promise(resolve => { finishOldSearch = resolve; });
    await context.route("**/api/v1/ha/entities/search?*", async route => {
      const params = new URL(route.request().url()).searchParams;
      if (params.get("field") === "panel_room") {
        return route.fulfill({ json: {
          protocol_version: 1, entities: [], next_cursor: null, panel_area: "Office",
        } });
      }
      const query = params.get("query");
      if (query === "") {
        const cursor = Number(params.get("cursor"));
        browseCursors.push(cursor);
        if (browseCursors.length === 1) return route.fulfill({ status: 503, json: { error: "Offline" } });
        return route.fulfill({ json: { status: "pending", request_id: 100 + cursor } });
      }
      if (Number(params.get("request_id")) >= 100) {
        const cursor = Number(params.get("request_id")) - 100;
        if (cursor === 25) await browseAfterFirstPage;
        const entities = lights.slice(cursor, cursor + 25);
        if (cursor === 75) entities.push(
          { entity_id: "light.hidden", name: "Hidden", hidden: true },
          { entity_id: "light.disabled", name: "Disabled", disabled: true },
          { entity_id: "sensor.other", name: "Wrong type" },
          lights[0],
        );
        return route.fulfill({ json: { protocol_version: 1, entities,
          next_cursor: cursor + 25 < lights.length ? cursor + 25 : null } });
      }
      if (query) {
        searches.push(query);
        if (query === "old") {
          await oldSearch;
          return route.fulfill({ status: 503, json: { error: "Unavailable" } });
        }
        const firstRequestId = { desk: 1, office: 2, "reading corner": 3 }[query];
        const requestId = firstRequestId + Number(params.get("cursor"));
        return route.fulfill({ status: 202, json: { status: "pending", request_id: requestId } });
      }
      const requestId = Number(params.get("request_id"));
      if (requestId === 2 || requestId === 27) {
        const cursor = requestId - 2;
        const matches = lights.filter(light => light.area_name === "Office");
        return route.fulfill({ json: { protocol_version: 1, entities: matches.slice(cursor, cursor + 25),
          next_cursor: cursor + 25 < matches.length ? cursor + 25 : null } });
      }
      if (requestId === 3) {
        const entities = lights.filter(light => light.device_name === "Reading corner");
        return route.fulfill({ json: { protocol_version: 1, entities, next_cursor: null } });
      }
      return route.fulfill({ json: {
        protocol_version: 1, next_cursor: null,
        entities: [
          { entity_id: "light.desk", name: "Desk", device_name: "Task Lamp", area_name: "Office" },
          { entity_id: "light.other", name: "Desk", device_name: "Monitor Light", area_name: "Office" },
          { entity_id: "light.hidden", name: "Desk", hidden: true },
          { entity_id: "sensor.desk", name: "Desk" },
        ],
      } });
    });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.waitForSelector('.sp-main [data-slot="1"]');
    const tab = name => page.getByRole("tab", { name, exact: true });
    await tab("Layout").press("ArrowRight");
    assert.equal(await tab("Screen").getAttribute("aria-selected"), "true");
    await page.keyboard.press("End");
    assert.equal(await tab("System").getAttribute("aria-selected"), "true");
    const time = page.getByRole("button", { name: "Time", exact: true });
    const zones = page.locator("#sp-set-timezone");
    assert.equal(await zones.locator("option").count(), 0, "Closed Time settings defer the zone list");
    await time.press("Enter");
    assert.equal(await time.getAttribute("aria-expanded"), "true");
    assert.equal(await zones.inputValue(), "Europe/London (GMT+0)");
    await time.press("Space");
    assert.equal(await time.getAttribute("aria-expanded"), "false");
    assert(await page.evaluate(() => {
      const card = document.querySelector('.sp-main [data-slot="1"]');
      window.__seedEspState([
        { id: "select-screen__timezone", state: "UTC (GMT+0)", option: ["UTC (GMT+0)"] },
        { id: "select-screen__language", state: "fr" },
        { id: "text-button_on_color", state: "112233" },
      ]);
      return card.isConnected;
    }), "Device events leave the hidden layout alone");
    await time.click();
    assert.equal(await zones.inputValue(), "UTC (GMT+0)", "Reopening uses the latest device options");
    await tab("System").press("Home");
    const first = page.locator('.sp-main [data-slot="1"]');
    assert.equal(await first.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#112233");
    await first.locator(".sp-btn-icon").click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.getByRole("button", { name: "Card Settings", exact: true }).click();
    assert(await page.locator("#sp-inp-label").evaluate(input => {
      const neighbour = document.querySelector('.sp-main [data-slot="2"]');
      const clock = document.querySelector(".sp-topbar").firstElementChild.firstElementChild;
      for (const value of ["A", "AB", "ABC"]) {
        input.value = value;
        input.dispatchEvent(new Event("input", { bubbles: true }));
      }
      return neighbour.isConnected && clock.isConnected &&
        document.querySelector('.sp-main [data-slot="1"] .sp-btn-label').textContent === "ABC";
    }), "Typing changes just the edited card");
    const entity = page.locator("#sp-inp-entity");
    const started = page.waitForRequest(request => new URL(request.url()).searchParams.get("query") === "old");
    await entity.fill("old");
    await started;
    await entity.evaluate(input => {
      for (const value of ["d", "de", "des", "desk"]) {
        input.value = value;
        input.dispatchEvent(new Event("input", { bubbles: true }));
      }
    });
    await entity.click();
    finishOldSearch();
    const options = page.locator(".sp-entity-dropdown.sp-open .sp-entity-option");
    await options.first().waitFor();
    assert.deepStrictEqual(searches, ["old", "desk"], "The latest typed search survives a superseded failure and a caret click");
    assert.deepStrictEqual(await options.locator(".sp-entity-option-name").allTextContents(), ["Desk", "Desk"]);
    assert.deepStrictEqual(await options.locator(".sp-entity-option-device").allTextContents(),
      ["Task Lamp", "Monitor Light"], "Duplicate names show their parent devices");
    assert.deepStrictEqual(await options.allTextContents(), ["DeskTask Lamp", "DeskMonitor Light"],
      "Rows display only the entity and device names");
    assert.deepStrictEqual(await page.locator(".sp-entity-dropdown.sp-open .sp-entity-area").allTextContents(), ["Office"]);
    assert.equal(await options.first().getAttribute("title"), null);
    await entity.press("Escape");
    assert.equal(await options.count(), 0);
    assert(await entity.isVisible(), "Dismissing suggestions keeps the draft open");
    await entity.fill("dismiss");
    await entity.press("Escape");
    assert(await entity.isVisible(), "Escape during a pending search keeps the editor open");
    await page.waitForTimeout(250);
    assert.deepStrictEqual(searches, ["old", "desk"], "Escape cancels a pending lookup");
    await entity.fill("pending");
    await entity.blur();
    await page.waitForTimeout(250);
    assert.deepStrictEqual(searches, ["old", "desk"], "Blur cancels a pending lookup");

    const list = page.locator(".sp-entity-dropdown.sp-open");
    const offline = page.waitForResponse(response => response.status() === 503 &&
      new URL(response.url()).searchParams.get("query") === "");
    await entity.focus();
    assert.equal(await list.count(), 0, "No remembered list while checking availability");
    await offline;
    await list.getByText(
      "EspControl Companion suggests related entities.",
      { exact: true },
    ).waitFor();
    const setup = list.getByRole("button", { name: "Install", exact: true });
    assert.equal(await entity.inputValue(), "pending", "Browsing preserves the field value");
    assert.equal(await options.count(), 0, "Offline entry has no remembered suggestions");
    assert.equal(await list.getByRole("button").count(), 1);
    assert.equal(await entity.getAttribute("aria-expanded"), "false");
    await setup.evaluate(button => {
      const open = window.open;
      window.open = (...args) => {
        window.open = open;
        button.dataset.destination = JSON.stringify(args);
        return null;
      };
    });
    await setup.click();
    assert.deepStrictEqual(JSON.parse(await setup.getAttribute("data-destination")),
      ["https://github.com/jtenniswood/espcontrol-assistant", "_blank", "noopener,noreferrer"]);
    await entity.press("Tab");
    assert(await setup.evaluate(button => document.activeElement === button), "Setup is keyboard accessible");
    await setup.press("Shift+Tab");
    await entity.fill("light.manual");
    await entity.blur();
    assert.equal(await entity.inputValue(), "light.manual");
    await entity.focus();
    await options.nth(24).waitFor();
    assert.equal(await list.locator("select").count(), 0, "The picker has no room filter");
    assert.equal(await list.getByRole("button", { name: "More results", exact: true }).count(), 0);
    assert.equal(await options.count(), 25, "The first page is usable while more results load");
    for (const viewport of [{ width: 360, height: 740 }, testCase.viewport]) {
      await page.setViewportSize(viewport);
      const fullyVisible = await list.evaluate(el => {
        el.scrollTop = 0;
        const heading = el.querySelector(".sp-entity-area").getBoundingClientRect();
        const bounds = el.getBoundingClientRect();
        const footer = el.closest(".sp-settings-modal").querySelector(".sp-btn-row--save").getBoundingClientRect();
        return [...el.querySelectorAll(".sp-entity-option")].filter(row => {
          const rect = row.getBoundingClientRect();
          return rect.top >= Math.max(heading.bottom, 0) && rect.bottom <= Math.min(bounds.bottom, footer.top, innerHeight);
        }).length;
      });
      assert(fullyVisible >= 5, "The open picker shows at least five complete single-line choices");
    }
    await entity.press("ArrowDown");
    finishBrowse();
    await list.locator(".sp-entity-catalog-status").waitFor({ state: "hidden" });
    assert.equal(await list.locator('[aria-selected="true"]').textContent(), "Fixture 00",
      "Loading more pages preserves the keyboard selection");
    assert.deepStrictEqual(browseCursors, [0, 0, 25, 50, 75]);
    await list.evaluate(el => { el.scrollTop = el.scrollHeight; });
    await options.nth(90).waitFor({ state: "attached" });
    assert.equal(await options.count(), 91, "Scrolling reaches every compatible, visible entity once");
    assert.deepStrictEqual(await list.locator(".sp-entity-area").allTextContents(), ["Hall", "Office", "No area"]);
    assert.equal(await options.last().textContent(), "Fixture 90");
    await entity.fill("office");
    await list.waitFor();
    await list.locator(".sp-entity-catalog-status").waitFor({ state: "hidden" });
    assert.equal(await list.evaluate(el => el.scrollTop), 0);
    assert.equal(await options.count(), 48, "Search pagination keeps all results for the area");
    await entity.fill("reading corner");
    await list.waitFor();
    await list.locator(".sp-entity-catalog-status").waitFor({ state: "hidden" });
    assert.equal(await options.count(), 1, "Search matches the Home Assistant device name");
    assert.deepStrictEqual(searches, ["old", "desk", "office", "office", "reading corner"]);
    await entity.press("ArrowDown");
    await entity.press("Enter");
    assert.equal(await entity.inputValue(), "Fixture 89", "The picker displays the selected entity name");
    assert.equal(await entity.getAttribute("aria-expanded"), "false");
    const restarted = page.waitForRequest(request => {
      const params = new URL(request.url()).searchParams;
      return params.get("query") === "" && params.get("cursor") === "0";
    });
    await entity.click();
    assert.equal(await entity.inputValue(), "light.fixture_89", "Reopening restores the selected entity ID");
    await restarted;
    await options.getByText("Fixture 18", { exact: true }).click();
    assert.equal(await entity.inputValue(), "Fixture 18", "Reopening allows another entity to be selected");
    await entity.click();
    await page.getByRole("button", { name: "Close settings" }).click();
    assert(!await entity.isVisible(), "Close receives the first click while the list is expanded");
  } finally {
    await context.close();
  }
}

async function assertEntityPickerSavesIds(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  try {
    await installRoutes(context, testCase.slug);
    const image = { entity_id: "image.rain_incoming_home_radar_128km", name: "128 km Rain Radar" };
    const light = { entity_id: "light.test_desk_lamp", name: "Reading Lamp" };
    await context.route("**/api/v1/ha/entities/search?*", route => {
      const params = new URL(route.request().url()).searchParams;
      return route.fulfill({ json: params.has("request_id")
        ? { protocol_version: 1, entities: [image, light], next_cursor: null }
        : { status: "pending", request_id: 1 } });
    });
    const posts = [];
    const page = await context.newPage();
    page.on("request", request => {
      if (request.method() === "POST") posts.push(postRecord(request.url()));
    });
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents().concat(
      { id: "text-screen_saver__camera_entity", state: "" },
    ));

    const entity = page.locator("#sp-inp-entity");
    const options = page.locator(".sp-entity-dropdown.sp-open").getByRole("option");
    const save = page.getByRole("button", { name: "Save", exact: true });
    async function saveCardEntity(record) {
      const start = posts.length;
      await save.click();
      await page.locator(".sp-settings-overlay").waitFor({ state: "hidden" });
      const post = posts.slice(start).find(entry => /^button[ _]\d+[ _]config$/i.test(entry.name));
      assert.equal(post?.value?.split(";")[0], record.entity_id, `Card save must send the selected entity ID. Writes: ${JSON.stringify(posts.slice(start))}`);
    }

    await page.locator(".sp-main [data-slot='1'] .sp-btn-icon").click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.getByRole("button", { name: "Card Settings", exact: true }).click();
    await entity.fill(light.entity_id);
    await options.getByText(light.name, { exact: true }).waitFor();
    await entity.press("ArrowDown");
    await entity.press("Enter");
    assert.equal(await entity.inputValue(), light.name);
    await saveCardEntity(light);

    await page.locator(".sp-empty-cell:not(.sp-info-only-hidden)").first().click();
    await page.getByRole("button", { name: "Camera Card card type", exact: true }).click();
    await entity.click();
    await options.getByText(image.name, { exact: true }).click();
    assert.equal(await entity.inputValue(), image.name);
    await saveCardEntity(image);

    await page.getByRole("tab", { name: "Screen" }).click();
    const screensaver = page.locator("#sp-settings .card").filter({
      has: page.getByRole("heading", { name: "Screensaver", exact: true }),
    });
    await screensaver.getByRole("button", { name: "Screensaver", exact: true }).click();
    await screensaver.getByRole("button", { name: "Timer", exact: true }).click();
    await page.locator("#sp-set-clock-mode").selectOption("camera");
    const start = posts.length;
    await page.locator("#sp-set-screensaver-camera").click();
    await options.getByText(image.name, { exact: true }).click();
    await waitForPost(posts, { name: "screen_saver__camera_entity", action: "set", value: image.entity_id },
      "Screensaver save must send the selected entity ID", start);
  } finally {
    await context.close();
  }
}

async function assertSettingsPage(page, label, options = {}, posts = []) {
  await page.getByRole("tab", { name: "Screen" }).click();
  await page.waitForSelector("#sp-settings.sp-page.active");
  const settingsVisible = await page.locator("#sp-settings").isVisible();
  const appearanceVisible = await page
    .locator("text=Appearance")
    .first()
    .isVisible();
  if (!(await page.locator("#sp-set-on-color").isVisible())) {
    await page.getByRole("heading", { name: "Active Colour", exact: true }).click();
  }
  const onColorVisible = await page.locator("#sp-set-on-color").isVisible();
  assert(settingsVisible, `${label}: settings page should be visible`);
  assert(appearanceVisible, `${label}: settings content should render`);
  assert.strictEqual(
    onColorVisible,
    true,
    `${label}: color controls should be visible`,
  );
  if (options.exerciseInteractions) {
    const picker = page.locator('#sp-set-on-color input[type="color"]');
    const originalColour = await picker.inputValue();
    const colourPosts = () => posts.filter(post => post.domain === "text" && post.name === "button_on_color");
    const savesBefore = colourPosts().length;
    await picker.evaluate(input => {
      for (const hex of ["#112233", "#223344", "#123abc"]) {
        input.value = hex;
        input.dispatchEvent(new Event("input", { bubbles: true }));
      }
    });
    await page.waitForTimeout(100);
    assert.strictEqual(colourPosts().length, savesBefore,
      `${label}: dragging the native picker must not save intermediate colours`);
    const committed = page.waitForRequest(request => request.method() === "POST" &&
      postRecord(request.url()).name === "button_on_color");
    await picker.dispatchEvent("change");
    await committed;
    assert.strictEqual(colourPosts().length, savesBefore + 1,
      `${label}: confirming the native picker saves exactly once`);
    assert.strictEqual(colourPosts().at(-1).value, "123ABC",
      `${label}: the committed colour is saved as uppercase hex`);
    await picker.dispatchEvent("change");
    await page.waitForTimeout(100);
    assert.strictEqual(colourPosts().length, savesBefore + 1,
      `${label}: repeated confirmation of the same colour does not save again`);
    const customSwatch = page.locator("#sp-set-on-color .sp-card-color-custom");
    assert.strictEqual(await customSwatch.evaluate(el => getComputedStyle(el).borderTopStyle), "solid",
      `${label}: choosing a custom colour fills its swatch with a solid border`);
    const presetSaved = page.waitForRequest(request => request.method() === "POST" &&
      postRecord(request.url()).name === "button_on_color");
    await page.locator('#sp-set-on-color [data-color="FF8C00"]').click();
    await presetSaved;
    assert.strictEqual(colourPosts().at(-1).value, "FF8C00", `${label}: preset selection still saves its colour`);
    assert.strictEqual(await customSwatch.getAttribute("data-selected"), "false");
    assert.strictEqual(await customSwatch.evaluate(el => getComputedStyle(el).backgroundColor), "rgb(18, 58, 188)",
      `${label}: selecting a preset retains the custom swatch colour`);
    assert.strictEqual(await customSwatch.evaluate(el => getComputedStyle(el).borderTopStyle), "solid");
    assert.strictEqual(await picker.inputValue(), "#123abc");
    const customSaved = page.waitForRequest(request => request.method() === "POST" &&
      postRecord(request.url()).name === "button_on_color");
    await picker.dispatchEvent("click");
    await customSaved;
    assert.strictEqual(colourPosts().at(-1).value, "123ABC", `${label}: clicking the custom swatch restores its retained colour`);
    assert.strictEqual(await customSwatch.getAttribute("data-selected"), "true");
    await picker.fill(originalColour);
  }
  const themeModes = page.locator("#sp-set-theme-mode");
  if (!(await themeModes.isVisible())) await page.getByRole("heading", { name: "Theme", exact: true }).click();
  assert.deepStrictEqual(await themeModes.locator("button").allTextContents(),
    ["Dark", "Light", "Automatic"], `${label}: theme modes render`);
  await themeModes.getByRole("button", { name: "Automatic" }).click();
  assert(await page.locator("#sp-set-theme-auto-method").isVisible(),
    `${label}: Auto exposes its method`);
  assert(await page.locator("#sp-set-theme-light-start").isVisible(),
    `${label}: Time exposes Light start`);
  assert(await page.locator("#sp-set-theme-dark-start").isVisible(),
    `${label}: Time exposes Dark start`);
  await page.locator("#sp-set-theme-auto-method").getByRole("button", { name: "Sunrise & Sunset", exact: true }).click();
  assert.strictEqual(await page.locator("#sp-set-theme-sunrise-offset").count(), 0,
    `${label}: solar method does not expose sunrise offset control`);
  assert.strictEqual(await page.locator("#sp-set-theme-sunset-offset").count(), 0,
    `${label}: solar method does not expose sunset offset control`);
  assert(!(await page.locator("#sp-set-theme-light-start").isVisible()),
    `${label}: solar method hides time inputs`);
  await themeModes.getByRole("button", { name: "Light" }).click();
  const lightPreview = await page.locator(".sp-screen").evaluate((screen) => {
    // Some layouts occupy every slot, so exercise the preview-only empty slot
    // style with a temporary element under the same themed screen.
    const placeholder = document.createElement("div");
    placeholder.className = "sp-empty-cell";
    placeholder.innerHTML = '<span class="sp-add-icon"></span>';
    screen.appendChild(placeholder);
    const result = {
      background: getComputedStyle(screen).backgroundColor,
      outline: getComputedStyle(placeholder).borderTopColor,
      foreground: getComputedStyle(placeholder.querySelector(".sp-add-icon")).color,
      card: getComputedStyle(screen).getPropertyValue("--preview-surface-card").trim(),
      sensor: getComputedStyle(screen).getPropertyValue("--preview-surface-sensor").trim(),
    };
    placeholder.remove();
    return result;
  });
  assert.strictEqual(lightPreview.background, "rgb(227, 227, 227)", `${label}: preview uses Light background`);
  assert.strictEqual(lightPreview.card, "#FFFFFF", `${label}: Light cards retain their separate white fill`);
  assert.strictEqual(lightPreview.sensor, "#F5F5F5", `${label}: Light sensors retain their separate grey fill`);
  assert.notStrictEqual(lightPreview.outline, lightPreview.background,
    `${label}: Light placeholder dashed outline separates from its background`);
  assert.strictEqual(lightPreview.foreground, "rgb(51, 51, 51)",
    `${label}: Light placeholder icon uses semantic foreground`);
  await page.evaluate(() => window.__seedEspState([{
    id: "text_sensor-screen__active_theme", state: "Light", value: "Light",
  }]));
  await themeModes.getByRole("button", { name: "Automatic" }).click();
  assert(await page.locator(".sp-screen").evaluate((screen) => screen.classList.contains("sp-theme-light")),
    `${label}: Auto preview follows Active Theme`);
  await themeModes.getByRole("button", { name: "Dark" }).click();
  const darkPreview = await page.locator(".sp-screen").evaluate((screen) => ({
    background: getComputedStyle(screen).backgroundColor,
    card: getComputedStyle(screen).getPropertyValue("--preview-surface-card").trim(),
    sensor: getComputedStyle(screen).getPropertyValue("--preview-surface-sensor").trim(),
  }));
  assert.strictEqual(darkPreview.background, "rgb(0, 0, 0)", `${label}: Dark restores the main background`);
  assert.strictEqual(darkPreview.card, "#313131", `${label}: Dark restores the main card fill`);
  assert.strictEqual(darkPreview.sensor, "#212121", `${label}: Dark restores the main sensor fill`);
  assert(!(await page.locator("#sp-set-theme-light-start").isVisible()),
    `${label}: manual theme hides Auto inputs`);
  assert.deepStrictEqual(
    await page
      .locator("#sp-settings .sp-settings-status-title")
      .evaluateAll((nodes) => nodes.map((node) => node.textContent)),
    ["Appearance", "Display", "Sleep & Schedule"],
    `${label}: settings groups should be ordered by purpose`,
  );
  const settingsPlacement = await page.locator("#sp-settings .sp-config").evaluate((config) => {
    let section = "";
    const placement = {};
    Array.from(config.children).forEach((child, index) => {
      if (child.classList.contains("sp-settings-status-header")) {
        section = child.querySelector(".sp-settings-status-title")?.textContent || "";
        return;
      }
      const title = child.querySelector(":scope > .card-header h3")?.textContent || "";
      if (title) placement[title] = { section, index };
    });
    return placement;
  });
  assert.strictEqual(
    settingsPlacement["Cover Art Screen Saver"]?.section,
    "Sleep & Schedule",
    `${label}: cover art settings should be grouped with sleep and schedule controls`,
  );
  assert.strictEqual(
    settingsPlacement.Idle?.section,
    "Display",
    `${label}: Idle should be grouped under Display`,
  );
  assert.strictEqual(
    settingsPlacement.Subpages?.index,
    settingsPlacement.Theme?.index + 1,
    `${label}: Subpages settings should appear immediately below Theme`,
  );
  assert.strictEqual(settingsPlacement["Clock Bar"]?.section, "Display",
    `${label}: Clock Bar should be grouped under Display`);
  assert.strictEqual(
    settingsPlacement["Clock Bar"]?.index,
    settingsPlacement.Idle?.index + 1,
    `${label}: Clock Bar should appear immediately below Idle`,
  );
  assert.strictEqual(settingsPlacement["Image Library"]?.section, "Appearance");
  assert.strictEqual(settingsPlacement["Image Library"]?.index, settingsPlacement.Subpages?.index + 1);
  assert.deepStrictEqual(await page.locator(".sp-nav [role='tab']").allTextContents(),
    ["Layout", "Screen", "System"], `${label}: System follows Screen in primary navigation`);
  await page.getByRole("tab", { name: "System", exact: true }).click();
  await page.waitForSelector("#sp-device.sp-page.active");
  assert(!(await page.locator("#sp-settings").isVisible()), `${label}: System hides Screen`);
  assert.strictEqual(await page.getByRole("tab", { name: "System", exact: true }).getAttribute("aria-selected"), "true");
  const deviceSections = await page.locator("#sp-device .sp-config").evaluate(config => {
    const sections = [];
    for (const child of config.children) {
      if (child.classList.contains("sp-settings-status-header")) {
        sections.push({ title: child.querySelector(".sp-settings-status-title").textContent, cards: [] });
      } else {
        const title = child.querySelector(":scope > .card-header h3")?.textContent;
        if (title) sections.at(-1).cards.push(title);
      }
    }
    return sections;
  });
  assert.strictEqual(settingsPlacement.Backlight?.section, "Display", `${label}: Backlight is under Screen > Display`);
  if (settingsPlacement.Rotation) {
    assert.strictEqual(settingsPlacement.Rotation.section, "Display", `${label}: Rotation is under Screen > Display`);
  }
  const batteryCards = await page.locator("#sp-set-battery-status").count() ? ["Battery"] : [];
  assert.deepStrictEqual(deviceSections, [
    { title: "General", cards: ["Device Name", "Language", "Time", "Temperature", "Media"] },
    { title: "Services", cards: ["Home Assistant", "MCP Server"] },
    { title: "Device", cards: ["Firmware", "Backup", ...batteryCards, "Diagnostics", "Wi-Fi", "Factory Reset"] },
  ], `${label}: the System tab should group controls in display order`);
  assert(await page.locator("#sp-device .sp-apply-btn").isVisible(), `${label}: System has Apply Configuration`);
  if (options.slug === "guition-esp32-p4-jc8012p4a1") {
    assert.strictEqual(
      await page.locator("label[for='sp-set-battery-status']").textContent(),
      "Enable battery support",
      `${label}: battery support should use its stable settings label`,
    );
  }
  const firmwareCard = page
    .locator("#sp-device .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Firmware$/ }),
    })
    .first();
  assert(
    await firmwareCard.isVisible(),
    `${label}: firmware settings card should render`,
  );
  if (options.exerciseInteractions) {
    await firmwareCard.locator(":scope > .card-header").click();
    await page.waitForSelector("#sp-fw-updates-panel", { state: "visible" });
    assert.deepStrictEqual(
      await firmwareCard
        .locator(".sp-fw-subpanels > .sp-disclosure")
        .evaluateAll((nodes) => nodes.map((node) => node.id)),
      ["sp-fw-updates-panel", "sp-fw-auto-panel", "sp-fw-channel-panel", "sp-fw-wifi-panel", "sp-fw-previous-panel"],
      `${label}: firmware sub-panels should use the requested order`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-updates-panel .sp-disclosure-button > span").first().innerText(),
      "Firmware updates",
      `${label}: firmware update details should have a clear panel title`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-updates-panel .sp-disclosure-button").getAttribute("aria-expanded"),
      "false",
      `${label}: firmware updates should start closed`,
    );
    assert(
      await page.locator("#sp-fw-updates-panel .sp-disclosure-badge").isVisible(),
      `${label}: available firmware should show an update badge while closed`,
    );
    await page.locator("#sp-fw-updates-panel .sp-disclosure-button").click();
    assert(
      await page.locator("#sp-fw-updates-panel .sp-fw-overview").isVisible(),
      `${label}: firmware update details should render inside the panel`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-updates-panel .sp-disclosure-badge").isVisible(),
      false,
      `${label}: firmware update badge should hide while open`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-auto-panel").getAttribute("class"),
      "sp-disclosure",
      `${label}: auto updates should start closed`,
    );
    assert(
      await page.locator("#sp-fw-auto-panel .sp-disclosure-badge").isVisible(),
      `${label}: enabled auto updates should show an On badge while closed`,
    );
    await page.locator("#sp-fw-auto-panel .sp-disclosure-button").click();
    assert.strictEqual(
      await page.locator("#sp-fw-auto-panel .sp-disclosure-button").getAttribute("aria-expanded"),
      "true",
      `${label}: auto updates should expose its expanded state`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-auto-panel .sp-disclosure-badge").isVisible(),
      false,
      `${label}: auto-update badge should hide while open`,
    );
    assert(
      await page.locator("#sp-set-update-freq").isVisible(),
      `${label}: enabled auto updates should show frequency inside the panel`,
    );
    assert.deepStrictEqual(
      await firmwareCard
        .locator(
          ".sp-fw-label, .sp-fw-version, .sp-disclosure-button, .sp-toggle-label, .sp-select, .sp-fw-btn",
        )
        .evaluateAll((nodes) => [
          ...new Set(nodes.map((node) => getComputedStyle(node).fontSize)),
        ]),
      ["14px"],
      `${label}: firmware labels, values, headings, fields, and actions should use one primary font size`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-previous-panel .sp-disclosure-button").getAttribute("aria-expanded"),
      "false",
      `${label}: previous firmware should start closed`,
    );
    await page.locator("#sp-fw-previous-panel .sp-disclosure-button").click();
    assert.deepStrictEqual(
      await page.locator("#sp-set-firmware-version option").evaluateAll(
        (options) => options.map((option) => option.value),
      ),
      ["v1.11.0"],
      `${label}: previous firmware should exclude latest and installed versions`,
    );
    assert.strictEqual(
      await page.locator("#sp-fw-previous-panel .sp-fw-btn").isEnabled(),
      true,
      `${label}: a previous firmware selection should enable Install`,
    );
    const confirmPromise = page.waitForEvent("dialog");
    const installClick = page.locator("#sp-fw-previous-panel .sp-fw-btn").click();
    const confirmDialog = await confirmPromise;
    assert.strictEqual(
      confirmDialog.message(),
      "Install older firmware v1.11.0? The display will restart during installation.",
      `${label}: previous firmware installation should require confirmation`,
    );
    await confirmDialog.dismiss();
    await installClick;
    assert.strictEqual(
      await page
        .locator("#sp-device .card-header h3")
        .filter({ hasText: /^WiFi$/ })
        .count(),
      0,
      `${label}: WiFi firmware should not remain a standalone settings card`,
    );
    await page.evaluate(() => window.__seedEspState([
      { id: "text_sensor-esp32_c6__current_firmware", state: "2.12.8" },
      { id: "text_sensor-esp32_c6__latest_firmware", state: "2.12.9" },
      { id: "switch-wifi_firmware__auto_update", state: "ON", value: true },
      { id: "button-firmware_esp32_c6__install_update", state: "" },
    ]));
    const wifiPanel = page.locator("#sp-fw-wifi-panel");
    assert(await wifiPanel.isVisible(), `${label}: supported WiFi firmware panel should render`);
    assert(
      await wifiPanel.locator(".sp-disclosure-badge").isVisible(),
      `${label}: WiFi update badge should show while the closed panel has an update`,
    );
    await wifiPanel.locator(".sp-disclosure-button").click();
    assert.strictEqual(
      await wifiPanel.locator(".sp-disclosure-badge").isVisible(),
      false,
      `${label}: WiFi update badge should hide while open`,
    );
    assert.deepStrictEqual(
      await wifiPanel.locator(".sp-fw-version").evaluateAll(
        (nodes) => nodes.map((node) => node.textContent),
      ),
      ["2.12.8", "2.12.9"],
      `${label}: WiFi panel should show current and available versions`,
    );
    assert.strictEqual(
      await wifiPanel.locator("#sp-set-c6-auto-update").isChecked(),
      true,
      `${label}: WiFi automatic updates should be enabled by default`,
    );
    assert(
      await firmwareCard.locator(".sp-fw-overview").evaluate((overview) => {
        const actionRight = overview.querySelector(".sp-fw-btn").getBoundingClientRect().right;
        return Array.from(overview.querySelectorAll(".sp-fw-version")).every(
          (version) => Math.abs(version.getBoundingClientRect().right - actionRight) < 1,
        );
      }),
      `${label}: firmware actions should align with the version values`,
    );
    await page.evaluate(() => window.__seedEspState([{
      id: "update-firmware__update",
      state: "INSTALLING",
      current_version: "v1.12.0",
      latest_version: "v1.13.0",
    }]));
    assert.strictEqual(
      await firmwareCard.locator(".sp-fw-overview .sp-fw-btn").innerText(),
      "Installing…",
      `${label}: install progress should stay in the action button`,
    );
    assert.strictEqual(
      await firmwareCard.locator(".sp-fw-overview .sp-fw-status").innerText(),
      "",
      `${label}: install progress should not be duplicated below the action`,
    );
  }
  await page.getByRole("tab", { name: "Screen", exact: true }).click();
  const clockBarCard = page
    .locator("#sp-settings .card")
    .filter({ hasText: "Clock Bar" })
    .first();
  const clockBarText = await clockBarCard.textContent();
  const voiceServicesCard = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Voice Services$/ }),
    })
    .first();
  const alarmDelayAudioCard = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Alarm Audio$/ }),
    })
    .first();
  assert(!clockBarText.includes("Voice Services"), `${label}: voice services are removed`);
  assert.strictEqual(await voiceServicesCard.count(), 0, `${label}: voice settings are not shown`);
  assert.strictEqual(await alarmDelayAudioCard.count(), 0, `${label}: alarm audio settings are not shown`);
  const nightScheduleCard = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Night Schedule$/ }),
    })
    .first();
  const brightnessCard = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Backlight$/ }),
    })
    .first();
  const screensaverCard = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Screensaver$/ }),
    })
    .first();
  assert(await brightnessCard.isVisible(), `${label}: backlight settings should render`);
  await brightnessCard.locator(".card-header").click();
  assert(await screensaverCard.isVisible(), `${label}: screensaver settings should render`);
  await screensaverCard.locator(".card-header").click();
  await screensaverCard.getByRole("button", { name: "Timer", exact: true }).click();
  const dimmedAction = screensaverCard.locator("#sp-set-clock-mode");
  const clockOverlayToggle = screensaverCard.locator("#sp-set-ss-clock-overlay");
  const clockOverlayRow = clockOverlayToggle.locator("..").locator("..");
  assert.strictEqual(await dimmedAction.locator('option[value="camera"]').count(), 0,
    `${label}: older firmware without camera entities does not offer Camera`);
  assert.strictEqual(await clockOverlayRow.isVisible(), false,
    `${label}: older firmware without the overlay entity hides Display Clock`);
  await page.evaluate(() => window.__seedEspState([
    { id: "text-screen_saver__camera_entity", state: "" },
    { id: "switch-screen_saver__clock_overlay", state: "OFF", value: false },
  ]));
  const dateToggle = screensaverCard.locator("#sp-set-clock-date");
  const dateRow = dateToggle.locator("..").locator("..");
  await dimmedAction.selectOption("clock");
  assert.strictEqual(await dateRow.isVisible(), false,
    `${label}: old firmware hides the date toggle`);
  await page.evaluate(() => window.__seedEspState([
    { id: "switch-screen_saver__show_date", state: "OFF", value: false },
  ]));
  await dateRow.waitFor({ state: "visible", timeout: 10000 });
  assert(await dateRow.isVisible(), `${label}: clock screensaver offers Show date`);
  assert.strictEqual(await dateToggle.isChecked(), false, `${label}: date defaults off`);
  await screensaverCard.locator('label[for="sp-set-clock-date"]').click();
  await page.evaluate(() => window.__seedEspState([
    { id: "switch-clock_screensaver_show_date", state: "ON", value: true },
  ]));
  assert(await dateToggle.isChecked(), `${label}: date state aliases synchronize`);
  await screensaverCard.getByRole("button", { name: "Sensor", exact: true }).click();
  const sensorDateToggle = screensaverCard.locator("#sp-set-sensor-clock-date");
  assert(await sensorDateToggle.locator("..").locator("..").isVisible(), `${label}: Sensor clock also offers Show date`);
  assert(await sensorDateToggle.isChecked(), `${label}: Sensor and Timer share date state`);
  await screensaverCard.locator('label[for="sp-set-sensor-clock-date"]').click();
  await screensaverCard.getByRole("button", { name: "Timer", exact: true }).click();
  assert.strictEqual(await dateToggle.isChecked(), false, `${label}: date changes sync across modes`);
  const hasCameraScreensaver = await dimmedAction.locator('option[value="camera"]').count() > 0;
  await dimmedAction.selectOption("dim");
  assert.strictEqual(
    await clockOverlayRow.isVisible(),
    false,
    `${label}: image clock overlay toggle hides unless Camera is selected`,
  );
  if (hasCameraScreensaver) {
    const cameraPanel = screensaverCard.locator("#sp-set-screensaver-camera-panel");
    assert.strictEqual(await cameraPanel.isVisible(), false, `${label}: camera panel hides for other screensavers`);
    const metadataInput = screensaverCard.locator("#sp-set-screensaver-metadata");
    const metadataToggle = screensaverCard.locator("#sp-set-ss-metadata-overlay");
    const metadataRow = metadataToggle.locator("..").locator("..");
    assert.strictEqual(await metadataRow.isVisible(), false, `${label}: metadata toggle hides outside Camera mode`);
    assert.strictEqual(await metadataInput.isVisible(), false, `${label}: metadata hides outside Camera mode`);
    await dimmedAction.selectOption("camera");
    const timerCamera = cameraPanel.locator("#sp-set-screensaver-camera");
    await timerCamera.fill("camera.front_door");
    await timerCamera.blur();
    assert(await cameraPanel.isVisible(), `${label}: Camera settings are grouped in a panel`);
    assert(await cameraPanel.evaluate(panel => parseFloat(getComputedStyle(panel).borderTopWidth) > 0 && parseFloat(getComputedStyle(panel).paddingLeft) > 0), `${label}: camera panel has a visible border and inset padding`);
    for (const id of ["sp-set-screensaver-camera", "sp-set-screensaver-camera-image-mode", "sp-set-ss-clock-overlay", "sp-set-ss-metadata-overlay", "sp-set-screensaver-metadata"])
      assert.strictEqual(await cameraPanel.locator(`#${id}`).count(), 1, `${label}: ${id} belongs to the camera panel`);
    assert.strictEqual(await cameraPanel.locator("#sp-set-ss-slideshow-progress").count(), 0,
      `${label}: the Companion owns the progress ring setting`);
    assert(await metadataRow.isVisible(), `${label}: Camera mode offers Display Metadata`);
    assert.strictEqual(await metadataInput.isVisible(), false, `${label}: disabled metadata hides its entity field`);
    const metadataPostStart = posts.length;
    await metadataRow.locator(".sp-toggle").click();
    await waitForPost(posts,
      { domain: "switch", name: "screen_saver__metadata_overlay", action: "turn_on" },
      `${label}: metadata toggle enables the firmware overlay`, metadataPostStart);
    assert(await metadataInput.isVisible(), `${label}: enabling metadata reveals its entity field`);
    await metadataInput.fill("sensor.current_photo_caption");
    await metadataInput.blur();
    await waitForPost(posts,
      { domain: "text", name: "Screen Saver: Photo Metadata Entity", action: "set", value: "sensor.current_photo_caption" },
      `${label}: photo metadata sensor is saved`, metadataPostStart);
    assert(
      await clockOverlayRow.isVisible(),
      `${label}: image clock overlay toggle shows for Camera screensavers`,
    );
    assert(
      await page.evaluate(() => {
        const clock = document.querySelector("#sp-set-ss-clock-overlay")?.closest(".sp-toggle-row");
        const metadata = document.querySelector("#sp-set-ss-metadata-overlay")?.closest(".sp-toggle-row");
        const entity = document.querySelector("#sp-set-screensaver-metadata")?.closest(".sp-field");
        return !!clock && !!metadata && !!entity && clock.nextElementSibling === metadata && metadata.nextElementSibling === entity;
      }),
      `${label}: Display Metadata follows Display Clock, with its entity field underneath`,
    );
    await metadataRow.locator(".sp-toggle").click();
    await waitForPost(posts,
      { domain: "switch", name: "screen_saver__metadata_overlay", action: "turn_off" },
      `${label}: metadata toggle disables the firmware overlay`, metadataPostStart);
    assert.strictEqual(await metadataInput.isVisible(), false, `${label}: disabling metadata hides the field`);
    await metadataRow.locator(".sp-toggle").click();
    assert.strictEqual(await metadataInput.inputValue(), "sensor.current_photo_caption", `${label}: disabling metadata preserves the entity`);
    await screensaverCard.getByRole("button", { name: "Sensor", exact: true }).click();
    const sensorCamera = cameraPanel.locator("#sp-set-sensor-screensaver-camera");
    assert.strictEqual(await sensorCamera.inputValue(), "camera.front_door", `${label}: camera input stays synchronized without a server echo`);
    await sensorCamera.fill("image.garden");
    await sensorCamera.blur();
    assert(await cameraPanel.isVisible(), `${label}: Sensor mode keeps camera settings grouped`);
    assert(await cameraPanel.locator("#sp-set-sensor-screensaver-camera").isVisible(), `${label}: Sensor camera entity is visible in the panel`);
    assert.strictEqual(await cameraPanel.locator("#sp-set-screensaver-camera").isVisible(), false, `${label}: Timer camera entity hides in Sensor mode`);
    assert(await metadataInput.isVisible(), `${label}: Sensor mode preserves enabled metadata`);
    await screensaverCard.getByRole("button", { name: "Disabled", exact: true }).click();
    assert.strictEqual(await cameraPanel.isVisible(), false, `${label}: disabled screensaver hides the entire camera panel`);
    await screensaverCard.getByRole("button", { name: "Timer", exact: true }).click();
    assert.strictEqual(await timerCamera.inputValue(), "image.garden", `${label}: Sensor camera changes also reach Timer mode`);
    assert(await cameraPanel.locator("#sp-set-screensaver-camera").isVisible(), `${label}: Timer mode restores its camera fields`);
    await dimmedAction.selectOption("dim");
    assert.strictEqual(await cameraPanel.isVisible(), false, `${label}: switching away from Camera hides the panel`);
    assert.strictEqual(await metadataInput.isVisible(), false, `${label}: enabled metadata also hides outside Camera mode`);
  }
  const manualDimmedBrightness = screensaverCard.locator("#sp-set-dimmed-brightness");
  const daytimeDimmedBrightness = screensaverCard.locator("#sp-set-daytime-dimmed-brightness");
  const nighttimeDimmedBrightness = screensaverCard.locator("#sp-set-nighttime-dimmed-brightness");
  await brightnessCard.getByRole("button", { name: "Manual", exact: true }).click();
  const manualPercent = brightnessCard.getByRole("spinbutton", { name: "Brightness (%)", exact: true });
  const manualRange = brightnessCard.getByRole("slider", { name: "Brightness", exact: true });
  const manualStart = posts.length;
  await manualPercent.fill("2");
  await manualPercent.press("Enter");
  await waitForPost(posts, { path: "/light/display_backlight/turn_on?brightness=5" }, "Manual saves 2%", manualStart);
  assert.strictEqual(await manualRange.inputValue(), "2");
  await manualPercent.fill("0");
  await manualPercent.blur();
  assert.strictEqual(await manualPercent.inputValue(), "2", "An invalid percentage restores the last value");
  assert(await manualDimmedBrightness.isVisible(), `${label}: Manual mode shows one dimmed-screen brightness`);
  assert.strictEqual(await daytimeDimmedBrightness.isVisible(), false, `${label}: Manual mode hides daytime dimmed brightness`);
  assert.strictEqual(await nighttimeDimmedBrightness.isVisible(), false, `${label}: Manual mode hides nighttime dimmed brightness`);
  await brightnessCard.getByRole("button", { name: "Automatic", exact: true }).click();
  const dayStart = posts.length;
  const dayRange = brightnessCard.getByRole("slider", { name: "Daytime Brightness", exact: true });
  await dayRange.press("Home");
  await dayRange.press("ArrowRight");
  await waitForPost(posts, { name: "Screen: Daytime Brightness", value: "2" }, "Automatic saves 2%", dayStart);
  assert.strictEqual(await brightnessCard.locator("#sp-set-day-brightness").inputValue(), "2");
  assert.strictEqual(await manualDimmedBrightness.isVisible(), false, `${label}: Automatic mode hides the manual dimmed brightness`);
  assert(await daytimeDimmedBrightness.isVisible(), `${label}: Automatic mode shows daytime dimmed brightness`);
  assert(await nighttimeDimmedBrightness.isVisible(), `${label}: Automatic mode shows nighttime dimmed brightness`);
  const dimmedBrightnessPostStart = posts.length;
  await daytimeDimmedBrightness.evaluate((input) => {
    input.value = "30";
    input.dispatchEvent(new Event("input", { bubbles: true }));
    input.dispatchEvent(new Event("change", { bubbles: true }));
  });
  await waitForPost(
    posts,
    { domain: "number", name: "screen_saver__daytime_dimmed_brightness", action: "set", value: "30" },
    `${label}: Automatic mode posts daytime dimmed brightness`,
    dimmedBrightnessPostStart,
  );
  await brightnessCard.getByRole("button", { name: "Timed", exact: true }).click();
  const nightStart = posts.length;
  const nightPercent = brightnessCard.locator("#sp-set-night-brightness");
  await nightPercent.fill("2");
  await nightPercent.blur();
  await waitForPost(posts, { name: "Screen: Nighttime Brightness", value: "2" }, "Timed saves 2%", nightStart);
  await page.evaluate(() => window.__seedEspState([{ id: "number-screen__nighttime_brightness", state: "7" }]));
  assert.strictEqual(await nightPercent.inputValue(), "7", "Device updates sync the percentage field");
  assert.strictEqual(await brightnessCard.getByRole("slider", { name: "Nighttime Brightness" }).inputValue(), "7");
  assert(await daytimeDimmedBrightness.isVisible(), `${label}: Timed mode keeps daytime dimmed brightness visible`);
  assert(await nighttimeDimmedBrightness.isVisible(), `${label}: Timed mode keeps nighttime dimmed brightness visible`);
  assert(
    await nightScheduleCard.isVisible(),
    `${label}: night schedule settings card should render`,
  );
  await nightScheduleCard.locator(".card-header").click();
  const nightScheduleInfo = page.locator("#sp-night-schedule-info");
  assert(
    await nightScheduleInfo.isVisible(),
    `${label}: night schedule override info panel should render`,
  );
  assert.strictEqual(
    await nightScheduleInfo.innerText(),
    "Time-based Night Schedule overrides screensaver presence wake and Media Cover Art while it is active.",
    `${label}: night schedule override info panel text should match`,
  );
  assert.strictEqual(
    await nightScheduleCard.locator("#sp-set-schedule-on-hour").isVisible(),
    false,
    `${label}: disabled night schedule should hide time fields`,
  );
  assert.strictEqual(
    await nightScheduleCard.locator("#sp-set-schedule-presence").isVisible(),
    false,
    `${label}: disabled night schedule should hide the sensor field`,
  );
  assert.strictEqual(
    await nightScheduleCard.locator("#sp-set-schedule-actions").isVisible(),
    false,
    `${label}: disabled night schedule should hide night action controls`,
  );
  const coverArtCard = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Cover Art Screen Saver$/ }),
    })
    .first();
  assert(
    await coverArtCard.isVisible(),
    `${label}: cover art settings card should render`,
  );
  await coverArtCard.locator(".card-header").click();
  assert.strictEqual(
    await page.locator("#sp-cover-art-info").count(),
    0,
    `${label}: media cover art override info panel should not render`,
  );
  assert.strictEqual(
    await page.locator("#sp-set-ss-media-sleep-prevention").count(),
    1,
    `${label}: keep-screen-awake option should exist in cover art settings`,
  );
  assert.strictEqual(
    await coverArtCard
      .getByText("Keep Screen Awake During Playback", { exact: true })
      .isVisible(),
    false,
    `${label}: keep-screen-awake option should hide when cover art is disabled`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-player").isVisible(),
    false,
    `${label}: media player entity field should hide when cover art is disabled`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-delay").isVisible(),
    false,
    `${label}: cover art show-after field should stay hidden until cover art is enabled`,
  );
  await coverArtCard
    .locator("#sp-set-ss-cover-art-enable + .sp-toggle-track")
    .click();
  assert.strictEqual(
    await coverArtCard
      .getByText("Keep Screen Awake During Playback", { exact: true })
      .isVisible(),
    false,
    `${label}: keep-screen-awake option should remain inside collapsed screensaver settings`,
  );
  assert(
    await coverArtCard.locator("#sp-set-ss-cover-art-player").isVisible(),
    `${label}: media player entity field should render when cover art is enabled`,
  );
  const screensaverSettings = coverArtCard
    .getByRole("button", { name: "Screensaver Settings", exact: true })
    .locator("..");
  const externalSources = coverArtCard
    .getByRole("button", { name: "External sources", exact: true })
    .locator("..");
  assert(await screensaverSettings.isVisible(), `${label}: cover art screensaver settings panel should render`);
  assert(await externalSources.isVisible(), `${label}: cover art external sources panel should render`);
  assert(
    !(await screensaverSettings.getAttribute("class")).includes("sp-open"),
    `${label}: cover art screensaver settings should start collapsed`,
  );
  assert(
    !(await externalSources.getAttribute("class")).includes("sp-open"),
    `${label}: cover art external sources should start collapsed`,
  );
  assert.strictEqual(
    await screensaverSettings.locator("#sp-set-ss-media-sleep-prevention").count(),
    1,
    `${label}: keep-screen-awake should belong to screensaver settings`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-player").evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: cover art primary entity should remain outside collapsible panels`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-delay").isVisible(),
    false,
    `${label}: cover art show-after field should begin inside collapsed screensaver settings`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-secondary-player").isVisible(),
    false,
    `${label}: cover art secondary entity should begin inside its collapsed panel`,
  );
  await screensaverSettings.locator("> .sp-disclosure-button").click();
  const trackControls = screensaverSettings.locator("#sp-set-ss-track-controls");
  assert.strictEqual(await trackControls.isChecked(), false, `${label}: track controls should be off by default`);
  for (const action of ["turn_on", "turn_off"]) {
    const beforeTrackControls = posts.length;
    await screensaverSettings.locator("#sp-set-ss-track-controls + .sp-toggle-track").click();
    await waitForPost(posts, {
      domain: "switch",
      name: "screen_saver__cover_art_track_controls",
      action,
    }, `${label}: save track controls ${action}`, beforeTrackControls);
  }
  assert.strictEqual(await coverArtCard.locator("#sp-set-cover-art-clock-overlay").count(), 0,
    `${label}: media Cover Art must not offer the camera clock overlay`);
  assert(
    await coverArtCard.locator("#sp-set-ss-cover-art-delay").isVisible(),
    `${label}: cover art show-after field should render inside screensaver settings`,
  );
  assert(
    await coverArtCard.getByText("Keep Screen Awake During Playback", { exact: true }).isVisible(),
    `${label}: keep-screen-awake should render inside screensaver settings`,
  );
  assert.deepStrictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-delay option").evaluateAll(
      (options) => options.map((option) => option.value),
    ),
    ["3", "5", "10", "30", "60", "300"],
    `${label}: cover art show-after options should start at three seconds`,
  );
  assert.strictEqual(
    await page.locator("#sp-set-ss-track-overlay").count(),
    options.coverArtSquareOverlay ? 1 : 0,
    `${label}: track overlay duration visibility should match square cover art layout`,
  );
  if (options.coverArtSquareOverlay) {
    const playbackToggle = screensaverSettings.locator("#sp-set-ss-playback-control");
    assert(await playbackToggle.isChecked(), `${label}: persistent playback control defaults on`);
    assert(await playbackToggle.evaluate((el) => {
      const awake = document.querySelector("#sp-set-ss-media-sleep-prevention");
      return !!(awake.compareDocumentPosition(el) & Node.DOCUMENT_POSITION_FOLLOWING);
    }), `${label}: playback toggle follows keep-screen-awake`);
    await screensaverSettings.locator("#sp-set-ss-playback-control + .sp-toggle-track").click();
    assert(!(await playbackToggle.isChecked()), `${label}: persistent playback control can be disabled`);
    await screensaverSettings.locator("#sp-set-ss-playback-control + .sp-toggle-track").click();
    assert(await playbackToggle.isChecked(), `${label}: persistent playback control can be re-enabled`);
    assert(
      await coverArtCard.locator("#sp-set-ss-track-overlay").isVisible(),
      `${label}: track overlay duration should render inside screensaver settings`,
    );
  } else {
    assert.strictEqual(await page.locator("#sp-set-ss-playback-control").count(), 0,
      `${label}: persistent playback setting is hidden on larger screens`);
  }
  await externalSources.locator("> .sp-disclosure-button").click();
  const coverArtSecondaryInfo = coverArtCard.locator("#sp-set-ss-cover-art-secondary-player-info");
  assert(await coverArtSecondaryInfo.isVisible(), `${label}: cover art secondary player explanation should render`);
  assert.strictEqual(
    await coverArtSecondaryInfo.textContent(),
    "Enable if you use an external media player connected to your speakers Line In, TV, or HDMI source. If you add a second media player, cover art, track details, and progress be displayed when the external source is used.",
    `${label}: cover art secondary player explanation should match`,
  );
  assert.strictEqual(
    await coverArtSecondaryInfo.getAttribute("role"),
    "note",
    `${label}: cover art secondary player explanation should be announced as a note`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-secondary-player").isVisible(),
    false,
    `${label}: cover art secondary entity should remain hidden until external sources are enabled`,
  );
  const showExternalInputToggle = coverArtCard.locator("#sp-set-ss-cover-art-show-external-input");
  assert(
    await coverArtCard.getByText("Show external sources", { exact: true }).isVisible(),
    `${label}: external sources should contain the positive show toggle`,
  );
  assert.strictEqual(
    await coverArtCard.getByText("Hide for external source inputs", { exact: true }).count(),
    0,
    `${label}: the inverted hide label should no longer render`,
  );
  assert.strictEqual(
    await showExternalInputToggle.isChecked(),
    false,
    `${label}: show-for-external-inputs should invert the default enabled hide setting`,
  );
  var beforeShowExternalInput = posts.length;
  await coverArtCard.locator("#sp-set-ss-cover-art-show-external-input + .sp-toggle-track").click();
  await waitForPost(
    posts,
    {
      domain: "switch",
      name: "screen_saver__hide_cover_art_on_external_input",
      action: "turn_off",
    },
    `${label}: enabling show-for-external-inputs disables the saved hide setting`,
    beforeShowExternalInput,
  );
  assert(await showExternalInputToggle.isChecked(), `${label}: show-for-external-inputs should become enabled`);
  assert(
    await coverArtCard.locator("#sp-set-ss-cover-art-secondary-player").isVisible(),
    `${label}: enabling external sources should reveal the secondary entity`,
  );
  var beforeHideExternalInput = posts.length;
  await coverArtCard.locator("#sp-set-ss-cover-art-show-external-input + .sp-toggle-track").click();
  await waitForPost(
    posts,
    {
      domain: "switch",
      name: "screen_saver__hide_cover_art_on_external_input",
      action: "turn_on",
    },
    `${label}: disabling show-for-external-inputs restores the saved hide setting`,
    beforeHideExternalInput,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-secondary-player").isVisible(),
    false,
    `${label}: disabling external sources should hide the secondary entity`,
  );
  assert(
    await coverArtCard
      .getByText("Advanced Options", { exact: true })
      .isVisible(),
    `${label}: media cover art advanced options should render`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-conditions").isVisible(),
    false,
    `${label}: cover art conditions field should be hidden until advanced filtering is enabled`,
  );
  await coverArtCard.getByText("Advanced Options", { exact: true }).click();
  assert(
    await coverArtCard
      .getByText("Advanced Filtering", { exact: true })
      .isVisible(),
    `${label}: advanced filtering toggle should render inside advanced options`,
  );
  await coverArtCard
    .locator("#sp-set-ss-cover-art-filtering + .sp-toggle-track")
    .click();
  assert(
    await coverArtCard.locator("#sp-set-ss-cover-art-conditions").isVisible(),
    `${label}: cover art conditions field should render after advanced filtering is enabled`,
  );
  if (
    !(await coverArtCard
      .locator("#sp-set-ss-media-sleep-prevention")
      .isChecked())
  ) {
    await coverArtCard
      .locator("#sp-set-ss-media-sleep-prevention + .sp-toggle-track")
      .click();
  }
  await coverArtCard
    .locator("#sp-set-ss-cover-art-enable + .sp-toggle-track")
    .click();
  assert.strictEqual(
    await coverArtCard
      .getByText("Keep Screen Awake During Playback", { exact: true })
      .isVisible(),
    false,
    `${label}: enabled keep-screen-awake option should hide when cover art is disabled`,
  );
  assert.strictEqual(
    await coverArtCard.locator("#sp-set-ss-cover-art-player").isVisible(),
    false,
    `${label}: media player entity field should hide when cover art is disabled even if keep-screen-awake is enabled`,
  );
  assert(
    (await page.locator("#sp-set-ss-cover-art-server").count()) === 0,
    `${label}: cover art fallback URL field should not render`,
  );
  assert(
    (await page.locator("#sp-set-ss-media-player").count()) === 0,
    `${label}: timer media player field should not render`,
  );
  assert.strictEqual(
    await page.locator("#sp-set-sensor-media-player-enable").count(),
    0,
    `${label}: sensor cover art override should not render`,
  );
  await page.getByRole("tab", { name: "System", exact: true }).click();
  const homeAssistantSettingsCard = page
    .locator("#sp-device .card")
    .filter({
      has: page.locator(".card-header h3", {
        hasText: /^Home Assistant$/,
      }),
    })
    .first();
  assert(
    await homeAssistantSettingsCard.isVisible(),
    `${label}: Home Assistant settings card should render`,
  );
  assert(
    !(await homeAssistantSettingsCard
      .locator("#sp-set-ha-artwork-port")
      .isVisible()),
    `${label}: Home Assistant settings card should be collapsed by default`,
  );
  const homeAssistantHeader = homeAssistantSettingsCard.locator(".card-header");
  const connectedBadge = homeAssistantHeader.locator(".sp-card-badge");
  assert(await connectedBadge.isHidden(), `${label}: unknown health does not show Connected`);
  await homeAssistantHeader.click();
  assert.strictEqual(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-protocol").isVisible(),
    false,
    `${label}: Home Assistant protocol should be hidden in Automatic mode`,
  );
  assert.strictEqual(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-port").isVisible(),
    false,
    `${label}: Home Assistant port should be hidden in Automatic mode`,
  );
  assert.strictEqual(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-host").isVisible(),
    false,
    `${label}: Home Assistant host should be hidden in Automatic mode`,
  );
  assert.strictEqual(
    await homeAssistantSettingsCard
      .locator("#sp-set-ha-artwork-port")
      .inputValue(),
    "8123",
    `${label}: Home Assistant port field should default to 8123`,
  );
  assert.strictEqual(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-endpoint-mode").inputValue(),
    "Automatic",
    `${label}: Home Assistant artwork endpoint should default to Automatic`,
  );
  const endpointStatus = homeAssistantSettingsCard.locator("#sp-ha-artwork-endpoint-status");
  const endpointHealth = homeAssistantSettingsCard.locator("#sp-ha-artwork-endpoint-health");
  assert.strictEqual(
    await endpointStatus.textContent(),
    "Home Assistant artwork endpoint: Automatic — http://192.0.2.10.",
    `${label}: Home Assistant artwork endpoint status should render`,
  );
  assert(await endpointStatus.isVisible());
  assert(await endpointHealth.isHidden());
  const setEndpointHealth = state => page.evaluate(value => window.__seedEspState([
    { id: "text_sensor-home_assistant_artwork_endpoint_health", state: value },
  ]), state);
  await setEndpointHealth("Images received");
  assert(await endpointStatus.isHidden(), `${label}: successful downloads hide the endpoint`);
  assert.strictEqual(await endpointHealth.textContent(), "Images received");
  assert(await endpointHealth.locator(":scope.sp-info-panel.sp-success > .mdi-check:first-child").isVisible());
  assert(await connectedBadge.isHidden(), `${label}: expanded card shows the full status`);
  await homeAssistantHeader.click();
  assert(await connectedBadge.isVisible(), `${label}: collapsed card shows Connected after receiving images`);
  assert.strictEqual(await connectedBadge.textContent(), "Connected");
  await setEndpointHealth("Access denied");
  assert(await connectedBadge.isHidden(), `${label}: connection failure clears Connected`);
  await homeAssistantHeader.click();
  assert(await endpointStatus.isVisible(), `${label}: failures restore the endpoint`);
  assert.strictEqual(await endpointHealth.innerText(), "Access denied");
  assert(await endpointHealth.locator(".mdi-check").isHidden());
  assert.strictEqual(await homeAssistantSettingsCard.locator(".sp-success").count(), 0);
  const endpointModePostsBefore = posts.length;
  await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-endpoint-mode").selectOption("Manual");
  await waitForPost(
    posts,
    { domain: "select", name: "home_assistant_artwork_endpoint_mode", action: "set", option: "Manual" },
    `${label}: Home Assistant artwork endpoint mode post`,
    endpointModePostsBefore,
  );
  assert(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-protocol").isEnabled(),
    `${label}: Home Assistant protocol should be editable in Manual mode`,
  );
  assert(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-protocol").isVisible(),
    `${label}: Home Assistant protocol should render in Manual mode`,
  );
  assert(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-port").isEnabled(),
    `${label}: Home Assistant port should be editable in Manual mode`,
  );
  assert(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-port").isVisible(),
    `${label}: Home Assistant port should render in Manual mode`,
  );
  assert(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-host").isVisible(),
    `${label}: Home Assistant host should render in Manual mode`,
  );
  assert(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-host").isEnabled(),
    `${label}: Home Assistant host should be editable in Manual mode`,
  );
  const hostPostsBefore = posts.length;
  await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-host").fill("ha.example.test");
  await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-host").dispatchEvent("change");
  await waitForPost(
    posts,
    { domain: "text", name: "home_assistant_artwork_host", value: "ha.example.test" },
    `${label}: Home Assistant host post`,
    hostPostsBefore,
  );
  assert(
    (await homeAssistantSettingsCard
      .locator("#sp-set-ha-artwork-port.sp-input--no-stepper")
      .count()) === 1,
    `${label}: Home Assistant port field should hide browser stepper controls`,
  );
  assert.strictEqual(
    await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-base-url").count(),
    0,
    `${label}: unsupported artwork base URL field should not render`,
  );
  await page.evaluate(() => window.__seedEspState([
    { id: "text_sensor-home_assistant_artwork_endpoint_status", state: "Manual — http://ha.example.test:8123" },
    { id: "text_sensor-home_assistant_artwork_endpoint_health", state: "Manual connection" },
  ]));
  assert.strictEqual(await endpointHealth.innerText(), "Manual connection");
  const automaticPostsBefore = posts.length;
  await homeAssistantSettingsCard.locator("#sp-set-ha-artwork-endpoint-mode").selectOption("Automatic");
  assert.strictEqual(await endpointHealth.innerText(), "Checking connection");
  assert.strictEqual(await endpointStatus.textContent(), "Home Assistant artwork endpoint: Discovering.");
  await waitForPost(posts,
    { domain: "select", name: "home_assistant_artwork_endpoint_mode", action: "set", option: "Automatic" },
    `${label}: switch to automatic artwork check`,
    automaticPostsBefore,
  );
  await setEndpointHealth("Connection checked");
  assert(await endpointStatus.isVisible(), `${label}: connection check alone does not hide endpoint details`);
  await homeAssistantHeader.click();
  assert(await connectedBadge.isVisible(), `${label}: collapsed card shows Connected after a connection check`);
  await homeAssistantHeader.click();
  await setEndpointHealth("Images received");
  assert(await endpointStatus.isHidden());
  assert(await endpointHealth.locator(".mdi-check").isVisible());
  const overflow = await page.evaluate(
    () => document.documentElement.scrollWidth > window.innerWidth + 1,
  );
  assert(!overflow, `${label}: settings page has horizontal overflow`);
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await assertVoiceClockBarPreview(page, label);
}

async function assertVoiceClockBarPreview(page, label) {
  const voiceItem = page.locator('[data-clockbar-item="voice"]');
  assert.strictEqual(await voiceItem.count(), 0, `${label}: voice clock bar item is removed`);
}

async function assertClockBarTypographyAndIconLayout(page, label) {
  const metrics = await page.evaluate(() => {
    const cardLabel = document.querySelector(".sp-main .sp-btn-label");
    const clock = document.querySelector(".sp-clock");
    const temperature = document.querySelector(".sp-temp");
    const networkIcon = document.querySelector(".sp-network-preview");
    const topbar = document.querySelector(".sp-topbar");
    if (!cardLabel || !clock || !temperature || !networkIcon || !topbar)
      return null;
    const cardStyle = getComputedStyle(cardLabel);
    const clockStyle = getComputedStyle(clock);
    const temperatureStyle = getComputedStyle(temperature);
    const networkStyle = getComputedStyle(networkIcon);
    const networkGlyphStyle = getComputedStyle(networkIcon, "::before");
    const iconRect = networkIcon.getBoundingClientRect();
    const clockRect = clock.getBoundingClientRect();
    const topbarRect = topbar.getBoundingClientRect();
    return {
      cardFontSize: cardStyle.fontSize,
      cardFontWeight: cardStyle.fontWeight,
      clockFontSize: clockStyle.fontSize,
      clockFontWeight: clockStyle.fontWeight,
      temperatureFontSize: temperatureStyle.fontSize,
      temperatureFontWeight: temperatureStyle.fontWeight,
      iconFontSize: networkStyle.fontSize,
      glyphFontSize: networkGlyphStyle.fontSize,
      iconHeight: iconRect.height,
      topbarHeight: topbarRect.height,
      iconCenterY: iconRect.y + iconRect.height / 2,
      clockCenterY: clockRect.y + clockRect.height / 2,
    };
  });
  assert(metrics, `${label}: clock bar typography is measurable`);
  assert.strictEqual(
    metrics.clockFontSize,
    metrics.cardFontSize,
    `${label}: clock font size matches card labels`,
  );
  assert.strictEqual(
    metrics.temperatureFontSize,
    metrics.cardFontSize,
    `${label}: temperature font size matches card labels`,
  );
  assert.strictEqual(
    metrics.clockFontWeight,
    metrics.cardFontWeight,
    `${label}: clock font weight matches card labels`,
  );
  assert.strictEqual(
    metrics.temperatureFontWeight,
    metrics.cardFontWeight,
    `${label}: temperature font weight matches card labels`,
  );
  assert.strictEqual(
    metrics.glyphFontSize,
    metrics.iconFontSize,
    `${label}: icon-font defaults do not override connectivity sizing`,
  );
  assert(
    metrics.iconHeight <= metrics.topbarHeight,
    `${label}: connectivity icon fits inside the clock bar`,
  );
  assert(
    Math.abs(metrics.iconCenterY - metrics.clockCenterY) <= 1,
    `${label}: connectivity icon is vertically aligned with the clock (${JSON.stringify(metrics)})`,
  );
}

async function assertMobileTabLayout(page, label, restoreViewport) {
  await page.setViewportSize({ width: 360, height: 740 });
  await page.waitForTimeout(100);
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  let mobile = await page.evaluate(() => {
    var support = document.querySelector(".sp-support-btn");
    var supportStyle = support ? getComputedStyle(support) : null;
    var screen = document.querySelector(".sp-screen").getBoundingClientRect();
    return {
      tab: document.querySelector("#sp-app").getAttribute("data-active-tab"),
      supportDismissControl: !!document.querySelector(".sp-support-dismiss"),
      viewportMeta:
        document.querySelector('meta[name="viewport"]') &&
        document.querySelector('meta[name="viewport"]').getAttribute("content"),
      supportVisible:
        !!support &&
        supportStyle.display !== "none" &&
        support.getBoundingClientRect().width > 1,
      screenWidth: screen.width,
      documentClientWidth: document.documentElement.clientWidth,
      documentScrollWidth: document.documentElement.scrollWidth,
      windowWidth: window.innerWidth,
    };
  });
  assert.strictEqual(
    mobile.tab,
    "screen",
    `${label}: screen tab is marked active on mobile`,
  );
  assert.strictEqual(
    mobile.viewportMeta,
    "width=device-width,initial-scale=1",
    `${label}: web app should provide mobile viewport metadata`,
  );
  assert.strictEqual(
    mobile.supportDismissControl,
    false,
    `${label}: support button should not have a dismiss control`,
  );
  assert(
    mobile.supportVisible,
    `${label}: support button remains visible on the screen tab`,
  );
  assert(
    mobile.screenWidth <= mobile.windowWidth + 1,
    `${label}: mobile screen preview fits viewport`,
  );
  assert(
    mobile.documentScrollWidth <= mobile.documentClientWidth + 1,
    `${label}: mobile screen tab has horizontal overflow`,
  );
  await page.locator('.sp-main [data-slot="1"] .sp-btn-icon').click();
  await page.waitForSelector(".sp-selection-bar.sp-visible");
  mobile = await page.evaluate(() => {
    var header = document.querySelector(".sp-header");
    var bar = document.querySelector(".sp-selection-bar");
    var label = document.querySelector(".sp-selection-label");
    var actions = document.querySelector(".sp-selection-actions");
    var headerRect = header ? header.getBoundingClientRect() : null;
    var barRect = bar ? bar.getBoundingClientRect() : null;
    var labelRect = label ? label.getBoundingClientRect() : null;
    var actionsRect = actions ? actions.getBoundingClientRect() : null;
    return {
      selectionBarVisible: !!barRect && barRect.width > 1 && barRect.height > 1,
      selectionBarMatchesHeader:
        !!headerRect &&
        !!barRect &&
        Math.abs(barRect.left - headerRect.left) <= 1 &&
        Math.abs(barRect.right - headerRect.right) <= 1,
      selectionBarWithinViewport:
        !!barRect &&
        barRect.left >= -1 &&
        barRect.right <= document.documentElement.clientWidth + 1,
      selectionLabelFits:
        !!labelRect &&
        !!actionsRect &&
        labelRect.left >= barRect.left - 1 &&
        labelRect.right <= actionsRect.left + 1,
      selectionActionsWithinViewport:
        !!actionsRect &&
        actionsRect.right <= document.documentElement.clientWidth + 1,
      documentClientWidth: document.documentElement.clientWidth,
      documentScrollWidth: document.documentElement.scrollWidth,
      windowWidth: window.innerWidth,
    };
  });
  assert(
    mobile.selectionBarVisible,
    `${label}: mobile card selection bar should be visible after selecting a card`,
  );
  assert(
    mobile.selectionBarMatchesHeader,
    `${label}: mobile card selection bar should match header width`,
  );
  assert(
    mobile.selectionBarWithinViewport,
    `${label}: mobile card selection bar should fit viewport`,
  );
  assert(
    mobile.selectionLabelFits,
    `${label}: mobile card selection label should shrink before action buttons`,
  );
  assert(
    mobile.selectionActionsWithinViewport,
    `${label}: mobile card selection actions should fit viewport`,
  );
  assert(
    mobile.documentScrollWidth <= mobile.documentClientWidth + 1,
    `${label}: mobile card selection bar has horizontal overflow`,
  );

  await page.getByRole("tab", { name: "Screen" }).click();
  await page.waitForSelector("#sp-settings.sp-page.active");
  const nightScheduleCard = page
    .locator("#sp-settings .card")
    .filter({ hasText: "Night Schedule" })
    .first();
  await nightScheduleCard.locator(".card-header").click();
  mobile = await page.evaluate(() => {
    var support = document.querySelector(".sp-support-btn");
    var supportStyle = support ? getComputedStyle(support) : null;
    var activeCard = Array.from(
      document.querySelectorAll("#sp-settings .card"),
    ).find(function (card) {
      return !card.classList.contains("collapsed");
    });
    var activeCardRect = activeCard ? activeCard.getBoundingClientRect() : null;
    var headers = Array.from(
      document.querySelectorAll("#sp-settings .card-header"),
    ).map(function (header) {
      var rect = header.getBoundingClientRect();
      return { width: rect.width, left: rect.left, right: rect.right };
    });
    return {
      tab: document.querySelector("#sp-app").getAttribute("data-active-tab"),
      supportVisible:
        !!support &&
        supportStyle.display !== "none" &&
        support.getBoundingClientRect().width > 1,
      activeCardVisible:
        !!activeCardRect &&
        activeCardRect.width > 1 &&
        activeCardRect.height > 1,
      activeCardWithinViewport:
        !!activeCardRect &&
        activeCardRect.left >= -1 &&
        activeCardRect.right <= window.innerWidth + 1,
      headersWithinViewport: headers.every(function (rect) {
        return rect.left >= -1 && rect.right <= window.innerWidth + 1;
      }),
      documentScrollWidth: document.documentElement.scrollWidth,
      windowWidth: window.innerWidth,
    };
  });
  assert.strictEqual(
    mobile.tab,
    "settings",
    `${label}: settings tab is marked active on mobile`,
  );
  assert(
    mobile.supportVisible,
    `${label}: support button remains visible on the settings tab`,
  );
  assert(
    mobile.activeCardVisible,
    `${label}: expanded mobile settings card should be visible`,
  );
  assert(
    mobile.activeCardWithinViewport,
    `${label}: expanded mobile settings card should fit viewport`,
  );
  assert(
    mobile.headersWithinViewport,
    `${label}: mobile settings headers should fit viewport`,
  );
  assert(
    mobile.documentScrollWidth <= mobile.windowWidth + 1,
    `${label}: mobile settings tab has horizontal overflow`,
  );
  await page.setViewportSize(restoreViewport);
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await page.waitForTimeout(100);
}

async function assertMobileDeviceViewport(browser, testCase) {
  const context = await browser.newContext({
    viewport: { width: 360, height: 740 },
    deviceScaleFactor: 3,
    hasTouch: true,
    isMobile: true,
  });
  await installRoutes(context, testCase.slug);
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await page.evaluate(
      (events) => window.__seedEspState(events),
      seededEvents(),
    );
    await page.waitForSelector(".sp-main > .sp-btn");
    await page.getByRole("tab", { name: "Screen" }).click();
    await page.waitForSelector("#sp-settings.sp-page.active");
    const mobile = await page.evaluate(() => {
      var support = document.querySelector(".sp-support-btn");
      var supportStyle = support ? getComputedStyle(support) : null;
      return {
        viewportMeta:
          document.querySelector('meta[name="viewport"]') &&
          document
            .querySelector('meta[name="viewport"]')
            .getAttribute("content"),
        windowWidth: window.innerWidth,
        documentScrollWidth: document.documentElement.scrollWidth,
        supportVisible:
          !!support &&
          supportStyle.display !== "none" &&
          support.getBoundingClientRect().width > 1,
      };
    });
    assert.strictEqual(
      mobile.viewportMeta,
      "width=device-width,initial-scale=1",
      `${testCase.name}: mobile browser should receive device-width viewport metadata`,
    );
    assert(
      mobile.windowWidth <= 380,
      `${testCase.name}: mobile browser should not render with a desktop layout viewport (${mobile.windowWidth}px)`,
    );
    assert(
      mobile.documentScrollWidth <= mobile.windowWidth + 1,
      `${testCase.name}: mobile device settings tab has horizontal overflow`,
    );
    assert(
      mobile.supportVisible,
      `${testCase.name}: support button remains visible on settings on mobile devices`,
    );
    for (const width of [360, 320]) {
      await page.setViewportSize({ width, height: 740 });
      for (const { label, id } of [
        { label: "System", id: "device" },
        { label: "Screen", id: "settings" },
        { label: "Layout", id: "screen" },
      ]) {
        await page.getByRole("tab", { name: label, exact: true }).click();
        assert(await page.locator(`#sp-${id}.active`).isVisible(),
          `${testCase.name}: ${label} opens at ${width}px`);
        assert.strictEqual(await page.locator(".sp-page.active").count(), 1,
          `${testCase.name}: only the selected page is shown`);
        assert(await page.locator(".sp-nav").evaluate(nav => {
          const rect = nav.getBoundingClientRect();
          return rect.left >= 0 && rect.right <= innerWidth + 1 &&
            document.documentElement.scrollWidth <= innerWidth + 1;
        }), `${testCase.name}: navigation fits ${width}px`);
        assert(await page.locator(".sp-brand").evaluate(brand =>
          brand.querySelector(".sp-brand-title").getBoundingClientRect().right <= brand.getBoundingClientRect().right + 1),
          `${testCase.name}: EspControl title fits beside navigation at ${width}px`);
      }
    }
  } catch (error) {
    fs.mkdirSync(FAILURE_DIR, { recursive: true });
    await page.screenshot({
      path: path.join(
        FAILURE_DIR,
        `${testCase.name}-${testCase.slug}-mobile.png`,
      ),
      fullPage: true,
    });
    throw error;
  } finally {
    await context.close();
  }
}

async function assertEmptyCellSettings(page, posts, label) {
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  if ((await emptyCell.count()) === 0) return;
  assert.strictEqual(
    await page.locator(".sp-btn .sp-add-pill").count(),
    0,
    `${label}: configured slots do not show add controls`,
  );
  const addPill = emptyCell.locator(".sp-add-pill");
  await page.mouse.move(0, 0);
  // The add control fades out after the pointer leaves the empty slot.
  await page.waitForFunction(
    (el) => getComputedStyle(el).opacity === "0",
    await addPill.elementHandle(),
    { timeout: 2000 },
  );
  await emptyCell.hover();
  await page.waitForFunction(
    (el) => parseFloat(getComputedStyle(el).opacity) > 0.9,
    await addPill.elementHandle(),
  );
  const pos = await emptyCell.getAttribute("data-pos");
  const before = posts.length;
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.waitForTimeout(100);
  assert.strictEqual(
    posts.length,
    before,
    `${label}: opening a new card draft should not post immediately`,
  );
  assert(
    await page.locator("#sp-card-type-picker").isVisible(),
    `${label}: new card draft shows the card type list`,
  );
  const picker = page.locator("#sp-card-type-picker");
  assert.strictEqual(await picker.locator(".sp-card-type-description").count(), 0,
    `${label}: card options show names without subtitles`);
  assert(await picker.getByRole("button").evaluateAll(rows => {
    const bounds = rows.map(row => row.getBoundingClientRect());
    return bounds.length > 1 && bounds.every((row, index) => !index ||
      (row.left === bounds[0].left && row.width === bounds[0].width && row.top >= bounds[index - 1].bottom));
  }), `${label}: card options form one vertical column`);
  const close = page.getByRole("button", { name: "Close settings" });
  const closeTop = (await close.boundingBox()).y;
  await picker.getByRole("button").last().scrollIntoViewIfNeeded();
  assert.strictEqual((await close.boundingBox()).y, closeTop, `${label}: Close stays in place when the card list scrolls`);
  const switchTypeOption = page.getByRole("button", {
    name: "Switch card type",
  });
  assert(
    await switchTypeOption.isVisible(),
    `${label}: new card draft shows Switch as a card type`,
  );
  assert(
    (
      await switchTypeOption.locator(".sp-card-type-icon").getAttribute("class")
    ).includes("mdi-toggle-switch"),
    `${label}: card type picker preserves pre-slugged MDI icon names`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-type").count(),
    0,
    `${label}: new card draft does not show the compact type dropdown before selection`,
  );
  assert.strictEqual(
    await page.locator(".sp-settings-modal .sp-save-btn").count(),
    0,
    `${label}: new card draft hides Save until a type is selected`,
  );
  assert.strictEqual(
    await page.locator(".sp-settings-modal .sp-delete-btn").count(),
    0,
    `${label}: new card draft hides Delete before save`,
  );
  const modalLayout = await page.evaluate(() => {
    var modal = document.querySelector(".sp-settings-modal");
    var rect = modal.getBoundingClientRect();
    return {
      visible: rect.width > 1 && rect.height > 1,
      left: rect.left,
      right: rect.right,
      top: rect.top,
      bottom: rect.bottom,
      windowWidth: window.innerWidth,
      windowHeight: window.innerHeight,
      documentScrollWidth: document.documentElement.scrollWidth,
    };
  });
  assert(
    modalLayout.visible,
    `${label}: card settings modal should be visible`,
  );
  assert(
    modalLayout.left >= -1 && modalLayout.right <= modalLayout.windowWidth + 1,
    `${label}: card settings modal overflows horizontally`,
  );
  assert(
    modalLayout.top < modalLayout.windowHeight && modalLayout.bottom > 0,
    `${label}: card settings modal is outside the viewport`,
  );
  assert(
    modalLayout.documentScrollWidth <= modalLayout.windowWidth + 1,
    `${label}: card settings modal introduced horizontal overflow`,
  );
  const closeControl = await page.evaluate(() => {
    var button = document.querySelector(".sp-settings-close");
    var icon = button && button.querySelector(".sp-settings-close-icon path");
    if (!button) return { visible: false };
    var rect = button.getBoundingClientRect();
    var styles = getComputedStyle(button);
    return {
      visible: rect.width > 1 && rect.height > 1,
      hasCloseIcon: !!icon,
      usesInlineIcon: !!icon && icon.tagName.toLowerCase() === "path",
      width: rect.width,
      height: rect.height,
      radius: parseFloat(styles.borderRadius),
      borderWidth: parseFloat(styles.borderTopWidth),
    };
  });
  assert(
    closeControl.visible,
    `${label}: settings modal close control is visible`,
  );
  assert(
    closeControl.hasCloseIcon,
    `${label}: settings modal close control uses a close icon`,
  );
  assert(
    closeControl.usesInlineIcon,
    `${label}: settings modal close control icon does not depend on external icon fonts`,
  );
  assert(
    Math.abs(closeControl.width - closeControl.height) <= 1,
    `${label}: settings modal close control is circular`,
  );
  assert(
    closeControl.radius >= closeControl.width / 2 - 1,
    `${label}: settings modal close control has a circle container`,
  );
  assert(
    closeControl.borderWidth >= 1,
    `${label}: settings modal close control has a visible container border`,
  );
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  assert.strictEqual(
    posts.length,
    before,
    `${label}: closing a new card draft before choosing a type should not post`,
  );
  await page
    .locator(`.sp-main [data-pos="${pos}"].sp-empty-cell`)
    .waitFor({ state: "visible" });

  await page.locator(`.sp-main [data-pos="${pos}"]`).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.getByRole("button", { name: "Switch card type" }).click();
  assert.strictEqual(
    await page.locator(".sp-settings-modal .sp-section-title").textContent(),
    "Switch",
    `${label}: a new card uses the same card-specific heading as a saved card`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-type").count(),
    0,
    `${label}: a selected new card does not show a redundant Card dropdown`,
  );
  await page.locator("#sp-inp-entity").waitFor({ state: "visible" });
  const switchCardSettings = page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first();
  assert(
    await switchCardSettings.isVisible(),
    `${label}: Switch should show a Card Settings panel`,
  );
  assert(
    !(await switchCardSettings.getAttribute("class")).includes("sp-open"),
    `${label}: Switch Card Settings should start collapsed`,
  );
  assert.strictEqual(
    await page
      .locator("#sp-inp-entity")
      .evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: Switch entity should sit outside Card Settings`,
  );
  for (const [selector, fieldLabel] of [
    ["#sp-inp-label", "Label"],
    ["#sp-inp-icon", "Off Icon"],
    ["#sp-inp-icon_on", "On Icon"],
    ["#sp-inp-sensor-when-on-toggle", "Active Display"],
    ["#sp-inp-confirm-toggle", "Confirmation Required"],
  ]) {
    assert.strictEqual(
      await page.locator(selector).evaluate((el) => !!el.closest(".sp-disclosure")),
      true,
      `${label}: Switch ${fieldLabel} should sit inside Card Settings`,
    );
  }
  await switchCardSettings.locator(".sp-disclosure-button").click();
  assert(
    await page.locator("#sp-inp-label").isVisible(),
    `${label}: opening Switch Card Settings should reveal its controls`,
  );
  assert.strictEqual(await page.locator("#sp-inp-icon").inputValue(), "Auto");
  assert.strictEqual(await page.locator("#sp-inp-sensor-when-on-toggle").isChecked(), false);
  assert(await page.locator(".sp-settings-modal .sp-save-btn").isVisible());
  assert.strictEqual(
    await page.locator(".sp-settings-modal .sp-delete-btn").count(),
    0,
    `${label}: unsaved new card keeps Delete hidden after type selection`,
  );
  await page.locator(".sp-settings-close").click();
  await emptyCell.click();
  await page.getByRole("button", { name: "Sensor card type" }).click();
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  const sensorTypeOptions = await page.locator("#sp-inp-sensor-type option").allTextContents();
  assert.deepStrictEqual(
    sensorTypeOptions,
    ["Numeric", "Time", "Text", "Icon"],
    `${label}: Home Assistant Sensor uses the Numeric, Time, Text, and Icon Type dropdown`,
  );
  const sensorActiveColor = page.locator("#sp-inp-sensor-active-color");
  const sensorActiveColorRow = sensorActiveColor.locator("xpath=../..");
  assert(
    await sensorActiveColorRow.isVisible(),
    `${label}: Numeric Sensor exposes Lit When Active`,
  );
  await sensorActiveColorRow.getByText("Lit When Active", { exact: true }).click();
  await page.locator("#sp-inp-sensor-type").selectOption("time");
  assert.strictEqual(
    await sensorActiveColorRow.isVisible(),
    false,
    `${label}: Time Sensor hides Lit When Active`,
  );
  assert(
    await page.locator("#sp-inp-time-unit").isVisible(),
    `${label}: Time type shows the input unit dropdown`,
  );
  assert(
    await page.getByText("Incoming Value Unit", { exact: true }).isVisible(),
    `${label}: Time input unit uses the clearer incoming-value label`,
  );
  assert(
    await page.getByText("Auto uses the unit reported by Home Assistant. A manual choice overrides it.", { exact: true }).isVisible(),
    `${label}: Time input unit explains Auto and manual override behaviour`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-time-unit").inputValue(),
    "",
    `${label}: Time input unit defaults to Auto`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-unit").isVisible(),
    false,
    `${label}: Time type hides the normal unit field`,
  );
  await page.locator("#sp-inp-time-unit").selectOption("hours");
  await page.locator("#sp-inp-sensor-type").selectOption("numeric");
  assert.strictEqual(
    await sensorActiveColor.isChecked(),
    false,
    `${label}: switching through Time clears Lit When Active`,
  );
  await page.locator("#sp-inp-sensor-type").selectOption("time");
  assert.strictEqual(
    await page.locator("#sp-inp-time-unit").inputValue(),
    "",
    `${label}: switching away from Time clears its manual input unit`,
  );
  await page.getByRole("button", { name: "Local Sensor", exact: true }).click();
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  assert.strictEqual(
    await page.locator("#sp-inp-sensor-type").count(),
    0,
    `${label}: Local Sensor keeps its existing configuration controls`,
  );
  assert(
    await page.getByRole("button", { name: "Numeric", exact: true }).isVisible() &&
      await page.getByRole("button", { name: "Text", exact: true }).isVisible(),
    `${label}: Local Sensor retains its Numeric and Text mode buttons`,
  );
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  await page.waitForTimeout(100);
  assert.strictEqual(
    posts.length,
    before,
    `${label}: closing a typed new card draft before Save should not post`,
  );
  await page
    .locator(`.sp-main [data-pos="${pos}"].sp-empty-cell`)
    .waitFor({ state: "visible" });

  await page.locator(`.sp-main [data-pos="${pos}"]`).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.getByRole("button", { name: "Switch card type" }).click();
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-label").fill("New Card");
  await page.locator("#sp-inp-entity").fill("switch.new_card");
  await page.getByRole("button", { name: "Save" }).click();
  await page
    .locator(`.sp-main [data-pos="${pos}"][data-slot]`)
    .waitFor({ state: "visible" });
  const slot = await page
    .locator(`.sp-main [data-pos="${pos}"]`)
    .getAttribute("data-slot");
  await waitForPost(
    posts,
    { domain: "text", name: "button_order", action: "set" },
    `${label}: saving new card posts button order`,
    before,
  );
  await waitForAnyPost(
    posts,
    [
      { domain: "text", name: `button_${slot}_config`, action: "set" },
      { domain: "text", name: `Button ${slot} Config`, action: "set" },
    ],
    `${label}: saving new card posts card config`,
    before,
  );
}

async function assertNewMediaCardDefaults(page, posts, label, mediaCoverArtSupported) {
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  if ((await emptyCell.count()) === 0) return;

  const before = posts.length;
  const pos = await emptyCell.getAttribute("data-pos");
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.getByRole("button", { name: "Media card type" }).click();
  await page.locator("#sp-inp-media-mode").waitFor({ state: "visible" });

  assert.strictEqual(
    await page.locator("#sp-inp-media-mode").inputValue(),
    mediaCoverArtSupported ? "cover_art" : "play_pause",
    `${label}: a new Media card should default to an available mode`,
  );
  if (mediaCoverArtSupported) {
    await page.locator("#sp-inp-media-mode").selectOption("play_pause");
    assert.strictEqual(
      await page.locator("#sp-inp-label").inputValue(),
      "Play/Pause",
      `${label}: leaving Cover Art should refresh the generated label`,
    );
  }

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });

  await page.locator(`.sp-main [data-pos="${pos}"].sp-empty-cell`).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.getByRole("button", { name: "Media card type" }).click();
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-label").fill("Custom media label");
  await page.locator("#sp-inp-media-mode").selectOption("play_pause");
  assert.strictEqual(
    await page.locator("#sp-inp-label").inputValue(),
    "Custom media label",
    `${label}: changing Media mode preserves its custom label`,
  );
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  assert.strictEqual(
    posts.length,
    before,
    `${label}: checking new Media card defaults should not post a card`,
  );
}

function boxSelectedSlots(page) {
  return page.locator(".sp-main .sp-btn.sp-selected").evaluateAll(cards =>
    cards.map(card => Number(card.dataset.slot)));
}

async function dragSelectionBox(page, fromSlot, toSlot, startAt = "top") {
  // Read the bounds together because device updates can replace the card elements.
  const points = await page.waitForFunction(({ fromSlot, toSlot, startAt }) => {
    const wrap = document.querySelector(".sp-wrap")?.getBoundingClientRect();
    const from = document.querySelector(`.sp-main [data-slot="${fromSlot}"]`)?.getBoundingClientRect();
    const to = document.querySelector(`.sp-main [data-slot="${toSlot}"]`)?.getBoundingClientRect();
    if (!wrap?.height || !from?.height || !to?.height) return null;
    const start = [from.x + from.width * 0.75, wrap.top + 8];
    if (startAt === "gap") {
      start[0] = (from.right + to.left) / 2;
      start[1] = from.top + from.height * 0.25;
    } else if (startAt === "left margin") {
      start[0] = wrap.left / 2;
    } else if (startAt === "right margin") {
      start[0] = (wrap.right + document.documentElement.clientWidth) / 2;
    }
    return { start, end: [to.x + to.width * 0.25, to.y + to.height * 0.5] };
  }, { fromSlot, toSlot, startAt });
  const { start, end } = await points.jsonValue();
  await points.dispose();
  await page.mouse.move(...start);
  await page.mouse.down();
  await page.mouse.move(...end, { steps: 8 });
  await page.locator(".sp-selection-box").waitFor();
}

async function assertCardBoxSelection(page, label) {
  const box = page.locator(".sp-selection-box");
  assert.deepStrictEqual(await boxSelectedSlots(page), [1], `${label}: starting selection`);
  await dragSelectionBox(page, 2, 1);
  assert.deepStrictEqual(await boxSelectedSlots(page), [1, 2], `${label}: cards highlight before release`);
  await page.keyboard.press("Escape");
  await page.mouse.up();
  assert.strictEqual(await box.count(), 0);
  assert.deepStrictEqual(await boxSelectedSlots(page), [1], `${label}: Escape restores the previous selection`);

  await dragSelectionBox(page, 1, 2, "gap");
  await page.mouse.up();
  assert.deepStrictEqual(await boxSelectedSlots(page), [2], `${label}: drag from a gap replaces the selection`);

  await page.keyboard.down("Shift");
  await dragSelectionBox(page, 1, 1);
  await page.mouse.up();
  await page.keyboard.up("Shift");
  assert.deepStrictEqual(await boxSelectedSlots(page), [1, 2], `${label}: Shift adds to the selection`);

  const toggleKey = process.platform === "darwin" ? "Meta" : "Control";
  await page.keyboard.down(toggleKey);
  await dragSelectionBox(page, 1, 1);
  await page.mouse.up();
  await page.keyboard.up(toggleKey);
  assert.deepStrictEqual(await boxSelectedSlots(page), [2], `${label}: Command or Ctrl toggles cards in the box`);

  const viewport = page.viewportSize();
  await page.setViewportSize({ ...viewport, width: 1440 });
  for (const [margin, slot] of [["left margin", 1], ["right margin", 2]]) {
    await dragSelectionBox(page, slot, slot, margin);
    await page.mouse.up();
    assert((await boxSelectedSlots(page)).includes(slot), `${label}: drag from the ${margin} selects the card`);
    assert.strictEqual(await page.evaluate(() => window.getSelection().toString()), "",
      `${label}: drag from the ${margin} leaves no selected text`);
  }
  await page.setViewportSize(viewport);

  await dragSelectionBox(page, 2, 1);
  await page.mouse.up();
  assert.deepStrictEqual(await boxSelectedSlots(page), [1, 2], `${label}: drag commits the selection`);
  assert.strictEqual(await box.count(), 0);
  assert.strictEqual(await page.locator(".sp-selection-label").textContent(), "2 cards selected");
}

async function assertContextColourPicker(browser, testCase) {
  for (const native of [false, true]) {
    const fixture = nativeConfigState(testCase.slug);
    fixture.maxRecordBodyBytes = 4096;
    fixture.document.buttons[1] += ";;;;;card_active_color=custom,card_on_color=FFFFFF";
    const legacyTextState = {};
    const context = await browser.newContext({ viewport: testCase.viewport });
    await installRoutes(context, testCase.slug, { nativeState: native ? fixture : null, legacyTextState });
    const page = await context.newPage();
    await page.addInitScript(() => { window.__ESPCONTROL_TEST_HOOKS__ = {}; });
    const errors = [];
    const configurationWrites = [];
    page.on("pageerror", error => errors.push(error.message));
    page.on("request", request => {
      const url = new URL(request.url());
      if ((request.method() === "POST" && url.pathname.startsWith("/text/")) ||
          (request.method() === "PUT" && url.pathname === "/api/v1/config")) configurationWrites.push(request.url());
    });
    await installFakeEventSource(page);
    const label = `${testCase.name}/${native ? "native" : "legacy"}`;
    const storedButton = slot => native ? fixture.document.buttons[slot] : legacyTextState[`button_${slot}_config`];
    const subpageChunkNames = ["subpage_3_config", "subpage_3_config_ext", ...Array.from({ length: 6 }, (_, i) => `subpage_3_config_ext_${i + 2}`)];
    const storedSubpage = () => native ? fixture.document.subpages[3] : subpageChunkNames.map(name => legacyTextState[name] || "").join("");
    const waitForSaved = async predicate => {
      const deadline = Date.now() + 10000;
      while (!predicate() && Date.now() < deadline) await new Promise(resolve => setTimeout(resolve, 25));
      assert(predicate(), `${label}: colour change persisted`);
    };
    const waitForWrites = () => page.evaluate(async () => {
      await window.__ESPCONTROL_TEST_HOOKS__.config.postQueueIdle();
    });
    const card = slot => page.locator(`.sp-main [data-slot="${slot}"]`);
    const menu = page.locator(".sp-ctx-menu");
    const openPicker = async target => {
      await target.click({ button: "right" });
      const trigger = menu.getByRole("button", { name: "Change Colour", exact: true });
      await trigger.hover();
      await menu.getByRole("group", { name: "Card colour presets", exact: true }).waitFor();
      assert.strictEqual(await trigger.getAttribute("aria-expanded"), "true");
      assert.strictEqual(await trigger.locator(".mdi-palette").count(), 1, `${label}: Change Colour uses the palette icon`);
      assert.strictEqual(await menu.getByText(/^Card Colours?$/, { exact: true }).count(), 0,
        `${label}: the colour panel has no redundant title`);
      assert(await trigger.evaluate(el => !["none", "normal", '""'].includes(getComputedStyle(el, "::after").content)),
        `${label}: Change Colour shows a submenu chevron`);
      assert(await menu.locator(":scope > .sp-ctx-item").count() > 0,
        `${label}: the original menu remains alongside the palette`);
      assert.strictEqual(await page.locator(".sp-settings-overlay.sp-visible").count(), 0,
        `${label}: quick colour picker does not open card settings`);
    };
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      await seedNativeDocument(page, fixture);
      await openPicker(card(1));
      const submenu = menu.locator(".sp-ctx-submenu");
      const trigger = menu.getByRole("button", { name: "Change Colour", exact: true });
      let menuBounds = await menu.boundingBox();
      let paletteBounds = await submenu.boundingBox();
      assert(paletteBounds.x >= menuBounds.x + menuBounds.width - 1,
        `${label}: the palette pops out to the right when space allows`);
      await menu.getByText("Duplicate", { exact: true }).hover();
      await submenu.waitFor({ state: "hidden" });
      assert.strictEqual(await submenu.isVisible(), false, `${label}: leaving the row closes its submenu`);
      await trigger.click();
      assert(await submenu.isVisible(), `${label}: clicking also opens the submenu`);
      await trigger.focus();
      await page.keyboard.press("ArrowRight");
      assert(await submenu.locator("button").first().evaluate(el => el === document.activeElement),
        `${label}: keyboard navigation enters the palette`);
      await page.keyboard.press("ArrowLeft");
      assert.strictEqual(await submenu.isVisible(), false);
      assert(await trigger.evaluate(el => el === document.activeElement));
      await trigger.click();
      await menu.locator('[data-color="6036B2"]').click();
      await waitForSaved(() => storedButton(1)?.includes("card_off_color=6036B2"));
      assert(storedButton(1).includes("card_on_color=FFFFFF"), `${label}: separate active colour survives`);
      await openPicker(card(1));
      assert.strictEqual(await menu.locator('[data-color="6036B2"]').getAttribute("aria-pressed"), "true");
      const picker = menu.getByLabel("Choose custom colour");
      await picker.dispatchEvent("click");
      assert.strictEqual(await menu.count(), 1, `${label}: native picker stays attached after click`);
      await picker.fill("#123abc");
      await waitForSaved(() => storedButton(1)?.includes("card_off_color=123ABC"));
      await openPicker(card(1));
      assert.strictEqual(await menu.locator(".sp-card-color-custom").getAttribute("data-selected"), "true");
      if (process.env.ESPCONTROL_CONTEXT_COLOUR_SCREENSHOT && native) {
        await page.screenshot({ path: process.env.ESPCONTROL_CONTEXT_COLOUR_SCREENSHOT });
      }
      await menu.getByText("Reset Colour", { exact: true }).click();
      await waitForSaved(() => !storedButton(1)?.includes("card_off_color="));
      assert(storedButton(1).includes("card_on_color=FFFFFF"));

      await assertCardBoxSelection(page, label);
      await openPicker(card(1));
      assert.strictEqual(await menu.locator('.sp-card-color-preset[aria-pressed="true"]').count(), 0,
        `${label}: mixed card backgrounds leave all presets unselected`);
      await menu.locator('[data-color="64AD54"]').click();
      await waitForSaved(() => [1, 2].every(slot => storedButton(slot)?.includes("card_off_color=64AD54")));
      assert(storedButton(2).includes("sensor.energy"), `${label}: bulk recolour keeps card configuration`);
      if (testCase.slots >= 10) {
        await card(1).click({ button: "right" });
        await menu.getByText("Duplicate 2 Cards", { exact: true }).click();
        const copies = await boxSelectedSlots(page);
        assert.strictEqual(copies.length, 2, `${label}: duplicate selects both copies`);
        assert(copies.every(slot => slot > 6), `${label}: duplicates receive unused slots`);
        await waitForSaved(() => copies.every(slot => storedButton(slot)?.includes("card_off_color=64AD54")));
        assert(copies.some(slot => storedButton(slot).includes("light.kitchen")));
        assert(copies.some(slot => storedButton(slot).includes("sensor.energy")));
        assert(await card(1).isVisible() && await card(2).isVisible(), `${label}: both originals remain visible`);
      }
      await page.locator(".sp-brand").click();
      await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
      await page.locator(".sp-back-btn").waitFor();
      await dragSelectionBox(page, -2, 1);
      assert.deepStrictEqual(await boxSelectedSlots(page), [1], `${label}: box selects the subpage card and skips Back`);
      await page.mouse.up();
      assert.deepStrictEqual(await boxSelectedSlots(page), [1], `${label}: subpage selection commits`);
      await openPicker(card(1));
      await menu.locator('[data-color="DA5125"]').click();
      await waitForSaved(() => storedSubpage()?.includes("card_off_color=DA5125"));
      if (testCase.slots >= 10) {
        await card(1).click({ button: "right" });
        await menu.getByText("Duplicate", { exact: true }).click();
        await waitForSaved(() => storedSubpage()?.match(/light\.kitchen/g)?.length === 2);
        await card(1).click({ modifiers: ["ControlOrMeta"] });
        await card(1).click({ button: "right" });
        await menu.getByText("Duplicate 2 Cards", { exact: true }).click();
        assert.deepStrictEqual((await boxSelectedSlots(page)).sort(), [3, 4], `${label}: both subpage copies are selected`);
        await waitForSaved(() => storedSubpage()?.match(/card_off_color=DA5125/g)?.length === 4);
      }
      await page.locator(".sp-brand").click();
      await openPicker(page.locator(".sp-back-btn"));
      await menu.locator('[data-color="3C64DE"]').click();
      await waitForSaved(() => storedSubpage()?.includes(":3C64DE"));
      await openPicker(page.locator(".sp-back-btn"));
      await menu.getByText("Reset Colour", { exact: true }).click();
      await waitForSaved(() => !storedSubpage()?.includes(":3C64DE"));
      await page.locator(".sp-back-btn .sp-back-hit").click();
      await card(1).click({ button: "right" });
      await menu.getByText("Change Colour", { exact: true }).click();
      await page.keyboard.press("Escape");
      assert.strictEqual(await menu.count(), 0, `${label}: Escape dismisses the picker`);
      await openPicker(card(1));
      await page.locator(".sp-brand").click();
      assert.strictEqual(await menu.count(), 0, `${label}: clicking outside dismisses the picker`);
      await card(1).evaluate((el, viewport) => el.dispatchEvent(new MouseEvent("contextmenu", {
        bubbles: true, cancelable: true, clientX: viewport.width - 5, clientY: viewport.height - 5,
      })), testCase.viewport);
      await trigger.hover();
      menuBounds = await menu.boundingBox();
      paletteBounds = await submenu.boundingBox();
      assert(paletteBounds.x + paletteBounds.width <= menuBounds.x + 1,
        `${label}: the submenu flips left near the right edge`);
      assert(paletteBounds.x >= 4 && paletteBounds.y >= 4 &&
        paletteBounds.x + paletteBounds.width <= testCase.viewport.width - 4 &&
        paletteBounds.y + paletteBounds.height <= testCase.viewport.height - 4,
        `${label}: the complete palette remains within the viewport`);
      await submenu.locator('[data-color="6036B2"]').hover();
      assert(await submenu.isVisible(), `${label}: moving across to the palette keeps it open`);
      await page.keyboard.press("Escape");
      const chunkCount = readManifest().devices[testCase.slug].firmware.package.subpageConfigChunks || 8;
      const subpageByteLimit = native ? fixture.maxRecordBodyBytes - 1 : chunkCount * 255;
      const subpageLimits = await page.evaluate(({ byteLimit, native }) => {
        const codec = window.__ESPCONTROL_TEST_HOOKS__.config;
        return ["card", "back", "both"].flatMap(target => [0, 1].map(overflow => {
          const original = codec.parseSubpageConfig("~B,1|,light.kitchen,Capacity,Lightbulb,Lightbulb");
          codec.buildSubpageGrid(original);
          const proposed = { ...original, buttons: original.buttons.map(button => ({ ...button, label: "" })) };
          if (target !== "back") proposed.buttons[0].options = "card_off_color=6036B2";
          if (target !== "card") proposed.backColor = "6036B2";
          proposed.order = codec.serializeSubpageGrid(proposed);
          const labelBytes = byteLimit + overflow - new TextEncoder().encode(codec.serializeSubpageConfig(proposed)).length;
          proposed.buttons[0].label = native
            ? "é".repeat(Math.floor(labelBytes / 2)) + "L".repeat(labelBytes % 2)
            : "L".repeat(labelBytes);
          original.buttons[0].label = proposed.buttons[0].label;
          return { target, overflow, before: codec.serializeSubpageConfig(original), after: codec.serializeSubpageConfig(proposed) };
        }));
      }, { byteLimit: subpageByteLimit, native });
      async function seedSubpage(full) {
        await page.evaluate(({ full, chunkCount, names, native }) => {
          const chunks = native ? [full] : window.__ESPCONTROL_TEST_HOOKS__.config.splitSubpageConfigChunks(full, chunkCount, 255);
          window.__seedEspState(names.map((name, index) => ({ id: "text-" + name, state: chunks[index] || "" })));
        }, { full, chunkCount, names: subpageChunkNames, native });
      }
      await seedSubpage(storedSubpage());
      for (const limit of subpageLimits) {
        assert(Buffer.byteLength(limit.before) <= subpageByteLimit);
        assert.strictEqual(Buffer.byteLength(limit.after), subpageByteLimit + limit.overflow);
        fixture.document.subpages[3] = limit.before;
        await seedSubpage(limit.before);
        await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
        const back = page.locator(".sp-back-btn");
        await back.waitFor();
        if (limit.target === "both") {
          const bounds = await back.boundingBox();
          await back.click({ position: { x: bounds.width - 12, y: 12 } });
          await card(1).click({ modifiers: ["ControlOrMeta"] });
        }
        const originals = await Promise.all([back, card(1)].map(el => el.evaluate(el => el.style.backgroundColor)));
        await waitForWrites();
        const writesBefore = configurationWrites.length;
        await openPicker(limit.target === "back" ? back : card(1));
        await menu.locator('[data-color="6036B2"]').click();
        if (!limit.overflow) {
          await waitForSaved(() => storedSubpage() === limit.after);
          // Acknowledge the saved chunks before seeding the next device state.
          await seedSubpage(limit.after);
        } else {
          await page.getByText("Subpage is too large to save. Shorten labels or entity IDs.", { exact: true })
            .waitFor({ state: "visible", timeout: 2000 });
          await page.waitForTimeout(500);
          assert.strictEqual(configurationWrites.length, writesBefore, `${label}: oversized ${limit.target} subpage recolouring sends no write`);
          assert.deepStrictEqual(await Promise.all([back, card(1)].map(el => el.evaluate(el => el.style.backgroundColor))), originals,
            `${label}: oversized ${limit.target} subpage recolouring leaves card and Back colours unchanged`);
          await openPicker(limit.target === "back" ? back : card(1));
          assert.strictEqual(await menu.locator('[data-color="6036B2"]').getAttribute("aria-pressed"), "false",
            `${label}: rejected subpage colours do not change local settings`);
          await page.keyboard.press("Escape");
        }
        await page.locator(".sp-brand").click();
        await page.locator(".sp-back-btn .sp-back-hit").click();
      }
      const buttonByteLimit = native ? fixture.maxRecordBodyBytes - 1 : 255;
      const limitConfigs = await page.evaluate(byteLimit => {
        const codec = window.__ESPCONTROL_TEST_HOOKS__.config;
        return [byteLimit, byteLimit + 1].map(length => {
          const button = codec.parseButtonConfig("light.kitchen;Large;Lightbulb;Lightbulb");
          button.options = "card_off_color=6036B2";
          const labelBytes = length - new TextEncoder().encode(codec.serializeButtonConfig({ ...button, label: "" })).length;
          button.label = "é".repeat(Math.floor(labelBytes / 2)) + "L".repeat(labelBytes % 2);
          return {
            before: codec.serializeButtonConfig({ ...button, options: "" }),
            after: codec.serializeButtonConfig(button),
          };
        });
      }, buttonByteLimit);
      assert.strictEqual(Buffer.byteLength(limitConfigs[0].after), buttonByteLimit);
      assert.strictEqual(Buffer.byteLength(limitConfigs[1].after), buttonByteLimit + 1);
      for (const [index, limitConfig] of limitConfigs.entries()) {
        fixture.document.buttons[1] = limitConfig.before;
        await seedNativeDocument(page, fixture);
        await page.locator(".sp-brand").click();
        const originalBackground = await card(1).evaluate(el => el.style.backgroundColor);
        await waitForWrites();
        const writesBefore = configurationWrites.length;
        await openPicker(card(1));
        await menu.locator('[data-color="6036B2"]').click();
        if (index === 0) {
          await waitForSaved(() => storedButton(1) === limitConfig.after);
        } else {
          await page.getByText("Card settings are too large to save. Shorten confirmation text, labels, or entity IDs.", { exact: true })
            .waitFor({ state: "visible", timeout: 2000 });
          // Allow the normal save debounce to pass before asserting no request was queued.
          await page.waitForTimeout(500);
          assert.strictEqual(configurationWrites.length, writesBefore, `${label}: an oversized colour change sends no write`);
          assert.strictEqual(await card(1).evaluate(el => el.style.backgroundColor), originalBackground,
            `${label}: a rejected colour does not change the preview`);
          await openPicker(card(1));
          assert.strictEqual(await menu.locator('[data-color="6036B2"]').getAttribute("aria-pressed"), "false",
            `${label}: a rejected colour does not change local card settings`);
          await page.keyboard.press("Escape");
        }
      }
      // The first selected card fits; the later card would exceed the limit.
      fixture.document.buttons[1] = BUTTON_FIXTURES[0];
      fixture.document.buttons[2] = limitConfigs[1].before;
      await seedNativeDocument(page, fixture);
      await page.locator(".sp-brand").click();
      await card(1).click({ position: { x: 12, y: 12 } });
      await card(2).click({ modifiers: ["ControlOrMeta"] });
      const originalBackgrounds = await Promise.all([1, 2].map(slot => card(slot).evaluate(el => el.style.backgroundColor)));
      await waitForWrites();
      const writesBeforeBulk = configurationWrites.length;
      await openPicker(card(1));
      await menu.locator('[data-color="6036B2"]').click();
      await page.getByText("Card settings are too large to save. Shorten confirmation text, labels, or entity IDs.", { exact: true })
        .waitFor({ state: "visible", timeout: 2000 });
      await page.waitForTimeout(500);
      assert.strictEqual(configurationWrites.length, writesBeforeBulk, `${label}: oversized bulk recolouring sends no partial write`);
      assert.deepStrictEqual(await Promise.all([1, 2].map(slot => card(slot).evaluate(el => el.style.backgroundColor))), originalBackgrounds,
        `${label}: oversized bulk recolouring leaves every selected card unchanged`);
      await page.locator(".sp-brand").click();
      for (const type of ["image", "wifi_qr_card"]) {
        await page.evaluate(type => window.__seedEspState([
          { id: "text-button_1_config", state: `camera.garden;Fixed Background;Auto;Auto;;;${type}` },
        ]), type);
        await card(1).click({ button: "right" });
        assert.strictEqual(await menu.getByText("Change Colour", { exact: true }).count(), 0,
          `${label}: ${type} keeps its fixed background`);
        await page.keyboard.press("Escape");
      }
      await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
      const back = page.locator(".sp-back-btn");
      const backWidth = (await back.boundingBox()).width;
      await back.click({ position: { x: backWidth - 12, y: 12 } });
      assert.deepStrictEqual(await boxSelectedSlots(page), [-2], `${label}: Back is selected`);
      await page.keyboard.press("Delete");
      assert(await back.isVisible(), `${label}: Delete preserves the Back card`);

      await card(1).click({ position: { x: 12, y: 12 } });
      await card(1).locator(".sp-editable-title").click();
      const name = card(1).getByRole("textbox", { name: "Card name" });
      await name.fill("Kitchen");
      await name.evaluate(input => input.setSelectionRange(input.value.length, input.value.length));
      await page.keyboard.press("Backspace");
      assert.strictEqual(await name.inputValue(), "Kitche", `${label}: Backspace still edits the card name`);
      await page.keyboard.press("Escape");
      assert.deepStrictEqual(await boxSelectedSlots(page), [1], `${label}: the card stays selected after editing`);
      await page.keyboard.press("Backspace");
      await card(1).waitFor({ state: "detached" });
      await waitForSaved(() => !storedSubpage()?.includes("light.kitchen"));
      await back.locator(".sp-back-hit").click();

      await dragSelectionBox(page, 2, 1);
      await page.mouse.up();
      assert.deepStrictEqual(await boxSelectedSlots(page), [1, 2], `${label}: two Home cards are selected`);
      await page.keyboard.press("Delete");
      await Promise.all([1, 2].map(slot => card(slot).waitFor({ state: "detached" })));
      await waitForSaved(() => {
        const order = native ? fixture.document.settings.button_order : legacyTextState.button_order;
        const slots = (order || "").split(",").map(value => parseInt(value, 10));
        return slots.includes(3) && !slots.includes(1) && !slots.includes(2);
      });
      assert(await card(3).isVisible(), `${label}: Delete leaves unselected cards in place`);
      assert.deepStrictEqual(errors, [], `${label}: colour menu has no browser errors`);
    } catch (error) {
      console.error(`${label}: browser errors`, errors);
      throw error;
    } finally { await context.close(); }
  }
}

async function assertCardActiveColourControls(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  const card = page.locator('.sp-main [data-slot="1"]');
  await card.click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.getByRole("button", { name: "Background", exact: true }).click();
  const controls = page.locator(".sp-card-color-editor");
  const tabs = controls.getByRole("group", { name: "Active state colour", exact: true });
  const background = controls.getByRole("group", { name: "Card colour presets", exact: true });
  const active = controls.getByRole("group", { name: "Active state colour presets", exact: true });
  assert.deepStrictEqual(await tabs.locator("button").allTextContents(), ["Matching", "Global", "Custom"]);
  assert.strictEqual(await active.isVisible(), false, `${label}: Matching hides the active picker`);
  const before = posts.length;
  await background.locator('[data-color="6036B2"]').click();
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#A086D1");
  await tabs.getByRole("button", { name: "Global", exact: true }).click();
  assert.strictEqual(await active.isVisible(), false, `${label}: Global hides the active picker`);
  const themePicker = page.locator('#sp-set-on-color input[type="color"]');
  const themeColor = (await themePicker.inputValue()).slice(1).toUpperCase();
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#" + themeColor);
  await tabs.getByRole("button", { name: "Custom", exact: true }).click();
  assert(await active.isVisible(), `${label}: Custom shows another picker`);
  assert.strictEqual(await active.locator('[data-color="A086D1"]').getAttribute("aria-pressed"), "true",
    `${label}: entering Custom from Global starts with Matching's shade selected`);
  await background.locator('[data-color="64AD54"]').click();
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#A2CE98",
    `${label}: Custom follows the background until an alternative is chosen`);
  assert.strictEqual(await active.locator('[data-color="A2CE98"]').getAttribute("aria-pressed"), "true");
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
  await card.click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.getByRole("button", { name: "Background", exact: true }).click();
  await background.locator('[data-color="6036B2"]').click();
  assert.strictEqual(await active.locator('[data-color="A086D1"]').getAttribute("aria-pressed"), "true",
    `${label}: automatic matching survives saving and reopening Custom`);
  const afterDefaultSave = posts.length;
  const backgroundPresets = await background.locator("button[data-color]").evaluateAll(buttons => buttons.map(button => button.dataset.color));
  const activePresets = await active.locator("button[data-color]").evaluateAll(buttons => buttons.map(button => button.dataset.color));
  assert.deepStrictEqual(activePresets, backgroundPresets.map(activeCardColor),
    `${label}: active presets use Matching's shades`);
  await active.locator('[data-color="FFBA66"]').click();
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#FFBA66",
    `${label}: selecting a matching swatch uses its displayed colour`);
  assert.strictEqual(await active.locator('[data-color="FFBA66"]').getAttribute("aria-pressed"), "true");
  assert.strictEqual(await active.locator(".sp-card-color-custom").getAttribute("data-selected"), "false");
  await active.locator('input[type="color"]').fill("#ffffff");
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#FFFFFF");
  const customSwatch = active.locator(".sp-card-color-custom");
  assert.strictEqual(await customSwatch.evaluate(el => getComputedStyle(el).borderTopStyle), "solid",
    `${label}: a picked custom colour has no dotted border`);
  await active.locator('[data-color="FFBA66"]').click();
  assert.strictEqual(await customSwatch.getAttribute("data-selected"), "false");
  assert.strictEqual(await customSwatch.evaluate(el => getComputedStyle(el).backgroundColor), "rgb(255, 255, 255)",
    `${label}: picking a preset retains the custom swatch's colour`);
  assert.strictEqual(await active.locator('input[type="color"]').inputValue(), "#ffffff");
  assert.strictEqual(await customSwatch.evaluate(el => getComputedStyle(el).borderTopStyle), "solid");
  await active.locator('input[type="color"]').dispatchEvent("click");
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#FFFFFF",
    `${label}: the retained custom colour can be selected again`);
  await background.locator('[data-color="212121"]').click();
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#FFFFFF",
    `${label}: changing the background retains a separate active colour`);
  for (const mode of ["Matching", "Global"]) {
    await tabs.getByRole("button", { name: mode, exact: true }).click();
    await tabs.getByRole("button", { name: "Custom", exact: true }).click();
    assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#FFFFFF",
      `${label}: returning from ${mode} restores the draft custom colour in the preview`);
    assert.strictEqual(await active.locator('input[type="color"]').inputValue(), "#ffffff");
  }
  assert(posts.length > before, `${label}: saving the matching default persists the draft`);
  assert.strictEqual(posts.length, afterDefaultSave, `${label}: colour edits stay in the draft until Save`);
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
  await card.click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.getByRole("button", { name: "Background", exact: true }).click();
  assert.strictEqual(await tabs.getByRole("button", { name: "Custom", exact: true }).getAttribute("aria-pressed"), "true");
  assert.strictEqual(await active.locator('input[type="color"]').inputValue(), "#ffffff");
  if (process.env.ESPCONTROL_ACTIVE_COLOUR_SCREENSHOT) {
    await page.screenshot({ path: process.env.ESPCONTROL_ACTIVE_COLOUR_SCREENSHOT, fullPage: true });
  }
  await page.getByRole("button", { name: "Reset colours to defaults", exact: true }).click();
  assert.strictEqual(await active.isVisible(), false);
  assert.strictEqual(await tabs.getByRole("button", { name: "Matching", exact: true }).getAttribute("aria-pressed"), "true");
  await background.locator('[data-color="6036B2"]').click();
  await tabs.getByRole("button", { name: "Custom", exact: true }).click();
  assert.strictEqual(await card.evaluate(el => el.style.getPropertyValue("--card-active-color")), "#A086D1",
    `${label}: reset discards the draft custom colour`);
  await page.getByRole("button", { name: "Reset colours to defaults", exact: true }).click();
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
}

async function assertAllCardSettingsGrouped(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  if ((await emptyCell.count()) === 0) return;
  const before = posts.length;
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");

  async function assertGrouped(context) {
    const result = await page.evaluate(() => {
      const panel = document.querySelector(".sp-settings-modal .sp-panel");
      if (!panel) return null;
      const direct = Array.from(panel.children).filter(
        (child) => !child.classList.contains("sp-btn-row"),
      );
      const ungrouped = direct
        .filter(
          (child) =>
            !child.classList.contains("sp-disclosure") &&
            !child.hasAttribute("data-sp-card-primary"),
        )
        .map((child) => ({
          className: child.className,
          text: String(child.textContent || "").trim().slice(0, 80),
        }));
      const primaryKinds = direct
        .map((child) => child.getAttribute("data-sp-card-primary"))
        .filter(Boolean);
      const cardSettings = direct.find((child) => {
        if (!child.classList.contains("sp-disclosure")) return false;
        const button = child.querySelector(".sp-disclosure-button");
        const heading = button && button.firstElementChild;
        return String((heading && heading.textContent) || "").trim() === "Card Settings";
      });
      return {
        ungrouped,
        primaryKinds,
        cardSettingsOpen:
          !!cardSettings && cardSettings.classList.contains("sp-open"),
      };
    });
    assert(result, `${label}: ${context} should render a settings panel`);
    assert.deepStrictEqual(
      result.ungrouped,
      [],
      `${label}: ${context} should not leave controls outside a group`,
    );
    assert.strictEqual(
      result.primaryKinds.filter((kind) => kind === "card").length,
      0,
      `${label}: ${context} should not show a redundant Card field`,
    );
    assert(
      result.primaryKinds.every((kind) =>
        ["type", "name", "entity"].includes(kind),
      ),
      `${label}: ${context} should only expose Type, Name, and Entity primary fields`,
    );
    for (const kind of ["type", "name", "entity"]) {
      assert(
        result.primaryKinds.filter((value) => value === kind).length <= 1,
        `${label}: ${context} should expose at most one ${kind} field outside groups`,
      );
    }
    assert.strictEqual(
      result.cardSettingsOpen,
      false,
      `${label}: ${context} Card Settings should start collapsed`,
    );
  }

  const cardSettings = page.locator(".sp-settings-modal .sp-panel > .sp-disclosure").filter({
    has: page.locator(':scope > .sp-disclosure-button > span:first-child:text-is("Card Settings")'),
  });

  const cardOptions = await page
    .locator(".sp-card-type-option:not([disabled])")
    .evaluateAll((options) =>
      options.map((option) => ({ value: option.getAttribute("data-card-type"), label: option.querySelector(".sp-card-type-title").textContent })),
    );
  for (const [index, cardOption] of cardOptions.entries()) {
    if (index > 0) {
      await page.locator(".sp-settings-close").click();
      await emptyCell.click();
    }
    await page.locator(`.sp-card-type-option[data-card-type="${cardOption.value}"]`).click();
    assert.strictEqual(
      await page.locator(".sp-settings-modal .sp-section-title").textContent(),
      cardOption.label,
      `${label}: ${cardOption.label} uses its card name as the editor heading`,
    );
    await assertGrouped(cardOption.label);

    if (cardOption.value === "wifi_qr") {
      const name = page.locator('.sp-settings-modal .sp-panel > [data-sp-card-primary="name"]');
      assert(await name.isVisible(), `${label}: Wifi Name should be outside Card Settings`);
      assert.strictEqual(await name.locator("label").textContent(), "Name");
      assert.strictEqual(
        await name.evaluate((field) => field.previousElementSibling.getAttribute("data-sp-card-primary")),
        "type",
        `${label}: Wifi Name should immediately follow Type`,
      );

    }

    if (cardOption.value === "screen_lock") {
      assert.strictEqual(
        await page.locator("#sp-inp-entity").count(),
        0,
        `${label}: Screen Lock should not show an unused Entity field`,
      );
      assert.strictEqual(
        await cardSettings.count(),
        1,
        `${label}: ${cardOption.label} groups its supporting detail in Card Settings`,
      );
      assert.strictEqual(await cardSettings.locator("#sp-inp-screen-lock-show-status").count(), 1);
    }

    if (cardOption.value === "weather") {
      assert.strictEqual(
        await cardSettings.count(),
        1,
        `${label}: ${cardOption.label} groups its supporting detail in Card Settings`,
      );
      assert.strictEqual(await cardSettings.locator("#sp-inp-supporting-information").count(), 1);
    }

    const primaryType = page.locator('.sp-settings-modal .sp-panel > [data-sp-card-primary="type"]');
    const typeSelect = primaryType.locator(cardOption.value === "weather" ? "#sp-inp-weather-display" : "select");
    if ((await typeSelect.count()) > 0) {
      if (cardOption.value === "fan_speed") {
        assert.deepStrictEqual(
          await typeSelect.locator("option").evaluateAll((options) =>
            options.map((option) => option.textContent),
          ),
          ["All Controls", "Switch", "Speed", "Oscillation", "Direction", "Preset"],
          `${label}: Fans should label the complete fan modal All Controls`,
        );
      }
      const typeOptions = await typeSelect
        .locator("option:not([disabled])")
        .evaluateAll((options) => options.map((option) => option.value));
      for (const typeValue of typeOptions) {
        await typeSelect.selectOption(typeValue);
        await assertGrouped(`${cardOption.label} / ${typeValue || "default"}`);
        if (cardOption.value === "weather" && typeValue === "radar") {
          assert.strictEqual(await cardSettings.count(), 1, `${label}: Radar groups its image options in Card Settings`);
          assert.strictEqual(await cardSettings.locator('[id$="-image-label-toggle"]').count(), 1,
            `${label}: Radar Card Settings should include Show Label`);
        } else if (cardOption.value === "weather" && typeValue) {
          assert.strictEqual(
            await cardSettings.count(),
            0,
            `${label}: Weather ${typeValue} should omit empty Card Settings`,
          );
        }
      }
    }

    const typeButtons = page.locator(
      '.sp-settings-modal .sp-panel > [data-sp-card-primary="type"] button',
    );
    const typeButtonCount = await typeButtons.count();
    for (let index = 0; index < typeButtonCount; index += 1) {
      await typeButtons.nth(index).click();
      await assertGrouped(`${cardOption.label} / type button ${index + 1}`);
    }
  }

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  assert.strictEqual(
    posts.length,
    before,
    `${label}: grouping audit should not save a card`,
  );
}

async function assertSliderActiveColours(page, label) {
  for (const theme of ["Dark", "Light"]) {
    for (const mode of ["matching", "theme", "custom"]) for (const renderWhileHidden of [false, true]) {
      const types = ["light_brightness", "fan_speed", "cover", "slider", "light_temperature"];
      const events = [
        { id: "text-button_order", state: "1,2,3,4,5" },
        { id: "text-button_on_color", state: "FFFFFF" },
        { id: "select-screen__theme_mode", state: theme, value: theme },
        ...types.map((type, index) => ({
          id: `text-button_${index + 1}_config`,
          state: `${type === "slider" && theme === "Light" ? "input_number.test" : "light.test"};${type};Lightbulb;Auto;;;${type};;card_off_color=313131,card_active_color=${mode},card_on_color=FFFFFF`,
        })),
      ];
      if (renderWhileHidden) {
        await page.getByRole("tab", { name: "Screen", exact: true }).click();
        assert.strictEqual(await page.locator("#sp-screen").isVisible(), false);
      }
      await page.evaluate(events => window.__seedEspState(events), events);
      await page.getByRole("tab", { name: "Layout" }).click();
      const cards = page.locator(".sp-main > .sp-btn");
      await cards.first().locator(".sp-slider-fill").waitFor({ state: "visible" });
      const rendered = await cards.evaluateAll(cards => cards.map(card => ({
        fill: card.style.getPropertyValue("--card-slider-fill-color"),
        fillTop: card.querySelector(".sp-slider-fill").getBoundingClientRect().top,
        fillBottom: card.querySelector(".sp-slider-fill").getBoundingClientRect().bottom,
        trackTop: card.querySelector(".sp-slider-track").getBoundingClientRect().top,
        trackBottom: card.querySelector(".sp-slider-track").getBoundingClientRect().bottom,
        sublabel: card.querySelector(".sp-card-sublabel")?.textContent,
        sublabelBelowName: card.querySelector(".sp-card-sublabel")?.getBoundingClientRect().top >
          card.querySelector(".sp-btn-label").getBoundingClientRect().bottom,
        texts: Array.from(card.querySelectorAll(".sp-btn-icon,.sp-btn-label,.sp-card-sublabel")).map(label => ({
          gradient: label.style.backgroundImage,
          clip: getComputedStyle(label).backgroundClip,
        })),
      })));
      for (const [index, card] of rendered.entries()) {
        assert.strictEqual(card.fill, mode === "matching" ? "#767676" : "#FFFFFF", `${label}: ${theme}/${types[index]}/${mode} fill`);
        const fromTop = types[index] === "cover";
        if (types[index] === "slider") {
          assert.strictEqual(card.sublabel, theme === "Light" ? "21.5" : "80%", label + ": Slider preview shows a sample value");
          assert(card.sublabelBelowName, label + ": Slider value sits below the name");
        }
        assert(Math.abs(fromTop ? card.fillTop - card.trackTop : card.fillBottom - card.trackBottom) < .1,
          `${label}: ${types[index]} fill grows from the ${fromTop ? "top" : "bottom"}`);
        if (mode !== "matching") {
          assert(card.texts.every(text => text.clip === "text" && text.gradient.includes("rgb(33, 33, 33)")),
            `${label}: ${theme}/${types[index]}/${mode}${renderWhileHidden ? " after returning from Settings" : ""} text contrasts with the pale fill`);
          assert(card.texts.every(text => text.gradient.startsWith(`linear-gradient(rgb(${fromTop ? "33, 33, 33" : "255, 255, 255"})`)),
            `${label}: ${types[index]} text contrast follows the fill direction`);
        }
      }
      if (mode === "custom" && theme === "Dark" && process.env.ESPCONTROL_SLIDER_COLOUR_SCREENSHOT) {
        await page.screenshot({ path: process.env.ESPCONTROL_SLIDER_COLOUR_SCREENSHOT, fullPage: true });
      }
    }
  }
}

async function assertFanOptionalLightSettings(page, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  if ((await emptyCell.count()) === 0) return;
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.locator('.sp-card-type-option[data-card-type="fan_speed"]').click();
  const fanType = page.locator(
    '.sp-settings-modal .sp-panel > [data-sp-card-primary="type"] select',
  );
  await fanType.selectOption("fan_control");
  await page.getByRole("button", { name: "Modal Settings" }).click();

  const lightTab = page.locator("#sp-inp-fan-tab-light");
  assert.strictEqual(
    await lightTab.isDisabled(),
    true,
    `${label}: Light tab should wait for an optional light entity`,
  );

  await page.getByRole("button", { name: "Optional Light" }).click();
  const lightEntity = page.locator("#sp-inp-fan-light-entity");
  await lightEntity.evaluate((input) => {
    input.value = "light.bedroom_fan";
    input.dispatchEvent(new Event("input", { bubbles: true }));
    input.dispatchEvent(new Event("change", { bubbles: true }));
  });
  await page.waitForFunction(() => {
    const input = document.querySelector("#sp-inp-fan-tab-light");
    return input instanceof HTMLInputElement && !input.disabled;
  });
  assert.strictEqual(
    await lightTab.isChecked(),
    true,
    `${label}: configuring a light should enable its tab automatically`,
  );
  assert.strictEqual(
    await lightTab.isDisabled(),
    false,
    `${label}: configured light tab should be editable`,
  );

  await page.getByRole("button", { name: "Move Light up" }).click();
  const orderedTabs = await page
    .locator(".sp-settings-modal .sp-light-tab-row")
    .evaluateAll((rows) => rows.map((row) => row.getAttribute("data-tab")));
  assert(
    orderedTabs.indexOf("light") < orderedTabs.indexOf("direction"),
    `${label}: Light tab should be movable with the other fan tabs`,
  );

  await page
    .locator('.sp-light-tab-row[data-tab="light"] .sp-toggle-track')
    .click();
  assert.strictEqual(
    await page.locator("#sp-inp-fan-tab-light").isChecked(),
    false,
    `${label}: configured Light tab should be disableable without clearing its entity`,
  );
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
}

async function assertInternalControlsPanel(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  if ((await emptyCell.count()) === 0) return;
  const before = posts.length;
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");

  const internalOption = page.locator(
    '.sp-card-type-option[data-card-type="internal"]:not([disabled])',
  );
  if ((await internalOption.count()) > 0) {
    await internalOption.click();
    const controlsButton = page.getByRole("button", {
      name: "Controls",
      exact: true,
    });
    const controlsPanel = controlsButton.locator("..");
    assert(
      await controlsButton.isVisible(),
      `${label}: Internal card should show a Controls panel`,
    );
    assert.strictEqual(
      await controlsButton.getAttribute("aria-expanded"),
      "false",
      `${label}: Internal Controls should start collapsed`,
    );
    assert.deepStrictEqual(
      await page
        .locator(".sp-settings-modal .sp-panel > .sp-disclosure > .sp-disclosure-button > span:first-child")
        .evaluateAll((headings) => headings.map((heading) => heading.textContent)),
      ["Controls", "Card Settings"],
      `${label}: Internal groups should preserve Controls and Card Settings order`,
    );
    assert.strictEqual(
      await page.locator("#sp-inp-internal-relay").evaluate((element) => {
        const disclosure = element.closest(".sp-disclosure");
        const heading = disclosure && disclosure.querySelector(".sp-disclosure-button > span:first-child");
        return heading && heading.textContent;
      }),
      "Controls",
      `${label}: Internal Relay should be inside Controls`,
    );
    await controlsButton.click();
    assert(
      await page.locator("#sp-inp-internal-relay").isVisible(),
      `${label}: expanding Internal Controls should reveal the relay`,
    );
    assert.strictEqual(
      await controlsPanel.getByRole("button", { name: "Switch", exact: true }).count(),
      1,
      `${label}: Internal Type should be inside Controls`,
    );
    const pushButton = controlsPanel.getByRole("button", {
      name: "Push Button",
      exact: true,
    });
    await pushButton.click();
    assert(
      (await pushButton.getAttribute("class")).includes("active"),
      `${label}: Internal Type should remain interactive inside Controls`,
    );
  }

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  assert.strictEqual(
    posts.length,
    before,
    `${label}: Internal Controls audit should not save a card`,
  );
}

async function assertWebhookSettingsPanel(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  if ((await emptyCell.count()) === 0) return;
  const before = posts.length;
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.locator('.sp-card-type-option[data-card-type="webhook"]').click();

  const webhookSettingsButton = page.getByRole("button", {
    name: "Webhook Settings",
    exact: true,
  });
  assert(
    await webhookSettingsButton.isVisible(),
    `${label}: Webhook card should show a Webhook Settings panel`,
  );
  assert.strictEqual(
    await webhookSettingsButton.getAttribute("aria-expanded"),
    "false",
    `${label}: Webhook Settings should start collapsed`,
  );
  assert.deepStrictEqual(
    await page
      .locator(".sp-settings-modal .sp-panel > .sp-disclosure > .sp-disclosure-button > span:first-child")
      .evaluateAll((headings) => headings.map((heading) => heading.textContent)),
    ["Webhook Settings", "Card Settings"],
    `${label}: Webhook groups should preserve Webhook Settings and Card Settings order`,
  );
  for (const fieldId of ["#sp-inp-webhook-method", "#sp-inp-webhook-url"]) {
    assert.strictEqual(
      await page.locator(fieldId).evaluate((element) => {
        const disclosure = element.closest(".sp-disclosure");
        const heading = disclosure && disclosure.querySelector(".sp-disclosure-button > span:first-child");
        return heading && heading.textContent;
      }),
      "Webhook Settings",
      `${label}: ${fieldId} should be inside Webhook Settings`,
    );
  }

  await webhookSettingsButton.click();
  assert(
    await page.locator("#sp-inp-webhook-headers").isVisible(),
    `${label}: Webhook Settings should contain Headers`,
  );
  await page.locator("#sp-inp-webhook-method").selectOption("POST");
  assert.strictEqual(
    await webhookSettingsButton.getAttribute("aria-expanded"),
    "false",
    `${label}: rerendered Webhook Settings should start collapsed`,
  );
  await webhookSettingsButton.click();
  assert(
    await page.locator("#sp-inp-webhook-body").isVisible(),
    `${label}: POST Body should remain inside Webhook Settings`,
  );
  assert(
    await page.locator("#sp-inp-webhook-headers").isVisible(),
    `${label}: POST Headers should remain inside Webhook Settings`,
  );

  await webhookSettingsButton.click();
  await page.getByRole("button", { name: "Save", exact: true }).click();
  assert.strictEqual(
    await webhookSettingsButton.getAttribute("aria-expanded"),
    "true",
    `${label}: missing URL validation should open Webhook Settings`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-webhook-url").getAttribute("aria-invalid"),
    "true",
    `${label}: missing webhook URL should remain visibly invalid`,
  );

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  assert.strictEqual(
    posts.length,
    before,
    `${label}: Webhook Settings audit should not save a card`,
  );
}

async function assertCoverSettingsPanels(page, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await page.locator('.sp-main [data-slot="5"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");

  const cardSettings = page.locator(".sp-settings-modal .sp-disclosure").filter({ hasText: "Card Settings" }).first();
  const modalSettings = page.locator(".sp-settings-modal .sp-disclosure").filter({ hasText: "Modal Settings" }).first();
  assert(await cardSettings.isVisible(), `${label}: cover card settings panel should render`);
  assert(await modalSettings.isVisible(), `${label}: cover modal settings panel should render`);
  assert(!(await cardSettings.getAttribute("class")).includes("sp-open"), `${label}: cover card settings panel should start collapsed`);
  assert(!(await modalSettings.getAttribute("class")).includes("sp-open"), `${label}: cover modal settings panel should start collapsed`);
  assert.strictEqual(
    await page.locator("#sp-inp-cover-interaction").evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: cover type selector should sit outside collapsible panels`
  );
  assert.strictEqual(
    await page.locator("#sp-inp-entity").evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: cover entity field should sit outside collapsible panels`
  );

  await modalSettings.locator(".sp-disclosure-button").click();
  assert(await modalSettings.getByText("Controls", { exact: true }).isVisible(), `${label}: cover modal settings panel should contain modal tab controls`);
  assert.strictEqual(
    await modalSettings.getByText("Modal Tabs", { exact: true }).count(),
    0,
    `${label}: cover modal settings panel should not show a Modal Tabs heading`
  );
  assert(
    await modalSettings.locator(".sp-light-tab-move").count() > 0,
    `${label}: cover modal settings panel should include non-drag move controls`
  );
  await page.locator("#sp-inp-cover-interaction").selectOption("toggle");
  await page.waitForFunction(() => {
    var panels = Array.from(document.querySelectorAll(".sp-settings-modal .sp-disclosure"));
    var panel = panels.find(function (item) {
      return item.textContent && item.textContent.indexOf("Modal Settings") !== -1;
    });
    return panel && getComputedStyle(panel).display === "none";
  });

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
}

async function assertCameraRefreshSettings(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  const before = posts.length;
  await page.locator(".sp-empty-cell:not(.sp-info-only-hidden)").first().click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.getByRole("button", { name: "Camera Card card type", exact: true }).click();
  await page.locator("#sp-inp-entity").fill("camera.front_door");
  await page.locator("#sp-inp-entity").dispatchEvent("change");
  await page.locator(".sp-settings-modal .sp-disclosure").filter({ hasText: "Refresh Settings" })
    .locator("> .sp-disclosure-button").click();
  const mode = page.locator("#sp-inp-image-refresh-mode");
  const interval = page.locator("#sp-inp-image-refresh-interval");
  const trigger = page.locator("#sp-inp-image-refresh-trigger");
  assert.strictEqual(await page.locator(".sp-settings-modal .sp-disclosure").filter({ hasText: "Modal Settings" })
    .locator("#sp-inp-image-refresh-mode").count(), 0,
    `${label}: refresh controls must sit outside Modal Settings`);
  assert(await page.getByText("On activity refreshes them every 5 seconds for 30 seconds.", { exact: false }).count() === 1);
  assert.strictEqual(await mode.inputValue(), "off", `${label}: camera refresh is opt-in`);
  assert(!(await interval.isVisible()));
  await mode.selectOption("periodic");
  assert.strictEqual(await interval.inputValue(), "10");
  await interval.selectOption("5");
  assert(!(await trigger.isVisible()));
  await mode.selectOption("activity");
  assert(await trigger.isVisible());
  assert(!(await interval.isVisible()));
  await page.getByRole("button", { name: "Save", exact: true }).click();
  const error = page.getByText("Choose a binary sensor or event entity for activity refresh.", { exact: true });
  assert(await error.isVisible());
  await trigger.fill("camera.other");
  await page.getByRole("button", { name: "Save", exact: true }).click();
  assert(await error.isVisible());
  await trigger.fill("event.doorbell");
  assert.strictEqual(await error.count(), 0);
  assert.strictEqual(posts.length, before, `${label}: invalid refresh drafts must not save`);
  await page.locator("#sp-inp-entity").fill("image.front_door");
  assert(!(await mode.isVisible()), `${label}: image entities use revision events instead of polling controls`);
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay").classList.contains("sp-visible"));
}

async function assertMediaCoverArtSettingsPanels(page, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await page.locator('.sp-main [data-slot="4"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  assert.strictEqual(
    await page.locator('#sp-inp-type option[value="media_cover_art"]').count(),
    0,
    `${label}: Cover Art should not appear as a top-level card type`,
  );
  assert.strictEqual(await page.locator("#sp-inp-type").count(), 0, `${label}: saved cards must not offer card type changes`);
  assert.strictEqual(await page.locator(".sp-settings-modal .sp-section-title").textContent(), "Media", `${label}: existing Cover Art card should show its card type as the title`);
  assert.strictEqual(await page.locator("#sp-inp-media-mode").inputValue(), "cover_art", `${label}: existing Cover Art card should retain its subtype`);
  assert.strictEqual(await page.locator("#sp-inp-entity").inputValue(), "media_player.living", `${label}: existing Cover Art card should retain its entity`);
  assert.deepStrictEqual(
    await page.locator("#sp-inp-media-mode option").evaluateAll((options) => options.slice(0, 3).map((option) => option.value)),
    ["control_modal", "cover_art", "playlist"],
    `${label}: Media Type should place Track, Album or Playlist below Cover Art`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-media-mode").locator('option[value="cover_art"]').textContent(),
    "Cover Art",
    `${label}: Media should offer Cover Art in its Type selector`,
  );
  assert.deepStrictEqual(
    await page
      .locator("#sp-inp-media-mode option")
      .evaluateAll((options) => options
        .filter((option) => ["play_pause", "previous", "next", "volume"].includes(option.value))
        .map((option) => option.textContent)),
    ["Play/Pause", "Previous", "Next", "Volume"],
    `${label}: Media action types should use their concise names`,
  );

  assert(await page.getByLabel("Name", { exact: true }).isVisible(), `${label}: Cover Art should expose Name`);
  assert(await page.locator("#sp-inp-label").evaluate((input) =>
    input.closest(".sp-field").previousElementSibling.contains(document.querySelector("#sp-inp-entity")) &&
    !input.closest(".sp-disclosure")), `${label}: Name should sit directly below Entity outside Card Settings`);

  const cardSettings = page.locator(".sp-settings-modal .sp-disclosure").filter({
    has: page.locator("#sp-inp-media-cover-art-card-settings"),
  });
  const externalSources = page.locator(".sp-settings-modal .sp-disclosure").filter({
    has: page.locator("#sp-inp-media-cover-art-secondary-player"),
  });
  const advanced = page.locator(".sp-settings-modal .sp-disclosure").filter({
    has: page.locator("#sp-inp-media-advanced"),
  });
  assert(await cardSettings.isVisible(), `${label}: Cover Art card settings panel should render`);
  assert(await externalSources.isVisible(), `${label}: Cover Art external sources panel should render`);
  assert(await advanced.isVisible(), `${label}: Cover Art advanced settings panel should render`);
  assert(!(await cardSettings.getAttribute("class")).includes("sp-open"), `${label}: Cover Art card settings should start collapsed`);
  assert(!(await externalSources.getAttribute("class")).includes("sp-open"), `${label}: Cover Art external sources should start collapsed`);
  assert(!(await advanced.getAttribute("class")).includes("sp-open"), `${label}: Cover Art advanced settings should start collapsed`);
  assert(
    await externalSources.getByText("External Sources", { exact: true }).isVisible(),
    `${label}: Cover Art external sources panel should use the shared title`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-entity").evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: Cover Art primary entity should remain outside collapsible panels`,
  );
  assert.strictEqual(
    await cardSettings.locator(".sp-field").filter({ hasText: "Press Action" }).count(),
    0,
    `${label}: Cover Art should not offer a configurable press action`,
  );
  assert.strictEqual(
    await cardSettings.locator("#sp-inp-media-cover-art-details").count(),
    1,
    `${label}: Cover Art track details toggle should be inside Card Settings`,
  );
  assert.strictEqual(
    await externalSources.locator("#sp-inp-media-cover-art-secondary-entity").count(),
    1,
    `${label}: Cover Art secondary entity should be inside External Sources`,
  );
  await advanced.locator("> .sp-disclosure-button").click();
  assert(await page.locator("#sp-inp-volume-max").isVisible(), `${label}: Cover Art Advanced should reveal maximum volume`);
  assert(await page.locator("#sp-inp-speaker-group-entity").isVisible(), `${label}: Cover Art Advanced should reveal speaker discovery`);

  await cardSettings.locator("> .sp-disclosure-button").click();
  assert(await page.locator("#sp-inp-media-cover-art-details").isChecked(), `${label}: existing Cover Art details setting should be retained`);
  assert(
    await cardSettings.getByText("Show Track Details", { exact: true }).isVisible(),
    `${label}: Cover Art Card Settings should reveal Show Track Details`,
  );
  assert.strictEqual(
    await cardSettings.locator("> .sp-disclosure-body").evaluate((el) => getComputedStyle(el).padding),
    "14px",
    `${label}: Cover Art Card Settings should keep compact spacing around its single toggle`,
  );
  await externalSources.locator("> .sp-disclosure-button").click();
  const info = externalSources.locator("#sp-inp-media-cover-art-secondary-player-info");
  assert(await info.isVisible(), `${label}: Cover Art secondary media player explanation should be visible`);
  assert.strictEqual(await info.getAttribute("role"), "note", `${label}: Cover Art secondary explanation should be announced as a note`);
  assert(
    (await info.textContent()).includes("Line In, TV, or HDMI"),
    `${label}: Cover Art secondary explanation should describe external sources`,
  );
  assert(
    await externalSources.getByText("External Source Media Entity", { exact: true }).isVisible(),
    `${label}: Cover Art secondary entity picker should be visible`,
  );

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
}

async function assertAlarmSettingsPanels(page, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await page.locator('.sp-main [data-slot="6"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");

  const cardSettings = page.locator(".sp-settings-modal .sp-disclosure").filter({ hasText: "Card Settings" }).first();
  const modalSettings = page.locator(".sp-settings-modal .sp-disclosure").filter({ hasText: "Modal Settings" }).first();
  assert(await cardSettings.isVisible(), `${label}: alarm card settings panel should render`);
  assert(await modalSettings.isVisible(), `${label}: alarm modal settings panel should render`);
  assert(!(await cardSettings.getAttribute("class")).includes("sp-open"), `${label}: alarm card settings panel should start collapsed`);
  assert(!(await modalSettings.getAttribute("class")).includes("sp-open"), `${label}: alarm modal settings panel should start collapsed`);
  assert.strictEqual(
    await page.locator("#sp-inp-alarm-card-type option:checked").textContent(),
    "All Controls",
    `${label}: alarm combined mode should be labelled All Controls`,
  );
  assert.strictEqual(
    await page.locator("#sp-inp-alarm-card-type").evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: alarm type selector should sit outside collapsible panels`
  );
  assert.strictEqual(
    await page.locator("#sp-inp-alarm-entity").evaluate((el) => !!el.closest(".sp-disclosure")),
    false,
    `${label}: alarm entity field should sit outside collapsible panels`
  );

  await cardSettings.locator("> .sp-disclosure-button").click();
  assert(await cardSettings.getByText("Icon Display", { exact: true }).isVisible());
  await page.locator("#sp-inp-alarm-label").waitFor({ state: "visible" });
  const alarmCard = page.locator('.sp-main [data-slot="6"]');
  const layout = await alarmCard.evaluate(card => {
    const name = card.querySelector(".sp-btn-label");
    const status = card.querySelector(".sp-card-sublabel");
    return {
      name: name.textContent,
      status: status.textContent,
      above: name.getBoundingClientRect().bottom <= status.getBoundingClientRect().top,
    };
  });
  assert(layout.name && layout.name !== layout.status && layout.above, `${label}: alarm keeps its name above the status`);
  assert.strictEqual(layout.status, "Disarmed");

  await modalSettings.locator("> .sp-disclosure-button").click();
  assert(await modalSettings.getByText("Visible Actions", { exact: true }).isVisible(), `${label}: alarm modal settings panel should contain visible actions controls`);
  const pinSettings = modalSettings.locator("> .sp-disclosure-body");
  const divider = pinSettings.getByRole("separator");
  const armPin = pinSettings.getByText("PIN required for arming", { exact: true });
  const disarmPin = pinSettings.getByText("PIN required for disarming", { exact: true });
  assert(await divider.isVisible(), `${label}: a divider separates alarm actions from PIN settings`);
  assert.strictEqual(await armPin.count(), 0, `${label}: arming PIN requirement comes from Home Assistant`);
  assert.strictEqual(await disarmPin.count(), 0, `${label}: disarming PIN requirement comes from Home Assistant`);
  const scrambleLabel = pinSettings.getByText("Scramble PIN keypad", { exact: true });
  const scramble = pinSettings.getByLabel("Scramble PIN keypad", { exact: true });
  assert(!(await scramble.isChecked()), `${label}: alarm PIN scrambling is off by default`);
  await scrambleLabel.click();
  await modalSettings.locator("> .sp-disclosure-button").click();
  await modalSettings.locator("> .sp-disclosure-button").click();
  assert(await scramble.isChecked(), `${label}: alarm PIN scrambling can be enabled`);
  await scrambleLabel.click();
  assert(!(await scramble.isChecked()), `${label}: alarm PIN scrambling can be disabled`);

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
}

async function assertPlaylistValidationOpensSourcePanel(page, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await page.locator('.sp-main [data-slot="4"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.locator("#sp-inp-media-mode").selectOption("playlist");
  await page.waitForSelector("#sp-inp-playlist-content-id", { state: "attached" });

  const sourceSettings = page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ has: page.locator("#sp-inp-playlist-source-settings") });
  const cardSettings = page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ has: page.locator("#sp-inp-playlist-card-settings") });
  assert(await sourceSettings.isVisible(), `${label}: playlist source panel should render`);
  assert(await cardSettings.isVisible(), `${label}: playlist card settings panel should render`);
  assert(
    !(await sourceSettings.getAttribute("class")).includes("sp-open"),
    `${label}: playlist source panel should start collapsed`,
  );
  assert(
    !(await cardSettings.getAttribute("class")).includes("sp-open"),
    `${label}: playlist card settings panel should start collapsed`,
  );
  await sourceSettings.locator("> .sp-disclosure-button").click();
  await page.locator("#sp-inp-playlist-content-id").fill("");
  await sourceSettings.locator("> .sp-disclosure-button").click();
  assert(
    !(await sourceSettings.getAttribute("class")).includes("sp-open"),
    `${label}: playlist source panel should be collapsed before validation`,
  );

  await page.getByRole("button", { name: "Save" }).click();
  await page.waitForFunction(() => {
    var input = document.querySelector("#sp-inp-playlist-content-id");
    var disclosure = input && input.closest(".sp-disclosure");
    return disclosure && disclosure.classList.contains("sp-open");
  });
  assert(
    await page.getByText("Add a media ID before saving.", { exact: true }).isVisible(),
    `${label}: playlist content ID error should be visible after validation`,
  );

  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
}

async function assertNumberActionRequiresValue(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  const emptyCell = page
    .locator(".sp-empty-cell:not(.sp-info-only-hidden)")
    .first();
  assert(await emptyCell.count(), `${label}: number action validation needs an empty cell`);

  const before = posts.length;
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.getByRole("button", { name: "Action card type" }).click();
  await page.locator("#sp-inp-action").selectOption("number.set_value");
  await page.locator("#sp-inp-entity").fill("number.target_level");
  await page.locator("#sp-inp-entity").press("Tab");
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator("> .sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-action-value").fill("");
  await page.getByRole("button", { name: "Save" }).click();

  assert(
    await page.getByText("Enter a value before saving.", { exact: true }).isVisible(),
    `${label}: a number action should reject a blank value`,
  );
  assert.strictEqual(
    posts.length,
    before,
    `${label}: an invalid number action should not post`,
  );

  await page.locator("#sp-inp-action-value").fill("12.5");
  assert.strictEqual(
    await page.getByText("Enter a value before saving.", { exact: true }).count(),
    0,
    `${label}: entering a number action value should clear the validation error`,
  );
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => {
    const overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
  assert.strictEqual(
    posts.length,
    before,
    `${label}: closing the number action draft should not post`,
  );
}

async function assertClimateModalTabOrder(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug);
  const page = await context.newPage();
  const posts = [];
  page.on("request", request => {
    if (request.method() === "POST") posts.push(postRecord(request.url()));
  });
  await installFakeEventSource(page);
  const openEditor = async () => {
    await page.locator('.sp-main [data-slot="3"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
  };
  const order = () => page.locator(".sp-light-tab-row").evaluateAll(rows => rows.map(row => row.dataset.tab));
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "Layout" }).click();
    await openEditor();

    const original = ["temperature", "mode", "preset", "fan", "swing", "horizontal_swing"];
    assert.deepStrictEqual(await order(), original, "Climate tabs start in their default order");
    const handle = await page.getByRole("button", { name: "Drag Fan", exact: true }).boundingBox();
    const mode = await page.locator('.sp-light-tab-row[data-tab="mode"]').boundingBox();
    const targetX = mode.x + 30;
    const targetY = mode.y + 4;
    await page.mouse.move(handle.x + handle.width / 2, handle.y + handle.height / 2);
    await page.mouse.down();
    await page.mouse.move(targetX, targetY, { steps: 10 });
    await page.mouse.move(targetX + 1, targetY);
    await page.mouse.up();

    const expected = ["temperature", "fan", "mode", "preset", "swing", "horizontal_swing"];
    assert.deepStrictEqual(await order(), expected, "Dragging Fan places it before Mode");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
    await openEditor();
    assert.deepStrictEqual(await order(), expected, "The dragged tab order persists after Save and reopen");
    const saved = posts.findLast(post => post.name === "button_3_config");
    assert(saved?.value.includes("climate_tabs=" + encodeURIComponent(expected.join("|"))),
      "Save sends the dragged Climate tab order to the panel");
  } finally {
    await context.close();
  }
}

async function assertMediaModalSettingsJourney(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug);
  const page = await context.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await installFakeEventSource(page);
  const defaults = ["controls", "progress", "volume", "speakers", "power"];
  const rows = page.locator("#sp-inp-media-modal-settings").locator("..").locator(".sp-light-tab-row");
  async function openEditor() {
    await page.locator('.sp-main [data-slot="4"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
  }
  async function saveEditor() {
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay").classList.contains("sp-visible"));
  }
  async function order() {
    return rows.evaluateAll((items) => items.map((row) => row.getAttribute("data-tab")));
  }
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate((events) => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "Layout" }).click();
    await openEditor();
    await page.locator("#sp-inp-media-mode").selectOption("control_modal");
    await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
    assert.deepStrictEqual(await order(), defaults, `${testCase.name}: default media tab order`);
    assert(!(await page.locator("#sp-inp-media-tab-power").isChecked()), `${testCase.name}: Power starts off`);
    assert(await page.locator("#sp-inp-media-tab-power").isDisabled(), `${testCase.name}: Power needs an optional entity`);
    await page.getByRole("button", { name: "Optional Power", exact: true }).click();
    const power = page.getByLabel("Power Entity", { exact: true });
    assert(await power.evaluate((input) => !!input.closest(".sp-disclosure").parentElement.closest(".sp-disclosure").querySelector("#sp-inp-media-modal-settings")), `${testCase.name}: Optional Power belongs inside Modal Settings`);
    assert.strictEqual(await page.locator("#sp-inp-media-power-info").count(), 0, `${testCase.name}: optional power has no info text`);
    await power.fill("media_player.living_room_tv");
    await power.blur();
    assert(await page.locator("#sp-inp-media-tab-power").isChecked(), `${testCase.name}: adding an entity enables Power`);
    assert(!(await page.locator("#sp-inp-media-tab-power").isDisabled()), `${testCase.name}: Power is available with an entity`);
    for (let i = 0; i < 4; i++) await page.getByRole("button", { name: "Move Power up", exact: true }).click();
    assert.strictEqual((await order())[0], "power", `${testCase.name}: arrows move Power first`);
    await page.locator("#sp-inp-media-tab-progress").locator("..").click();
    await rows.filter({ has: page.locator("#sp-inp-media-tab-volume") }).dragTo(
      rows.filter({ has: page.locator("#sp-inp-media-tab-power") }), { targetPosition: { x: 10, y: 2 } });
    assert.deepStrictEqual((await order()).slice(0, 2), ["volume", "power"], `${testCase.name}: dragging saves the tab order`);
    assert.strictEqual(await power.inputValue(), "media_player.living_room_tv", `${testCase.name}: tab changes retain the separate power device`);
    await saveEditor();
    await openEditor();
    const modes = testCase.mediaCoverArtSupported ? ["cover_art", "control_modal"] : ["control_modal"];
    for (const mode of modes) {
      await page.locator("#sp-inp-media-mode").selectOption(mode);
      await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
      await page.getByRole("button", { name: "Optional Power", exact: true }).click();
      assert.deepStrictEqual((await order()).slice(0, 2), ["volume", "power"], `${testCase.name}: ${mode} retains order`);
      assert.strictEqual(await page.locator("#sp-inp-media-tab-progress").isChecked(), false, `${testCase.name}: ${mode} retains hidden tabs`);
      assert.strictEqual(await power.inputValue(), "media_player.living_room_tv", `${testCase.name}: ${mode} retains power entity`);
      await saveEditor();
      await openEditor();
    }
    await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
    await page.getByRole("button", { name: "Optional Power", exact: true }).click();
    for (const tab of ["power", "controls", "speakers"]) await page.locator(`#sp-inp-media-tab-${tab}`).locator("..").click();
    await page.locator("#sp-inp-media-tab-volume").locator("..").click();
    assert(await page.locator("#sp-inp-media-tab-volume").isChecked(), `${testCase.name}: the last tab stays enabled`);
    assert.strictEqual(await power.inputValue(), "media_player.living_room_tv", `${testCase.name}: hiding Power keeps its entity`);
    await power.fill("");
    await power.fill("media_player.living_room_tv");
    await power.blur();
    assert(await page.locator("#sp-inp-media-tab-power").isChecked(), `${testCase.name}: re-entering an entity enables Power without interrupting typing`);
    assert.strictEqual((await order())[0], "volume", `${testCase.name}: adding power preserves custom tab order`);

    await power.fill("");
    await power.blur();
    assert(!(await page.locator("#sp-inp-media-tab-power").isChecked()), `${testCase.name}: clearing the entity switches Power off`);
    assert(await page.locator("#sp-inp-media-tab-power").isDisabled(), `${testCase.name}: clearing the entity makes Power unavailable`);
    await saveEditor();
    await openEditor();
    for (const mode of modes) {
      await page.locator("#sp-inp-media-mode").selectOption(mode);
      await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
      assert(!(await page.locator("#sp-inp-media-tab-power").isChecked()), `${testCase.name}: ${mode} keeps Power off after clearing`);
      assert(await page.locator("#sp-inp-media-tab-power").isDisabled(), `${testCase.name}: ${mode} keeps Power unavailable after clearing`);
      await saveEditor();
      await openEditor();
    }

    await page.locator("#sp-inp-media-mode").selectOption("volume");
    assert.strictEqual(await page.getByRole("button", { name: "Modal Settings", exact: true }).count(), 0, `${testCase.name}: simple media types have no modal tab settings`);
    assert.deepStrictEqual(errors, [], `${testCase.name}: media modal settings have no browser errors`);
  } finally {
    await context.close();
  }
}

async function assertSpeakerGroupEditorAndPreview(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");
  await page.locator('.sp-main [data-slot="4"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.locator("#sp-inp-media-mode").selectOption("control_modal");
  assert(await page.getByLabel("Name", { exact: true }).isVisible(), `${label}: All Controls should expose Name`);
  await page.getByLabel("Name", { exact: true }).fill("Office speakers");
  await page.getByLabel("Name", { exact: true }).dispatchEvent("change");
  await page.locator("#sp-inp-media-mode").selectOption("cover_art");
  assert.strictEqual(await page.getByLabel("Name", { exact: true }).inputValue(), "Office speakers", `${label}: Cover Art should retain the custom modal name`);
  await page.locator("#sp-inp-media-mode").selectOption("control_modal");
  assert.strictEqual(await page.getByLabel("Name", { exact: true }).inputValue(), "Office speakers", `${label}: All Controls should retain the custom modal name`);
  for (const name of ["Media", "Now Playing", "Cover Art", "Speaker Group", "All Controls"]) {
    await page.getByLabel("Name", { exact: true }).fill(name);
    await page.getByLabel("Name", { exact: true }).dispatchEvent("change");
    assert.strictEqual(await page.getByLabel("Name", { exact: true }).inputValue(), name, `${label}: editing Name must preserve ${name}`);
    for (const mode of ["cover_art", "control_modal"]) {
      await page.locator("#sp-inp-media-mode").selectOption(mode);
      assert.strictEqual(await page.getByLabel("Name", { exact: true }).inputValue(), name, `${label}: ${mode} must preserve the explicit name ${name}`);
    }
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay").classList.contains("sp-visible"));
    await page.locator('.sp-main [data-slot="4"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
    assert.strictEqual(await page.getByLabel("Name", { exact: true }).inputValue(), name, `${label}: reopening All Controls must preserve ${name}`);
  }
  await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
  await page.getByRole("button", { name: "Optional Power", exact: true }).click();
  const powerEntity = page.getByLabel("Power Entity", { exact: true });
  await powerEntity.fill("media_player.living_room_tv");
  await powerEntity.blur();
  assert.strictEqual(await powerEntity.inputValue(), "media_player.living_room_tv", `${label}: typing and blurring retain the power entity`);
  await page.getByRole("button", { name: "Card Settings", exact: true }).click();
  await page.locator(".sp-settings-modal").getByRole("button", { name: "Volume", exact: true }).click();
  assert.strictEqual(await powerEntity.inputValue(), "media_player.living_room_tv", `${label}: power entity survives editor rerender`);
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay").classList.contains("sp-visible"));
  await page.locator('.sp-main [data-slot="4"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.getByRole("button", { name: "Modal Settings", exact: true }).click();
  await page.getByRole("button", { name: "Optional Power", exact: true }).click();
  assert.strictEqual(await powerEntity.inputValue(), "media_player.living_room_tv", `${label}: saved power entity survives reopening`);
  await powerEntity.fill("");
  await powerEntity.blur();
  assert.strictEqual(await powerEntity.inputValue(), "", `${label}: clearing the override restores the default`);
  const advanced = page.locator(".sp-settings-modal .sp-disclosure").filter({
    has: page.locator("#sp-inp-media-advanced"),
  });
  assert(await advanced.isVisible(), `${label}: All Controls advanced settings should render`);
  assert(!(await advanced.getAttribute("class")).includes("sp-open"), `${label}: All Controls advanced settings should start collapsed`);
  assert.strictEqual(await page.locator("#sp-inp-volume-max").isVisible(), false, `${label}: maximum volume should start hidden under Advanced`);
  assert.strictEqual(await page.locator("#sp-inp-speaker-group-entity").isVisible(), false, `${label}: speaker discovery should start hidden under Advanced`);
  await advanced.locator("> .sp-disclosure-button").click();
  assert(await page.locator("#sp-inp-volume-max").isVisible(), `${label}: Advanced should reveal maximum volume`);
  assert(await page.locator("#sp-inp-speaker-group-entity").isVisible(), `${label}: Advanced should reveal speaker discovery`);
  await page.locator("#sp-inp-media-mode").selectOption("next");
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator("> .sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-label").fill("Whole House");
  await page.locator("#sp-inp-icon").fill("Home");
  const before = posts.length;
  await page.locator("#sp-inp-media-mode").selectOption("speaker_group");
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator("> .sp-disclosure-button")
    .click();
  const helper = page.locator("#sp-inp-speaker-group-entity");
  await helper.waitFor({ state: "visible" });
  assert(await page.getByText("Speaker Discovery Entity (optional)", { exact: true }).isVisible(), `${label}: speaker discovery field should render`);
  await page.waitForSelector('.sp-main [data-slot="4"].sp-media-group-active');
  assert(await page.locator('.sp-main [data-slot="4"].sp-media-group-active').count(), `${label}: speaker group preview should use active styling`);
  assert.strictEqual(await page.locator('.sp-main [data-slot="4"] .sp-media-group-count').count(), 0, `${label}: speaker group preview should not invent a member count`);
  assert.strictEqual(await page.locator("#sp-inp-label").inputValue(), "Whole House", `${label}: speaker group should expose its preserved custom label`);
  await page.locator("#sp-inp-icon").fill("Home");
  const homeIconOption = page.locator(".sp-icon-dropdown .sp-icon-option").filter({
    has: page.locator(".sp-icon-option-label", { hasText: /^Home$/ }),
  });
  await homeIconOption.click();
  await page.waitForSelector('.sp-main [data-slot="4"] .mdi-home', { state: "attached" });
  assert(await page.locator('.sp-main [data-slot="4"] .mdi-home').count(), `${label}: speaker group preview should use its selected icon`);
  const queries = [];
  await page.route("**/api/v1/ha/entities/search?*", (route) => {
    const params = new URL(route.request().url()).searchParams;
    if (params.has("request_id")) {
      const legacy = { entity_id: "sensor.speaker_group_2", name: "Speaker Group 2" };
      const custom = { entity_id: "sensor.downstairs_audio", name: "Downstairs Audio" };
      const entities = params.get("request_id") === "401" ? [legacy, custom]
        : [{ entity_id: "sensor.office_current", name: "Office Current", area_name: "Office" }];
      return route.fulfill({ json: { protocol_version: 1, entities, next_cursor: null } });
    }
    queries.push({ query: params.get("query"), field: params.get("field"), area: params.get("area") });
    const requestId = params.get("query") === "sensor.speaker_group" ? 401 : 402;
    return route.fulfill({ status: 202, json: { status: "pending", request_id: requestId } });
  });
  await helper.focus();
  const options = page.locator(".sp-entity-dropdown.sp-open .sp-entity-option");
  await options.getByText("Downstairs Audio", { exact: true }).waitFor();
  assert.deepStrictEqual(queries, [{ query: "sensor.speaker_group", field: "sensor", area: null }]);
  assert.equal(await options.count(), 2, `${label}: browse includes suffixed and renamed groups`);
  await helper.fill("sensor.speaker_group_2");
  await page.waitForFunction(() =>
    document.querySelectorAll(".sp-entity-dropdown.sp-open .sp-entity-option").length === 1
    && !document.querySelector(".sp-entity-dropdown.sp-open .sp-entity-catalog-status"));
  assert.deepStrictEqual(queries, [{ query: "sensor.speaker_group", field: "sensor", area: null }],
    `${label}: typing filters the speaker list without searching unrelated sensors`);
  await options.getByText("Speaker Group 2", { exact: true }).click();
  await page.unroute("**/api/v1/ha/entities/search?*");
  await page.getByRole("button", { name: "Save" }).click();
  await waitForPost(
    posts,
    { domain: "text", name: "button_4_config", action: "set" },
    `${label}: speaker group save`,
    before,
  );
  const saved = posts.slice(before).find((post) =>
    postMatches(post, { domain: "text", name: "button_4_config", action: "set" })
  );
  assert.strictEqual(
    String(saved && saved.value || "").split(";")[2],
    "Home",
    `${label}: speaker group should save the selected icon`,
  );
  assert.match(String(saved?.value), /speaker_group_entity=sensor\.speaker_group_2/,
    `${label}: selected discovery sensor is saved as its Home Assistant entity ID`);
  await page.waitForFunction(() => {
    var overlay = document.querySelector(".sp-settings-overlay");
    return overlay && !overlay.classList.contains("sp-visible");
  });
}

function postRecord(requestUrl) {
  const url = new URL(requestUrl);
  const parts = url.pathname
    .split("/")
    .filter(Boolean)
    .map((part) => decodeURIComponent(part));
  return {
    time: Date.now(),
    domain: parts[0] || "",
    name: parts[1] || "",
    action: parts.slice(2).join("/"),
    value: url.searchParams.get("value"),
    option: url.searchParams.get("option"),
    path: decodeURIComponent(url.pathname) + url.search,
  };
}

function postMatches(post, expected) {
  return Object.keys(expected).every((key) => post[key] === expected[key]);
}

async function waitForPost(posts, expected, label, startIndex = 0) {
  const deadline = Date.now() + 4000;
  while (Date.now() < deadline) {
    if (posts.slice(startIndex).some((post) => postMatches(post, expected)))
      return;
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  assert.fail(
    `${label}: expected POST ${JSON.stringify(expected)}, got ${JSON.stringify(posts.slice(startIndex), null, 2)}`,
  );
}

async function waitForAnyPost(posts, expectedList, label, startIndex = 0) {
  const deadline = Date.now() + 4000;
  while (Date.now() < deadline) {
    if (
      posts
        .slice(startIndex)
        .some((post) =>
          expectedList.some((expected) => postMatches(post, expected)),
        )
    )
      return;
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  assert.fail(
    `${label}: expected one of ${JSON.stringify(expectedList)}, got ${JSON.stringify(posts.slice(startIndex), null, 2)}`,
  );
}

function backupButtons(count) {
  const buttons = Array.from({ length: count }, () => ({}));
  buttons[0] = {
    entity: "light.kitchen",
    label: "Kitchen",
    icon: "Lightbulb",
    icon_on: "Lightbulb",
  };
  buttons[1] = {
    entity: "sensor.energy",
    label: "Energy",
    icon: "Gauge",
    sensor: "sensor.energy",
    unit: "W",
    type: "sensor",
    precision: "0",
  };
  buttons[2] = { label: "Rooms", icon: "Home", type: "subpage" };
  buttons[3] = {
    entity: "media_player.living",
    label: "Media",
    type: "media",
    sensor: "play_pause",
  };
  return buttons;
}

function backupFixture(device, slots, nativeProfile = null) {
  const backup = {
    version: 2,
    format: "espcontrol.backup",
    device,
    source: { device, slots },
    exported_at: "2026-05-24T12:00:00.000Z",
    button_order: "1,2,3w,4",
    button_on_color: "AA5500",
    button_off_color: "101010",
    sensor_card_color: "202020",
    buttons: backupButtons(slots),
    subpages: {
      3: "~B,1,2,6,5,3,4,7|,switch.office_filament_heater_893b,Heater,Movie Roll,,sensor.office_filament_heater_sensor_humidity,%25,,confirm_off%2Cconfirm_on|,switch.office_3d_printer_power,Printer,Printer 3D,,sensor.centauri_carbon_percent_complete_helper,%25|,switch.battery_charger,Battery,Battery 30%25,Battery Charging|H,climate.central_heating,Heating|C,cover.office_blind,Blind,Blinds Open,Blinds,modal,,,cover_tabs=controls%257Cposition%257Ctilt|Y,alarm_control_panel.alarmo,Alarm,Security|H,climate.office_air_conditioner,Aircon",
    },
    settings: {
      indoor_temp_enable: true,
      outdoor_temp_enable: false,
      indoor_temp_entity: "sensor.indoor_temperature",
      outdoor_temp_entity: "sensor.outdoor_temperature",
      temperature_unit: "°C",
      clock_bar: true,
      clock_bar_time: true,
      network_status_icon: true,
      temperature_degree_symbol: true,
      timezone: "Europe/London (GMT+0)",
      language: "en",
      clock_format: "24h",
      ntp_server_1: "pool.ntp.org",
      ntp_server_2: "time.nist.gov",
      ntp_server_3: "time.cloudflare.com",
      screensaver_mode: "timer",
      presence_sensor_entity: "binary_sensor.office_presence",
      media_player_sleep_prevention: true,
      media_player_sleep_prevention_entity: "media_player.living",
      cover_art_screensaver: true,
      cover_art_media_player_entity: "media_player.living",
      cover_art_attribute_conditions: "app_id=com.apple.TVMusic",
      cover_art_delay: 30,
      cover_art_track_overlay_duration: 10,
      cover_art_hide_external_input: false,
      home_assistant_artwork_protocol: "https",
      home_assistant_artwork_port: 9443,
      firmware_auto_update: false,
      firmware_update_frequency: "Weekly",
      screensaver_action: "dim",
      clock_brightness_day: 44,
      clock_brightness_night: 22,
      screensaver_dimmed_brightness: 15,
      screensaver_dimmed_brightness_day: 30,
      screensaver_dimmed_brightness_night: 5,
      screensaver_timeout: 60,
      home_screen_timeout: 120,
      screen_rotation: "90",
    },
    screen: {
      brightness_day: 88,
      brightness_night: 55,
      brightness_mode: "fixed_times",
      manual_brightness: 62,
      schedule_enabled: true,
      schedule_sensor_activation: "on",
      schedule_sensor_entity: "binary_sensor.night_schedule",
      schedule_on_hour: 7,
      schedule_off_hour: 22,
      schedule_mode: "clock",
      schedule_wake_timeout: 30,
      schedule_wake_brightness: 70,
      schedule_dimmed_brightness: 12,
      schedule_clock_brightness: 40,
    },
  };
  if (nativeProfile) {
    backup.native_config = createPanelConfigBackupPayload(
      encodePanelConfig({
        deviceProfile: nativeProfile,
        buttons: { 1: "light.kitchen;Kitchen;Lightbulb;Lightbulb" },
        subpages: {},
        settings: { button_order: "1,2,3w,4", button_on_color: "AA5500" },
      }),
    );
  }
  return backup;
}

function writeJsonFixture(name, value) {
  fs.mkdirSync(FAILURE_DIR, { recursive: true });
  const file = path.join(
    os.tmpdir(),
    `${name}-${process.pid}-${Date.now()}.json`,
  );
  fs.writeFileSync(
    file,
    typeof value === "string" ? value : JSON.stringify(value, null, 2),
  );
  return file;
}

async function openBackupControls(page) {
  await page.getByRole("tab", { name: "System" }).click();
  await page.waitForSelector("#sp-device.sp-page.active");
  if (!(await page.getByRole("button", { name: "Import" }).isVisible())) {
    await page.getByText("Backup", { exact: true }).click();
  }
  await page
    .getByRole("button", { name: "Import" })
    .waitFor({ state: "visible" });
}

async function importBackup(page, data, name) {
  const file = writeJsonFixture(name, data);
  await openBackupControls(page);
  const chooserPromise = page.waitForEvent("filechooser");
  await page.getByRole("button", { name: "Import" }).click();
  const chooser = await chooserPromise;
  await chooser.setFiles(file);
}

async function startBannerCapture(page) {
  await page.evaluate(() => {
    window.__bannerMessages = [];
    if (!window.__bannerTextCaptureInstalled) {
      var descriptor = Object.getOwnPropertyDescriptor(
        Node.prototype,
        "textContent",
      );
      if (descriptor && descriptor.set && descriptor.get) {
        Object.defineProperty(Node.prototype, "textContent", {
          get: function () {
            return descriptor.get.call(this);
          },
          set: function (value) {
            if (this.classList && this.classList.contains("sp-banner")) {
              window.__bannerMessages = window.__bannerMessages || [];
              window.__bannerMessages.push({
                className: this.className || "",
                text: String(value || ""),
              });
            }
            return descriptor.set.call(this, value);
          },
          configurable: true,
        });
        window.__bannerTextCaptureInstalled = true;
      }
    }
    if (window.__bannerObserver) window.__bannerObserver.disconnect();
    var banner = document.querySelector(".sp-banner");
    if (!banner) return;
    function record() {
      window.__bannerMessages.push({
        className: banner.className,
        text: banner.textContent || "",
      });
    }
    window.__bannerObserver = new MutationObserver(record);
    window.__bannerObserver.observe(banner, {
      attributes: true,
      childList: true,
      subtree: true,
    });
    record();
  });
}

async function assertBackupImportSmoke(page, posts, testCase) {
  const before = posts.length;
  await importBackup(
    page,
    backupFixture(testCase.slug, testCase.slots),
    "same-device-backup",
  );
  await page.waitForSelector(".sp-banner.sp-success");
  assert(
    (await page.locator(".sp-banner").textContent()).includes(
      "Configuration imported successfully",
    ),
    "same-device import succeeds",
  );
  await waitForPost(
    posts,
    { domain: "text", name: "button_on_color", action: "set", value: "AA5500" },
    "backup color import",
    before,
  );
  await waitForPost(
    posts,
    { domain: "text", name: "button_3_config", action: "set" },
    "backup subpage button config",
    before,
  );
  await waitForPost(
    posts,
    { domain: "text", name: "Subpage 3 Config", action: "set" },
    "backup subpage config",
    before,
  );
  await waitForPost(
    posts,
    { domain: "text", name: "Subpage 3 Config Ext", action: "set" },
    "backup subpage config extension",
    before,
  );
  await waitForPost(
    posts,
    {
      domain: "select",
      name: "screen__timezone",
      action: "set",
      option: "Europe/London (GMT+0)",
    },
    "backup timezone import",
    before,
  );
  await waitForPost(
    posts,
    { domain: "select", name: "screen__language", action: "set", option: "en" },
    "backup language import",
    before,
  );
  await waitForPost(
    posts,
    { domain: "switch", name: "screen__clock_bar_time", action: "turn_on" },
    "backup clock bar time reset",
    before,
  );
  const screensaverImportPosts = [
    [
      { domain: "text", name: "screensaver_mode", action: "set", value: "timer" },
      "backup screensaver mode import",
    ],
    [
      {
        domain: "text",
        name: "presence_sensor_entity",
        action: "set",
        value: "binary_sensor.office_presence",
      },
      "backup screensaver presence import",
    ],
    [
      {
        domain: "switch",
        name: "screen_saver__media_player_sleep_prevention",
        action: "turn_on",
      },
      "backup media sleep prevention import",
    ],
    [
      {
        domain: "text",
        name: "media_player_sleep_prevention_entity",
        action: "set",
        value: "media_player.living",
      },
      "backup media sleep prevention entity import",
    ],
    [
      { domain: "switch", name: "screen_saver__cover_art", action: "turn_on" },
      "backup cover art import",
    ],
    [
      {
        domain: "text",
        name: "screen_saver__cover_art_entity",
        action: "set",
        value: "media_player.living",
      },
      "backup cover art entity import",
    ],
    [
      {
        domain: "text",
        name: "screen_saver__cover_art_conditions",
        action: "set",
        value: "app_id=com.apple.TVMusic",
      },
      "backup cover art conditions import",
    ],
    [
      {
        domain: "number",
        name: "screen_saver__cover_art_delay",
        action: "set",
        value: "30",
      },
      "backup cover art delay import",
    ],
    [
      {
        domain: "number",
        name: "screen_saver__track_overlay_duration",
        action: "set",
        value: "10",
      },
      "backup cover art track overlay import",
    ],
    [
      {
        domain: "switch",
        name: "screen_saver__hide_cover_art_on_external_input",
        action: "turn_off",
      },
      "backup cover art external input import",
    ],
    [
      {
        domain: "select",
        name: "home_assistant_artwork_protocol",
        action: "set",
        option: "https",
      },
      "backup Home Assistant artwork protocol import",
    ],
    [
      {
        domain: "number",
        name: "home_assistant_artwork_port",
        action: "set",
        value: "9443",
      },
      "backup Home Assistant artwork port import",
    ],
    [
      {
        domain: "select",
        name: "home_assistant_artwork_endpoint_mode",
        action: "set",
        option: "Manual",
      },
      "backup Home Assistant artwork endpoint mode import",
    ],
    [
      {
        domain: "switch",
        name: "firmware__auto_update",
        action: "turn_off",
      },
      "backup firmware auto-update import",
    ],
    [
      {
        domain: "select",
        name: "firmware__update_frequency",
        action: "set",
        option: "Weekly",
      },
      "backup firmware update frequency import",
    ],
    [
      {
        domain: "select",
        name: "screen_saver__action",
        action: "set",
        option: "Screen Dimmed",
      },
      "backup screensaver action import",
    ],
    [
      { domain: "switch", name: "screen_saver__clock", action: "turn_off" },
      "backup clock screensaver switch import",
    ],
    [
      {
        domain: "number",
        name: "screen_saver__dimmed_brightness",
        action: "set",
        value: "15",
      },
      "backup dimmed screensaver brightness import",
    ],
    [
      {
        domain: "number",
        name: "screen_saver__daytime_dimmed_brightness",
        action: "set",
        value: "30",
      },
      "backup daytime dimmed screensaver brightness import",
    ],
    [
      {
        domain: "number",
        name: "screen_saver__nighttime_dimmed_brightness",
        action: "set",
        value: "5",
      },
      "backup nighttime dimmed screensaver brightness import",
    ],
    [
      { domain: "number", name: "screensaver_timeout", action: "set", value: "60" },
      "backup screensaver timeout import",
    ],
    [
      { domain: "number", name: "home_screen_timeout", action: "set", value: "120" },
      "backup home screen timeout import",
    ],
  ];
  for (const [expected, label] of screensaverImportPosts) {
    await waitForPost(posts, expected, label, before);
  }
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "screen_schedule_sensor_entity",
      action: "set",
      value: "binary_sensor.night_schedule",
    },
    "backup Night Schedule sensor import",
    before,
  );
  await waitForPost(
    posts,
    {
      domain: "number",
      name: "Screen: Daytime Brightness",
      action: "set",
      value: "88",
    },
    "backup brightness import",
    before,
  );
  await waitForPost(
    posts,
    { domain: "select", name: "screen__rotation", action: "set", option: "90" },
    "backup rotation import",
    before,
  );
  const importPosts = posts.slice(before);
  assert(
    importPosts.length >= 3 && importPosts[1].time - importPosts[0].time >= 40,
    `backup import posts should be throttled for device stability: ${JSON.stringify(importPosts.slice(0, 3), null, 2)}`,
  );

  await importBackup(page, "{", "invalid-backup");
  await page.waitForSelector(".sp-banner.sp-error");
  assert(
    (await page.locator(".sp-banner").textContent()).includes(
      "could not parse JSON",
    ),
    "invalid JSON shows an error",
  );

  await startBannerCapture(page);
  await importBackup(
    page,
    backupFixture("different-panel", 3),
    "cross-device-backup",
  );
  await page.waitForSelector(".sp-banner.sp-success");
  const warnings = await page.evaluate(() => window.__bannerMessages || []);
  assert(
    warnings.some(
      (entry) =>
        entry.className.includes("sp-warning") &&
        (entry.text.includes("different panel") ||
          entry.text.includes("slots")),
    ),
    `cross-device import shows an adaptation warning: ${JSON.stringify(warnings)}`,
  );

  if (testCase.slug === "guition-esp32-p4-jc8012p4a1") {
    const expectedNativeWarning =
      "This backup was taken from guition-esp32-p4-jc8012p4a1-v2; this device is guition-esp32-p4-jc8012p4a1. Layout will be restored, but the native configuration will be skipped.";
    const expectedSlotWarning = "Backup has 19 slots, current config has 20 - adapting";
    await startBannerCapture(page);
    await page.evaluate(() => {
      window.__bannerMessages = [];
    });
    await importBackup(
      page,
      backupFixture(
        "guition-esp32-p4-jc8012p4a1-v2",
        testCase.slots - 1,
        "guition-esp32-p4-jc8012p4a1-v2",
      ),
      "cross-profile-native-backup",
    );
    await page.waitForFunction(
      (expected) =>
        (window.__bannerMessages || []).some(
          (entry) =>
            entry.className.includes("sp-warning") &&
            entry.text.includes(expected) &&
            entry.text.includes("Backup has 19 slots, current config has 20 - adapting"),
        ),
      expectedNativeWarning,
    );
    await page.waitForFunction(() =>
      (window.__bannerMessages || []).some(
        (entry) =>
          entry.className.includes("sp-success") &&
          entry.text.includes("Configuration imported successfully"),
      ),
    );
    const nativeWarnings = await page.evaluate(() => window.__bannerMessages || []);
    const nativeWarningIndex = nativeWarnings.findIndex(
      (entry) =>
        entry.className.includes("sp-warning") &&
        entry.text.includes(expectedNativeWarning) &&
        entry.text.includes(expectedSlotWarning),
    );
    const successIndex = nativeWarnings.findIndex(
      (entry) =>
        entry.className.includes("sp-success") &&
        entry.text.includes("Configuration imported successfully"),
    );
    assert.strictEqual(
      nativeWarnings[nativeWarningIndex]?.text.includes(expectedNativeWarning),
      true,
      `cross-profile native import shows the specific warning: ${JSON.stringify(nativeWarnings)}`,
    );
    assert(
      nativeWarnings[nativeWarningIndex]?.text.includes(expectedSlotWarning),
      `cross-profile native import retains the slot adaptation warning: ${JSON.stringify(nativeWarnings)}`,
    );
    assert(
      successIndex >= 0,
      `cross-profile native import succeeds: ${JSON.stringify(nativeWarnings)}`,
    );
    assert(
      nativeWarningIndex >= 0 && nativeWarningIndex < successIndex,
      "cross-profile native warning appears before import completion",
    );
  }
}

async function entitySuggestionNames(page, inputSelector, query, expectedName) {
  await page.locator(inputSelector).fill(query);
  const suggestions = await page.waitForFunction(
    ({ selector, query, expectedName }) => {
      const input = document.querySelector(selector);
      const normalizedQuery = String(query || "").toLowerCase();
      if (!input || String(input.value || "").toLowerCase() !== normalizedQuery)
        return false;
      const options = Array.from(
        input.parentElement.querySelectorAll(
          ".sp-entity-dropdown.sp-open .sp-entity-option",
        ),
      );
      if (!options.length) return false;
      const names = options.map(option => option.querySelector(".sp-entity-option-name")?.textContent);
      return names.includes(expectedName) && names;
    },
    { selector: inputSelector, query, expectedName },
  );
  return suggestions.jsonValue();
}

async function assertEditSmoke(page, posts, errors) {
  const before = posts.length;
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");

  await page.locator('.sp-main [data-slot="1"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  const catalogRoute = "**/api/v1/ha/entities/search?*";
  await page.route(catalogRoute, route => {
    const params = new URL(route.request().url()).searchParams;
    if (!params.has("request_id")) {
      return route.fulfill({ status: 202, json: { status: "pending", request_id: 1 } });
    }
    return route.fulfill({ json: {
      protocol_version: 1,
      entities: [
        { entity_id: "light.kitchen", name: "Kitchen" },
        { entity_id: "switch.hall", name: "Hall" },
      ],
      next_cursor: null,
    } });
  });
  const switchSuggestions = await entitySuggestionNames(page, "#sp-inp-entity", "light", "Kitchen");
  assert.deepStrictEqual(switchSuggestions, ["Kitchen"],
    "Search by entity ID matches the light in the live catalog and displays its name");
  await page.locator("#sp-inp-entity").press("Escape");
  await page.unroute(catalogRoute);
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-label").fill("Kitchen Main");
  await page.locator("#sp-inp-entity").fill("switch.kitchen_main");
  await page.getByRole("button", { name: "Save" }).click();
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "button_1_config",
      action: "set",
      value: "switch.kitchen_main;Kitchen Main;Lightbulb;Lightbulb",
    },
    "switch card edit",
    before,
  );

  await page.locator('.sp-main [data-slot="2"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-label").fill("Energy Usage");
  await page.getByRole("button", { name: "Save" }).click();
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "button_2_config",
      action: "set",
      value: "sensor.energy;Energy Usage;Gauge;Auto;sensor.energy;W;sensor;0",
    },
    "sensor card edit",
    before,
  );

  await page.locator('.sp-main [data-slot="4"]').click();
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page
    .locator(".sp-settings-modal .sp-disclosure")
    .filter({ hasText: "Card Settings" })
    .first()
    .locator(".sp-disclosure-button")
    .click();
  await page.locator("#sp-inp-label").fill("Living Media");
  await page.getByRole("button", { name: "Save" }).click();
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "button_4_config",
      action: "set",
    },
    "media card edit",
    before,
  );

  assert.deepStrictEqual(
    errors,
    [],
    "browser errors were reported during edit interactions",
  );
}

async function assertApplySmoke(page, posts, errors) {
  const before = posts.length;
  await page.getByRole("button", { name: "Apply Configuration" }).click();
  await waitForPost(
    posts,
    {
      domain: "button",
      name: "Apply Configuration",
      action: "press",
    },
    "apply configuration",
    before,
  );
  assert.deepStrictEqual(
    errors,
    [],
    "browser errors were reported during edit interactions",
  );
}

async function openPasteCardCodeDialog(page) {
  const emptyCell = page.locator(".sp-main .sp-empty-cell").first();
  assert(await emptyCell.isVisible(), "card transfer test requires an empty destination cell");
  const pos = await emptyCell.getAttribute("data-pos");
  await emptyCell.click({ button: "right", force: true });
  const menu = page.locator(".sp-ctx-menu");
  await menu.waitFor({ state: "visible" });
  const menuLabels = await menu.locator(":scope > .sp-ctx-item").allTextContents();
  assert.strictEqual(menuLabels[0].trim(), "Create Card", "empty-slot menu starts with Create Card");
  const createSubpageIndex = menuLabels.findIndex((text) => text.trim() === "Create Subpage");
  assert.strictEqual(createSubpageIndex, 1, "home empty-slot menu shows Create Subpage second");
  assert.ok(
    !menuLabels.some((text) => text.trim() === "Suggest Room Layout"),
    "home empty-slot menu does not offer room layout suggestions",
  );
  assert.strictEqual(menuLabels.at(-1).trim(), "Paste Code", "empty-slot menu ends with Paste Code");
  const trailingMenuStructure = await menu.locator(":scope > *").evaluateAll((elements) =>
    elements.slice(-2).map((element) =>
      element.classList.contains("sp-ctx-divider") ? "divider" : element.textContent.trim(),
    ),
  );
  assert.deepStrictEqual(
    trailingMenuStructure,
    ["divider", "Paste Code"],
    "empty-slot menu separates Paste Code from the actions above it",
  );
  await menu.getByText("Paste Code", { exact: true }).click();
  await page.locator(".sp-transfer-dialog").waitFor({ state: "visible" });
  const dialog = page.locator(".sp-transfer-dialog");
  assert.strictEqual(
    await dialog.getByRole("heading", { name: "Paste Code", exact: true }).count(),
    1,
    "paste dialog uses the concise title",
  );
  const cancel = dialog.getByRole("button", { name: "Cancel", exact: true });
  const paste = dialog.getByRole("button", { name: "Paste", exact: true });
  assert(
    await cancel.evaluate((button) =>
      button.classList.contains("sp-action-btn") && button.classList.contains("sp-cancel-btn"),
    ),
    "paste dialog cancel action uses the standard modal button style",
  );
  assert(
    await paste.evaluate((button) =>
      button.classList.contains("sp-action-btn") && button.classList.contains("sp-save-btn"),
    ),
    "paste dialog primary action uses the standard modal button style",
  );
  return { dialog, pos };
}

async function assertCardTransferSmoke(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.locator('.sp-main [data-slot="1"]').click({ button: "right", force: true });
  await page.locator(".sp-ctx-menu").waitFor({ state: "visible" });
  assert(
    await page.locator(".sp-ctx-menu").getByText("Copy Code", { exact: true }).isVisible(),
    `${label}: card context menu exposes transfer-code copying`,
  );
  let code;
  for (const mode of ["modern", "http", "denied", "blocked"]) {
    await page.evaluate((mode) => {
      window.__copyTestOriginalClipboard = Object.getOwnPropertyDescriptor(navigator, "clipboard");
      window.__copyTestOriginalExec = document.execCommand;
      window.__copiedCode = null;
      document.querySelector(".sp-banner").className = "sp-banner";
      Object.defineProperty(navigator, "clipboard", { configurable: true, value: mode === "http" ? undefined : {
        writeText: async (value) => {
          if (mode !== "modern") throw new Error("Clipboard permission denied");
          window.__copiedCode = value;
        },
      } });
      document.execCommand = (command) => {
        if (command !== "copy" || mode === "blocked") return false;
        const textarea = document.activeElement;
        window.__copiedCode = textarea.value.slice(textarea.selectionStart, textarea.selectionEnd);
        return true;
      };
    }, mode);
    if (mode !== "modern") {
      await page.locator('.sp-main [data-slot="1"]').click({ button: "right", force: true });
      await page.locator(".sp-ctx-menu").waitFor({ state: "visible" });
    }
    const textareaCount = await page.locator("textarea").count();
    await page.locator(".sp-ctx-menu").getByText("Copy Code", { exact: true }).click();
    await page.locator(mode === "blocked" ? ".sp-banner.sp-error" : ".sp-banner.sp-success").waitFor({ state: "visible" });
    assert.strictEqual(await page.locator(".sp-transfer-dialog").count(), 0,
      `${label}: copying code does not open a modal`);
    assert.strictEqual(await page.locator("textarea").count(), textareaCount,
      `${label}: copying cleans up the fallback textarea`);
    assert.strictEqual(await page.locator(".sp-banner").textContent(), mode === "blocked"
      ? "Could not copy card code. Check your browser clipboard permissions and try again."
      : "Card code copied to clipboard.", `${label}: copying reports success only when it succeeds`);
    const copiedCode = await page.evaluate(() => window.__copiedCode);
    if (mode === "modern") code = copiedCode;
    assert.strictEqual(copiedCode, mode === "blocked" ? null : code,
      `${label}: ${mode} clipboard path copies the exact code or reports failure`);
    await page.evaluate(() => {
      if (window.__copyTestOriginalClipboard) Object.defineProperty(navigator, "clipboard", window.__copyTestOriginalClipboard);
      else delete navigator.clipboard;
      document.execCommand = window.__copyTestOriginalExec;
      delete window.__copyTestOriginalClipboard;
      delete window.__copyTestOriginalExec;
      delete window.__copiedCode;
    });
  }
  const envelope = JSON.parse(code);
  assert.strictEqual(envelope.format, "espcontrol.cards", `${label}: copied card code has the format marker`);
  assert.strictEqual(envelope.version, 1, `${label}: copied card code uses version 1`);
  assert.strictEqual(envelope.cards.length, 1, `${label}: single-card code contains one card`);
  assert(String(envelope.cards[0].entity || "").includes("."),
    `${label}: copied code preserves the configured entity`);

  const beforePaste = posts.length;
  const destination = await openPasteCardCodeDialog(page);
  await destination.dialog.locator("textarea").fill(code);
  await destination.dialog.getByRole("button", { name: "Paste", exact: true }).click();
  await page.locator(`.sp-main [data-pos="${destination.pos}"][data-slot]`).waitFor({ state: "visible" });
  const pastedSlot = await page
    .locator(`.sp-main [data-pos="${destination.pos}"]`)
    .getAttribute("data-slot");
  await waitForAnyPost(
    posts,
    [
      { domain: "text", name: `button_${pastedSlot}_config`, action: "set" },
      { domain: "text", name: `Button ${pastedSlot} Config`, action: "set" },
    ],
    `${label}: transferred card is saved`,
    beforePaste,
  );
  assert(
    (await page.locator(".sp-banner").textContent()).includes("Card pasted"),
    `${label}: successful transfer is reported`,
  );

  const noRoom = JSON.parse(code);
  noRoom.cards = Array.from({ length: 20 }, () => ({ ...noRoom.cards[0] }));
  await page.waitForTimeout(500);
  const beforeNoRoom = posts.length;
  const noRoomDialog = await openPasteCardCodeDialog(page);
  await noRoomDialog.dialog.locator("textarea").fill(JSON.stringify(noRoom));
  await noRoomDialog.dialog.getByRole("button", { name: "Paste", exact: true }).click();
  await page.waitForFunction(() => {
    const error = document.querySelector(".sp-transfer-error");
    return error && /not enough room/.test(error.textContent || "");
  });
  assert.strictEqual(posts.length, beforeNoRoom, `${label}: an impossible bulk paste writes nothing`);

  const unknown = JSON.parse(code);
  unknown.cards[0].type = "not_a_real_card";
  await noRoomDialog.dialog.locator("textarea").fill(JSON.stringify(unknown));
  await noRoomDialog.dialog.getByRole("button", { name: "Paste", exact: true }).click();
  await page.waitForFunction(() => {
    const error = document.querySelector(".sp-transfer-error");
    return error && /does not support/.test(error.textContent || "");
  });
  assert.strictEqual(posts.length, beforeNoRoom, `${label}: an unknown card type writes nothing`);

  const oversized = JSON.parse(code);
  oversized.cards[0].label = "x".repeat(300);
  await noRoomDialog.dialog.locator("textarea").fill(JSON.stringify(oversized));
  await noRoomDialog.dialog.getByRole("button", { name: "Paste", exact: true }).click();
  await page.waitForFunction(() => {
    const error = document.querySelector(".sp-transfer-error");
    return error && /settings are too large/.test(error.textContent || "");
  });
  assert.strictEqual(posts.length, beforeNoRoom, `${label}: an oversized card config writes nothing`);
  await noRoomDialog.dialog.getByRole("button", { name: "Cancel" }).click();

  const local = JSON.parse(code);
  local.cards[0] = {
    ...local.cards[0],
    entity: "local_action_key",
    type: "action",
    sensor: "local",
    options: "",
  };
  const localDialog = await openPasteCardCodeDialog(page);
  await localDialog.dialog.locator("textarea").fill(JSON.stringify(local));
  await localDialog.dialog.getByRole("button", { name: "Paste", exact: true }).click();
  await page.waitForSelector(".sp-banner.sp-warning");
  assert(
    (await page.locator(".sp-banner").textContent()).includes("Review local device references"),
    `${label}: local-device transfers show a review warning`,
  );

  const subpage = JSON.parse(code);
  subpage.cards[0] = {
    entity: "",
    label: "Transferred Page",
    icon: "Folder",
    icon_on: "Auto",
    sensor: "generic",
    unit: "",
    type: "subpage",
    precision: "",
    options: "",
    size: 3,
    subpage: {
      order: ["B", "1"],
      back_label: "Return",
      buttons: [{
        entity: "switch.transferred",
        label: "Transferred Switch",
        icon: "Toggle Switch",
        icon_on: "Toggle Switch",
        sensor: "",
        unit: "",
        type: "",
        precision: "",
        options: "",
      }],
    },
  };
  const beforeSubpage = posts.length;
  const subpageDialog = await openPasteCardCodeDialog(page);
  await subpageDialog.dialog.locator("textarea").fill(JSON.stringify(subpage));
  await subpageDialog.dialog.getByRole("button", { name: "Paste", exact: true }).click();
  const transferredSubpage = page
    .locator(".sp-main [data-slot]")
    .filter({ hasText: "Transferred Page" })
    .first();
  await transferredSubpage.waitFor({ state: "visible" });
  const subpageSlot = await transferredSubpage.getAttribute("data-slot");
  await waitForPost(
    posts,
    { domain: "text", name: `Subpage ${subpageSlot} Config`, action: "set" },
    `${label}: transferred subpage configuration is saved`,
    beforeSubpage,
  );
}

async function assertClockBarEditorSmoke(page, posts, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  await page.waitForSelector("#sp-screen.sp-page.active");

  async function openClockBarContextMenu(item, expectedAction) {
    await page
      .locator(`[data-clockbar-item="${item}"]`)
      .click({ button: "right", force: true });
    await page.locator(".sp-ctx-menu").waitFor({ state: "visible" });
    assert(
      await page
        .locator(".sp-ctx-menu")
        .getByText(expectedAction, { exact: true })
        .isVisible(),
      `${label}: right click menu for ${item} shows ${expectedAction}`,
    );
  }

  const fixedItems = [
    { selector: '[data-clockbar-item="temperature"]', section: "left" },
    { selector: '[data-clockbar-item="time"]', section: "middle" },
    { selector: '[data-clockbar-item="network"]', section: "right" },
  ];
  for (const item of fixedItems) {
    const selector = `${item.selector}[data-clockbar-section="${item.section}"]`;
    const box = await page.locator(selector).boundingBox();
    assert(box, `${label}: ${selector} remains visible in the fixed clock bar`);
  }

  assert.strictEqual(
    await page.locator("[data-clockbar-add]").count(),
    0,
    `${label}: clock bar add controls are removed`,
  );
  assert.strictEqual(
    await page.locator("#sp-clockbar-type-picker").count(),
    0,
    `${label}: add-item selector is not present`,
  );
  assert.strictEqual(
    await page.locator("#sp-clockbar-weather-entity").count(),
    0,
    `${label}: clock bar weather editor is not present`,
  );
  assert.strictEqual(
    await page.locator("#sp-clockbar-temperature-entity-0").count(),
    0,
    `${label}: clock bar temperature editor is not present`,
  );

  const before = posts.length;
  await page
    .locator('.sp-clockbar-section[data-clockbar-section="left"]')
    .hover();
  await page.locator('[data-clockbar-item="time"]').click({ force: true });
  assert.strictEqual(
    await page
      .locator('[data-clockbar-item="time"]')
      .getAttribute("data-clockbar-section"),
    "middle",
    `${label}: clock bar time remains in the fixed middle section`,
  );
  assert.strictEqual(
    await page.locator(".sp-selection-bar.sp-visible").count(),
    1,
    `${label}: clicking clock bar selects an item`,
  );
  assert(
    (await page.locator(".sp-selection-bar").textContent()).includes(
      "Clock selected",
    ),
    `${label}: clock selection is labelled`,
  );
  assert.strictEqual(
    await page.getByRole("button", { name: "Edit", exact: true }).isDisabled(),
    true,
    `${label}: clock edit button is disabled`,
  );
  assert.strictEqual(
    await page
      .getByRole("button", { name: "Clock bar actions", exact: true })
      .count(),
    0,
    `${label}: clock selection does not expose redundant actions menu button`,
  );
  const selectedClockItem = page.locator('[data-clockbar-item="time"]');
  await page.mouse.move(0, 0);
  await page.waitForTimeout(250);
  const selectedClockStyle = await selectedClockItem.evaluate((el) => {
    var style = getComputedStyle(el);
    return {
      borderColor: style.borderTopColor,
      backgroundColor: style.backgroundColor,
    };
  });
  await selectedClockItem.hover();
  await page.waitForTimeout(250);
  const hoveredSelectedClockStyle = await selectedClockItem.evaluate((el) => {
    var style = getComputedStyle(el);
    return {
      borderColor: style.borderTopColor,
      backgroundColor: style.backgroundColor,
    };
  });
  assert.notStrictEqual(
    selectedClockStyle.borderColor,
    "rgba(0, 0, 0, 0)",
    `${label}: selected clock bar item has a visible border`,
  );
  assert.deepStrictEqual(
    hoveredSelectedClockStyle,
    selectedClockStyle,
    `${label}: selected clock bar item keeps its selected styling while hovered`,
  );
  await openClockBarContextMenu("time", "Hide Clock");
  await page
    .locator(".sp-ctx-menu")
    .getByText("Hide Clock", { exact: true })
    .click();
  await waitForPost(
    posts,
    { domain: "switch", name: "screen__clock_bar_time", action: "turn_off" },
    `${label}: hiding clock posts clock switch`,
    before,
  );
  assert(
    (
      await page.locator('[data-clockbar-item="time"]').getAttribute("class")
    ).includes("sp-clockbar-hidden"),
    `${label}: hidden clock is greyed in preview`,
  );
  await openClockBarContextMenu("time", "Show Clock");
  await page
    .locator(".sp-ctx-menu")
    .getByText("Show Clock", { exact: true })
    .click();
  await waitForPost(
    posts,
    { domain: "switch", name: "screen__clock_bar_time", action: "turn_on" },
    `${label}: showing clock posts clock switch`,
    before,
  );

  await openClockBarContextMenu("network", "Hide Connectivity");
  assert(
    (await page.locator(".sp-selection-bar").textContent()).includes(
      "Connectivity selected",
    ),
    `${label}: connectivity selection is labelled`,
  );
  assert.strictEqual(
    await page.getByRole("button", { name: "Edit", exact: true }).isDisabled(),
    true,
    `${label}: connectivity edit button is disabled`,
  );
  await page
    .locator(".sp-ctx-menu")
    .getByText("Hide Connectivity", { exact: true })
    .click();
  await waitForPost(
    posts,
    {
      domain: "switch",
      name: "screen__network_status_icon",
      action: "turn_off",
    },
    `${label}: hiding connectivity posts network switch`,
    before,
  );
  assert(
    (
      await page.locator('[data-clockbar-item="network"]').getAttribute("class")
    ).includes("sp-clockbar-hidden"),
    `${label}: hidden connectivity is greyed in preview`,
  );
  const hiddenNetworkPreview = await page
    .locator('[data-clockbar-item="network"] .sp-network-preview')
    .evaluate((el) => {
      const style = getComputedStyle(el);
      const rect = el.getBoundingClientRect();
      return {
        className: el.className,
        opacity: style.opacity,
        width: rect.width,
        height: rect.height,
      };
    });
  assert(
    hiddenNetworkPreview.className.includes("sp-visible"),
    `${label}: hidden connectivity keeps the preview icon visible`,
  );
  assert.strictEqual(
    hiddenNetworkPreview.opacity,
    "1",
    `${label}: hidden connectivity icon is not faded out by its own style`,
  );
  assert(
    hiddenNetworkPreview.width > 0 && hiddenNetworkPreview.height > 0,
    `${label}: hidden connectivity icon remains measurable`,
  );
  await openClockBarContextMenu("network", "Show Connectivity");
  await page
    .locator(".sp-ctx-menu")
    .getByText("Show Connectivity", { exact: true })
    .click();
  await waitForPost(
    posts,
    {
      domain: "switch",
      name: "screen__network_status_icon",
      action: "turn_on",
    },
    `${label}: showing connectivity posts network switch`,
    before,
  );

  await page
    .locator('[data-clockbar-item="temperature"]')
    .click({ force: true });
  assert(
    (await page.locator(".sp-selection-bar").textContent()).includes(
      "Temperature selected",
    ),
    `${label}: temperature selection is labelled`,
  );
  assert.strictEqual(
    await page.getByRole("button", { name: "Edit", exact: true }).isDisabled(),
    false,
    `${label}: temperature edit button is enabled`,
  );
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page
    .locator("#sp-clockbar-temperature-entity")
    .fill("sensor.porch_temperature");
  const precision = page.locator("#sp-clockbar-temperature-precision");
  assert.strictEqual(await precision.inputValue(), "0", label + ": precision defaults to whole numbers");
  assert.deepStrictEqual(await precision.locator("option").allTextContents(), ["10", "10.2", "10.21"]);
  await precision.selectOption("2");
  const degreeSymbolLabel = page.locator(
    'label[for="sp-clockbar-temperature-degree-symbol"]',
  );
  assert.strictEqual(
    await degreeSymbolLabel.count(),
    1,
    `${label}: degree-symbol label is clickable`,
  );
  await degreeSymbolLabel.click();
  assert.strictEqual(
    await page.locator("#sp-clockbar-temperature-degree-symbol").isChecked(),
    false,
    `${label}: clicking the degree-symbol label toggles the control`,
  );
  await page.getByRole("button", { name: "Save", exact: true }).click();
  await waitForAnyPost(
    posts,
    [
      {
        domain: "text",
        name: "Clock Bar: Temperature Entities",
        action: "set",
        value: "sensor.porch_temperature",
      },
      {
        domain: "text",
        name: "clock_bar__temperature_entities",
        action: "set",
        value: "sensor.porch_temperature",
      },
    ],
    `${label}: saving temperature posts entity`,
    before,
  );
  await waitForPost(
    posts,
    {
      domain: "switch",
      name: "screen__temperature_degree_symbol",
      action: "turn_off",
    },
    `${label}: saving temperature posts degree symbol`,
    before,
  );
  assert(
    !(
      await page
        .locator('[data-clockbar-item="temperature"] .sp-temp')
        .textContent()
    ).includes("\u00B0"),
    `${label}: saving temperature removes the degree symbol from the preview`,
  );
  await page
    .locator('[data-clockbar-item="temperature"]')
    .click({ force: true });
  await page.getByRole("button", { name: "Edit", exact: true }).click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  assert.strictEqual(await precision.inputValue(), "2", label + ": precision selection is retained");
  assert.strictEqual(
    await page.locator('[data-clockbar-item="temperature"] .sp-temp').textContent(),
    "--",
    label + ": preview stays blank without a reading",
  );
  await waitForAnyPost(posts, [
    { domain: "number", name: "Clock Bar: Temperature Precision", action: "set", value: "2" },
    { domain: "number", name: "clock_bar__temperature_precision", action: "set", value: "2" },
  ], label + ": saving posts precision", before);
  for (const option of ["1", "0"]) {
    await precision.selectOption(option);
    await page.getByRole("button", { name: "Save", exact: true }).click();
    assert.strictEqual(await page.locator('[data-clockbar-item="temperature"] .sp-temp').textContent(), "--");
    await page.locator('[data-clockbar-item="temperature"]').click({ force: true });
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
    assert.strictEqual(await precision.inputValue(), option, label + ": precision survives reopening");
  }
  const modalHideButton = page.locator(".sp-settings-modal .sp-hide-btn");
  assert.strictEqual(
    await modalHideButton.count(),
    1,
    `${label}: temperature modal shows one hide button`,
  );
  assert.strictEqual(
    (await modalHideButton.innerText()).trim(),
    "Hide",
    `${label}: temperature modal hide button is labelled`,
  );
  const hideIconClass = await modalHideButton
    .locator(".mdi")
    .getAttribute("class");
  assert(
    hideIconClass.includes("mdi-eye-off-outline"),
    `${label}: temperature modal hide button uses the eye-off icon`,
  );
  assert(
    !hideIconClass.includes("trash"),
    `${label}: temperature modal hide button does not use a trash icon`,
  );
  await modalHideButton.click();
  await waitForPost(
    posts,
    { domain: "switch", name: "outdoor_temp_enable", action: "turn_off" },
    `${label}: hiding temperature posts visibility switch`,
    before,
  );
  assert(
    (
      await page
        .locator('[data-clockbar-item="temperature"]')
        .getAttribute("class")
    ).includes("sp-clockbar-hidden"),
    `${label}: hidden temperature is greyed in preview`,
  );
  await page
    .locator('[data-clockbar-item="temperature"]')
    .click({ force: true });
  await page.getByRole("button", { name: "Show", exact: true }).click();
  await waitForPost(
    posts,
    { domain: "switch", name: "outdoor_temp_enable", action: "turn_on" },
    `${label}: showing temperature posts visibility switch`,
    before,
  );

  await openClockBarContextMenu("temperature", "Edit Temperature");
  assert(
    await page
      .locator(".sp-ctx-menu")
      .getByText("Hide Temperature", { exact: true })
      .isVisible(),
    `${label}: right click menu for temperature includes visibility action`,
  );
  await page
    .locator(".sp-ctx-menu")
    .getByText("Hide Temperature", { exact: true })
    .click();
  await waitForPost(
    posts,
    { domain: "switch", name: "outdoor_temp_enable", action: "turn_off" },
    `${label}: hiding temperature posts visibility switch`,
    before,
  );
  assert(
    (
      await page
        .locator('[data-clockbar-item="temperature"]')
        .getAttribute("class")
    ).includes("sp-clockbar-hidden"),
    `${label}: hidden temperature is greyed in preview`,
  );
  await openClockBarContextMenu("temperature", "Show Temperature");
  await page
    .locator(".sp-ctx-menu")
    .getByText("Show Temperature", { exact: true })
    .click();
  await waitForPost(
    posts,
    { domain: "switch", name: "outdoor_temp_enable", action: "turn_on" },
    `${label}: showing temperature posts visibility switch`,
    before,
  );
  assert.strictEqual(
    await page.locator(".sp-settings-overlay.sp-visible").count(),
    0,
    `${label}: clock bar temperature dialog closes after save`,
  );

  const screenBox = await page.locator(".sp-screen").boundingBox();
  const timeBox = await page
    .locator('[data-clockbar-item="time"][data-clockbar-section="middle"]')
    .boundingBox();
  assert(screenBox && timeBox, `${label}: middle clock bar time is measurable`);
  const screenCenter = screenBox.x + screenBox.width / 2;
  const timeCenter = timeBox.x + timeBox.width / 2;
  assert(
    Math.abs(timeCenter - screenCenter) <= 1,
    `${label}: middle clock bar time remains centered on the screen`,
  );

  const topbarBox = await page.locator(".sp-topbar").boundingBox();
  const networkBox = await page
    .locator('[data-clockbar-item="network"][data-clockbar-section="right"]')
    .boundingBox();
  const firstCardBox = await page.locator(".sp-main > *").first().boundingBox();
  assert(
    topbarBox && networkBox,
    `${label}: network status has a visible bounded area`,
  );
  assert(
    networkBox.y > topbarBox.y,
    `${label}: network status does not touch the top of the clock bar`,
  );
  assert(
    networkBox.y + networkBox.height < topbarBox.y + topbarBox.height,
    `${label}: network status does not touch the bottom of the clock bar`,
  );
  assert(firstCardBox, `${label}: first card has a visible bounded area`);
  assert(
    networkBox.y + networkBox.height < firstCardBox.y,
    `${label}: network status stays clear of the first card row`,
  );

  await page.getByRole("tab", { name: "System", exact: true }).click();
  await page.waitForSelector("#sp-device.sp-page.active");
  const timeSettingsCard = page
    .locator("#sp-device .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Time$/ }),
    })
    .first();
  assert(await timeSettingsCard.isVisible(), `${label}: Time is visible on the System tab`);
  const timeSettingsText = await timeSettingsCard.textContent();
  assert(
    timeSettingsText.includes("Timezone"),
    `${label}: timezone remains in global time settings`,
  );
  assert(
    timeSettingsText.includes("Clock Format"),
    `${label}: clock format remains in global time settings`,
  );
  await page.getByRole("tab", { name: "Screen", exact: true }).click();
  await page.waitForSelector("#sp-settings.sp-page.active");
  const clockBarCard = page
    .locator("#sp-settings .card")
    .filter({ hasText: "Clock Bar" })
    .first();
  assert(await clockBarCard.isVisible(), `${label}: Clock Bar is visible on the Screen tab`);
  const clockBarText = await clockBarCard.textContent();
  assert(
    clockBarText.includes("Show Clock Bar"),
    `${label}: clock bar settings keep the master toggle`,
  );
  assert(
    !clockBarText.includes("Show Network Status Icon"),
    `${label}: network toggle moved out of clock bar settings`,
  );
  assert(
    !clockBarText.includes("Outdoor Temperature"),
    `${label}: outdoor controls moved out of clock bar settings`,
  );
  assert(
    !clockBarText.includes("Indoor Temperature"),
    `${label}: indoor controls moved out of clock bar settings`,
  );
  assert(
    !clockBarText.includes("Show Degree Symbol"),
    `${label}: degree-symbol control moved out of clock bar settings`,
  );
  await page.getByRole("tab", { name: "Layout" }).click();
}

async function assertNightScheduleSensorControls(page, posts, label) {
  await page.getByRole("tab", { name: "Screen" }).click();
  await page.waitForSelector("#sp-settings.sp-page.active");
  const card = page
    .locator("#sp-settings .card")
    .filter({
      has: page.locator(".card-header h3", { hasText: /^Night Schedule$/ }),
    })
    .first();
  if (await card.evaluate((element) => element.classList.contains("collapsed"))) {
    await card.locator(".card-header").click();
  }

  const timeButton = card.getByRole("button", { name: "Time", exact: true });
  const sensorButton = card.getByRole("button", { name: "Sensor", exact: true });
  const disabledButton = card.getByRole("button", { name: "Disabled", exact: true });
  const timeFields = card.locator("#sp-set-schedule-on-hour");
  const sensorField = card.locator("#sp-set-schedule-presence");
  const sensorFieldLabel = card.getByText("Sensor Entity", { exact: true });
  const sensorActivation = card.locator("#sp-set-schedule-sensor-activation");
  const actions = card.locator("#sp-set-schedule-actions");
  const actionSelect = card.locator("#sp-set-schedule-mode");
  const wakeTimeout = card.locator("#sp-set-schedule-wake-timeout");
  const wakeBrightness = card.locator("#sp-set-schedule-wake-brightness");
  const dimmedBrightness = card.locator("#sp-set-schedule-dimmed-brightness");
  const clockBrightness = card.locator("#sp-set-schedule-clock-brightness");
  const clockTextColor = card.locator("#sp-set-schedule-clock-text-color");
  async function actionGroupGap() {
    return actions.evaluate((element) => {
      let previous = element.previousElementSibling;
      while (previous && getComputedStyle(previous).display === "none") {
        previous = previous.previousElementSibling;
      }
      if (!previous) return 0;
      return element.getBoundingClientRect().top - previous.getBoundingClientRect().bottom;
    });
  }

  let before = posts.length;
  await timeButton.click();
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "screen__schedule_trigger",
      action: "set",
      value: "time",
    },
    `${label}: selecting time schedule posts its trigger`,
    before,
  );
  assert(await timeFields.isVisible(), `${label}: Time mode should show time fields`);
  assert.strictEqual(
    await sensorField.isVisible(),
    false,
    `${label}: Time mode should hide the sensor field`,
  );
  assert.strictEqual(
    await sensorActivation.isVisible(),
    false,
    `${label}: Time mode should hide the sensor activation field`,
  );
  assert(await actions.isVisible(), `${label}: Time mode should show night action controls`);
  assert(
    (await actionGroupGap()) >= 22,
    `${label}: Time mode should leave space before the night action controls`,
  );
  assert(await wakeTimeout.isVisible(), `${label}: Screen Off should show wake controls`);
  before = posts.length;
  await wakeBrightness.press("Home");
  await waitForPost(
    posts,
    { domain: "number", name: "screen__schedule_wake_brightness", action: "set", value: "1" },
    `${label}: Night Schedule saves 1% wake brightness`,
    before,
  );
  assert.strictEqual(await wakeBrightness.inputValue(), "1");
  await wakeBrightness.press("ArrowRight");
  assert.strictEqual(await wakeBrightness.inputValue(), "2", `${label}: wake brightness changes in 1% steps`);
  assert.strictEqual(
    await dimmedBrightness.isVisible(),
    false,
    `${label}: Screen Off should hide dimmed brightness`,
  );
  assert.strictEqual(
    await clockBrightness.isVisible(),
    false,
    `${label}: Screen Off should hide clock controls`,
  );

  before = posts.length;
  await actionSelect.selectOption("clock");
  await waitForPost(
    posts,
    {
      domain: "select",
      name: "screen__schedule_mode",
      action: "set",
      option: "Clock",
    },
    `${label}: selecting the night clock posts the shared action`,
    before,
  );
  assert.strictEqual(
    await wakeTimeout.isVisible(),
    false,
    `${label}: Clock should hide Screen Off wake controls`,
  );
  assert(await clockBrightness.isVisible(), `${label}: Clock should show brightness`);
  assert(await clockTextColor.isVisible(), `${label}: Clock should show its text colour`);

  before = posts.length;
  await sensorButton.click();
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "screen__schedule_trigger",
      action: "set",
      value: "sensor",
    },
    `${label}: selecting sensor schedule posts its trigger`,
    before,
  );
  assert.strictEqual(
    await timeFields.isVisible(),
    false,
    `${label}: Sensor mode should hide time fields`,
  );
  assert(await sensorField.isVisible(), `${label}: Sensor mode should show the sensor entity`);
  assert(await sensorFieldLabel.isVisible(), `${label}: Sensor mode should label the sensor entity clearly`);
  assert.strictEqual(
    await sensorField.getAttribute("placeholder"),
    "Sensor Entity",
    `${label}: Sensor mode should use the sensor entity field prompt`,
  );
  assert(await sensorActivation.isVisible(), `${label}: Sensor mode should show the sensor activation field`);
  assert.strictEqual(
    await sensorActivation.inputValue(),
    "off",
    `${label}: Sensor mode should default to activating when the sensor is off`,
  );
  assert(await actions.isVisible(), `${label}: Sensor mode should show night action controls`);
  assert(
    (await actionGroupGap()) >= 22,
    `${label}: Sensor mode should leave space before the night action controls`,
  );
  assert.strictEqual(
    await actionSelect.inputValue(),
    "clock",
    `${label}: switching to Sensor mode should preserve the selected night action`,
  );
  assert(await clockBrightness.isVisible(), `${label}: Sensor clock should show brightness`);
  assert(await clockTextColor.isVisible(), `${label}: Sensor clock should show its text colour`);

  before = posts.length;
  await sensorActivation.selectOption("on");
  await waitForPost(
    posts,
    {
      domain: "select",
      name: "screen__schedule_sensor_activation",
      action: "set",
      option: "Sensor On",
    },
    `${label}: Sensor mode posts the selected activation state`,
    before,
  );
  assert.strictEqual(
    await sensorActivation.inputValue(),
    "on",
    `${label}: Sensor activation choice should remain selected`,
  );

  before = posts.length;
  await sensorField.fill("binary_sensor.all_lights_on");
  await sensorField.blur();
  await clockBrightness.evaluate((input) => {
    input.value = "4";
    input.dispatchEvent(new Event("input", { bubbles: true }));
    input.dispatchEvent(new Event("change", { bubbles: true }));
  });
  await clockTextColor.fill("330000");
  await clockTextColor.blur();
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "screen_schedule_sensor_entity",
      action: "set",
      value: "binary_sensor.all_lights_on",
    },
    `${label}: Sensor mode posts the dedicated sensor entity`,
    before,
  );
  await waitForPost(
    posts,
    {
      domain: "number",
      name: "screen__schedule_clock_brightness",
      action: "set",
      value: "4",
    },
    `${label}: Sensor mode posts clock brightness`,
    before,
  );
  await waitForPost(
    posts,
    {
      domain: "text",
      name: "Screen: Schedule Clock Text Color",
      action: "set",
      value: "330000",
    },
    `${label}: Sensor mode posts clock text colour`,
    before,
  );

  await actionSelect.selectOption("screen_dimmed");
  assert(await dimmedBrightness.isVisible(), `${label}: Sensor Dimmed should show brightness`);
  assert.strictEqual(
    await clockBrightness.isVisible(),
    false,
    `${label}: Sensor Dimmed should hide clock controls`,
  );
  await actionSelect.selectOption("screen_off");
  assert(await wakeTimeout.isVisible(), `${label}: Sensor Screen Off should show wake controls`);
  assert.strictEqual(
    await dimmedBrightness.isVisible(),
    false,
    `${label}: Sensor Screen Off should hide dimmed brightness`,
  );

  await timeButton.click();
  assert.strictEqual(
    await sensorField.isVisible(),
    false,
    `${label}: returning to Time mode should hide the sensor field`,
  );
  await sensorButton.click();
  assert.strictEqual(
    await sensorField.inputValue(),
    "binary_sensor.all_lights_on",
    `${label}: trigger changes should preserve the sensor entity`,
  );

  await disabledButton.click();
  assert.strictEqual(
    await timeFields.isVisible(),
    false,
    `${label}: Disabled should hide time fields after interaction`,
  );
  assert.strictEqual(
    await sensorField.isVisible(),
    false,
    `${label}: Disabled should hide the sensor field after interaction`,
  );
  assert.strictEqual(
    await actions.isVisible(),
    false,
    `${label}: Disabled should hide shared night action controls`,
  );

  await page.getByRole("tab", { name: "Layout" }).click();
}

function panelConfigLabel(document, slot) {
  return String(document.buttons[slot] || "").split(";")[1] || "";
}

async function waitForNativeState(nativeState, predicate, label, timeoutMs = 10000) {
  const deadline = Date.now() + timeoutMs;
  let stableSince = 0;
  let stablePutCount = -1;
  while (Date.now() < deadline) {
    const putCount = nativeState.puts.length;
    if (predicate()) {
      if (stablePutCount !== putCount) {
        stablePutCount = putCount;
        stableSince = Date.now();
      } else if (Date.now() - stableSince >= 250) {
        return;
      }
    } else {
      stableSince = 0;
      stablePutCount = -1;
    }
    await new Promise((resolve) => setTimeout(resolve, 25));
  }
  assert.fail(`${label}: native state did not settle (${nativeState.requests.join(", ")})`);
}

async function seedNativeDocument(page, nativeState) {
  await page.evaluate(
    (events) => window.__seedEspState(events),
    nativeDocumentEvents(nativeState.document),
  );
  await page.waitForSelector('.sp-main [data-slot="2"]');
}

async function assertInlineCardNames(page, nativeState, label) {
  const title = page.locator('.sp-main [data-slot="1"] .sp-editable-title');
  const input = page.getByRole("textbox", { name: "Card name", exact: true });
  const fields = value => value.startsWith("~") ? value.slice(1).split(",").map(decodeConfigField) : value.split(";");
  const original = nativeState.document.buttons[1];
  const originalLabel = panelConfigLabel(nativeState.document, 1);
  await title.click();
  assert.strictEqual(await input.inputValue(), originalLabel, `${label}: starts with the saved name`);
  assert.strictEqual(await page.locator(".sp-settings-overlay.sp-visible").count(), 0);
  await input.fill('Kitchen <&> "; café');
  assert.strictEqual(nativeState.document.buttons[1], original, `${label}: typing does not save`);
  // A device update must not discard the editor, value, focus, or text selection.
  await input.evaluate(el => el.setSelectionRange(2, 5));
  await seedNativeDocument(page, nativeState);
  await page.waitForFunction(() => {
    const el = document.querySelector(".sp-card-name-input");
    return el === document.activeElement && el.selectionStart === 2 && el.selectionEnd === 5;
  });
  assert.strictEqual(await input.inputValue(), 'Kitchen <&> "; café');
  await input.press("Enter");
  await waitForNativeState(nativeState,
    () => fields(nativeState.document.buttons[1])[1] === 'Kitchen <&> "; café', `${label}: Enter saves`);
  await page.waitForFunction(name =>
    document.querySelector('.sp-main [data-slot="1"] .sp-editable-title')?.textContent === name,
    'Kitchen <&> "; café');
  assert.strictEqual(await title.textContent(), 'Kitchen <&> "; café', `${label}: names render as text`);
  assert.strictEqual(await input.count(), 0);
  const renamed = nativeState.document.buttons[1];
  assert.deepStrictEqual(fields(renamed).filter((_, i) => i !== 1),
    fields(original).filter((_, i) => i !== 1), `${label}: only the label changes`);
  await title.focus();
  await title.evaluate(el => { el.dataset.beforeNativeRefresh = "true"; });
  await seedNativeDocument(page, nativeState);
  await page.waitForFunction(() => {
    const title = document.querySelector('.sp-main [data-slot="1"] .sp-editable-title');
    return title && !title.dataset.beforeNativeRefresh && title === document.activeElement;
  });
  await page.keyboard.press("Enter");
  await input.fill("Cancelled");
  await input.press("Escape");
  assert.strictEqual(nativeState.document.buttons[1], renamed, `${label}: Escape cancels`);
  await title.click();
  await input.fill("Also cancelled");
  await page.locator(".sp-preview-hint, .sp-hint").first().click();
  await page.waitForFunction(() => !document.querySelector(".sp-card-name-input"));
  assert.strictEqual(nativeState.document.buttons[1], renamed, `${label}: clicking away cancels`);
  await title.click();
  await input.fill("   ");
  await input.press("Enter");
  await waitForNativeState(nativeState, () => fields(nativeState.document.buttons[1])[1] === "", `${label}: empty name restores fallback`);
  await title.click();
  await input.fill(originalLabel);
  await input.dispatchEvent("keydown", { key: "Enter", isComposing: true, bubbles: true });
  assert.strictEqual(await input.count(), 1, `${label}: composition Enter does not save`);
  assert.strictEqual(await page.locator('.sp-main [data-slot="1"]').getAttribute("draggable"), "false");
  await input.press("Enter");
  await waitForNativeState(nativeState, () => nativeState.document.buttons[1] === original, `${label}: restore main name`);
  await title.click({ modifiers: ["Control"] });
  assert.strictEqual(await input.count(), 0, `${label}: modified clicks still select`);
  await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
  await title.click();
  await input.fill("Subpage lamp");
  await input.press("Enter");
  await waitForNativeState(nativeState, () => nativeState.document.subpages[3].includes("Subpage lamp"), `${label}: save subpage card name`);
  assert.strictEqual(nativeState.document.buttons[1], original, `${label}: subpage rename leaves main alone`);
  await title.click();
  await input.fill("Kitchen");
  await input.press("Enter");
  await waitForNativeState(nativeState, () => nativeState.document.subpages[3].includes("Kitchen") && !nativeState.document.subpages[3].includes("Subpage lamp"), `${label}: restore subpage name`);
  const back = page.locator('.sp-back-btn .sp-editable-title');
  await back.click();
  await input.fill("Return home");
  await input.press("Enter");
  await waitForNativeState(nativeState, () => nativeState.document.subpages[3].includes("Return home"), `${label}: save Back name`);
  assert.strictEqual(await back.textContent(), "Return home");
  await back.click();
  await input.fill("Back");
  await input.press("Enter");
  await waitForNativeState(nativeState, () => !nativeState.document.subpages[3].includes("Return home"), `${label}: restore Back name`);
  await page.locator(".sp-back-btn .sp-back-hit").click();
  nativeState.document.buttons[1] = "camera.garden;Garden;Auto;Auto;;;image;;image_label";
  await seedNativeDocument(page, nativeState);
  await title.click();
  await input.fill("Garden camera");
  const box = await input.boundingBox();
  assert(box.width > 20 && box.height > 10, `${label}: image name editor is visible`);
  await input.press("Enter");
  await waitForNativeState(nativeState, () => fields(nativeState.document.buttons[1])[1] === "Garden camera", `${label}: image title saves`);
  assert.strictEqual(await title.locator(".sp-image-label-main").textContent(), "Garden camera");
  for (const [type, config] of [
    ["sensor text", ";Hidden name;Cog;Auto;sensor.machine;;sensor;text"],
    ["local sensor text", "room_temp;Hidden name;Cog;Auto;local;;sensor;text"],
    ["subpage text", ";Hidden name;Home;Auto;sensor.machine;;subpage;text"],
    ["media play status", "media_player.living;Hidden name;Auto;Auto;play_pause;;media;state"],
    ["media position status", "media_player.living;Hidden name;Auto;Auto;position;;media;state"],
    ["media controls legacy state", "media_player.living;Hidden name;Auto;Auto;control_modal;;media;;supporting_information=off"],
    ["media track details", "media_player.living;Hidden name;Auto;Auto;now_playing;;media"],
    ["weather condition", "weather.home;Hidden name;Auto;Auto;;;weather"],
    ["legacy weather forecast", "weather.home;Hidden name;Auto;Auto;;;weather_forecast"],
    ["calendar", "sensor.date;;Auto;Auto;;;calendar"],
    ["calendar datetime", "sensor.date;;Auto;Auto;;;calendar;datetime"],
    ["clock", ";;Auto;Auto;;;clock"],
    ["timezone", "Europe/London;;Auto;Auto;;;timezone"],
    ["screen_lock", ";;Lock;Lock Open;;;screen_lock"],
  ]) {
    nativeState.document.buttons[1] = config;
    await seedNativeDocument(page, nativeState);
    const card = page.locator('.sp-main [data-slot="1"]');
    await page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
    assert.strictEqual(await card.locator(".sp-editable-title").count(), 0,
      `${label}: ${type} does not offer renaming for generated text`);
    const generatedLabel = card.locator(".sp-btn-label");
    if (await generatedLabel.count()) {
      assert.strictEqual(await generatedLabel.getAttribute("tabindex"), null);
      await page.locator(".sp-preview-hint, .sp-hint").first().click();
      await generatedLabel.click();
      assert(await card.evaluate(el => el.classList.contains("sp-selected")),
        `${label}: clicking ${type} text still selects its card`);
      assert.strictEqual(await input.count(), 0);
    }
  }
  nativeState.document.buttons[1] = ";;Cog;Auto;sensor.machine;W;sensor;0;supporting_information=reading";
  await seedNativeDocument(page, nativeState);
  await page.waitForSelector('.sp-main [data-slot="1"] .sp-card-sublabel');
  assert.strictEqual(await title.textContent(), "sensor.machine", `${label}: a live reading keeps the sensor name fallback`);
  // The same families must still rename and persist when they display the name.
  for (const [type, config, expectedDetail] of [
    ["climate status", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=status"],
    ["climate actual", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=actual"],
    ["climate target", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=target"],
    ["climate status with icon", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=status,number_display=icon"],
    ["alarm status", "alarm_control_panel.home;Custom name;Security;Auto;;;alarm;;label_display=status"],
    ["garage status", "cover.garage;Custom name;Garage;Auto;;;garage;;label_display=status"],
    ["gate status", "cover.gate;Custom name;Gate;Auto;;;gate;;label_display=status"],
    ["climate", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=label"],
    ["climate icon", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=label,number_display=icon"],
    ["climate off", "climate.hall;Custom name;Thermostat;Auto;;;climate;;label_display=off"],
    ["cover off", "cover.blind;Custom name;Blinds;Auto;;;cover;;label_display=off"],
    ["sensor", ";Custom name;Cog;Auto;sensor.machine;;sensor;0"],
    ["local sensor", "room_temp;Custom name;Cog;Auto;local;;sensor;0"],
    ["subpage", ";Custom name;Home;Auto;;;subpage"],
    ["media controls status", "media_player.living;Custom name;Auto;Auto;control_modal;;media"],
    ["media controls off", "media_player.living;Custom name;Auto;Auto;control_modal;;media;;supporting_information=off,label_display=label"],
    ["media playback", "media_player.living;Custom name;Auto;Auto;play_pause;;media"],
    ["media position", "media_player.living;Custom name;Auto;Auto;position;;media"],
    ["switch reading status", "switch.plug;Custom name;Power Plug;Auto;sensor.power;W;;;supporting_information=reading"],
    ["sensor reading status", ";Custom name;Cog;Auto;sensor.machine;;sensor;text;supporting_information=reading"],
    ["cover position status", "cover.blind;Custom name;Blinds;Auto;toggle;;cover;;supporting_information=position"],
    ["speaker group status", "media_player.living;Custom name;Auto;Auto;speaker_group;;media;;supporting_information=group"],
    ["track position status", "media_player.living;Custom name;Auto;Auto;position;;media;;supporting_information=state"],
    ["media source status", "media_player.office_sonos;Custom name;Music;Auto;playlist;;media;;supporting_information=source,playlist_content_id=spotify%3Atrack%3Atest", "Spotify"],
    ["media player status", "media_player.office_sonos;Custom name;Music;Auto;playlist;;media;;supporting_information=player,playlist_content_id=test", "Office Sonos"],
    ["media type status", "media_player.office_sonos;Custom name;Music;Auto;playlist;;media;;supporting_information=media_type,playlist_content_id=test,playlist_content_type=album", "Album"],
    ["media playlist off", "media_player.office_sonos;Custom name;Music;Auto;playlist;;media;;playlist_content_id=test"],
    ["slider off", "number.volume;Custom name;Auto;Auto;;;slider;;supporting_information=off"],
    ["alarm", "alarm_control_panel.home;Custom name;Security;Auto;;;alarm;;label_display=name"],
    ["garage", "cover.garage;Custom name;Garage;Auto;;;garage;;label_display=label"],
    ["gate", "cover.gate;Custom name;Gate;Auto;;;gate;;label_display=label"],
  ]) {
    nativeState.document.buttons[1] = config;
    await seedNativeDocument(page, nativeState);
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"] .sp-editable-title')?.textContent === "Custom name");
    if (type.includes("status") || type === "climate actual" || type === "climate target") {
      const detail = page.locator('.sp-main [data-slot="1"] .sp-card-sublabel');
      if (expectedDetail) assert.strictEqual(await detail.textContent(), expectedDetail);
      assert(await detail.isVisible() && await detail.textContent(), `${label}: ${type} retains supporting text`);
      assert.strictEqual(await title.evaluate(el => getComputedStyle(el).whiteSpace), "nowrap");
    }
    if (type.endsWith(" off")) {
      assert.strictEqual(await page.locator('.sp-main [data-slot="1"] .sp-card-sublabel').count(), 0);
      assert.strictEqual(await title.evaluate(el => getComputedStyle(el).whiteSpace), "normal");
    }
    await title.click();
    const renamed = "Renamed " + type;
    await input.fill(renamed);
    await input.press("Enter");
    await waitForNativeState(nativeState, () => fields(nativeState.document.buttons[1])[1] === renamed,
      `${label}: ${type} name mode persists the rename`);
    await seedNativeDocument(page, nativeState);
    await page.waitForFunction(value => document.querySelector('.sp-main [data-slot="1"] .sp-editable-title')?.textContent === value, renamed);
  }
  async function openCardSettings(config) {
    nativeState.document.buttons[1] = config;
    await seedNativeDocument(page, nativeState);
    await page.waitForFunction(name => document.querySelector('.sp-main [data-slot="1"] .sp-editable-title')?.textContent === name, fields(config)[1]);
    const card = page.locator('.sp-main [data-slot="1"]');
    if (!(await card.evaluate(el => el.classList.contains("sp-selected"))))
      await card.click({ position: { x: 12, y: 12 } });
    await page.getByRole("button", { name: "Edit", exact: true }).click();
  }
  for (const [config, selected] of [
    ["climate.hall;Hall Climate;Auto;Auto;;;climate", "Auto (Status)"],
    ["climate.hall;Hall Actual;Auto;Auto;;;climate;;number_display=actual", "Auto (Target temperature)"],
    ["light.hall;Hall Brightness;Auto;Auto;;;light_brightness", "Brightness"],
    ["media_player.office;Office Playlist;Auto;Auto;playlist;;media;;supporting_information=source,playlist_content_id=spotify%3Atrack%3Atest", "Source"],
  ]) {
    await openCardSettings(config);
    if (selected.startsWith("Auto ("))
      await page.locator(".sp-settings-modal").getByRole("button", { name: "Card Settings", exact: true }).click();
    const select = page.locator(".sp-settings-modal").getByLabel("Supporting Information", { exact: true });
    assert.strictEqual(await select.locator("option").first().textContent(), "Off", `${label}: Off is the first dropdown option`);
    assert.strictEqual(await select.locator("option:checked").textContent(), selected,
      `${label}: the selected value is preserved`);
    if (selected === "Auto (Target temperature)") {
      assert.strictEqual(await select.locator('option[value="actual"]').count(), 0, "A temperature already shown above is excluded");
    }
    if (selected === "Auto (Status)") {
      await select.selectOption("off");
      await page.getByRole("button", { name: "Save", exact: true }).click();
      await waitForNativeState(nativeState, () => fields(nativeState.document.buttons[1])[8]?.includes("label_display=off"),
        `${label}: selecting Off saves the climate option`);
    } else {
      await page.locator(".sp-settings-close").click();
    }
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
  }

  await openCardSettings("switch.plug;Active reading;Power Plug;Auto");
  const modal = page.locator(".sp-settings-modal");
  await modal.getByRole("button", { name: "Card Settings", exact: true }).click();
  await modal.locator("#sp-inp-sensor-when-on-toggle + .sp-toggle-track").click();
  const sensor = modal.locator("#sp-inp-sensor");
  const supporting = modal.getByLabel("Supporting Information", { exact: true });
  assert.strictEqual(await supporting.count(), 0);
  await sensor.fill("sensor.power");
  assert.strictEqual(await supporting.count(), 1, `${label}: adding a sensor exposes the active reading immediately`);
  await supporting.selectOption("reading");
  await sensor.fill("");
  assert.strictEqual(await supporting.count(), 0, `${label}: clearing the sensor hides its options`);
  await sensor.fill("sensor.new_power");
  assert.strictEqual(await supporting.inputValue(), "reading", `${label}: replacing the sensor keeps the draft choice`);
  await modal.getByRole("button", { name: "Save", exact: true }).click();
  await waitForNativeState(nativeState, () => {
    const saved = fields(nativeState.document.buttons[1]);
    return saved[4] === "sensor.new_power" && saved[8]?.includes("supporting_information=reading");
  }, `${label}: the sensor and reading save together`);
  await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
  nativeState.document.buttons[1] = original;
  await seedNativeDocument(page, nativeState);
}

async function assertGuestWifiSettings(page, label) {
  await page.getByRole("tab", { name: "Layout" }).click();
  const emptyCell = page.locator(".sp-empty-cell:not(.sp-info-only-hidden)").first();
  assert(await emptyCell.count(), `${label}: guest Wi-Fi test needs an empty slot`);
  await emptyCell.click();
  await page.waitForSelector(".sp-settings-overlay.sp-visible");
  await page.locator('.sp-card-type-option[data-card-type="wifi_qr"]').click();
  const guestTab = page.locator("#sp-inp-wifi-tab-guest");
  assert.strictEqual(await guestTab.isChecked(), false, `${label}: Guest Wi-Fi defaults off`);
  assert.strictEqual(await page.locator("#sp-inp-wifi-guest-entity").count(), 0);
  await page.locator("#sp-inp-wifi-modal-tabs").click();
  await page.locator("#sp-inp-wifi-tab-guest + .sp-toggle-track").click();
  const guestEntity = page.locator("#sp-inp-wifi-guest-entity");
  await guestEntity.waitFor({ state: "visible" });
  await page.getByRole("button", { name: "Save", exact: true }).click();
  assert.strictEqual(await guestEntity.getAttribute("aria-invalid"), "true", `${label}: an enabled guest tab requires a switch`);
  await guestEntity.fill("light.guest_wifi");
  await page.getByRole("button", { name: "Save", exact: true }).click();
  assert.strictEqual(await guestEntity.getAttribute("aria-invalid"), "true", `${label}: Guest Wi-Fi rejects non-switch entities`);
  await guestEntity.fill("switch.guest_wifi");
  await guestEntity.blur();
  await page.locator("#sp-inp-wifi-card-type").selectOption("wifi_qr_card");
  assert.strictEqual(await guestEntity.inputValue(), "switch.guest_wifi");
  assert.strictEqual(await guestTab.isChecked(), true);
  await page.locator("#sp-inp-wifi-card-type").selectOption("wifi_qr");
  await page.locator("#sp-inp-wifi-tab-guest + .sp-toggle-track").click();
  await guestEntity.waitFor({ state: "detached" });
  await page.locator("#sp-inp-wifi-tab-guest + .sp-toggle-track").click();
  await guestEntity.waitFor({ state: "visible" });
  assert.strictEqual(await guestEntity.inputValue(), "switch.guest_wifi", `${label}: disabled tabs retain their switch`);
  await page.locator("#sp-inp-wifi-tab-guest + .sp-toggle-track").click();
  await page.locator(".sp-settings-close").click();
  await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay.sp-visible"));
}

async function assertAiLayoutAccessSettings(browser, testCase) {
  const nativeState = nativeConfigState(testCase.slug);
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState });
  const page = await context.newPage();
  await page.addInitScript(() => {
    Object.defineProperty(navigator, "clipboard", { value: undefined });
    document.execCommand = (command) => {
      if (command !== "copy" || !window.allowCopy) return false;
      window.copiedText = document.activeElement.value;
      return true;
    };
    window.allowCopy = true;
  });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    async function openToggle() {
      await page.getByRole("tab", { name: "System", exact: true }).click();
      await page.getByRole("heading", { name: "MCP Server", exact: true }).click();
      const toggle = page.getByRole("checkbox", { name: "Allow AI layout access" });
      await page.waitForFunction(() => document.querySelector("#sp-set-ai-layout-access")?.disabled === false);
      return toggle;
    }

    const heading = page.getByRole("heading", { name: "MCP Server", exact: true });
    const badge = page.locator('.card-header [aria-label="MCP server on"]');
    const toggle = await openToggle();
    await heading.click();
    assert(await badge.isHidden(), "the collapsed MCP header has no On badge while disabled");
    await heading.click();
    const banner = page.locator(".sp-info-panel#sp-ai-layout-access-description");
    assert(await banner.isVisible(), "MCP Server shows its description in the info banner");
    assert.equal(await banner.innerText(), "Turn on access to arrange your display with your AI assistant.");
    assert.equal(await toggle.getAttribute("aria-describedby"), "sp-ai-layout-access-description");
    assert.equal(await toggle.isChecked(), false, "AI layout access defaults to off");
    assert.equal(nativeState.puts.length, 0, "Viewing the toggle never opts the panel in");
    assert(await page.getByRole("link", { name: "Setup guide" }).isVisible());
    assert(await page.getByRole("button", { name: "Copy prompt" }).isHidden());
    assert(await page.getByRole("button", { name: "Setup prompt", exact: true }).isHidden());
    assert(await page.getByRole("button", { name: "Manual setup" }).isHidden());
    const track = page.locator("#sp-set-ai-layout-access + .sp-toggle-track");
    await track.click();
    await waitForNativeState(nativeState, () => nativeState.document.settings.ai_layout_access === "1",
      "enabling AI layout access persists the setting");
    await heading.click();
    await badge.waitFor({ state: "visible" });
    assert.equal(await badge.innerText(), "ON");

    await page.reload({ waitUntil: "domcontentloaded" });
    await page.getByRole("tab", { name: "System", exact: true }).click();
    await badge.waitFor({ state: "visible" });
    assert(await page.locator("#sp-set-ai-layout-access").isHidden(),
      "the saved On badge appears before expanding the MCP card");
    const savedToggle = await openToggle();
    assert.equal(await savedToggle.isChecked(), true, "AI layout access remains on after reload");
    assert(await badge.isHidden(), "the toggle shows the state while the MCP card is open");

    const serverUrl = "http://espcontrol.test/api/v1/espcontrol/mcp";
    assert.equal(await banner.innerText(), "Open Setup prompt, then copy and paste it into your AI assistant.");
    const manual = page.getByRole("button", { name: "Manual setup" });
    assert.equal(await manual.getAttribute("aria-expanded"), "false");
    assert(await page.getByLabel("Server URL").isHidden());

    const setup = page.getByRole("button", { name: "Setup prompt", exact: true });
    const promptField = page.getByRole("textbox", { name: "Setup prompt" });
    assert.equal(await setup.getAttribute("aria-expanded"), "false");
    assert(await promptField.isHidden(), "the prompt panel starts collapsed");
    await setup.press("Space");
    assert.equal(await setup.getAttribute("aria-expanded"), "true");
    assert(await promptField.isVisible(), "opening Setup prompt shows the prompt");
    const visiblePrompt = await promptField.inputValue();
    assert.equal(visiblePrompt, `Help me connect my EspControl display using MCP at ${serverUrl}.`);

    const copyPrompt = page.getByRole("button", { name: "Copy prompt" });
    await copyPrompt.click();
    assert.equal(await page.evaluate(() => window.copiedText), visiblePrompt);

    await page.evaluate(() => { window.allowCopy = false; });
    await copyPrompt.click();
    assert(await promptField.evaluate(el => document.activeElement === el &&
      el.selectionStart === 0 && el.selectionEnd === el.value.length),
      "the prompt is selected when clipboard access is blocked");

    await page.setViewportSize({ width: 360, height: 740 });
    assert(await page.locator(".sp-mcp-setup").evaluate(el => el.scrollWidth <= el.clientWidth + 1),
      "MCP setup fits a narrow viewport");
    await manual.click();
    assert.equal(await manual.getAttribute("aria-expanded"), "true");
    assert.equal(await page.getByLabel("Server URL").inputValue(), serverUrl);
    assert(await page.locator(".sp-mcp-setup").evaluate(el => el.scrollWidth <= el.clientWidth + 1),
      "expanded manual setup fits a narrow viewport");
    await page.evaluate(() => { window.allowCopy = true; });
    await page.getByRole("button", { name: "Copy URL" }).click();
    assert.equal(await page.evaluate(() => window.copiedText), serverUrl);

    await track.click();
    await waitForNativeState(nativeState, () => !("ai_layout_access" in nativeState.document.settings),
      "turning AI layout access off removes the opt-in");
    await copyPrompt.waitFor({ state: "hidden" });
    await heading.click();
    await badge.waitFor({ state: "hidden" });
  } finally {
    await context.close();
  }
}

async function assertNativeLayoutStartup(browser, testCase) {
  const nativeState = nativeConfigState(testCase.slug);
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState });
  const missingEntities = [];
  await context.route(/\/text\/(Button(%20|_)Order|Button(%20|_)On(%20|_)Color|(?:Button|Subpage)(%20|_)\d+(%20|_)Config[^/?]*)\b/i, route => {
    missingEntities.push(new URL(route.request().url()).pathname);
    return route.fulfill({ status: 404, body: "Not found" });
  });
  // The API may advertise support just before a rebooting panel can serve the document.
  await context.route("**/api/v1/config", route => route.fulfill({ status: 503, body: "Starting up" }), { times: 1 });
  try {
    const page = await context.newPage();
    await page.goto(`http://espcontrol.test/${testCase.slug}`, { waitUntil: "domcontentloaded" });
    await page.locator(".sp-banner.sp-offline").waitFor({ state: "visible" });
    await page.locator('.sp-main [data-slot="2"]').getByText("Energy", { exact: true }).waitFor();
    assert.strictEqual(await page.locator(".sp-banner.sp-offline").count(), 0);
    await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
    await page.locator(".sp-main").getByText("Kitchen", { exact: true }).waitFor();
    assert.deepStrictEqual(missingEntities, [], `${testCase.name}: native startup does not request removed entities`);
    assert.strictEqual(nativeState.puts.length, 0, `${testCase.name}: startup leaves the saved layout intact`);
  } finally {
    await context.close();
  }
}

async function assertNativeProfileJourney(browser, testCase, documentVersions = [1]) {
  const nativeState = nativeConfigState(testCase.slug);
  nativeState.documentVersions = documentVersions;
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState });
  const page = await context.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.at(-1)?.readyState === 1);
    if (testCase.exerciseInteractions) {
      // Wait for the saved layout before seeding events that also render the grid.
      // A late startup response would otherwise clear a newly selected empty slot.
      await page.locator('.sp-main [data-slot="2"]').getByText("Energy", { exact: true }).waitFor();
    }
    await seedNativeDocument(page, nativeState);
    if (testCase.exerciseInteractions) await assertGuestWifiSettings(page, testCase.name);

    await assertInlineCardNames(page, nativeState, testCase.name);
    await assertSubpageTitleTypography(page, testCase.name, nativeState);

    const sensor = page.locator('.sp-main [data-slot="2"]');
    assert(
      (await sensor.textContent()).includes("Energy"),
      `${testCase.name}: sensor preview renders before editing`,
    );
    await sensor.click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
    const cardSettings = page
      .locator(".sp-settings-modal .sp-disclosure")
      .filter({ hasText: "Card Settings" })
      .first();
    if (!(await page.locator("#sp-inp-label").isVisible())) {
      await cardSettings.locator(".sp-disclosure-button").click();
    }
    const editedLabel = `Accepted ${testCase.slug}`;
    await page.locator("#sp-inp-label").fill(editedLabel);
    const beforeSave = nativeState.puts.length;
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(
      (label) => document.querySelector('.sp-main [data-slot="2"]')?.textContent?.includes(label),
      editedLabel,
    );
    await waitForNativeState(
      nativeState,
      () => nativeState.puts.length > beforeSave &&
        panelConfigLabel(nativeState.document, 2) === editedLabel,
      `${testCase.name}: native sensor save`,
    );
    assert.strictEqual(
      panelConfigLabel(nativeState.document, 2),
      editedLabel,
      `${testCase.name}: sensor edit saves through native PanelConfig ` +
        `(PUT labels: ${nativeState.puts.map((put) => panelConfigLabel(put.document, 2)).join(" -> ")})`,
    );

    const sourceCount = await page.evaluate(() => window.__eventSources.length);
    await page.evaluate(() => window.__disconnectEsp());
    await page.waitForFunction(
      (count) => window.__eventSources.length > count,
      sourceCount,
      { timeout: 7000 },
    );
    await seedNativeDocument(page, nativeState);
    assert(
      (await page.locator('.sp-main [data-slot="2"]').textContent()).includes(editedLabel),
      `${testCase.name}: reconnect reloads the saved sensor card`,
    );

    await page.reload({ waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await seedNativeDocument(page, nativeState);
    assert(
      (await page.locator('.sp-main [data-slot="2"]').textContent()).includes(editedLabel),
      `${testCase.name}: reload retains the native sensor edit`,
    );

    await openBackupControls(page);
    const downloadPromise = page.waitForEvent("download");
    await page.getByRole("button", { name: "Export", exact: true }).click();
    const download = await downloadPromise;
    const downloadPath = await download.path();
    assert(downloadPath, `${testCase.name}: backup export creates a file`);
    const archive = readStoredZip(new Uint8Array(fs.readFileSync(downloadPath)));
    const backup = JSON.parse(Buffer.from(archive["backup.json"]).toString("utf8"));
    assert.strictEqual(backup.version, 2, `${testCase.name}: backup export uses v2`);
    assert.strictEqual(
      backup.native_config.device_profile,
      testCase.slug,
      `${testCase.name}: backup includes the native device profile`,
    );

    const restoredLabel = `Restored ${testCase.slug}`;
    const restoredDocument = JSON.parse(JSON.stringify(nativeState.document));
    const restoredFields = restoredDocument.buttons[2].split(";");
    restoredFields[1] = restoredLabel;
    restoredDocument.buttons[2] = restoredFields.join(";");
    restoredDocument.settings.future_native_setting = `native-${testCase.slug}`;
    backup.buttons[1].label = `Readable ${testCase.slug}`;
    backup.native_config = createPanelConfigBackupPayload(
      encodePanelConfig(restoredDocument),
    );
    const beforeRestore = nativeState.puts.length;
    await importBackup(page, backup, `native-restore-${testCase.slug}`);
    await page.waitForSelector(".sp-banner.sp-success", { timeout: 10000 });
    await waitForNativeState(
      nativeState,
      () => nativeState.puts.length > beforeRestore &&
        panelConfigLabel(nativeState.document, 2) === restoredLabel,
      `${testCase.name}: native backup restore`,
    );
    assert.strictEqual(
      panelConfigLabel(nativeState.document, 2),
      restoredLabel,
      `${testCase.name}: backup restore writes the native document`,
    );
    assert.strictEqual(
      nativeState.document.settings.future_native_setting,
      `native-${testCase.slug}`,
      `${testCase.name}: backup restore retains native-only settings`,
    );
    await page.reload({ waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await seedNativeDocument(page, nativeState);
    assert(
      (await page.locator('.sp-main [data-slot="2"]').textContent()).includes(restoredLabel),
      `${testCase.name}: restored backup survives a reload`,
    );
    assert.deepStrictEqual(errors, [], `${testCase.name}: native journey has no browser errors`);
    assert(nativeState.puts.length > 0 && nativeState.puts.every(put => put.version === (documentVersions.includes(2) ? 2 : 1)),
      `${testCase.name}: every editor save and backup restore uses the negotiated representation`);
  } finally {
    await context.close();
  }
}

async function assertNativeBackupPreservation(browser, testCase, documentVersions = [1]) {
  const nativeState = nativeConfigState(testCase.slug);
  nativeState.documentVersions = documentVersions;
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState });
  const page = await context.newPage();
  const errors = [];
  page.on("pageerror", error => errors.push(error.message));
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    // The seeded events can paint the grid before the initial snapshot arrives.
    // Simulate the other browser saving only after this editor has loaded it.
    await page.waitForLoadState("networkidle");
    assert((await page.locator('.sp-main [data-slot="1"]').textContent()).includes("Kitchen"));
    // Another browser saves a record before its SSE projection reaches this editor.
    nativeState.document.buttons[1] = "light.other;Saved elsewhere;Lightbulb;Auto";
    nativeState.document.settings.button_order = "1,3";
    nativeState.document.settings.button_on_color = "123ABC";
    nativeState.document.settings.future_native_setting = "温度🌡️".repeat(100);
    nativeState.document.buttons[testCase.slots] = "sensor.inactive;Inactive;Gauge;Auto;;;sensor";
    nativeState.document.subpages[testCase.slots] = "~B,1|,light.hidden,Hidden,Lightbulb,Auto";
    const expectedBytes = encodePanelConfig(nativeState.document);
    await openBackupControls(page);
    const downloadPromise = page.waitForEvent("download");
    await page.getByRole("button", { name: "Export", exact: true }).click();
    const backup = readDownloadedBackup(await (await downloadPromise).path());
    assert.deepStrictEqual(Array.from(decodePanelConfigBackupPayload(backup.native_config)), Array.from(expectedBytes),
      `${testCase.name}: exported native bytes include unknown settings and inactive records`);
    assert.strictEqual(backup.buttons[0].label, "Saved elsewhere", "portable cards project the same saved document");
    assert.strictEqual(backup.button_order, "1,3", "portable order projects the saved document");
    assert.strictEqual(backup.button_on_color, "123ABC", "portable colour projects the saved document");
    assert((await page.locator('.sp-main [data-slot="1"]').textContent()).includes("Kitchen"),
      "exporting a current snapshot does not mutate the editor's displayed state");

    const unexpectedDownloads = [];
    page.on("download", download => unexpectedDownloads.push(download.suggestedFilename()));
    const configPath = "http://espcontrol.test/api/v1/config";
    const failExport = async (reply) => {
      await context.route(configPath, route => route.fulfill(reply));
      await page.locator(".sp-banner").evaluate(node => { node.className = "sp-banner"; node.textContent = ""; });
      await page.getByRole("button", { name: "Export", exact: true }).click();
      await page.getByText("Could not export the backup. Check that changes have saved and the panel is connected, then try again.", { exact: true }).waitFor();
      assert.deepStrictEqual(unexpectedDownloads, [], "an unreadable native document cannot download a partial backup");
      await context.unroute(configPath);
    };
    for (const status of [401, 403, 404, 503]) await failExport({ status, body: "unavailable" });
    await failExport({ status: 200, body: Buffer.from([1, 2, 3]) });
    await failExport({ status: 200, body: Buffer.from(encodePanelConfig({
      ...nativeState.document, deviceProfile: "different-panel",
    })) });
    const retryDownload = page.waitForEvent("download");
    await page.getByRole("button", { name: "Export", exact: true }).click();
    await retryDownload;
    assert.strictEqual(unexpectedDownloads.length, 1, "export recovers when the saved document becomes readable");
    assert.strictEqual(nativeState.puts.length, 0, "backup export never writes panel configuration");
    assert.deepStrictEqual(errors, [], "snapshot export has no browser errors");
  } finally { await context.close(); }
}

async function assertRetainedBackupAdmission(browser, testCase) {
  const message = "This backup needs newer panel firmware to restore all saved cards and settings. Update the panel before importing it. No backup settings were changed.";
  for (const mode of ["missing", "false", "malformed", "missing-portable", "current-v1", "current-v2", "legacy", "legacy-native-setting"]) {
    const nativeState = nativeConfigState(testCase.slug);
    nativeState.documentVersions = mode === "current-v2" ? [1, 2] : [1];
    nativeState.preservesInactiveRecords = mode.startsWith("current") ? true
      : mode === "false" ? false : mode === "malformed" ? "true" : undefined;
    const legacy = mode.startsWith("legacy");
    const accepted = mode.startsWith("current") || mode === "missing-portable";
    const context = await browser.newContext({ viewport: testCase.viewport });
    await installRoutes(context, testCase.slug, legacy ? {} : { nativeState });
    const page = await context.newPage();const errors = [], posts = [];
    page.on("pageerror", error => errors.push(error.message));
    await installFakeEventSource(page);
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
      await page.waitForSelector("#sp-app");
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      if (!legacy) await seedNativeDocument(page, nativeState);
      const backup = backupFixture(testCase.slug, testCase.slots, testCase.slug);
      delete backup.settings;delete backup.screen;
      const document = decodePanelConfig(decodePanelConfigBackupPayload(backup.native_config));
      document.settings.future_retained = "温度 🌡️";
      if (mode !== "legacy-native-setting" && mode !== "missing-portable") {
        document.buttons[31] = "";
        document.buttons[32] = "sensor.hidden;Retained;Auto;Auto;;;sensor;;";
        document.subpages[32] = "B|sensor.hidden:Retained:Auto:Auto:::sensor::";
      }
      backup.native_config = createPanelConfigBackupPayload(encodePanelConfig(document));
      const before = JSON.stringify(nativeState.document), generation = nativeState.generation;
      page.on("request", request => { if (request.method() === "POST") posts.push(request.url()); });
      await importBackup(page, backup, `retained-backup-${mode}`);
      if (accepted) {
        await waitForNativeState(nativeState, () => nativeState.document.settings.future_retained === "温度 🌡️", "supported retained backup");
        if (mode !== "missing-portable") assert.strictEqual(nativeState.document.buttons[31], "", "explicit empty records survive supported restores");
        assert.strictEqual(nativeState.document.subpages[32], document.subpages[32]);
        assert.strictEqual(nativeState.document.settings.future_retained, "温度 🌡️");
      } else {
        await page.getByText(message, { exact: true }).waitFor();
        assert.strictEqual(nativeState.puts.length, 0, `${mode}: no native PUT`);
        assert.deepStrictEqual(posts, [], `${mode}: no legacy or unrelated setting POST`);
        assert.strictEqual(nativeState.generation, generation);
        assert.strictEqual(JSON.stringify(nativeState.document), before);
      }
      assert.deepStrictEqual(errors, [], `${mode}: no browser exceptions`);
    } finally { await context.close(); }
  }
}

async function assertLegacyProfileFallback(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug);
  const page = await context.newPage();
  const posts = [];
  page.on("request", (request) => {
    const requestUrl = new URL(request.url());
    if (request.method() === "POST" && requestUrl.hostname === "espcontrol.test") {
      posts.push(postRecord(request.url()));
    }
  });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await page.evaluate((events) => window.__seedEspState(events), seededEvents());
    await page.waitForSelector('.sp-main [data-slot="2"]');
    await page.locator('.sp-main [data-slot="2"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    const cardSettings = page
      .locator(".sp-settings-modal .sp-disclosure")
      .filter({ hasText: "Card Settings" })
      .first();
    if (!(await page.locator("#sp-inp-label").isVisible())) {
      await cardSettings.locator(".sp-disclosure-button").click();
    }
    await page.locator("#sp-inp-label").fill(`Legacy ${testCase.slug}`);
    const before = posts.length;
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForAnyPost(
      posts,
      [
        { domain: "text", name: "button_2_config", action: "set" },
        { domain: "text", name: "Button 2 Config", action: "set" },
      ],
      `${testCase.name}: unsupported native API falls back to legacy save`,
      before,
    );
  } finally {
    await context.close();
  }
}

async function assertLegacyRestoreVerificationFailure(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { truncateLegacyText: "button_16_config" });
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources && window.__eventSources.length > 0);
    await page.evaluate((events) => window.__seedEspState(events), seededEvents());
    await importBackup(page, backupFixture(testCase.slug, testCase.slots), "truncated-legacy-backup");
    await page.waitForSelector(".sp-banner.sp-error", { timeout: 30000 });
    const message = await page.locator(".sp-banner").textContent();
    assert(message.includes("Button 16 Config"), "legacy verification identifies a truncated slot");
    assert(!message.includes("successfully"), "legacy verification failure suppresses import success");
  } finally {
    await context.close();
  }
}

async function assertOfflineProfileFallback(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { offlineFallback: true });
  const page = await context.newPage();
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app", { timeout: 5000 });
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await page.evaluate((events) => window.__seedEspState(events), seededEvents());
    await page.waitForSelector(".sp-main > .sp-btn");
    assert.strictEqual(
      await page.evaluate(() => globalThis.__ESPCONTROL_USING_EMBEDDED__),
      true,
      `${testCase.name}: failed remote bundle starts the embedded editor`,
    );
    assert.deepStrictEqual(
      errors,
      [],
      `${testCase.name}: embedded offline fallback has no browser errors`,
    );
  } finally {
    await context.close();
  }
}

async function assertMediaCoverArtCompactPreview(page, label) {
  const layout = await page.evaluate(() => {
    const card = document.querySelector('.sp-main [data-slot="4"]');
    const artist = card.querySelector(".sp-media-now-artist");
    const standardLabel = document.querySelector('.sp-main [data-slot="1"] .sp-btn-label');
    const artistStyle = getComputedStyle(artist);
    const standardStyle = getComputedStyle(standardLabel);
    const largeCard = card.cloneNode(true);
    largeCard.classList.remove("sp-media-cover-details-single");
    largeCard.classList.add("sp-btn-big");
    largeCard.style.cssText = "position:fixed;left:-1000px;top:0;width:400px;height:400px";
    document.body.appendChild(largeCard);
    const largeTitleRect = largeCard.querySelector(".sp-media-cover-details-title").getBoundingClientRect();
    const largeArtistRow = largeCard.querySelector(".sp-media-cover-details-row");
    const largeArtistRect = largeArtistRow.querySelector(".sp-media-now-artist").getBoundingClientRect();
    const largeArtistMarginTop = parseFloat(getComputedStyle(largeArtistRow).marginTop);
    const extraLargeCard = card.cloneNode(true);
    extraLargeCard.classList.remove("sp-media-cover-details-single");
    extraLargeCard.classList.add("sp-btn-extra-large");
    extraLargeCard.style.cssText = "position:fixed;left:-1000px;top:0;width:600px;height:600px";
    document.body.appendChild(extraLargeCard);
    const extraLargeTitleLineClamp = getComputedStyle(
      extraLargeCard.querySelector(".sp-media-cover-details-title"),
    ).webkitLineClamp;
    const extraLargeArtistFontWeight = getComputedStyle(
      extraLargeCard.querySelector(".sp-media-now-artist"),
    ).fontWeight;
    const result = {
      compactClass: card.classList.contains("sp-media-cover-details-single"),
      whiteSpace: artistStyle.whiteSpace,
      textOverflow: artistStyle.textOverflow,
      fontFamily: artistStyle.fontFamily,
      fontSize: artistStyle.fontSize,
      fontWeight: artistStyle.fontWeight,
      standardFontFamily: standardStyle.fontFamily,
      standardFontSize: standardStyle.fontSize,
      standardFontWeight: standardStyle.fontWeight,
      hasTypeBadge: Boolean(card.querySelector(".sp-type-badge")),
      largeArtistMarginTop,
      largeTitleArtistGap: largeArtistRect.top - largeTitleRect.bottom,
      extraLargeTitleLineClamp,
      extraLargeArtistFontWeight,
    };
    largeCard.remove();
    extraLargeCard.remove();
    return result;
  });

  assert(layout.compactClass, `${label}: 1x1 Cover Art details preview uses its compact layout`);
  assert.strictEqual(layout.whiteSpace, "nowrap", `${label}: 1x1 Cover Art artist stays on one line`);
  assert.strictEqual(layout.textOverflow, "ellipsis", `${label}: long 1x1 Cover Art artists truncate cleanly`);
  assert.strictEqual(layout.fontFamily, layout.standardFontFamily, `${label}: Cover Art artist uses the card-label font`);
  assert.strictEqual(layout.fontSize, layout.standardFontSize, `${label}: Cover Art artist uses the card-label size`);
  assert.strictEqual(layout.fontWeight, layout.standardFontWeight, `${label}: Cover Art artist uses the card-label weight`);
  assert.strictEqual(layout.hasTypeBadge, false, `${label}: 1x1 Cover Art omits the card-type icon`);
  assert(layout.largeArtistMarginTop > 0, `${label}: 2x2 Cover Art artist has extra top spacing`);
  assert(layout.largeTitleArtistGap >= layout.largeArtistMarginTop - 1, `${label}: 2x2 Cover Art title and artist remain separated`);
  assert.strictEqual(layout.extraLargeTitleLineClamp, "5", `${label}: 3x3 Cover Art title is limited to five lines`);
  assert.strictEqual(layout.extraLargeArtistFontWeight, "300", `${label}: 3x3 Cover Art artist uses a light font weight`);
}

async function assertCardIconsTopLeft(page, label) {
  const icons = await page.evaluate(() =>
    Array.from(document.querySelectorAll(
      ".sp-main > .sp-btn .sp-btn-icon, .sp-main > .sp-btn .sp-image-preview-icon",
    )).map((icon) => {
      const card = icon.closest(".sp-btn");
      const cardRect = card.getBoundingClientRect();
      const iconRect = icon.getBoundingClientRect();
      const iconStyle = getComputedStyle(icon);
      const cardStyle = getComputedStyle(card);
      const inFlow = iconStyle.position === "relative";
      const sliderPreview = card.querySelector(".sp-slider-preview");
      return {
        visible: iconRect.width > 0 && iconRect.height > 0,
        leftGap: iconRect.left - cardRect.left,
        topGap: iconRect.top - cardRect.top,
        leftInset: parseFloat(inFlow ? cardStyle.paddingLeft : iconStyle.left) || 0,
        topInset: parseFloat(inFlow ? cardStyle.paddingTop : iconStyle.top) || 0,
        iconZIndex: parseInt(iconStyle.zIndex, 10) || 0,
        sliderZIndex: sliderPreview
          ? (parseInt(getComputedStyle(sliderPreview).zIndex, 10) || 0)
          : null,
      };
    }).filter((measurement) => measurement.visible),
  );
  assert(icons.length > 0, `${label}: preview contains visible card icons`);
  for (const icon of icons) {
    assert(
      Math.abs(icon.leftGap - icon.leftInset) <= 3,
      `${label}: card icon is inset from the left edge by the shared card padding (${JSON.stringify(icon)})`,
    );
    assert(
      Math.abs(icon.topGap - icon.topInset) <= 3,
      `${label}: card icon is inset from the top edge by the shared card padding (${JSON.stringify(icon)})`,
    );
    if (icon.sliderZIndex !== null) {
      assert(
        icon.iconZIndex > icon.sliderZIndex,
        `${label}: slider card icon stays above its fill overlay (${JSON.stringify(icon)})`,
      );
    }
  }
}

async function assertTimerEntityValidation(page) {
  await page.locator(".sp-main .sp-empty-cell").first().click();
  await page.getByRole("button", { name: "Timer card type", exact: true }).click();
  const entity = page.locator("#sp-inp-entity");
  await entity.waitFor({ state: "visible" });
  assert.strictEqual(await entity.evaluate(el => !!el.closest(".sp-disclosure")), false);
  const save = page.locator(".sp-settings-modal .sp-save-btn");
  await save.click();
  await page.getByText("Add a timer entity before saving.", { exact: true }).waitFor();
  await entity.fill("switch.kitchen");
  await save.click();
  await page.getByText("Choose a timer entity (timer.*).", { exact: true }).waitFor();
  await entity.fill("timer.kitchen");
  await save.click();
  await page.waitForFunction(() =>
    !document.querySelector(".sp-settings-overlay.sp-visible"));
}

async function runCase(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  const expectedMissingReadUrls = new Set();
  await installRoutes(context, testCase.slug, { expectedMissingReadUrls });
  const page = await context.newPage();
  const errors = [];
  const posts = [];
  const thirdPartyAssetRequests = [];

  page.on("pageerror", (error) => errors.push(error.message));
  page.on("console", (message) => {
    if (message.type() === "error" &&
        message.text() === "Failed to load resource: the server responded with a status of 404 (Not Found)" &&
        expectedMissingReadUrls.has(message.location().url)) return;
    if (message.type() === "error" || message.type() === "warning")
      errors.push(`[${message.type()}] ${message.text()} (${message.location().url})`);
  });
  page.on("request", (request) => {
    const requestUrl = new URL(request.url());
    if (
      ["cdn.jsdelivr.net", "fonts.googleapis.com", "cdn.buymeacoffee.com"].includes(
        requestUrl.hostname,
      )
    ) {
      thirdPartyAssetRequests.push(requestUrl.href);
    }
    if (
      request.method() === "POST" &&
      requestUrl.hostname === "espcontrol.test"
    ) {
      posts.push(postRecord(request.url()));
    }
  });
  await installFakeEventSource(page);

  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, {
      waitUntil: "domcontentloaded",
    });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(
      () => window.__eventSources && window.__eventSources.length > 0,
    );
    await page.evaluate(
      (events) => window.__seedEspState(events),
      seededEvents(),
    );
    await page.waitForSelector(".sp-main > .sp-btn");
    await page.waitForTimeout(100);

    assert.deepStrictEqual(
      errors,
      [],
      `${testCase.name}: browser errors were reported`,
    );
    assert.deepStrictEqual(
      thirdPartyAssetRequests,
      [],
      `${testCase.name}: the editor should not need third-party CDN assets`,
    );
    const iconStyle = await page.evaluate(() => {
      const style = document.getElementById("espcontrol-local-web-assets");
      return style ? style.textContent || "" : "";
    });
    assert(
      iconStyle.includes(".mdi-cog::before{content:'\\F0493'}"),
      `${testCase.name}: the local icon stylesheet should use a CSS codepoint escape`,
    );
    assert(
      iconStyle.includes("@font-face{font-family:'Inter'"),
      `${testCase.name}: the local stylesheet should embed the interface font`,
    );
    assert.strictEqual(
      await page.locator(".sp-support-link").textContent(),
      "Buy me a coffee",
      `${testCase.name}: the support button should retain its recognised label`,
    );
    const supportPosition = await page.locator(".sp-support-btn").evaluate((button) => {
      const bounds = button.getBoundingClientRect();
      return {
        position: getComputedStyle(button).position,
        right: window.innerWidth - bounds.right,
        bottom: window.innerHeight - bounds.bottom,
      };
    });
    assert.deepStrictEqual(
      supportPosition,
      { position: "fixed", right: 28, bottom: 28 },
      `${testCase.name}: the support button should float in the bottom-right corner`,
    );
    assertNoLayoutBreaks(
      await measureCoreLayout(page),
      testCase.name,
      testCase,
    );
    await assertCardIconsTopLeft(page, testCase.name);
    await assertClockBarTypographyAndIconLayout(page, testCase.name);
    if (testCase.mediaCoverArtSupported) {
      await assertMediaCoverArtCompactPreview(page, testCase.name);
    }
    await assertSettingsPage(page, testCase.name, testCase, posts);
    if (testCase.exerciseInteractions) {
      await assertNightScheduleSensorControls(page, posts, testCase.name);
    }
    assertNoLayoutBreaks(
      await measureCoreLayout(page),
      `${testCase.name} after settings`,
      testCase,
    );
    await assertCoverSettingsPanels(page, testCase.name);
    if (testCase.mediaCoverArtSupported) {
      await assertMediaCoverArtSettingsPanels(page, testCase.name);
    }
    await assertAlarmSettingsPanels(page, testCase.name);
    await assertPlaylistValidationOpensSourcePanel(page, testCase.name);
    await assertSpeakerGroupEditorAndPreview(page, posts, testCase.name);
    if (testCase.exerciseInteractions) {
      await assertContextColourPicker(browser, testCase);
      await assertCardActiveColourControls(page, posts, testCase.name);
      await assertMobileTabLayout(page, testCase.name, testCase.viewport);
      await assertAllCardSettingsGrouped(page, posts, testCase.name);
      await assertFanOptionalLightSettings(page, testCase.name);
      await assertWebhookSettingsPanel(page, posts, testCase.name);
      await assertNumberActionRequiresValue(page, posts, testCase.name);
      await assertCameraRefreshSettings(page, posts, testCase.name);
    }
    await assertInternalControlsPanel(page, posts, testCase.name);
    await assertEmptyCellSettings(page, posts, testCase.name);
    await assertNewMediaCardDefaults(
      page,
      posts,
      testCase.name,
      testCase.mediaCoverArtSupported,
    );
    if (testCase.exerciseInteractions) {
      await assertClockBarEditorSmoke(page, posts, testCase.name);
      await assertBackupImportSmoke(page, posts, testCase);
      await assertEditSmoke(page, posts, errors);
      await assertCardTransferSmoke(page, posts, testCase.name);
      await assertApplySmoke(page, posts, errors);
    } else if (testCase.exerciseDeviceMocks) {
      await assertBackupImportSmoke(page, posts, testCase);
    }
    if (testCase.slug === "guition-esp32-p4-jc1060p470") {
      await assertTimerEntityValidation(page);
    }
  } catch (error) {
    fs.mkdirSync(FAILURE_DIR, { recursive: true });
    try {
      await page.screenshot({
        path: path.join(FAILURE_DIR, `${testCase.name}-${testCase.slug}.png`),
        fullPage: true,
        timeout: 5000,
      });
    } catch (screenshotError) {
      console.error(`${testCase.name}: could not capture failure screenshot: ${screenshotError.message}`);
    }
    throw error;
  } finally {
    await context.close();
  }
}

async function assertHomeAssistantArtworkWithoutEvents(browser) {
  const testCase = CASES.find(item => item.slug === "guition-esp32-p4-jc1060p470-v2");
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState: nativeConfigState(testCase.slug) });
  let mode = "Manual";
  let health = "Manual connection";
  let automaticHealthReads = 0;
  await context.route("http://espcontrol.test/**", route => {
    const url = new URL(route.request().url());
    const name = decodeURIComponent(url.pathname).toLowerCase().replaceAll(" ", "_");
    if (name === "/text_sensor/home_assistant_artwork_connection_health") {
      const reported = health;
      if (mode === "Automatic" && ++automaticHealthReads === 1) health = "Images received";
      return route.fulfill({ json: { id: "text_sensor/Home Assistant Artwork Connection Health", state: reported } });
    }
    if (name === "/text_sensor/home_assistant_artwork_endpoint") {
      return route.fulfill({ json: { id: "text_sensor/Home Assistant Artwork Endpoint", state: mode + " — http://ha.test:8123" } });
    }
    if (name === "/select/home_assistant_artwork_connection" || name === "/select/home_assistant_artwork_endpoint_mode") {
      return route.fulfill({ json: { id: "select/Home Assistant Artwork Connection", state: mode } });
    }
    if (route.request().method() === "POST" && name.startsWith("/select/home_assistant_artwork_")) {
      assert.equal(url.searchParams.get("option"), "Automatic");
      mode = "Automatic";
      health = "Checking connection";
      return route.fulfill({ status: 200 });
    }
    return route.fallback();
  });
  try {
    const page = await context.newPage();
    await page.goto(`http://espcontrol.test/${testCase.slug}`);
    await page.getByRole("tab", { name: "System", exact: true }).click();
    const card = page.locator("#sp-device .card").filter({
      has: page.getByRole("heading", { name: "Home Assistant", exact: true }),
    });
    await card.locator(".card-header").click();
    const endpoint = card.locator("#sp-ha-artwork-endpoint-status");
    const connection = card.locator("#sp-set-ha-artwork-endpoint-mode");
    const received = card.locator("#sp-ha-artwork-endpoint-health");
    await page.getByText("Manual connection", { exact: true }).waitFor();
    assert.equal(await connection.inputValue(), "Manual");
    await connection.selectOption("Automatic");
    assert.equal(await received.innerText(), "Checking connection");
    await card.locator(".card-header").click();
    await card.locator(".sp-card-badge").waitFor({ state: "visible", timeout: 5000 });
    await card.locator(".card-header").click();
    await received.locator(".mdi-check:first-child").waitFor({ state: "visible", timeout: 5000 });
    assert.equal(await received.innerText(), "Images received");
    assert(await endpoint.isHidden());
    assert(automaticHealthReads >= 2, "the editor continues polling with the event stream disabled");
  } finally {
    await context.close();
  }
}

async function assertHostedCompatibility(browser) {
  const testCase = CASES.find(item => item.slug === "guition-esp32-p4-jc8012p4a1-v2");
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState: nativeConfigState(testCase.slug) });
  const firmwareBody = "test firmware download";
  let releaseDownload;
  const downloadReady = new Promise(resolve => { releaseDownload = resolve; });
  await context.route("https://jtenniswood.github.io/**/*.ota.bin", async route => {
    await downloadReady;
    return route.fulfill({
      status: 200,
      contentType: "application/octet-stream",
      headers: { "Access-Control-Allow-Origin": "*" },
      body: firmwareBody,
    });
  });
  const uploads = [];
  context.on("request", request => {
    if (new URL(request.url()).pathname === "/update") uploads.push(request);
  });
  await context.addInitScript(() => {
    const transport = window.fetch.bind(window);
    window.__compatRequests = [];
    let activeReads = 0;
    window.fetch = async (input, init) => {
      const request = new Request(new URL(String(input), location.href), init);
      const record = { url: request.url, credentials: request.credentials, status: 0 };
      // The hosted loader discovers its bundle before any event stream exists.
      const panelRead = window.__eventSources?.length > 0 && request.method === "GET" &&
        new URL(request.url).origin === location.origin;
      if (panelRead) record.activeReads = ++activeReads;
      window.__compatRequests.push(record);
      try {
        const response = await transport(input, init);
        record.status = response.status;
        return response;
      } finally {
        if (panelRead) --activeReads;
      }
    };
  });
  const page = await context.newPage();
  const unhandled = [];
  page.on("console", message => { if (message.text().includes("[state] unhandled:")) unhandled.push(message.text()); });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.waitForFunction(() => ["native.json", "native-versions.json"].every(name =>
      window.__compatRequests.some(item => item.url.startsWith("https://jtenniswood.github.io/espcontrol/firmware/") && item.url.endsWith(name) && item.status === 200)));
    await page.waitForFunction(() => window.__compatRequests.some(item =>
      item.url.endsWith("/espcontrol/version") && item.status > 0));
    const requests = await page.evaluate(() => window.__compatRequests);
    assert.equal(Math.max(...requests.map(item => item.activeReads || 0)), 1,
      "live startup leaves room for the event stream by reading one panel endpoint at a time");
    assert(!requests.some(item => item.url.startsWith("https://jtenniswood.github.io/espcontrol/firmware/") && item.url.endsWith("/manifest.json")),
      "the editor must not treat the installer gateway as the latest release");
    for (const request of requests.filter(item => item.url.startsWith("https://jtenniswood.github.io/espcontrol/firmware/"))) {
      assert.equal(request.credentials, "omit", "public metadata must not include browser credentials");
    }
    assert(requests.some(item => item.url.endsWith("/espcontrol/version") && item.credentials === "include"), "device state requests retain authentication");
    await page.getByRole("tab", { name: "System" }).click();
    await page.evaluate(() => window.__seedEspState([
      { id: "select/Home Assistant Artwork Connection", state: "Manual" },
      { id: "text_sensor/Home Assistant Artwork Endpoint", state: "Manual — http://ha.test:8123" },
      { id: "text_sensor/Home Assistant Artwork Connection Health", state: "Manual connection" },
    ]));
    assert.equal(await page.locator("#sp-set-ha-artwork-endpoint-mode").inputValue(), "Manual");
    assert.equal(await page.locator("#sp-ha-artwork-endpoint-status").textContent(), "Home Assistant artwork endpoint: Manual — http://ha.test:8123.");
    assert.equal(await page.locator("#sp-ha-artwork-endpoint-health").textContent(), "Manual connection");
    assert(!unhandled.some(message => message.includes("Home Assistant Artwork")), "display-name artwork events are handled");
    const firmwareCard = page.locator(".card").filter({ has: page.locator(".card-header h3", { hasText: /^Firmware$/ }) });
    await firmwareCard.locator(":scope > .card-header").click();
    await page.locator("#sp-fw-previous-panel .sp-disclosure-button").click();
    page.once("dialog", dialog => dialog.accept());
    await page.locator("#sp-fw-previous-panel .sp-fw-btn").click();
    await page.waitForFunction(() => window.__compatRequests.some(item => item.url.endsWith(".ota.bin")));
    const download = await page.evaluate(() => window.__compatRequests.find(item => item.url.endsWith(".ota.bin")));
    assert.equal(download.credentials, "omit", "public firmware downloads must not include browser credentials");
    await page.evaluate(() => window.__seedEspState([
      { id: "update-firmware__update", state: "NO UPDATE", current_version: "v1.12.0", latest_version: "v1.13.0" },
    ]));
    assert.equal(await page.locator("#sp-fw-previous-panel .sp-fw-btn").innerText(), "Installing…", "routine status must not cancel a pending download");
    assert(await page.locator("#sp-fw-previous-panel .sp-fw-btn").isDisabled(), "duplicate uploads stay disabled");
    releaseDownload();
    await page.waitForFunction(() => window.__compatRequests.some(item => item.url.endsWith("/update") && item.status === 204));
    const upload = await page.evaluate(() => window.__compatRequests.find(item => item.url.endsWith("/update")));
    assert.equal(upload.credentials, "include", "firmware uploads retain device authentication");
    assert.equal(uploads.length, 1, "previous firmware is uploaded once");
    assert.equal(uploads[0].method(), "POST");
    assert(uploads[0].postData().includes(firmwareBody), "the downloaded firmware reaches the device upload");
    assert(uploads[0].postData().includes(`${testCase.slug}.ota.bin`), "the upload retains the device firmware filename");
    await page.getByText("Firmware uploaded. Waiting for device to restart…", { exact: true }).waitFor();
  } finally { await context.close(); }
}

async function assertFirmwareReleaseChannel(browser) {
  const testCase = CASES.find(item => item.slug === "esp32-p4-86");
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { nativeState: nativeConfigState(testCase.slug) });
  await context.route("**/espcontrol/version", route => route.fulfill({ json: { version: "v2.16.0" } }));
  await context.route("**/text_sensor/**", route => {
    if (decodeURIComponent(new URL(route.request().url()).pathname).endsWith("Firmware: Installed Release Channel"))
      return route.fulfill({ json: { value: "v2.16.0|Stable" } });
    return route.fallback();
  });
  let installPosts = 0;
  await context.route("**/button/**", route => {
    const path = decodeURIComponent(new URL(route.request().url()).pathname).toLowerCase();
    if (route.request().method() !== "POST" || !path.includes("firmware") || !path.includes("install"))
      return route.fallback();
    installPosts++;
    return route.fulfill({ status: 200 });
  });
  let savedChannel = "Stable";
  let previousChannel = savedChannel;
  let staleReads = 0;
  await context.route("**/select/**", route => {
    const url = new URL(route.request().url());
    const path = decodeURIComponent(url.pathname);
    if (!path.includes("firmware__release_channel") && !path.includes("Firmware: Release Channel"))
      return route.fallback();
    if (path.includes("firmware__release_channel")) return route.fulfill({ status: 404 });
    if (route.request().method() === "POST") {
      previousChannel = savedChannel;
      savedChannel = url.searchParams.get("option");
      staleReads = 1;
    } else if (staleReads > 0) {
      staleReads--;
      return route.fulfill({ json: { value: previousChannel } });
    }
    return route.fulfill({ json: { value: savedChannel, state: savedChannel } });
  });
  await context.route("https://jtenniswood.github.io/espcontrol/firmware/**", route => {
    const path = new URL(route.request().url()).pathname;
    const version = path.includes("/nightly/") ? "v0.0.0-nightly.48500700933" : path.includes("/stable/") ? "v2.16.2" : "v2.18.1";
    const ota = { path: `${testCase.slug}.ota.bin`, md5: "0".repeat(32) };
    const release = path.includes("/nightly/") ? { version, release_date: "2026-12-11" } : { version };
    const json = path.endsWith("versions.json")
      ? { device: testCase.slug, versions: [{ ...release, ota }] }
      : { ...release, builds: [{ ota }] };
    return route.fulfill({ json, headers: { "Access-Control-Allow-Origin": "*" } });
  });
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), [
      ...seededEvents(), { id: "button-firmware__install_update", state: "" },
    ]);
    await page.getByRole("tab", { name: "System" }).click();
    const card = page.locator(".card").filter({ has: page.locator(".card-header h3", { hasText: /^Firmware$/ }) });
    await card.locator(":scope > .card-header").click();
    const updates = page.locator("#sp-fw-updates-panel");
    const panel = page.locator("#sp-fw-auto-panel + #sp-fw-channel-panel");
    const channel = panel.getByLabel("Release channel");
    await panel.locator(".sp-disclosure-button").click();
    await updates.locator(".sp-disclosure-button").click();
    await updates.getByText("Stable v2.16.2", { exact: true }).waitFor();
    assert.equal(await channel.inputValue(), "Stable");
    const nightlyLabel = "Nightly 2026-12-11 (v0.0.0-nightly.48500700933)";
    for (const [option, version] of [["Latest", "Standard v2.18.1"], ["Nightly", nightlyLabel], ["Stable", "Stable v2.16.2"]]) {
      await channel.selectOption(option);
      await updates.getByText(version, { exact: true }).waitFor();
      await updates.getByText("Stable v2.16.0", { exact: true }).waitFor();
      assert.equal(savedChannel, option);
      assert.equal(await panel.getByRole("status").textContent(), "");
      assert.equal(await channel.evaluate(el => getComputedStyle(el.parentElement).borderTopWidth), "0px");
    }
    savedChannel = "Latest";
    await updates.getByRole("button", { name: "Install Update", exact: true }).click();
    await updates.getByText("Standard v2.18.1", { exact: true }).waitFor();
    assert.equal(installPosts, 0, "a stale Stable offer cannot start a Standard install");

    savedChannel = "Nightly";
    await page.evaluate(() => window.__seedEspState([{
      id: "select-firmware__release_channel", state: "Nightly",
    }]));
    await updates.getByText(nightlyLabel, { exact: true }).waitFor();
    assert.equal(await channel.inputValue(), "Nightly", "an external channel change refreshes the selector");
  } finally {
    await context.close();
  }
}

async function assertFirmwareRetryFeedback(browser) {
  const testCase = CASES.find(item => item.slug === "guition-esp32-p4-jc8012p4a1-v2");
  for (const action of ["check", "install", "check_then_install"]) {
    const context = await browser.newContext({ viewport: testCase.viewport });
    await installRoutes(context, testCase.slug, { nativeState: nativeConfigState(testCase.slug) });
    await context.route("https://jtenniswood.github.io/**/*.ota.bin", route => route.fulfill({
      status: 503, headers: { "Access-Control-Allow-Origin": "*" }, body: "Unavailable",
    }));
    const page = await context.newPage();
    await installFakeEventSource(page);
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
      await page.waitForSelector("#sp-app");
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      await page.evaluate(events => window.__seedEspState(events), seededEvents());
      await page.getByRole("tab", { name: "System" }).click();
      const card = page.locator(".card").filter({ has: page.locator(".card-header h3", { hasText: /^Firmware$/ }) });
      await card.locator(":scope > .card-header").click();
      await page.locator("#sp-fw-previous-panel .sp-disclosure-button").click();
      page.once("dialog", dialog => dialog.accept());
      await page.locator("#sp-fw-previous-panel .sp-fw-btn").click();
      const status = page.locator("#sp-fw-updates-panel .sp-fw-status");
      await page.waitForFunction(() => document.querySelector("#sp-fw-updates-panel .sp-fw-status")?.textContent.includes("Firmware update failed"));
      await page.evaluate(action => window.__seedEspState([{
        id: "update-firmware__update",
        state: action === "install" ? "UPDATE AVAILABLE" : "NO UPDATE",
        current_version: action === "check" ? "v1.13.0" : "v1.12.0",
        latest_version: "v1.13.0",
      }]), action);
      assert((await status.textContent()).includes("Firmware update failed"), `${action}: idle refresh preserves failure`);
      await page.locator("#sp-fw-updates-panel .sp-disclosure-button").click();
      await page.locator("#sp-fw-updates-panel .sp-fw-btn").click();
      assert(!(await status.textContent()).includes("Firmware update failed"), `${action}: new attempt clears previous failure`);
      assert.equal(await page.locator("#sp-fw-updates-panel .sp-fw-btn").innerText(), action === "check" ? "Checking…" : "Installing…");
    } finally { await context.close(); }
  }
}

async function assertResetControls(browser) {
  for (const mode of ["customization", "factory", "unsupported"]) {
    const testCase = CASES[0];
    const resetState = { epoch: 3, pending: false, requests: [] };
    const context = await browser.newContext({ viewport: testCase.viewport });
    await installRoutes(context, testCase.slug, { nativeState: nativeConfigState(testCase.slug), resetState: mode === "unsupported" ? null : resetState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
      await page.waitForSelector("#sp-app");
      await seedNativeDocument(page, nativeConfigState(testCase.slug));
      await page.getByRole("tab", { name: "System" }).click();
      const card = page.locator(".card").filter({ has: page.locator("h3", { hasText: /^Factory Reset$/ }) });
      if (mode === "unsupported") { assert(!(await card.isVisible())); continue; }
      await card.waitFor({ state: "visible" });
      await card.locator(".card-header").click();
      assert(await card.getByRole("button", { name: "Save backup", exact: true }).isVisible());
      const download = page.waitForEvent("download");
      await card.getByRole("button", { name: "Save backup", exact: true }).click();
      await download;
      const label = mode === "factory" ? "Complete reset" : "Partial reset";
      if (mode === "factory") {
        page.on("dialog", async dialog => {
          await dialog.dismiss();
          assert.fail("Complete reset must not open a browser prompt");
        });
        const confirmation = page.getByRole("dialog", { name: "Complete reset", exact: true });
        await card.getByRole("button", { name: label, exact: true }).click();
        assert(await confirmation.isVisible());
        if (process.env.ESPCONTROL_RESET_SCREENSHOT) {
          await page.screenshot({ path: process.env.ESPCONTROL_RESET_SCREENSHOT });
        }
        const confirmationInput = confirmation.getByRole("textbox", { name: "Type RESET to confirm", exact: true });
        const resetButton = confirmation.getByRole("button", { name: label, exact: true });
        assert(await confirmationInput.evaluate(el => el === document.activeElement));
        assert(await resetButton.isDisabled());
        assert(await confirmation.locator(".sp-reset-warning").isVisible());
        await page.setViewportSize({ width: 320, height: 700 });
        assert(await confirmation.evaluate(el => el.scrollWidth <= el.clientWidth), "confirmation must fit a narrow phone");
        await page.setViewportSize(testCase.viewport);
        assert((await confirmation.innerText()).includes("Saved Wi-Fi credentials and the Home Assistant API key will be erased."));
        for (const text of ["", "reset", " RESET", "RESET ", "RESE"]) {
          await confirmationInput.fill(text);
          await confirmationInput.press("Enter");
          assert(await resetButton.isDisabled());
          assert.strictEqual(resetState.requests.length, 0, "invalid typed confirmation must not reset");
        }
        assert.strictEqual(resetState.requests.length, 0, "opening confirmation must not reset");
        await confirmation.getByRole("button", { name: "Cancel", exact: true }).click();
        await confirmation.waitFor({ state: "detached" });
        assert.strictEqual(resetState.requests.length, 0, "cancel must not reset");
        await card.getByRole("button", { name: label, exact: true }).click();
        await page.keyboard.press("Escape");
        await confirmation.waitFor({ state: "detached" });
        assert.strictEqual(resetState.requests.length, 0, "Escape must not reset");
        await card.getByRole("button", { name: label, exact: true }).click();
        assert.strictEqual(await confirmationInput.inputValue(), "", "reopening must clear confirmation");
        await confirmationInput.fill("RESET");
        assert(await resetButton.isEnabled());
        await confirmationInput.fill("RESE");
        assert(await resetButton.isDisabled(), "editing confirmation must disable reset again");
        await confirmationInput.fill("RESET");
        await resetButton.click();
      } else {
        page.once("dialog", dialog => dialog.dismiss());
        await card.getByRole("button", { name: label, exact: true }).click();
        assert.strictEqual(resetState.requests.length, 0, "cancel must not reset");
        page.once("dialog", dialog => dialog.accept());
        await card.getByRole("button", { name: label, exact: true }).click();
      }
      await page.waitForFunction(() => document.querySelector(".sp-reset-dialog")?.textContent?.includes("restarting") || document.querySelector(".sp-reset-dialog")?.textContent?.includes("Restarting"));
      assert.deepStrictEqual(resetState.requests, [{ mode }]);
      assert(await page.locator(".sp-reset-dialog").isVisible());
    } finally { await context.close(); }
  }
}

async function assertNamingOfflineBackups(browser) {
  const testCase = ACTIVE_CASES[0];
  const context = await browser.newContext({ viewport: testCase.viewport });
  const identityState = { posts: [], failLoad: true, info: {} };
  await installRoutes(context, testCase.slug, { identityState });
  const page = await context.newPage();
  const restartRequests = [];
  page.on("request", request => {
    if (request.method() === "POST" && request.url().includes("/button/")) restartRequests.push(request.url());
  });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await openBackupControls(page);
    const downloadPromise = page.waitForEvent("download");
    await page.getByRole("button", { name: "Export", exact: true }).click();
    const download = await downloadPromise;
    const archive = readStoredZip(new Uint8Array(fs.readFileSync(await download.path())));
    const exported = JSON.parse(Buffer.from(archive["backup.json"]).toString("utf8"));
    assert(!Object.hasOwn(exported, "identity"), "naming outage omits optional metadata");
    assert(exported.native_config, "naming outage still exports configuration");
    await page.getByText("Backup exported without the panel name because naming is unavailable.").waitFor();
    const offlineBackup = backupFixture(testCase.slug, testCase.slots);
    offlineBackup.identity = { version: 1, name: "Other panel", hostname: "other-panel-ffffff", mac_suffix: "ffffff" };
    await importBackup(page, offlineBackup, "identity-offline-restore");
    await page.waitForSelector(".sp-banner.sp-success");
    assert.strictEqual(identityState.posts.length, 0, "offline restore cannot rename the destination");
    assert.strictEqual(restartRequests.length, 0, "offline restore cannot restart for naming");
    assert.strictEqual(await page.locator("dialog[open]").count(), 0, "offline restore skips the optional name dialog");
  } finally { await context.close(); }
}

async function assertPanelNaming(browser) {
  const testCase = ACTIVE_CASES[0];
  const context = await browser.newContext({ viewport: testCase.viewport });
  const identityState = { posts: [], failLoad: true, failSave: false, info: {
    name: "Kitchen", friendly_name: "Kitchen", hostname: "kitchen-b2c3",
    mac_suffix: "b2c3", ip_address: "192.168.1.25", restart_required: false,
  } };
  await installRoutes(context, testCase.slug, { identityState });
  const page = await context.newPage();
  const errors = [];
  const restartRequests = [];
  page.on("pageerror", error => errors.push(error.message));
  page.on("request", request => {
    if (request.method() === "POST" && request.url().includes("/button/")) restartRequests.push(request.url());
  });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "System" }).click();
    const card = page.locator(".card").filter({ has: page.locator(".card-header", { hasText: "Device Name" }) });
    await card.locator(".card-header").click();
    await card.getByText("Could not read the panel name. Check the connection and try again.").waitFor();
    identityState.failLoad = false;
    await card.getByRole("button", { name: "Try again", exact: true }).click();
    await page.waitForFunction(() => document.title === "EspControl - Kitchen");
    assert.strictEqual(await page.locator(".sp-brand").textContent(), "EspControl Kitchen");
    const save = card.getByRole("button", { name: "Save & Restart", exact: true });
    assert(await save.isDisabled(), "unchanged names cannot be saved");
    await page.locator("#sp-panel-name").fill("Office");
    assert((await card.textContent()).includes("office-b2c3.local"));
    if (process.env.ESPCONTROL_NAMING_SCREENSHOT) await page.screenshot({ path: process.env.ESPCONTROL_NAMING_SCREENSHOT, fullPage: true });
    identityState.failSave = true;
    await save.click();
    await page.waitForFunction(() => document.querySelector('#sp-panel-name')?.closest('.card')?.querySelector('[role="status"]')?.textContent?.includes("Could not save"));
    assert.strictEqual(restartRequests.length, 0, "failed save must not restart");
    assert.strictEqual(await page.title(), "EspControl - Kitchen");
    identityState.failSave = false;
    await save.click();
    await page.waitForSelector("dialog[open]");
    await page.waitForFunction(() => document.title === "EspControl - Office");
    assert.strictEqual(await page.locator("dialog a").first().getAttribute("href"), "http://office-b2c3.local/");
    await page.waitForTimeout(500);
    assert.strictEqual(restartRequests.length, 1, "successful save requests one restart");
    await page.getByRole("button", { name: "Close", exact: true }).click();
    const backup = backupFixture(testCase.slug, testCase.slots);
    backup.identity = { version: 1, name: "Bedroom", hostname: "espcontrol-bedroom-ffffff", mac_suffix: "ffffff" };
    // Inspect the optional import before doing any configuration writes.
    await importBackup(page, backup, "named-backup");
    await page.waitForSelector("dialog[open]");
    const choice = page.getByRole("checkbox", { name: "Also restore panel name" });
    assert(!await choice.isChecked(), "name restore defaults off");
    assert((await page.locator("dialog").textContent()).includes("bedroom-b2c3.local"), "restore uses destination MAC");
    await page.getByRole("button", { name: "Cancel", exact: true }).click();
    assert.strictEqual(identityState.posts.length, 2, "cancel import cannot rename");
    await importBackup(page, backup, "keep-destination-name");
    await page.getByRole("button", { name: "Restore", exact: true }).click();
    await page.waitForSelector(".sp-banner.sp-success");
    assert.strictEqual(identityState.posts.length, 2, "unchecked name restore preserves identity");
    await importBackup(page, backup, "restore-source-name");
    await page.getByRole("checkbox", { name: "Also restore panel name" }).check();
    await page.getByRole("button", { name: "Restore", exact: true }).click();
    await page.waitForFunction(() => document.title === "EspControl - Bedroom");
    assert.strictEqual(identityState.info.hostname, "bedroom-b2c3", "selected name restore keeps destination suffix");
    assert.strictEqual(identityState.posts.length, 3, "name written once after successful restore");
    assert.deepStrictEqual(errors, [], "naming journey has no browser errors");
  } finally { await context.close(); }
}

async function assertScreensaverPinSettings(browser) {
  const testCase = ACTIVE_CASES[0];
  const context = await browser.newContext({ viewport: testCase.viewport });
  const pin = { enabled: false, pin: "", randomize: true, allowPlayback: false, posts: [], failSave: false };
  const resetState = { epoch: 3, pending: false, requests: [] };
  await installRoutes(context, testCase.slug, { screensaverPinState: pin, resetState });
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "Screen" }).click();
    const card = page.locator("#sp-settings .card").filter({ has: page.locator("#sp-set-screensaver-pin") });
    await card.locator(".card-header").click();
    const input = page.locator("#sp-set-screensaver-pin");
    await input.waitFor({ state: "hidden" });
    assert.strictEqual(await input.getAttribute("type"), "password");
    const enable = page.locator("#sp-set-screensaver-pin-enabled + .sp-toggle-track");
    const randomize = page.locator("#sp-set-screensaver-pin-randomize");
    const randomizeTrack = page.locator("#sp-set-screensaver-pin-randomize + .sp-toggle-track");
    await enable.click();
    assert.strictEqual(await page.locator("#sp-set-screensaver-pin-enabled").isChecked(), true);
    await input.waitFor({ state: "visible" });
    await randomizeTrack.click();
    assert.strictEqual(pin.posts.length, 0, "cannot enable protection without a saved PIN");
    assert.strictEqual(pin.enabled, false, "opening PIN setup does not persist protection");
    await input.fill("0042");
    await page.reload({ waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "Screen" }).click();
    await card.locator(".card-header").click();
    await page.waitForFunction(() => !document.querySelector("#sp-set-screensaver-pin-enabled").disabled);
    assert.strictEqual(await page.locator("#sp-set-screensaver-pin-enabled").isChecked(), false,
      "refresh discards setup without a saved PIN");
    await input.waitFor({ state: "hidden" });
    assert.strictEqual(await input.inputValue(), "", "refresh clears the unsaved PIN");
    assert.strictEqual(await randomize.isChecked(), true, "refresh discards the unsaved layout choice");
    await enable.click();
    await input.waitFor({ state: "visible" });
    await randomizeTrack.click();
    pin.failSave = true;
    await input.fill("0042");
    await card.getByRole("button", { name: "Save", exact: true }).click();
    await card.getByRole("alert").getByText("Could not save or read PIN settings. Check the connection and try again.", { exact: true }).waitFor();
    assert.strictEqual(await page.locator("#sp-set-screensaver-pin-enabled").isChecked(), true,
      "failed save keeps PIN setup open");
    assert.strictEqual(await input.inputValue(), "0042", "failed save preserves the entry for retry");
    assert.strictEqual(pin.enabled, false, "failed save leaves protection disabled");
    pin.failSave = false;
    await card.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(() => document.querySelector("#sp-set-screensaver-pin").value === "");
    assert.strictEqual(pin.pin, "0042");
    assert.strictEqual(pin.enabled, true, "saving the required PIN enables protection");
    assert.strictEqual(pin.randomize, false, "first PIN save includes the layout preference");
    assert.strictEqual(await input.getAttribute("placeholder"), "••••", "mask length matches saved PIN");
    await input.fill("004200");
    await randomizeTrack.click();
    await page.waitForFunction(() => !document.querySelector("#sp-set-screensaver-pin-randomize").disabled);
    assert.strictEqual(pin.randomize, true, "saved PIN layout can be changed independently");
    assert.strictEqual(pin.pin, "0042", "layout update preserves stored PIN");
    assert.strictEqual(await input.inputValue(), "004200", "layout update preserves an unsaved replacement PIN");
    const playback = page.locator("#sp-set-screensaver-pin-allow-playback");
    const playbackTrack = page.locator("#sp-set-screensaver-pin-allow-playback + .sp-toggle-track");
    assert.strictEqual(await playback.isChecked(), false, "playback exception defaults off");
    pin.failSave = true;
    await playbackTrack.click();
    await card.getByRole("alert").waitFor();
    assert.strictEqual(pin.allowPlayback, false, "failed setting change keeps protection");
    assert.strictEqual(await playback.isChecked(), false, "failed save restores the toggle");
    pin.failSave = false;
    await playbackTrack.click();
    await page.waitForFunction(() => !document.querySelector("#sp-set-screensaver-pin-allow-playback").disabled);
    assert.strictEqual(pin.allowPlayback, true, "playback exception can be enabled independently");
    assert.strictEqual(pin.pin, "0042", "playback preference preserves the PIN");
    assert.strictEqual(await input.inputValue(), "004200", "playback preference preserves unsaved replacement PIN");
    await enable.click();
    await page.waitForFunction(() => !document.querySelector("#sp-set-screensaver-pin-enabled").disabled);
    assert.strictEqual(pin.enabled, false);
    await input.waitFor({ state: "hidden" });
    await enable.click();
    await page.waitForFunction(() => !document.querySelector("#sp-set-screensaver-pin-enabled").disabled);
    assert.strictEqual(pin.pin, "0042", "disable preserves secret");
    await input.waitFor({ state: "visible" });
    await input.fill("12bad");
    const count = pin.posts.length;
    await card.getByRole("button", { name: "Save", exact: true }).click();
    assert.strictEqual(pin.posts.length, count, "invalid PIN stays local");
    await input.fill("6789");
    await card.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(() => document.querySelector("#sp-set-screensaver-pin").value === "");
    assert.strictEqual(pin.pin, "6789");
    pin.failSave = true;
    await input.fill("1111");
    await card.getByRole("button", { name: "Save", exact: true }).click();
    await card.getByText("Could not save or read PIN settings. Check the connection and try again.", { exact: true }).waitFor();
    assert.strictEqual(pin.pin, "6789", "failed save preserves stored secret");
    pin.failSave = false;
    await card.getByRole("button", { name: "Clear", exact: true }).click();
    await page.waitForFunction(() => document.querySelector("#sp-set-screensaver-pin-enabled").checked === false &&
      document.querySelector("#sp-set-screensaver-pin").disabled === false);
    assert.strictEqual(pin.pin, "");
    // A Screen Lock card edits the same PIN and cannot be saved before the
    // device has accepted one. Manual locking does not require wake locking.
    pin.randomize = false;
    await page.getByRole("tab", { name: "Layout" }).click();
    await page.locator(".sp-empty-cell:not(.sp-info-only-hidden)").first().click();
    await page.locator('.sp-card-type-option[data-card-type="screen_lock"]').click();
    const lockSettings = page.locator('.sp-settings-modal [data-sp-pin-settings]');
    const lockInput = lockSettings.locator('input[type="password"]');
    await lockInput.waitFor({ state: "visible" });
    await page.waitForFunction(() => !document.querySelector('.sp-settings-modal input[type="password"]').disabled);
    assert.strictEqual(await lockSettings.locator('input[id$="-randomize"]').isChecked(), false);
    assert.strictEqual(await lockSettings.locator('input[id$="-allow-playback"]').isChecked(), true,
      'Screen Lock editor reads the shared playback preference');
    assert.strictEqual(await lockSettings.getByText('Require PIN after wake', { exact: true }).count(), 0,
      'manual Screen Lock always requires its saved PIN');
    assert.strictEqual(await lockSettings.getByRole('button', { name: 'Clear', exact: true }).count(), 0);
    assert(await lockSettings.evaluate(form => {
      const pin = form.querySelector('input[type="password"]');
      const randomize = form.querySelector('input[id$="-randomize"]');
      return !!(pin.compareDocumentPosition(randomize) & Node.DOCUMENT_POSITION_FOLLOWING);
    }), 'randomize appears below the PIN field');
    const behavior = page.locator('.sp-settings-modal .sp-disclosure').filter({ hasText: 'Screensaver on lock' });
    await behavior.locator('> .sp-disclosure-button').click();
    const screensaverToggle = page.locator('.sp-settings-modal input[id$="screensaver-on-lock"]');
    assert.strictEqual(await screensaverToggle.isChecked(), false, 'screensaver on lock defaults off');
    await page.locator(".sp-settings-modal .sp-save-btn").click();
    await page.getByText("Save a PIN before saving this card.", { exact: true }).waitFor();
    await lockInput.fill("12bad");
    await lockSettings.getByRole("button", { name: "Save", exact: true }).click();
    await lockSettings.getByRole("alert").getByText("Enter a PIN containing 1–16 digits.").waitFor();
    await lockInput.fill("123456");
    pin.failSave = true;
    await lockSettings.getByRole("button", { name: "Save", exact: true }).click();
    await lockSettings.getByRole("alert").getByText("Could not save or read PIN settings. Check the connection and try again.").waitFor();
    await page.locator(".sp-settings-modal .sp-save-btn").click();
    assert(await page.locator(".sp-settings-overlay.sp-visible").isVisible(), "failed PIN write cannot save the card");
    pin.failSave = false;
    await lockSettings.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(() => document.querySelector('.sp-settings-modal input[type="password"]').value === "");
    assert.strictEqual(pin.pin, "123456");
    assert.strictEqual(pin.enabled, false, "card PIN can be saved without enabling automatic wake protection");
    await lockSettings.locator('input[id$="-allow-playback"] + .sp-toggle-track').click();
    await page.waitForFunction(() => !document.querySelector('.sp-settings-modal input[id$="-allow-playback"]').disabled);
    assert.strictEqual(pin.allowPlayback, false);
    assert.strictEqual(await playback.isChecked(), false, 'Screen Lock changes synchronize PIN Protection settings');
    assert.strictEqual(await input.getAttribute("placeholder"), "••••••", "card save updates screensaver PIN controls");
    await page.locator('.sp-settings-modal input[id$="screensaver-on-lock"] + .sp-toggle-track').click();
    await page.locator(".sp-settings-modal .sp-save-btn").click();
    await page.locator(".sp-settings-overlay.sp-visible").waitFor({ state: "hidden" });
    await page.getByRole("tab", { name: "Screen" }).click();
    await enable.click();
    await input.waitFor({ state: "visible" });
    assert.strictEqual(await input.getAttribute("placeholder"), "••••••");
    await input.fill("9876");
    await card.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForFunction(() => document.querySelector("#sp-set-screensaver-pin").value === "");
    await page.getByRole("tab", { name: "Layout" }).click();
    await page.locator('.sp-main [data-slot]').filter({ hasText: "Screen Unlocked" }).first().click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await lockInput.waitFor({ state: "visible" });
    await page.waitForFunction(() => !document.querySelector('.sp-settings-modal input[type="password"]').disabled);
    assert.strictEqual(await lockInput.getAttribute("placeholder"), "••••", "screensaver PIN save is visible in the card editor");
    assert.strictEqual(await screensaverToggle.isChecked(), true, 'screensaver preference survives saving and re-opening the card');
    await behavior.locator('> .sp-disclosure-button').click();
    await page.locator('.sp-settings-modal input[id$="screensaver-on-lock"] + .sp-toggle-track').click();
    await page.locator('.sp-settings-modal .sp-save-btn').click();
    await page.locator('.sp-settings-overlay.sp-visible').waitFor({ state: 'hidden' });
    await page.locator('.sp-main [data-slot]').filter({ hasText: 'Screen Unlocked' }).first().click();
    await page.getByRole('button', { name: 'Edit', exact: true }).click();
    await page.waitForFunction(() => !document.querySelector('.sp-settings-modal input[type="password"]').disabled);
    assert.strictEqual(await screensaverToggle.isChecked(), false, 'screensaver preference can be disabled');
    await page.locator(".sp-settings-close").click();
    await page.getByRole("tab", { name: "Screen" }).click();
    await card.getByRole('button', { name: 'Clear', exact: true }).click();
    await page.waitForFunction(() => !document.querySelector('#sp-set-screensaver-pin-enabled').checked &&
      !document.querySelector('#sp-set-screensaver-pin').disabled);
    assert.strictEqual(pin.pin, '');
    assert.strictEqual(pin.enabled, false, 'shared PIN can still be cleared from screensaver settings');
    // A protected destination importing an ordinary backup must clear its PIN.
    pin.pin = "2468"; pin.enabled = true;
    await importBackup(page, backupFixture(testCase.slug, testCase.slots), "screensaver-pin-restore");
    await page.waitForSelector(".sp-banner.sp-success");
    assert.strictEqual(pin.pin, "");
    assert.strictEqual(pin.enabled, false);
  } finally { await context.close(); }

  const legacyContext = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(legacyContext, testCase.slug);
  const legacyPage = await legacyContext.newPage();
  await installFakeEventSource(legacyPage);
  try {
    await legacyPage.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await legacyPage.waitForSelector("#sp-app");
    await legacyPage.getByRole("tab", { name: "Screen" }).click();
    await legacyPage.waitForFunction(() => {
      const input = document.querySelector("#sp-set-screensaver-pin");
      return input && input.closest(".card").hidden;
    });
    const legacyCard = legacyPage.locator("#sp-settings .card").filter({ has: legacyPage.locator("#sp-set-screensaver-pin") });
    assert.strictEqual(await legacyCard.isVisible(), false, "unsupported firmware hides the whole PIN panel");
  } finally { await legacyContext.close(); }
}

async function assertDevicePreviewScale(browser, testCase) {
  const profile = readManifest().devices[testCase.slug];
  const firmware = profile.firmware.package.substitutions;
  const display = fs.readFileSync(path.join(ROOT, "devices", testCase.slug, "device", "lvgl.yaml"), "utf8");
  const fonts = fs.readFileSync(path.join(ROOT, "devices", testCase.slug, "device", "fonts.yaml"), "utf8");
  const fontSize = id => Number(fonts.match(new RegExp("id: " + id + "\n +size: (\\d+)"))[1]);
  const main = display.split("- id: main_page")[1];
  const inset = side => Number(main.match(new RegExp("pad_" + side + ": (\\d+)"))[1]);
  const statusFont = display.split("id: network_status_icon_label")[1].match(/text_font: (\w+)/)[1];
  const pixels = value => parseInt(value.replaceAll('"', ""), 10);
  const expected = {
    gap: pixels(firmware.main_page_card_gap),
    left: inset("left"),
    right: inset("right"),
    bottom: inset("bottom"),
    padding: pixels(firmware.padding),
    label: fontSize(firmware.label_font),
    icon: fontSize(firmware.icon_font),
    value: fontSize(profile.firmware.fonts.sensor),
    clock: fontSize(firmware.label_font),
    status: fontSize(statusFont),
    barHeight: pixels(firmware.main_page_pad_top),
  };
  const context = await browser.newContext({ viewport: testCase.viewport });
  try {
    await installRoutes(context, testCase.slug);
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.waitForSelector('.sp-main [data-slot="1"]');
    const check = async (panelWidth, top) => {
      const actual = await page.evaluate(nativeWidth => {
        const screen = document.querySelector(".sp-screen");
        const frame = getComputedStyle(screen);
        const screenWidth = screen.getBoundingClientRect().width - parseFloat(frame.borderLeftWidth) - parseFloat(frame.borderRightWidth);
        const scale = screenWidth / nativeWidth;
        const card = '.sp-main [data-slot="1"]';
        const metric = (selector, key) => parseFloat(getComputedStyle(document.querySelector(selector))[key]) / scale;
        return {
          top: metric(".sp-main", "top"),
          gap: metric(".sp-main", "columnGap"),
          left: metric(".sp-main", "left"),
          right: metric(".sp-main", "right"),
          bottom: metric(".sp-main", "bottom"),
          padding: metric(card, "paddingLeft"),
          label: metric(card + " .sp-btn-label", "fontSize"),
          icon: metric(card + " .sp-btn-icon", "fontSize"),
          value: metric(".sp-main .sp-sensor-value", "fontSize"),
          clock: metric(".sp-clock", "fontSize"),
          status: metric(".sp-network-preview", "fontSize"),
          barHeight: metric(".sp-topbar", "height"),
        };
      }, panelWidth);
      for (const [key, value] of Object.entries({ ...expected, top })) {
        assert(Math.abs(actual[key] - value) < .1,
          `${testCase.slug} at ${panelWidth} native pixels: ${key} is ${actual[key]}px, expected ${value}px`);
      }
    };
    for (const rotation of profile.web.portrait ? ["0", "90"] : ["0"]) {
      const panelWidth = pixels(rotation === "0" ? firmware.screen_width : firmware.screen_height);
      await page.evaluate(value => window.__seedEspState([
        { id: "select-screen__rotation", state: value, value, option: ["0", "90", "180", "270"] },
        { id: "switch-screen__clock_bar", state: "ON", value: true },
      ]), rotation);
      await page.setViewportSize(testCase.viewport);
      await check(panelWidth, expected.barHeight);
      await page.setViewportSize({ width: 390, height: 850 });
      await check(panelWidth, expected.barHeight);
      await page.evaluate(() => window.__seedEspState([
        { id: "switch-screen__clock_bar", state: "OFF", value: false },
      ]));
      await check(panelWidth, pixels(firmware.main_page_compact_pad_top));
    }
  } finally {
    await context.close();
  }
}

async function assertCardCurveSettings(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  let savedPreset = "Large";
  try {
    await installRoutes(context, testCase.slug);
    await context.route("**/select/screen__card_curve/set**", async route => {
      savedPreset = new URL(route.request().url()).searchParams.get("option");
      assert(["Small", "Medium", "Large"].includes(savedPreset));
      await route.fulfill({ status: 200, contentType: "text/plain", body: "" });
    });
    const page = await context.newPage();
    await installFakeEventSource(page);
    const seed = async () => page.evaluate(events => window.__seedEspState(events), [
      ...seededEvents(),
      { id: "text-button_3_config", state: ";Rooms;Home;Auto;;;subpage" },
      { id: "text-subpage_3_config", state: "~B,1|,light.kitchen,Kitchen,Lightbulb,Lightbulb" },
      { id: "select-screen__rotation", state: "0", value: "0", option: ["0", "90", "180", "270"] },
      { id: "select-screen__card_curve", state: savedPreset, value: savedPreset, option: ["Small", "Medium", "Large"] },
    ]);
    const open = async () => {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      await seed();
      await page.getByRole("tab", { name: "Screen", exact: true }).click();
      const appearance = page.locator("#sp-settings .card").filter({ has: page.locator("#sp-set-card-curve") });
      if (!(await page.locator("#sp-set-card-curve").isVisible())) await appearance.locator(".card-header").click();
      await page.locator("#sp-set-card-curve").waitFor({ state: "visible" });
      const headings = await page.locator("#sp-settings .sp-settings-status-title, #sp-settings .card-header h3").allTextContents();
      const displayStart = headings.indexOf("Display");
      const sleepStart = headings.indexOf("Sleep & Schedule");
      assert.deepStrictEqual(headings.slice(0, displayStart),
        ["Appearance", "Active Colour", "Card Style", "Theme", "Subpages", "Image Library"], "Appearance contains the appearance cards");
      assert.deepStrictEqual(headings.slice(displayStart + 1, sleepStart).slice(-2),
        ["Idle", "Clock Bar"], "Idle and Clock Bar are grouped under Display");
      assert.strictEqual(await page.locator("#sp-set-wallpaper, #sp-set-card-transparency, #sp-set-active-card-transparency").count(), 0,
        "wallpaper controls belong exclusively to the wallpaper PR");
    };
    await open();
    const profile = readManifest().devices[testCase.slug];
    const substitutions = profile.firmware.package.substitutions;
    const width = Number(substitutions.screen_width.replaceAll('"', ""));
    const base = Number(substitutions.radius.replace("px", ""));
    const small = Number((substitutions.card_curve_small_radius || '').replace('px', '')) || Math.round(base * .6);
    const medium = Number((substitutions.card_curve_medium_radius || '').replace('px', '')) || Math.round(base * .8);
    const large = Number((substitutions.card_curve_large_radius ?? substitutions.radius).replace('px', ''));
    for (const [preset, firmwareRadius] of [["Small", small], ["Medium", medium], ["Large", large]]) {
      const expected = firmwareRadius;
      const posted = page.waitForResponse(response => response.url().includes(`/select/screen__card_curve/set?option=${preset}`));
      await page.locator("#sp-set-card-curve").getByRole("button", { name: preset, exact: true }).click();
      await posted;
      assert.strictEqual(savedPreset, preset, "curve changes must reach the saved firmware select");
      const radius = await page.evaluate(logicalWidth => parseFloat(document.documentElement.style.getPropertyValue("--btn-r")) * logicalWidth / 100, width);
      assert(Math.abs(radius - expected) < .001, `${testCase.slug}: ${preset} must match the configured preview radius ${expected}`);
      await page.getByRole("tab", { name: "Layout", exact: true }).click();
      const checkCards = async surface => {
        await page.waitForFunction(() => [...document.querySelectorAll(".sp-main .sp-btn")].every(card => getComputedStyle(card).clipPath.startsWith("path(")));
        const shapes = await page.locator(".sp-main .sp-btn").evaluateAll(cards => cards.map(card => {
          const clip = getComputedStyle(card).clipPath;
          const path = new Path2D(clip.slice(6, -2));
          const radius = parseFloat(document.documentElement.style.getPropertyValue("--btn-r")) * document.querySelector(".sp-screen").clientWidth / 100;
          const ctx = document.createElement("canvas").getContext("2d");
          return !ctx.isPointInPath(path, radius, radius * .02) && ctx.isPointInPath(path, radius, radius * .1);
        }));
        assert(shapes.length >= 2 && shapes.every(Boolean), `${preset}: every ${surface} card must retain the gradual curve`);
      };
      await checkCards("home");
      await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
      await page.waitForSelector(".sp-back-btn");
      await checkCards("subpage, including Back");
      await page.locator(".sp-back-btn .sp-back-hit").click();
      await page.waitForSelector(".sp-back-btn", { state: "detached" });
      await page.getByRole("tab", { name: "Screen", exact: true }).click();
    }
    const posted = page.waitForResponse(response => response.url().includes("/select/screen__card_curve/set?option=Medium"));
    await page.locator("#sp-set-card-curve").getByRole("button", { name: "Medium", exact: true }).click();
    await posted;
    await open();
    assert.strictEqual(await page.locator("#sp-set-card-curve").getByRole("button", { name: "Medium", exact: true }).getAttribute("aria-pressed"), "true", "reload follows the saved curve");
    await openBackupControls(page);
    const downloadPromise = page.waitForEvent("download");
    await page.getByRole("button", { name: "Export", exact: true }).click();
    const download = await downloadPromise;
    const archive = readStoredZip(new Uint8Array(fs.readFileSync(await download.path())));
    const backup = JSON.parse(Buffer.from(archive["backup.json"]).toString("utf8"));
    assert.strictEqual(backup.screen.card_curve, "Medium", "export includes the saved curve");
  } finally { await context.close(); }
}

// Read the actual rasterized border so covered outlines and thin clipped
// corners fail even when the CSS reports the expected selection state.
async function assertPreviewOutlinePixels(page, card, label) {
  await page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
  const png = await page.screenshot({ animations: "disabled", scale: "device", fullPage: true });
  const geometry = await card.evaluate(card => {
    const style = getComputedStyle(card);
    const radiusName = card.classList.contains("sp-empty-cell") ? "--empty-r" : "--btn-r";
    const bounds = card.getBoundingClientRect();
    return { width: bounds.width, height: bounds.height, left: bounds.left + window.scrollX, top: bounds.top + window.scrollY, scale: window.devicePixelRatio,
      radius: parseFloat(getComputedStyle(document.documentElement).getPropertyValue(radiusName)) * document.querySelector(".sp-screen").clientWidth / 100,
      continuous: style.clipPath.startsWith("path("), dashed: card.classList.contains("sp-empty-cell") };
  });


  const thicknesses = await page.evaluate(async ({ geometry: g, png }) => {
    const image = new Image(); image.src = png; await image.decode();
    const canvas = document.createElement("canvas"); canvas.width = image.width; canvas.height = image.height;
    const ctx = canvas.getContext("2d"); ctx.drawImage(image, 0, 0);
    const pixels = ctx.getImageData(0, 0, image.width, image.height).data;
    const ink = (x, y) => {
      // Interpolate pixel centers to avoid diagonal sampling bias at low DPI.
      x = (x + g.left) * g.scale - .5; y = (y + g.top) * g.scale - .5;
      const px = Math.floor(x), py = Math.floor(y), fx = x - px, fy = y - py;
      const sample = (sx, sy) => {
        if (sx < 0 || sy < 0 || sx >= image.width || sy >= image.height) return 0;
        const i = (sy * image.width + sx) * 4;
        return Math.max(0, Math.min(1, (Math.min(pixels[i], pixels[i + 2]) - pixels[i + 1]) / 255));
      };
      return sample(px, py) * (1 - fx) * (1 - fy) + sample(px + 1, py) * fx * (1 - fy) +
        sample(px, py + 1) * (1 - fx) * fy + sample(px + 1, py + 1) * fx * fy;
    };
    const thickness = (x, y, nx, ny) => {
      let total = 0;
      // Include antialiased pixels immediately outside the mathematical edge.
      for (let d = -1; d < 5; d += .25) total += ink(x + nx * d, y + ny * d) * .25;
      return total;
    };
    const groups = [[], [], [], [], []];
    for (let i = 6; i <= 26; ++i) {
      const a = i * Math.PI / 64, c = Math.cos(a), s = Math.sin(a);
      const x = g.continuous ? g.radius * 2 * (1 - Math.sqrt(c)) : g.radius * (1 - c);
      const y = g.continuous ? g.radius * 2 * (1 - Math.sqrt(s)) : g.radius * (1 - s);
      const gx = g.continuous ? c ** 1.5 : c, gy = g.continuous ? s ** 1.5 : s;
      const length = Math.hypot(gx, gy), nx = gx / length, ny = gy / length;
      groups[0].push(thickness(x, y, nx, ny));
      groups[1].push(thickness(g.width - x, y, -nx, ny));
      groups[2].push(thickness(x, g.height - y, nx, -ny));
      groups[3].push(thickness(g.width - x, g.height - y, -nx, -ny));
      const edge = g.width / 2 + i - 16;
      groups[4].push(thickness(edge, 0, 0, 1), thickness(edge, g.height, 0, -1));
    }
    return groups.map(group => {
      const inked = g.dashed ? group.filter(value => value > 1) : group;
      return { samples: inked.length, width: inked.reduce((sum, value) => sum + value, 0) / inked.length };
    });
  }, { geometry, png: `data:image/png;base64,${png.toString("base64")}` });
  for (const [index, measurement] of thicknesses.entries()) {
    assert(measurement.samples >= 3 && measurement.width > 1.2 && measurement.width < 2.8,
      `${label}: ${index < 4 ? "corner " + index : "straight sides"} must show an even 2px outline: ${JSON.stringify(thicknesses)}`);
  }
  // Average opposing corners to cancel pixel-phase differences when card
  // bounds land between device pixels. Each corner still has its own limit.
  const cornerWidth = thicknesses.slice(0, 4).reduce((sum, value) => sum + value.width, 0) / 4;
  assert(Math.abs(cornerWidth - thicknesses[4].width) < .65,
    `${label}: corner thickness must match the sides: ${JSON.stringify(thicknesses)}`);
}

async function assertPreviewOutlines(browser, testCase, exhaustive = false) {
  const context = await browser.newContext({ viewport: testCase.viewport, deviceScaleFactor: 2 });
  try {
    await installRoutes(context, testCase.slug);
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.addInitScript(() => { window.__ESPCONTROL_TEST_HOOKS__ = {}; });
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.locator('.sp-main > .sp-btn[data-slot="1"]').click();
    await page.waitForSelector('.sp-main > .sp-btn[data-slot="1"].sp-selected');
    const outlineStyle = await page.addStyleTag({ content: ".sp-btn,.sp-empty-cell{transition:none!important;--accent:#ff00ff!important;--card-outline-color:#ff00ff!important}" });
    // Keep the normal smoke run bounded: cover plain, image, artwork, slider
    // and QR content. The opt-in sweep covers every card and curve preset.
    const fixtures = await page.evaluate(exhaustive => {
      const hooks = window.__ESPCONTROL_TEST_HOOKS__.config;
      const keys = exhaustive
        ? [...new Set([...hooks.cardContractCardKeys(), ...hooks.buttonTypePickerKeysFor(false), "media_cover_art"])]
        : ["weather", "image", "media_cover_art", "light_brightness", "wifi_qr_card"];
      return keys.map(key => {
        const config = hooks.buttonTypeDefaultConfig(key);
        return config ? { key, config: hooks.serializeButtonConfig(config) } : null;
      }).filter(Boolean);
    }, exhaustive);
    assert(fixtures.some(fixture => fixture.key === "image"), "outline sweep must include image cards");
    if (testCase.mediaCoverArtSupported) assert(fixtures.some(fixture => fixture.key === "media_cover_art"), "outline sweep must include Cover Art");
    for (const preset of (exhaustive ? ["Small", "Medium", "Large"] : ["Medium"])) {
      await page.evaluate(preset => window.__seedEspState([{ id: "select-screen__card_curve", state: preset, value: preset }]), preset);
      for (const fixture of fixtures) {
        await page.evaluate(config => window.__seedEspState([
          { id: "text-button_order", state: "1" }, { id: "text-button_1_config", state: config },
        ]), fixture.config);
        const card = page.locator('.sp-main > .sp-btn[data-slot="1"]');
        // Info-only profiles deliberately hide unsupported cards.
        if (!(await card.count())) continue;
        await page.waitForSelector('.sp-main > .sp-btn[data-slot="1"].sp-selected');
        await assertPreviewOutlinePixels(page, page.locator('.sp-main > .sp-btn[data-slot="1"]'), `${testCase.slug}/${preset}/${fixture.key}`);
      }
      const empty = page.locator(".sp-main > .sp-empty-cell:not(.sp-info-only-hidden)").first();
      await empty.hover();
      await assertPreviewOutlinePixels(page, empty, `${testCase.slug}/${preset}/empty`);
    }
    // A resized, large artwork card exercises mask regeneration as well as layering.
    if (testCase.mediaCoverArtSupported) {
      const art = fixtures.find(fixture => fixture.key === "media_cover_art");
      await page.evaluate(config => window.__seedEspState([
        { id: "text-button_order", state: "1b" }, { id: "text-button_1_config", state: config },
      ]), art.config);
      await page.setViewportSize({ width: 700, height: 900 });
      const card = page.locator('.sp-main > .sp-btn[data-slot="1"]');
      if (!(await card.evaluate(card => card.classList.contains("sp-selected")))) await card.click();
      await page.waitForSelector('.sp-main > .sp-btn[data-slot="1"].sp-selected');
      await assertPreviewOutlinePixels(page, page.locator('.sp-main > .sp-btn[data-slot="1"]'), `${testCase.slug}/resized artwork`);
    }
    await outlineStyle.evaluate(style => style.remove());
    if (process.env.ESPCONTROL_OUTLINE_SCREENSHOT) await page.locator(".sp-screen").screenshot({ path: process.env.ESPCONTROL_OUTLINE_SCREENSHOT });
  } finally { await context.close(); }
}

async function assertContinuousPreview(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  try {
    await installRoutes(context, testCase.slug);
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    // Emulate browsers that only draw circular border-radius corners.
    await page.addStyleTag({ content: ".sp-continuous-corners .sp-btn,.sp-continuous-corners .sp-empty-cell{corner-shape:round!important;border-radius:var(--btn-r)!important;transition:none!important}" });
    await page.waitForFunction(() => [...document.querySelectorAll(".sp-btn")].some(card => getComputedStyle(card).clipPath.startsWith("path(")));
    const checkShape = async () => {
      const shape = await page.locator(".sp-btn").first().evaluate(card => {
        const style = getComputedStyle(card);
        const screen = document.querySelector(".sp-screen");
        const radius = parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--btn-r")) * screen.clientWidth / 100;
        const clip = style.clipPath;
        const path = new Path2D(clip.slice(6, -2));
        const ctx = document.createElement("canvas").getContext("2d");
        return { clip, circle: style.cornerShape, nativeSupported: CSS.supports("corner-shape", "superellipse(2)"),
          nativeRadius: parseFloat(style.borderRadius), radius,
          edgeClear: !ctx.isPointInPath(path, radius, radius * .02),
          interiorSolid: ctx.isPointInPath(path, radius, radius * .1),
          cornerClear: !ctx.isPointInPath(path, 0, 0),
          centerSolid: ctx.isPointInPath(path, parseFloat(style.width) / 2, parseFloat(style.height) / 2) };
      });
      assert(!shape.nativeSupported || ["round", "superellipse(1)"].includes(shape.circle), "the fallback test must force circular native corners");
      assert(Math.abs(shape.nativeRadius - shape.radius) < .05, "the fallback fixture must retain the nominal circular radius");
      assert(shape.edgeClear && shape.interiorSolid && shape.cornerClear && shape.centerSolid,
        `${testCase.slug}: the fallback must follow the firmware curve rather than a circular arc`);
      return shape.clip;
    };
    const before = await checkShape();
    await page.setViewportSize({ width: 700, height: 900 });
    await page.waitForFunction(old => getComputedStyle(document.querySelector(".sp-btn")).clipPath !== old, before);
    await checkShape();
    const gaps = await page.locator(".sp-main").evaluate(grid => ({
      row: parseFloat(getComputedStyle(grid).rowGap),
      column: parseFloat(getComputedStyle(grid).columnGap),
      expected: parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--grid-gap")) * document.querySelector(".sp-screen").clientWidth / 100,
    }));
    assert(Math.abs(gaps.row - gaps.expected) < .05 && Math.abs(gaps.column - gaps.expected) < .05,
      "preview card gaps must retain the configured scale after resizing");
  } finally { await context.close(); }
}

async function assertWeatherWidthScaling(browser) {
  const { createWebStyles } = loadTypeScriptModule(path.join(ROOT, "src/webserver/application/styles.ts"));
  const layoutScript = require("esbuild").buildSync({entryPoints:[path.join(ROOT,"src/webserver/application/weather_daily_preview.ts")],bundle:true,write:false,format:"iife",globalName:"WeatherPreview"}).outputFiles[0].text;
  const page = await browser.newPage();
  try {
    await page.setContent('<style>' + createWebStyles(false) + '</style><div id="weather" class="sp-btn sp-weather-daily-card" style="position:relative;width:120px;height:120px;--btn-label:16px;--btn-icon:32px;--btn-pad:8px;--r:8px"><span class="sp-weather-days">' +
      Array.from({ length: 8 }, (_, i) => '<span class="sp-weather-day"><span class="mdi">☀</span><span>' + (i ? 'Tue' : 'Today') + '</span><span class="sp-weather-temperature-high sp-card-sublabel">18°/2°</span></span>').join('') + '</span></div>');
    const firstDayRows = await page.locator('.sp-weather-day').first().evaluate(day => Array.from(day.children).map(child => child.textContent));
    assert.deepStrictEqual(firstDayRows, ['☀', 'Today', '18°/2°'], 'Daily preview matches the device order and omits a separate low temperature row.');
    await page.addScriptTag({content:layoutScript});
    await page.evaluate(() => {
      window.weatherLayout = WeatherPreview.createWeatherDailyPreviewLayout(document, { displayWidth: 480, displayHeight: 480 }, () => false);
      window.weatherLayout.observe(document.querySelector('#weather'));
    });
    const counts = [];
    for (const width of [120, 240, 420, 900]) {
      await page.locator('#weather').evaluate((card, value) => { card.style.width = value + 'px'; card.getBoundingClientRect(); }, width);
      await page.waitForFunction(previousCount => {
        const card = document.querySelector('#weather');
        return card.dataset.weatherRows === '1' && Number(card.dataset.weatherColumns) > previousCount;
      }, counts.at(-1) ?? 0);
      counts.push(await page.locator('.sp-weather-day').evaluateAll(days => days.filter(day => getComputedStyle(day).display !== 'none').length));
      const fill = await page.locator('.sp-weather-days').evaluate(row => {
        const columns = Array.from(row.children).filter(day => !day.hidden).map(day => day.getBoundingClientRect());
        const bounds = row.getBoundingClientRect();
        return {left: columns[0].left - bounds.left, right: bounds.right - columns[columns.length - 1].right,
          widths: columns.map(column => column.width)};
      });
      assert(Math.abs(fill.left) < 1 && Math.abs(fill.right) < 1,
        'Visible forecast days fill the row at every card width, including when all eight fit: ' + JSON.stringify(fill));
      assert(Math.max(...fill.widths) - Math.min(...fill.widths) < 1, 'Forecast panels share the remaining space equally.');

    }
    assert(counts[0] === 1 && counts[3] === 8 && counts.every((count, i) => i === 0 || count > counts[i - 1]),
      'Daily forecast preview adds complete day columns as its width increases: ' + counts.join(','));
    await page.locator('#weather').evaluate(card => { card.style.width = '420px'; card.getBoundingClientRect(); });
    await page.waitForFunction(count => {
      const card = document.querySelector('#weather');
      return card.dataset.weatherRows === '1' && Number(card.dataset.weatherColumns) === count;
    }, counts[2]);
    const columnGap = await page.locator('.sp-weather-day').evaluateAll(days => {
      const visible = days.filter(day => getComputedStyle(day).display !== 'none');
      return visible[1].getBoundingClientRect().left - visible[0].getBoundingClientRect().right;
    });
    assert(columnGap >= 19, 'Daily forecast preview matches the wider device gap between columns: ' + columnGap);
    // Keep this fixture in one row. The S3 span checks below cover multi-row layouts.
    for (const height of [120, 144]) {
      await page.locator('#weather').evaluate((card, value) => { card.style.height = value + 'px'; }, height);
      await page.waitForFunction(value => Math.abs(document.querySelector('#weather').getBoundingClientRect().height - value) < 1, height);
      // Let ResizeObserver apply the forecast row layout before measuring it.
      await page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
      const columns = await page.locator('.sp-weather-day').evaluateAll(days => days
        .filter(day => getComputedStyle(day).display !== 'none').map(day => {
          const column = day.getBoundingClientRect();
          const [icon, weekday, temperature] = Array.from(day.children).map(child => child.getBoundingClientRect());
          return { left: column.left, top: column.top, bottom: column.bottom,
            iconLeft: icon.left, iconTop: icon.top, iconBottom: icon.bottom,
            dayLeft: weekday.left, dayTop: weekday.top,
            temperatureLeft: temperature.left, temperatureBottom: temperature.bottom };
        }));
      for (const column of columns) {
        assert([column.iconLeft, column.dayLeft, column.temperatureLeft].every(left => Math.abs(left - column.left) < 1),
          'Each forecast day aligns its icon and text to the left.');
        assert(Math.abs(column.iconTop - column.top) < 1 && Math.abs(column.temperatureBottom - column.bottom) < 1,
          'Forecast icons stay at the top and temperatures stay at the bottom as the card height changes.');
        assert(column.dayTop - column.iconBottom > 10, 'Forecast text has open space above it.');
      }
    }
    console.log('Daily forecast browser scaling passed: ' + counts.join(',') + ' complete columns.');
    await page.evaluate(() => window.weatherLayout.disconnect());
    // The dimensions of the S3 test fixture are in native panel pixels.
    const grid = { top: 40, left: 5, right: 5, bottom: 4, gap: 10 };
    const button = { padding: 14, radius: 26, labelSize: 22, iconSize: 44, smallTextSize: 18 };
    const vars = { '--screen-w': '480px', '--screen-aspect': '1/1', '--grid-cols': 'repeat(3,1fr)', '--grid-rows': 'repeat(3,1fr)' };
    for (const [key, value] of Object.entries(grid)) {
      vars['--grid-' + key] = value / 4.8 + 'cqw';
    }
    for (const [key, variable] of [['padding', '--btn-pad'], ['radius', '--btn-r'], ['labelSize', '--btn-label'], ['iconSize', '--btn-icon'], ['smallTextSize', '--btn-small-text']]) {
      vars[variable] = button[key] / 4.8 + 'cqw';
    }
    const roboto = fs.readFileSync(path.join(ROOT, 'common/assets/fonts/roboto-latin.woff2')).toString('base64');
    await page.setContent('<style>@font-face{font-family:Roboto;src:url(data:font/woff2;base64,' + roboto + ')}' + createWebStyles(false) + '</style>' +
      '<div class="sp-screen" style="' + Object.entries(vars).map(([key, value]) => key + ':' + value).join(';') + '"><div class="sp-main">' +
      '<div id="weather" class="sp-btn sp-weather-daily-card" style="grid-column:span 3"><span class="sp-weather-days">' +
      ['Today','Tue','Wed','Thu','Fri','Sat','Sun','Mon'].map(day => '<span class="sp-weather-day"><span class="mdi">☀</span><span>' + day + '</span><span class="sp-weather-temperature-high sp-card-sublabel">18°/2°</span></span>').join('') + '</span></div></div></div>');
    await page.evaluate(() => document.fonts.ready);
    await page.addScriptTag({content:layoutScript});
    await page.evaluate(() => {
      window.weatherLayout = WeatherPreview.createWeatherDailyPreviewLayout(document, { displayWidth: 480, displayHeight: 480 }, () => false);
      window.weatherLayout.observe(document.querySelector('#weather'));
    });
    for (const width of [360, 480, 960]) {
      await page.locator('.sp-screen').evaluate((screen, value) => screen.style.setProperty('--screen-w', value + 'px'), width);
      for (const [span, expected] of [[1, 1], [2, 2], [3, 4]]) {
        await page.locator('#weather').evaluate((card, value) => card.style.gridColumn = 'span ' + value, span);
        await page.waitForFunction(count => Array.from(document.querySelectorAll('.sp-weather-day')).filter(day => !day.hidden).length === count, expected, { timeout: 5000 }).catch(async error => {
          const geometry = await page.locator('#weather').evaluate(card => {
            const context = document.createElement('canvas').getContext('2d');
            context.font = getComputedStyle(card.querySelector('.sp-weather-day')).font;
            const scale = card.closest('.sp-screen').clientWidth / 480;
            return { width: card.clientWidth, screen: card.closest('.sp-screen').clientWidth,
              padding: getComputedStyle(card).paddingLeft, font: context.font,
              glyphs: Array.from('-18.8°').map(glyph => context.measureText(glyph).width / scale),
              gap: card.querySelector('.sp-weather-days').style.gap,
              days: Array.from(card.querySelectorAll('.sp-weather-day')).filter(day => !day.hidden).length };
          });
          throw new Error('S3 forecast mismatch at preview width ' + width + ', span ' + span + ': ' + JSON.stringify(geometry), { cause: error });
        });
        await page.waitForFunction(() => {
          const day = document.querySelector('.sp-weather-day');
          return getComputedStyle(day).fontSize === getComputedStyle(day.parentElement.parentElement).fontSize;
        });
        const typography = await page.locator('.sp-weather-day').first().evaluate(day => ({ day: getComputedStyle(day).fontSize, card: getComputedStyle(day.parentElement.parentElement).fontSize }));
        assert.strictEqual(typography.day, typography.card, 'Daily text keeps the device font size instead of scaling against its own card.');
        if (span === 3) {
          const spacing = await page.locator('#weather').evaluate(card => {
            const days = Array.from(card.querySelectorAll('.sp-weather-day')).filter(day => !day.hidden);
            const scale = card.closest('.sp-screen').clientWidth / 480;
            const row = card.querySelector('.sp-weather-days').getBoundingClientRect();
            const bounds = days.map(day => day.getBoundingClientRect());
            return { widths: bounds.map(day => day.width / scale),
              gap: (bounds[1].left - bounds[0].right) / scale,
              unused: (row.right - bounds[bounds.length - 1].right) / scale };
          });
          assert(Math.abs(spacing.unused) < 1 && Math.max(...spacing.widths) - Math.min(...spacing.widths) < 1,
            'S3 forecast panels stretch equally to fill the row at every preview scale: ' + JSON.stringify(spacing));
          assert(spacing.widths.every(width => width >= 80) && spacing.gap >= 24,
            'S3 forecast days retain readable minimum widths and gaps: ' + JSON.stringify(spacing));
        }
      }
    }
    for(const previewWidth of [360,480,960]) {
      await page.locator('.sp-screen').evaluate((screen,value)=>screen.style.setProperty('--screen-w',value+'px'),previewWidth);
      for(const [wide,tall,columns,rows,list] of [[1,1,1,1,false],[2,1,2,1,false],[3,1,4,1,false],
        [1,2,1,2,false],[2,2,2,2,false],[3,2,4,2,false],[1,3,1,3,false],[2,3,2,3,false],[3,3,3,3,false]]) {
        await page.locator('#weather').evaluate((card,span)=>{card.style.gridColumn='span '+span[0];card.style.gridRow='span '+span[1];},[wide,tall]);
        await page.waitForFunction(expected=>{
          const card=document.querySelector('#weather');
          const days=[...card.querySelectorAll('.sp-weather-day')].filter(day=>!day.hidden);
          return Number(card.dataset.weatherColumns)===expected[0] && Number(card.dataset.weatherRows)===expected[1]
            && days.length===Math.min(8,expected[0]*expected[1]) && card.querySelector('.sp-weather-days').classList.contains('sp-weather-list')===expected[2];
        },[columns,rows,list],{timeout:5000});
        const bounds=await page.locator('#weather').evaluate(card=>{
          const area=card.querySelector('.sp-weather-days').getBoundingClientRect();
          return [...card.querySelectorAll('.sp-weather-day:not([hidden])')].every(day=>[...day.children].every(label=>{
            const r=label.getBoundingClientRect();return r.left>=area.left-1 && r.top>=area.top-1 && r.right<=area.right+1 && r.bottom<=area.bottom+1;
          }));
        });
        assert(bounds,`${wide}w ${tall}h forecast content fits at preview width ${previewWidth}`);
        if(wide===1 && tall>1){
          assert.deepEqual(await page.locator('#weather .sp-weather-day:not([hidden])>span:nth-child(2)').allTextContents(),
            ['Today','Tue','Wed'].slice(0,rows),'Narrow stacked cards show consecutive days without skipping entries');
        }
        if(rows>1 && !list){
          const spacing=await page.locator('#weather').evaluate((card,columns)=>{
            const scale=card.closest('.sp-screen').clientWidth/480;
            const days=[...card.querySelectorAll('.sp-weather-day:not([hidden])')];
            return days.map((day,index)=>{
              const [icon,label,temperature]=[...day.children].map(child=>child.getBoundingClientRect());
              const previous=index>=columns?days[index-columns].lastElementChild.getBoundingClientRect():null;
              return {iconGap:(label.top-icon.bottom)/scale,
                rowGap:previous?(icon.top-previous.bottom)/scale:null};
            });
          },columns);
          assert(spacing.every(day=>day.iconGap>=7 && day.iconGap<=9),
            'Grid icons have a visible gap before the day at every preview scale: '+JSON.stringify(spacing));
          assert(spacing.every(day=>day.rowGap===null || day.rowGap>=13),
            'Grid rows have more separation than icon/data lines: '+JSON.stringify(spacing));
        }
      }
    }
    console.log('All nine S3 forecast spans reflow into stacked rows and grids at three preview scales; 3w2h shows eight days.');
    await page.locator('.sp-screen').screenshot({ path: '/tmp/weather-preview-s3-after.png' });
    console.log('S3 forecast preview matches device spans 1×1, 2×1, 3×1: 1,2,4 days at three preview scales.');
  } finally { await page.close(); }
}

async function assertForecastOrderPreviews(browser) {
  const slug = "guition-esp32-p4-jc1060p470-v2";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "weather.home;;Auto;Auto;;;weather;today";
  nativeState.document.buttons[2] = "weather.home;;Auto;Auto;;;weather;tomorrow";
  nativeState.document.buttons[3] = "weather.home;;Auto;Auto;;;weather;daily";
  const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });
  try {
    await installRoutes(context, slug, { nativeState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${slug}?events=1`);
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);

    const highFirst = [["18°/2°"], ["20°/9°"], ["18°/2°", "20°/9°", "18°/14°", "20°/13°", "14°/6°", "18°/10°", "19°/11°", "17°/8°"]];
    const lowFirst = highFirst.map(ranges => ranges.map(range => range.split("/").reverse().join("/")));
    const readRanges = () => Promise.all([1, 2, 3].map(slot => page
      .locator(`.sp-main [data-slot="${slot}"] .sp-weather-temperature-high`).allTextContents()));
    assert.deepStrictEqual(await readRanges(), highFirst, "All forecast periods default to High/Low");

    await page.getByRole("tab", { name: "System", exact: true }).click();
    const order = page.getByLabel("Forecast Order", { exact: true });
    if (!(await order.isVisible())) await page.getByRole("heading", { name: "Temperature", exact: true }).click();
    await order.selectOption("Low/High");
    await page.getByRole("tab", { name: "Layout", exact: true }).click();
    assert.deepStrictEqual(await readRanges(), lowFirst, "Changing Forecast Order updates every preview immediately");

    await page.evaluate(() => window.__seedEspState([
      { id: "select-screen__forecast_order", value: "High/Low", state: "High/Low" },
    ]));
    assert.deepStrictEqual(await readRanges(), highFirst, "A device update restores High/Low in every preview");
    console.log("Today, Tomorrow and Week previews follow both forecast orders.");
  } finally {
    await context.close();
  }
}

async function assertS3ForecastEditorLayout(browser) {
  const measureDay = day => {
    const left = day.getBoundingClientRect().left;
    const [icon, weekday, temperature] = day.children;
    return {
      leftAligned: [icon, weekday, temperature].every(child => Math.abs(child.getBoundingClientRect().left - left) < 1),
      iconTop: icon.getBoundingClientRect().top,
      weekdayTop: weekday.getBoundingClientRect().top,
      temperature: temperature.textContent,
    };
  };
  const slug = 'guition-esp32-s3-4848s040';
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = 'weather.home;;Auto;Auto;;;weather;daily';
  nativeState.document.buttons[2] = 'camera.original;;Auto;Auto;;;image';
  nativeState.document.buttons[4] = 'light.hall;Hall;Lightbulb;Auto';
  const radarSources = [
    { entity_id: "camera.generic_radar", name: "Local Radar Feed" },
    { entity_id: "image.rain_incoming_radar_64km", name: "Rain Incoming Neighbourhood" },
  ];
  nativeState.document.settings.button_order = '1x,2,3w,4,5,6';
  const context = await browser.newContext({ viewport: { width: 1000, height: 900 } });
  await installRoutes(context, slug, { nativeState });
  const radarSearches = new Map();
  await context.route("**/api/v1/ha/entities/search?*", route => {
    const params = new URL(route.request().url()).searchParams;
    const requestId = params.get("request_id");
    if (!requestId) {
      const id = radarSearches.size + 1;
      radarSearches.set(String(id), (params.get("query") || "").toLowerCase());
      return route.fulfill({ json: { status: "pending", request_id: id } });
    }
    const query = radarSearches.get(requestId);
    return route.fulfill({ json: {
      protocol_version: 1,
      entities: radarSources.filter(source => source.name.toLowerCase().includes(query)),
      next_cursor: null,
    } });
  });
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto('http://espcontrol.test/' + slug + '?events=1');
    await page.waitForSelector('#sp-app');
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    await page.evaluate(() => document.fonts.ready);
    for (const width of [1000, 1400]) {
      await page.setViewportSize({ width, height: 1000 });
      await page.waitForFunction(() => document.querySelectorAll('.sp-weather-daily-card .sp-weather-day:not([hidden])').length === 4);
      const day = page.locator('.sp-weather-day:not([hidden])').first();
      assert((await day.evaluate(measureDay)).leftAligned, 'Forecast icons and text align with the left edge of the day.');
    }
    await page.locator('.sp-screen').screenshot({ path: '/tmp/weather-preview-s3-editor-after.png' });
    console.log('S3 editor integration: 3×1 forecast shows four left-aligned days before and after resizing.');
    await page.locator('.sp-main [data-slot="1"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
    const modeSelect = page.locator('[id$="weather-display"]');
    assert.deepStrictEqual(await modeSelect.locator('option').allTextContents(),
      ["Air Pressure", "Current Conditions", "Forecast", "Humidity", "Radar", "Rainfall", "Temperature", "Visibility", "Wind"]);
    assert.strictEqual(await modeSelect.inputValue(), "forecast");
    assert.strictEqual(await page.locator('[id$="weather-period"]').inputValue(), "daily");
    assert.deepStrictEqual(await page.locator('[id$="weather-period"] option').allTextContents(), ["Today", "Tomorrow", "Week"]);
    for (const [mode, label] of [["today", "Today"], ["tomorrow", "Tomorrow"]]) {
      await page.locator('[id$="weather-period"]').selectOption(mode);
      await page.getByRole("button", { name: "Save", exact: true }).click();
      await page.waitForSelector(".sp-settings-overlay.sp-visible", {state: "hidden"});
      const days = page.locator('.sp-main [data-slot="1"] .sp-weather-day:not([hidden])');
      await page.waitForFunction(expected => {
        const days = document.querySelectorAll('.sp-main [data-slot="1"] .sp-weather-day:not([hidden])');
        return days.length === 1 && days[0].textContent.includes(expected);
      }, label);
      assert.strictEqual(await days.count(), 1);
      const geometry = await days.first().evaluate(measureDay);
      assert(geometry.leftAligned, 'Single-day forecast icons and text align with the left edge of the day.');
      assert(geometry.iconTop < geometry.weekdayTop && /^\d+°\/\d+°$/.test(geometry.temperature),
        'Single-day forecasts keep the icon above the day and show the high/low pair.');
      await page.setViewportSize({width: 1000, height: 1000});
      assert.strictEqual(await days.count(), 1, 'Single-day mode stays one day on a 3×1 card after resizing.');
      await page.locator('.sp-screen').screenshot({path: `/tmp/weather-preview-s3-${mode}-after.png`});
      await page.locator('.sp-main [data-slot="1"]').click();
      await page.getByRole("button", { name: "Edit", exact: true }).click();
      await page.waitForSelector(".sp-settings-overlay.sp-visible");
      assert.strictEqual(await page.locator('[id$="weather-period"]').inputValue(), mode, "Saved forecast period is retained");
      assert.strictEqual(await page.locator('[id$="weather-display"]').inputValue(), "forecast");
      assert.strictEqual(await page.getByText("Large Temperature Numbers", {exact: true}).count(), 0);
      assert.strictEqual(await page.locator('.sp-settings-modal #sp-inp-label').count(), 0);
    }
    await page.locator('[id$="weather-period"]').selectOption("daily");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes("daily"), "Week forecast saved with its existing stored value");
    await page.reload();
    await page.waitForSelector('#sp-app');
    await seedNativeDocument(page, nativeState);
    await page.waitForFunction(() => document.querySelectorAll('.sp-main [data-slot="1"] .sp-weather-day:not([hidden])').length === 4);
    await page.locator('.sp-main [data-slot="1"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
    assert.strictEqual(await page.locator('[id$="weather-display"]').inputValue(), "forecast");
    assert.strictEqual(await page.locator('[id$="weather-period"]').inputValue(), "daily", "Week survives a full page reload");
    await page.locator('.sp-settings-modal').screenshot({ path: '/tmp/weather-forecast-period-editor.png' });
    await page.locator('[id$="weather-display"]').selectOption("");
    assert.strictEqual(await page.locator('[id$="weather-period"]').count(), 0, "Period only appears for Forecast");
    await page.locator('[id$="weather-display"]').selectOption("forecast");
    assert.strictEqual(await page.locator('[id$="weather-period"]').inputValue(), "today", "New Forecast selection defaults to Today");
    assert.strictEqual(await page.locator('.sp-settings-modal input[id$="entity"]').inputValue(), "weather.home", "Switching between weather types retains the weather entity");
    console.log('Grouped Forecast editor: alphabetic types, Today/Tomorrow/Week period changes, legacy values, save/reload and conditional Period passed.');

    await modeSelect.selectOption("radar");
    const radarEntity = page.getByLabel("Radar Entity", { exact: true });
    assert.strictEqual(await radarEntity.inputValue(), "", "Radar clears the previous weather entity");
    assert.strictEqual(await page.getByLabel("Image fit", { exact: true }).inputValue(), "fit");
    await radarEntity.fill("weather.home");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.getByText("Choose a camera or image entity.", { exact: true }).waitFor();
    async function pickSource(field, { name }) {
      await field.fill(name);
      await page.getByRole("option", { name, exact: false }).click();
      await field.focus();
      await page.getByLabel("Name", { exact: true }).focus();
      assert.strictEqual(await field.inputValue(), name, "The picker shows the friendly name after blur");
    }
    for (const source of radarSources) {
      const entity = source.entity_id;
      await pickSource(radarEntity, source);
      await page.getByRole("button", { name: "Save", exact: true }).click();
      await waitForNativeState(nativeState, () => {
        const card = nativeState.document.buttons[1] || "";
        return card.startsWith(entity + ";") && card.includes(";image;;") && card.includes("weather_radar");
      }, "Radar saved with the image runtime and the selected Home Assistant entity");
      await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
      await page.reload();
      await page.waitForSelector("#sp-app");
      await seedNativeDocument(page, nativeState);
      await page.locator('.sp-main [data-slot="1"] .sp-image-preview').waitFor();
      await page.locator('.sp-main [data-slot="1"]').click();
      await page.getByRole("button", { name: "Edit", exact: true }).click();
      assert.strictEqual(await modeSelect.inputValue(), "radar");
      assert.strictEqual(await radarEntity.inputValue(), entity, "Weather Radar and its entity survive a reload");
    }
    await modeSelect.selectOption("forecast");
    assert.strictEqual(await page.getByLabel("Weather Entity", { exact: true }).inputValue(), "");
    assert.strictEqual(await page.locator('[id$="weather-period"]').inputValue(), "today");
    await page.getByLabel("Weather Entity", { exact: true }).fill("weather.home");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
    await page.locator('.sp-main [data-slot="2"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    const cameraEntity = page.locator(".sp-settings-modal").getByLabel("Camera Entity", { exact: true });
    await pickSource(cameraEntity, radarSources[0]);
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForNativeState(nativeState,
      () => (nativeState.document.buttons[2] || "").startsWith(radarSources[0].entity_id + ";"),
      "Camera saves the selected entity ID");
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
    console.log("Weather Radar and Camera save selected entity IDs when friendly names are displayed.");

  } finally { await context.close(); }
}


async function assertSensorValueScreensaver(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  const nativeState = nativeConfigState(testCase.slug);
  await installRoutes(context, testCase.slug, { nativeState });
  const page = await context.newPage();
  const posts = [];
  page.on("request", request => {
    if (request.method() === "POST" && new URL(request.url()).hostname === "espcontrol.test") posts.push(postRecord(request.url()));
  });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "Screen", exact: true }).click();
    const card = page.locator("#sp-settings .card").filter({ has: page.locator(".card-header h3", { hasText: /^Screensaver$/ }) }).first();
    await card.locator(".card-header").click();
    await card.getByRole("button", { name: "Timer", exact: true }).click();
    const action = card.locator("#sp-set-clock-mode");
    assert.strictEqual(await action.locator('option[value="sensor_value"]').count(), 0,
      "older firmware hides Sensor value");
    await page.evaluate(() => window.__seedEspState([
      { id: "text-screen_saver__sensor_entity", state: "sensor.ev_battery" },
      { id: "text-screen_saver__sensor_label", state: "EV battery" },
      { id: "text-screen_saver__sensor_unit", state: "%" },
      { id: "switch-screen_saver__show_date", state: "ON", value: true },
    ]));
    const start = posts.length;
    await action.selectOption("sensor_value");
    await waitForPost(posts, { domain: "select", name: "screen_saver__action", action: "set", option: "Sensor Value" },
      "Sensor value action saves", start);
    const timerEntity = card.locator("#sp-set-clock-mode-sensor-entity");
    const timerLabel = card.locator("#sp-set-clock-mode-sensor-label");
    const timerUnit = card.locator("#sp-set-clock-mode-sensor-unit");
    assert.strictEqual(await timerLabel.getAttribute("placeholder"), "");
    assert.strictEqual(await timerUnit.getAttribute("placeholder"), "");
    assert.strictEqual(await timerEntity.inputValue(), "sensor.ev_battery");
    assert.strictEqual(await timerLabel.inputValue(), "EV battery");
    assert.strictEqual(await timerUnit.inputValue(), "%");
    const unitBox = await timerUnit.boundingBox();
    const brightnessLabel = card.getByText("Daytime Brightness", { exact: true }).filter({ visible: true });
    const brightnessBox = await brightnessLabel.boundingBox();
    assert(brightnessBox.y - (unitBox.y + unitBox.height) >= 28, "Unit and brightness controls have a visible gap");
    const dateRow = card.locator("#sp-set-clock-date").locator("..").locator("..");
    assert.strictEqual(await dateRow.isVisible(), false);
    const beforeEdit = posts.length;
    await timerLabel.fill("Car charge");
    await timerLabel.press("Enter");
    await waitForPost(posts, { domain: "text", name: "screen_saver__sensor_label", action: "set", value: "Car charge" },
      "sensor label saves", beforeEdit);
    await card.getByRole("button", { name: "Sensor", exact: true }).click();
    assert.strictEqual(await card.locator("#sp-set-sensor-clock-mode").inputValue(), "sensor_value");
    assert.strictEqual(await card.locator("#sp-set-sensor-clock-mode-sensor-label").inputValue(), "Car charge");
    await card.getByRole("button", { name: "Timer", exact: true }).click();
    await action.selectOption("clock");
    assert.strictEqual(await timerEntity.isVisible(), false, "Clock hides the sensor fields");
    assert.strictEqual(await dateRow.isVisible(), true);
    await action.selectOption("sensor_value");
    await openBackupControls(page);
    const download = page.waitForEvent("download");
    await page.getByRole("button", { name: "Export", exact: true }).click();
    const backup = readDownloadedBackup(await (await download).path());
    assert.strictEqual(backup.settings.screensaver_action, "sensor_value");
    assert.strictEqual(backup.settings.screensaver_sensor_entity, "sensor.ev_battery");
    assert.strictEqual(backup.settings.screensaver_sensor_label, "Car charge");
    assert.strictEqual(backup.settings.screensaver_sensor_unit, "%");
    backup.settings.screensaver_sensor_label = "Battery charge";
    const beforeRestore = posts.length;
    await importBackup(page, backup, `sensor-value-${testCase.slug}`);
    await page.waitForSelector(".sp-banner.sp-success", { timeout: 15000 });
    await waitForPost(posts, { domain: "text", name: "screen_saver__sensor_label", action: "set", value: "Battery charge" },
      "backup restores the sensor label", beforeRestore);
    assert.strictEqual(await timerLabel.inputValue(), "Battery charge");
  } finally { await context.close(); }
}


async function assertCameraScreensaverDimming(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  const nativeState = nativeConfigState(testCase.slug);
  await installRoutes(context, testCase.slug, { nativeState });
  const page = await context.newPage();
  const posts = [], errors = [];
  page.on("pageerror", error => errors.push(error.message));
  page.on("request", request => {
    if (request.method() === "POST" && new URL(request.url()).hostname === "espcontrol.test") posts.push(postRecord(request.url()));
  });
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", { name: "Screen", exact: true }).click();
    const card = page.locator("#sp-settings .card").filter({ has: page.locator(".card-header h3", { hasText: /^Screensaver$/ }) }).first();
    await card.locator(".card-header").click();
    await card.getByRole("button", { name: "Timer", exact: true }).click();
    await page.evaluate(() => window.__seedEspState([
      { id: "text-screen_saver__camera_entity", state: "image.garden" },
      { id: "switch-screen_saver__clock_overlay", state: "ON", value: true },
    ]));
    const action = card.locator("#sp-set-clock-mode");
    const timer = card.locator("#sp-set-screensaver-camera-dimming");
    const sensor = card.locator("#sp-set-sensor-screensaver-camera-dimming");
    const exportBackup = async () => {
      await openBackupControls(page);
      const downloadPromise = page.waitForEvent("download");
      await page.getByRole("button", { name: "Export", exact: true }).click();
      return readDownloadedBackup(await (await downloadPromise).path());
    };
    if (!await action.locator('option[value="camera"]').count()) {
      assert.strictEqual(await timer.isVisible(), false, "unsupported displays hide camera dimming");
      return;
    }
    await action.selectOption("camera");
    assert.strictEqual(await timer.isVisible(), false, "older camera firmware hides dimming");
    const oldFirmwareBackup = await exportBackup();
    assert.strictEqual(Object.hasOwn(oldFirmwareBackup.settings, "screensaver_camera_dimming"), false,
      "backups from unsupported firmware omit the uninitialized dimming setting");
    await page.getByRole("tab", { name: "Screen", exact: true }).click();
    await page.evaluate(() => window.__seedEspState([{ id: "number-screen_saver__camera_dimming", state: "unknown" }]));
    assert.strictEqual(await timer.isVisible(), false, "unknown state cannot enable unsupported dimming");
    await page.evaluate(() => window.__seedEspState([{ id: "number-screen_saver__camera_dimming", state: "0 %", value: "0" }]));
    await timer.waitFor({ state: "visible" });
    assert.strictEqual(await timer.inputValue(), "0", "raw zero is accepted");
    assert.strictEqual((await exportBackup()).settings.screensaver_camera_dimming, 0,
      "backups retain a supported zero-percent dimming value");
    await page.getByRole("tab", { name: "Screen", exact: true }).click();
    assert.strictEqual(await timer.getAttribute("min"), "0");
    assert.strictEqual(await timer.getAttribute("max"), "100");
    assert.strictEqual(await timer.getAttribute("step"), "1");
    assert.strictEqual(await card.getByLabel("Background Dimming", { exact: true }).first().getAttribute("id"), await timer.getAttribute("id"));
    const set = async (slider, value) => {
      const start = posts.length;
      await slider.fill(String(value));
      await slider.dispatchEvent("change");
      await waitForPost(posts, { domain: "number", name: "screen_saver__camera_dimming", action: "set", value: String(value) }, "camera dimming saves", start);
    };
    await set(timer, 50);
    await card.getByRole("button", { name: "Sensor", exact: true }).click();
    assert.strictEqual(await sensor.inputValue(), "50", "Sensor shares Timer dimming without a server echo");
    await set(sensor, 100);
    await card.getByRole("button", { name: "Timer", exact: true }).click();
    assert.strictEqual(await timer.inputValue(), "100", "Timer shares Sensor dimming");
    await set(timer, 0);
    await page.evaluate(() => window.__seedEspState([{ id: "number-screensaver_camera_dimming", state: "25 %" }]));
    assert.strictEqual(await timer.inputValue(), "25", "formatted percentages and entity aliases are supported");
    await page.evaluate(() => window.__seedEspState([{ id: "number-screen_saver__camera_dimming", state: "unavailable" }]));
    assert.strictEqual(await timer.inputValue(), "25", "invalid events retain the last valid dimming");
    assert.strictEqual(await card.locator("#sp-set-ss-clock-overlay").isChecked(), true, "dimming preserves the clock overlay");
    await action.selectOption("clock");
    assert.strictEqual(await timer.isVisible(), false, "other screensaver modes hide camera dimming");
    await action.selectOption("camera");
    const backup = await exportBackup();
    assert.strictEqual(backup.settings.screensaver_camera_dimming, 25, "backup exports camera dimming");
    backup.settings.screensaver_camera_dimming = 65;
    const beforeRestore = posts.length;
    await importBackup(page, backup, `camera-dimming-${testCase.slug}`);
    await page.waitForSelector(".sp-banner.sp-success", { timeout: 15000 });
    await waitForPost(posts, { domain: "number", name: "screen_saver__camera_dimming", action: "set", value: "65" }, "backup restores camera dimming", beforeRestore);
    assert.strictEqual(await timer.inputValue(), "65");
    const beforeLegacy = posts.length;
    await page.locator(".sp-banner").evaluate(node => { node.className = "sp-banner"; });
    await importBackup(page, oldFirmwareBackup, `camera-dimming-legacy-${testCase.slug}`);
    await page.waitForSelector(".sp-banner.sp-success", { timeout: 15000 });
    assert.strictEqual(await timer.inputValue(), "65", "older backups preserve the current dimming");
    assert.strictEqual(posts.slice(beforeLegacy).some(post => post.name === "screen_saver__camera_dimming"), false, "older backups do not post a default dimming");
    assert.deepStrictEqual(errors, []);
  } finally { await context.close(); }
}


async function assertSubpageChevronSetting(browser) {
  const slug = "esp32-p4-86";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = ";Rooms;Folder;Auto;;;subpage;;";
  nativeState.document.subpages[1] = "~B";
  const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });
  try {
    await installRoutes(context, slug, { nativeState });
    const page = await context.newPage();
    const posts = [];
    page.on("request", request => {
      if (request.method() === "POST" && new URL(request.url()).hostname === "espcontrol.test")
        posts.push(postRecord(request.url()));
    });
    await installFakeEventSource(page);
    await page.goto("http://espcontrol.test/" + slug + "?events=1");
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    const preview = page.locator(".sp-main");
    const badge = preview.locator('[data-slot="1"] .sp-subpage-badge');
    await badge.waitFor({ state: "visible" });

    const screen = page.getByRole("tab", { name: "Screen", exact: true });
    const layout = page.getByRole("tab", { name: "Layout", exact: true });
    const subpages = page.locator("#sp-settings .card").filter({
      has: page.getByRole("heading", { name: "Subpages", exact: true }),
    });
    const toggle = page.locator("#sp-set-subpage-chevron");
    const label = subpages.locator('label[for="sp-set-subpage-chevron"]');
    await screen.click();
    if (!(await label.isVisible()))
      await subpages.locator(".card-header").click();
    assert(!(await toggle.isChecked()), "panel chevrons default to off");
    await label.click();
    await waitForPost(posts, { domain: "switch", name: "screen__subpage_chevron", action: "turn_on" },
      "show Subpage chevrons on the panel");
    await layout.click();
    await badge.waitFor();

    await screen.click();
    await label.click();
    await waitForPost(posts, { domain: "switch", name: "screen__subpage_chevron", action: "turn_off" },
      "hide Subpage chevrons on the panel");
    await layout.click();

    // Confirm a live panel update leaves subpage navigation available in the editor.
    await page.evaluate(() => window.__seedEspState([
      { id: "switch-screen__subpage_chevron", state: "ON", value: true },
    ]));
    assert(await toggle.isChecked(), "the editor matches the panel's setting");
    await page.evaluate(() => window.__seedEspState([
      { id: "switch-screen__subpage_chevron", state: "OFF", value: false },
    ]));
    assert(!(await toggle.isChecked()), "the editor reflects the panel turning chevrons off");
    await badge.click();
    await preview.locator(".sp-back-btn").waitFor({ state: "visible" });
  } finally {
    await context.close();
  }
}

async function assertSensorSubpageEditor(browser) {
  const slug = "guition-esp32-p4-jc1060p470";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "input_number.power;Energy;Gauge;Auto;indicator;;subpage;;subpage_kind=sensor";
  nativeState.document.subpages[1] = "~B";
  const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });
  await installRoutes(context, slug, { nativeState });
  const page = await context.newPage();
  await installFakeEventSource(page);
  const modal = page.locator(".sp-settings-modal");
  const sensor = modal.locator('input[id$="-sensor"]');
  const cardSettings = modal.getByRole("button", { name: "Card Settings", exact: true });
  const display = modal.locator('select[id$="-sensor-type"]');
  const unit = modal.getByLabel("Unit", { exact: true });
  const fields = slot => {
    const value = nativeState.document.buttons[slot];
    return value.startsWith("~") ? value.slice(1).split(",").map(decodeConfigField) : value.split(";");
  };
  async function edit(slot) {
    await page.locator(`.sp-main [data-slot="${slot}"]`).click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
  }
  async function save() {
    await modal.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
  }
  try {
    await page.goto(`http://espcontrol.test/${slug}?events=1`);
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await edit(1);
    assert.strictEqual(await sensor.inputValue(), "input_number.power", "legacy helper is still selected");
    await cardSettings.click();
    await modal.locator("#sp-inp-label").fill("Power");
    await save();
    await waitForNativeState(nativeState, () => fields(1)[1] === "Power", "Sensor helper saved");
    assert.strictEqual(fields(1)[0], "input_number.power", "older firmware can still read the saved entity");
    assert.strictEqual(fields(1)[4], "input_number.power", "current firmware uses the same sensor");

    await edit(3);
    await modal.locator('select[id$="-subpage-kind"]').selectOption("sensor");
    await cardSettings.click();
    await sensor.fill("binary_sensor.door");
    assert.strictEqual(await display.inputValue(), "text");
    assert(!(await unit.isVisible()), "automatic Text mode hides numeric formatting");
    await save();
    await waitForNativeState(nativeState, () => fields(3)[7] === "text", "binary sensor default saved");
    assert.strictEqual(fields(3)[4], "binary_sensor.door");

    await edit(3);
    await cardSettings.click();
    assert.deepStrictEqual(await display.locator("option").allTextContents(), ["Numeric", "Time", "Text", "Icon"]);
    await display.selectOption("numeric");
    await unit.waitFor();
    await sensor.fill("binary_sensor.window");
    assert.strictEqual(await display.inputValue(), "numeric");
    await save();
    await waitForNativeState(nativeState, () => fields(3)[4] === "binary_sensor.window", "explicit Numeric mode saved");
    assert.strictEqual(fields(3)[0], "binary_sensor.window", "changing the sensor also updates the old entity field");
    assert.strictEqual(fields(3)[7], "0", "explicit Numeric mode survives with zero decimals");
  } finally {
    await context.close();
  }
}

async function assertWindSensorEditor(browser) {
  const slug = "guition-esp32-p4-jc1060p470";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "weather.home;;Auto;Auto;;;weather;wind";
  nativeState.document.buttons[2] = "weather.home;;Auto;Auto;;;weather;today";
  const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });
  await installRoutes(context, slug, { nativeState });
  const page = await context.newPage();
  await installFakeEventSource(page);
  async function openWind() {
    await page.locator('.sp-main [data-slot="1"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible");
  }
  try {
    await page.goto('http://espcontrol.test/' + slug + '?events=1');
    await page.waitForSelector('#sp-app');
    await seedNativeDocument(page, nativeState);
    await openWind();
    await page.locator('[id$="wind-source"]').getByRole("button", {name:"Forecast",exact:true}).click();
    assert.strictEqual(await page.locator('.sp-settings-modal input[id$="entity"]').inputValue(), "weather.home", "Active Wind Forecast preserves its entity");
    const sourceGroup = page.locator('.sp-disclosure').filter({ has: page.locator('[id$="wind-source-settings"]') });
    assert.strictEqual(await sourceGroup.locator('.sp-disclosure-button').innerText(), "Source");
    assert.strictEqual(await sourceGroup.locator('.sp-disclosure-body input[id$="entity"]').count(), 1);
    assert(await sourceGroup.locator('.sp-disclosure-body').evaluate(body =>
      body.getBoundingClientRect().bottom - body.lastElementChild.getBoundingClientRect().bottom >= 28),
      "Wind Source retains extra bottom spacing");
    await page.locator('[id$="wind-source"]').getByRole("button", { name: "Sensor", exact: true }).click();
    assert.strictEqual(await sourceGroup.locator('.sp-disclosure-body input[id$="wind-direction"]').count(), 1);
    assert.strictEqual(await sourceGroup.locator('.sp-disclosure-body input[id$="wind-speed"]').count(), 1);
    await page.locator('[id$="wind-source-settings"]').click();
    assert(!(await page.locator('input[id$="wind-speed"]').isVisible()), "Source group collapses like Custom Colours");
    await page.locator('[id$="wind-source-settings"]').click();
    await page.locator('input[id$="wind-direction"]').fill("sensor.wind_direction");
    await page.locator('input[id$="wind-speed"]').fill("sensor.wind_speed");
    await page.locator('input[id$="wind-speed"]').press("Tab");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes("sensor.wind_speed"), "Wind sensors saved");
    assert(nativeState.document.buttons[1].includes("wind_source"));
    const geometry = await page.locator('.sp-main [data-slot="1"] .sp-weather-wind-speed').evaluate(speed => {
      const card = speed.closest('.sp-btn').getBoundingClientRect();
      const rect = speed.getBoundingClientRect();
      return { left: rect.left - card.left, bottom: card.bottom - rect.bottom };
    });
    assert(geometry.left >= 10 && geometry.bottom >= 10, "Wind preview retains card padding");
    const styles = await page.evaluate(() => {
      const properties = ["fontFamily", "fontSize", "fontWeight", "color", "opacity"];
      const style = selector => {
        const css = getComputedStyle(document.querySelector(selector));
        return Object.fromEntries(properties.map(key => [key, css[key]]));
      };
      return { wind: style('.sp-main [data-slot="1"] .sp-weather-wind-speed'),
        forecast: style('.sp-main [data-slot="2"] .sp-weather-temperature-high') };
    });
    assert.deepStrictEqual(styles.wind, styles.forecast, "Wind secondary text matches forecast temperatures");
    await page.reload();
    await page.waitForSelector('#sp-app');
    await seedNativeDocument(page, nativeState);
    await openWind();
    assert(await page.locator('[id$="wind-source"]').getByRole("button", { name: "Sensor", exact: true }).evaluate(button => button.classList.contains("active")));
    assert.strictEqual(await page.locator('input[id$="wind-direction"]').inputValue(), "sensor.wind_direction");
    await page.locator('[id$="wind-source"]').getByRole("button", {name:"Sensor",exact:true}).click();
    assert.strictEqual(await page.locator('input[id$="wind-direction"]').inputValue(), "sensor.wind_direction", "Active Wind Sensor preserves direction");
    assert.strictEqual(await page.locator('input[id$="wind-speed"]').inputValue(), "sensor.wind_speed", "Active Wind Sensor preserves speed");
    await page.locator('[id$="wind-source"]').getByRole("button", { name: "Forecast", exact: true }).click();
    assert.strictEqual(await page.locator('input[id$="wind-speed"]').count(), 0);
    await page.locator('.sp-settings-modal input[id$="entity"]').fill("weather.home");
    await page.locator('.sp-settings-modal input[id$="entity"]').press("Tab");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await page.waitForSelector(".sp-settings-overlay.sp-visible", { state: "hidden" });
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes("weather.home"), "Weather source saved");
    assert(!nativeState.document.buttons[1].includes("sensor.wind_speed"));
    assert(!nativeState.document.buttons[1].includes("wind_source"));
    console.log("Wind editor: separate sensors save/reload, source switching, and padded preview passed.");
  } finally { await context.close(); }
}

async function assertRainfallEditor(browser) {
  const slug="guition-esp32-p4-jc1060p470";
  const nativeState=nativeConfigState(slug);
  nativeState.document.buttons[1]="sensor.rainfall_today;;Auto;Auto;;;weather;rainfall";
  nativeState.document.buttons[2]="weather.home;;Auto;Auto;;;weather;today";
  const context=await browser.newContext({viewport:{width:1280,height:900}});
  await installRoutes(context,slug,{nativeState});
  const page=await context.newPage(); await installFakeEventSource(page);
  async function open(){
    await page.locator('.sp-main [data-slot="1"]').click();
    await page.getByRole("button",{name:"Edit",exact:true}).click();
    await page.waitForSelector('.sp-settings-overlay.sp-visible');
  }
  async function save(){
    await page.getByRole("button",{name:"Save",exact:true}).click();
    await page.waitForSelector('.sp-settings-overlay.sp-visible',{state:"hidden"});
  }
  try {
    await page.goto('http://espcontrol.test/'+slug+'?events=1');
    await page.waitForSelector('#sp-app'); await seedNativeDocument(page,nativeState);
    await open();
    await page.locator('[id$="rainfall-source"]').getByRole("button", {name:"Sensor",exact:true}).click();
    const sourceGroup = page.locator('.sp-disclosure').filter({ has: page.locator('[id$="rainfall-source-settings"]') });
    assert.strictEqual(await sourceGroup.locator('.sp-disclosure-button').innerText(), "Source");
    assert(await sourceGroup.locator('.sp-disclosure-body').evaluate(body =>
      body.getBoundingClientRect().bottom - body.lastElementChild.getBoundingClientRect().bottom >= 28),
      "Rainfall Source retains extra bottom spacing");
    assert(await page.locator('[id$="rainfall-source"]').getByRole("button", {name:"Sensor",exact:true}).evaluate(button=>button.classList.contains("active")));
    await page.locator('[id$="rainfall-source-settings"]').click();
    assert(!(await page.locator('.sp-settings-modal input[id$="entity"]').isVisible()), "Rainfall Source collapses like Custom Colours");
    await page.locator('[id$="rainfall-source-settings"]').click();
    assert.strictEqual(await page.locator('.sp-settings-modal input[id$="entity"]').inputValue(),"sensor.rainfall_today");
    await page.locator('[id$="rainfall-source"]').getByRole("button", {name:"Forecast",exact:true}).click();
    assert.strictEqual(await page.locator('.sp-settings-modal input[id$="unit"]').count(), 0, "Forecast rainfall keeps provider units");
    await page.locator('.sp-settings-modal input[id$="entity"]').fill("weather.home");
    await page.locator('.sp-settings-modal input[id$="entity"]').press("Tab");
    await save();
    await waitForNativeState(nativeState,()=>nativeState.document.buttons[1].includes("rainfall_source"),"Forecast rainfall saved");
    await page.reload(); await page.waitForSelector('#sp-app'); await seedNativeDocument(page,nativeState);
    await open();
    assert(await page.locator('[id$="rainfall-source"]').getByRole("button", {name:"Forecast",exact:true}).evaluate(button=>button.classList.contains("active")));
    await page.locator('[id$="rainfall-source"]').getByRole("button", {name:"Forecast",exact:true}).click();
    assert.strictEqual(await page.locator('.sp-settings-modal input[id$="entity"]').inputValue(),"weather.home", "Active Rainfall Forecast preserves its entity");
    await page.locator('[id$="rainfall-source"]').getByRole("button", {name:"Sensor",exact:true}).click();
    await page.locator('.sp-settings-modal input[id$="entity"]').fill("sensor.rainfall_today");
    await page.locator('.sp-settings-modal input[id$="entity"]').press("Tab");
    await save();
    await waitForNativeState(nativeState,()=>nativeState.document.buttons[1].includes("sensor.rainfall_today"),"Rainfall sensor saved");
    assert(!nativeState.document.buttons[1].includes("rainfall_source"));
    for (const suffix of ["in", "mm", ""]) {
      await open();
      await page.locator('.sp-settings-modal input[id$="unit"]').fill(suffix);
      await page.locator('.sp-settings-modal input[id$="unit"]').press("Tab");
      await save();
      await page.reload(); await page.waitForSelector('#sp-app'); await seedNativeDocument(page,nativeState);
      assert.strictEqual(await page.locator('.sp-main [data-slot="1"] .sp-rainfall-value').innerText(), "2.4 " + (suffix || "mm"));
      await open();
      assert.strictEqual(await page.locator('.sp-settings-modal input[id$="unit"]').inputValue(), suffix, "Rainfall unit suffix survives save and reload");
      await save();
    }
    const styles=await page.evaluate(()=>{
      const keys=["fontFamily","fontSize","fontWeight","color","opacity"];
      const style=selector=>{const css=getComputedStyle(document.querySelector(selector));return Object.fromEntries(keys.map(key=>[key,css[key]]))};
      const node=document.querySelector('.sp-main [data-slot="1"] .sp-rainfall-value');
      const bounds=node.getBoundingClientRect(),card=node.closest('.sp-btn').getBoundingClientRect();
      return {rain:style('.sp-main [data-slot="1"] .sp-rainfall-value'),forecast:style('.sp-main [data-slot="2"] .sp-weather-temperature-high'),left:bounds.left-card.left,bottom:card.bottom-bounds.bottom};
    });
    assert.deepStrictEqual(styles.rain,styles.forecast,"Rainfall matches forecast secondary text");
    assert(styles.left>=10 && styles.bottom>=10,"Rainfall retains card padding");
    console.log("Rainfall editor source changes, unit suffix save/reload, padding and forecast text-style parity passed.");
  } finally {await context.close()}
}

async function assertWeatherReadingEditors(browser) {
  const slug = "guition-esp32-p4-jc1060p470";
  for (const mode of ["pressure", "humidity", "visibility", "temperature"]) {
    const nativeState = nativeConfigState(slug);
    const sensor = "sensor." + mode;
    nativeState.document.buttons[1] = (mode === "visibility" ? "weather.home" : sensor) + ";;Auto;Auto;;;weather;" + mode;
    nativeState.document.buttons[2] = "weather.home;;Auto;Auto;;;weather;rainfall";
    const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });
    await installRoutes(context, slug, { nativeState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    const entity = () => page.locator('.sp-settings-modal input[id$="entity"]');
    const source = () => page.locator('[id$="' + mode + '-source"]');
    async function open() {
      await page.locator('.sp-main [data-slot="1"]').click();
      await page.getByRole("button", { name: "Edit", exact: true }).click();
      await page.waitForSelector('.sp-settings-overlay.sp-visible');
    }
    async function save() {
      await page.getByRole("button", { name: "Save", exact: true }).click();
      await page.waitForSelector('.sp-settings-overlay.sp-visible', { state: "hidden" });
    }
    try {
      await page.goto('http://espcontrol.test/' + slug + '?events=1');
      await page.waitForSelector('#sp-app');
      await seedNativeDocument(page, nativeState);
      await open();
      if (mode === "visibility") {
        assert.strictEqual(await source().count(), 0, "Visibility has no source tabs");
        assert.strictEqual(await entity().inputValue(), "weather.home");
      } else {
        assert.strictEqual(await source().getByRole("button").count(), 2);
        assert.strictEqual(await entity().inputValue(), sensor);
        await source().getByRole("button", { name: "Forecast", exact: true }).click();
        assert.strictEqual(await entity().inputValue(), "", "Changing source clears the sensor entity");
      }
      await entity().fill("weather.home");
      await entity().press("Tab");
      await save();
      await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes("weather.home"), mode + " weather source saved");
      if (mode !== "visibility") assert(nativeState.document.buttons[1].includes(mode + "_source"));
      else assert(!nativeState.document.buttons[1].includes("visibility_source"));
      const styles = await page.evaluate(() => {
        const keys = ["fontFamily", "fontSize", "fontWeight", "color", "opacity"];
        const style = slot => {
          const css = getComputedStyle(document.querySelector('.sp-main [data-slot="' + slot + '"] .sp-rainfall-value'));
          return Object.fromEntries(keys.map(key => [key, css[key]]));
        };
        const reading = document.querySelector('.sp-main [data-slot="1"] .sp-rainfall-value');
        const rect = reading.getBoundingClientRect(), card = reading.closest('.sp-btn').getBoundingClientRect();
        return { reading: style(1), rain: style(2), text: reading.textContent, left: rect.left - card.left, bottom: card.bottom - rect.bottom };
      });
      assert.deepStrictEqual(styles.reading, styles.rain, mode + " matches Rainfall text styling");
      assert(styles.left >= 10 && styles.bottom >= 10, mode + " retains card padding");
      assert.strictEqual(styles.text, mode === "temperature" ? "18.5 °C" : mode === "pressure" ? "1013 hPa" : mode === "humidity" ? "65 %" : "10 km");
      await page.reload();
      await page.waitForSelector('#sp-app');
      await seedNativeDocument(page, nativeState);
      await open();
      assert.strictEqual(await entity().inputValue(), "weather.home", mode + " retains its entity on reload");
      if (mode === "visibility") assert.strictEqual(await source().count(), 0);
      else {
        assert(await source().getByRole("button", { name: "Forecast", exact: true }).evaluate(button => button.classList.contains("active")));
        await source().getByRole("button", { name: "Forecast", exact: true }).click();
        assert.strictEqual(await entity().inputValue(), "weather.home", "Active source preserves entity");
        await source().getByRole("button", { name: "Sensor", exact: true }).click();
        assert.strictEqual(await entity().inputValue(), "");
        await entity().fill(sensor);
        await entity().press("Tab");
        await save();
        await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes(sensor), mode + " sensor source saved");
        assert(!nativeState.document.buttons[1].includes(mode + "_source"));
        await page.reload();
        await page.waitForSelector('#sp-app');
        await seedNativeDocument(page, nativeState);
        await open();
        assert.strictEqual(await entity().inputValue(), sensor, mode + " retains sensor source on reload");
        assert(await source().getByRole("button", { name: "Sensor", exact: true }).evaluate(button => button.classList.contains("active")));
      }
      console.log(mode + " editor source controls, save/reload and Rainfall preview parity passed.");
    } finally { await context.close(); }
  }
}

async function assertSensorThresholdColours(browser) {
  const slug = "esp32-p4-86";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "sensor.room_humidity;Humidity;Auto;Auto;sensor.room_humidity;%;sensor;;active_color";
  const context = await browser.newContext({ viewport: { width: 1000, height: 900 } });
  try {
    await installRoutes(context, slug, { nativeState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${slug}?events=1`);
    const openColours = async () => {
      await page.waitForSelector("#sp-app");
      await seedNativeDocument(page, nativeState);
      await page.locator('.sp-main [data-slot="1"]').click();
      await page.getByRole("button", { name: "Edit", exact: true }).click();
      await coloursPanel.click();
    };
    const coloursPanel = page.getByRole("button", { name: "Background", exact: true });
    const staticTab = page.getByRole("tab", { name: "Static", exact: true });
    const conditional = page.getByRole("tab", { name: "Conditional", exact: true });
    const staticPicker = page.getByRole("group", { name: "Card colour presets", exact: true });
    const lower = page.getByLabel("Lower threshold", { exact: true });
    const upper = page.getByLabel("Upper threshold", { exact: true });
    const below = page.getByRole("group", { name: "Below lower threshold", exact: true });
    const within = page.getByRole("group", { name: "Within range (inclusive)", exact: true });
    const above = page.getByRole("group", { name: "Above upper threshold", exact: true });
    const thresholdTest = page.getByRole("button", { name: "Test your conditions", exact: true });
    const thresholdSample = page.getByLabel("Preview a value", { exact: true });
    const result = page.locator(".sp-color-rule-result:visible");
    const save = page.getByRole("button", { name: "Save", exact: true });
    const assertStackedLayout = async () => {
      let previous = await lower.boundingBox();
      for (const control of [upper, below, within, above]) {
        const bounds = await control.boundingBox();
        assert(previous && bounds && Math.abs(previous.x - bounds.x) < 1 &&
          bounds.y >= previous.y + previous.height,
          "Both threshold inputs appear above the three colour pickers");
        previous = bounds;
      }
    };
    await openColours();
    assert.strictEqual(await staticTab.getAttribute("aria-selected"), "true");
    assert(await staticPicker.isVisible() && !(await lower.isVisible()), "Static shows only the card colours");
    await staticPicker.getByRole("button", { name: "Set colour to purple", exact: true }).click();
    await staticTab.press("ArrowRight");
    assert.strictEqual(await conditional.getAttribute("aria-selected"), "true");
    assert(await conditional.evaluate(tab => tab === document.activeElement));
    assert(!(await staticPicker.isVisible()), "Conditional hides the static picker");
    await assertStackedLayout();
    await lower.fill("70");
    await upper.fill("65.5");
    await save.click();
    assert.strictEqual(await upper.getAttribute("aria-invalid"), "true");
    assert(!nativeState.document.buttons[1].includes("threshold_colors"));
    await lower.fill("35");
    assert.strictEqual(await upper.getAttribute("aria-invalid"), null);
    for (const picker of [below, within, above]) {
      assert.strictEqual(await picker.getByRole("button", { pressed: true }).count(), 0);
      assert.strictEqual(await picker.locator(".sp-card-color-custom").getAttribute("data-selected"), "false");
    }
    await coloursPanel.click();
    await save.click();
    assert.strictEqual(await coloursPanel.getAttribute("aria-expanded"), "true");
    assert.strictEqual(await below.getAttribute("aria-invalid"), "true");
    assert(await below.evaluate(group => group === document.activeElement));
    assert(!nativeState.document.buttons[1].includes("threshold_colors"));
    await below.getByRole("button", { name: "Set colour to red", exact: true }).click();
    await within.getByLabel("Choose custom colour").fill("#123abc");
    await above.getByRole("button", { name: "Set colour to blue", exact: true }).click();
    assert.strictEqual(await below.getAttribute("aria-invalid"), null);
    await save.click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes(
      "threshold_colors=35/65.5/EA3323/123ABC/3C64DE"), "Numeric Sensor thresholds saved");
    await page.reload();
    await openColours();
    assert.strictEqual(await conditional.getAttribute("aria-selected"), "true");
    assert.strictEqual(await lower.inputValue(), "35");
    assert.strictEqual(await upper.inputValue(), "65.5");
    assert(await below.getByRole("button", { name: "Set colour to red", pressed: true }).isVisible());
    assert.strictEqual(await within.getByLabel("Choose custom colour").inputValue(), "#123abc");
    assert.strictEqual(await within.locator(".sp-card-color-custom").getAttribute("data-selected"), "true");
    assert(await above.getByRole("button", { name: "Set colour to blue", pressed: true }).isVisible());
    await page.setViewportSize({ width: 320, height: 700 });
    await assertStackedLayout();
    assert.strictEqual(await thresholdTest.getAttribute("aria-expanded"), "false");
    assert(!(await thresholdSample.isVisible()), "Threshold test starts collapsed");
    await thresholdTest.click();
    const testCard = page.locator(".sp-color-rule-preview:visible");
    const gridCard = page.locator('.sp-main [data-slot="1"]');
    const proportions = card => card.evaluate(tile => {
      const width = tile.getBoundingClientRect().width;
      const style = getComputedStyle(tile);
      return {
        radius: parseFloat(style.borderTopLeftRadius) / width,
        padding: parseFloat(style.paddingLeft) / width,
        value: parseFloat(getComputedStyle(tile.querySelector(".sp-sensor-value")).fontSize) / width,
        label: parseFloat(getComputedStyle(tile.querySelector(".sp-btn-label")).fontSize) / width,
      };
    });
    const assertCardScale = async () => {
      const preview = await proportions(testCard);
      const grid = await proportions(gridCard);
      for (const key of ["radius", "padding", "value", "label"]) {
        assert(Math.abs(preview[key] - grid[key]) < 0.01,
          "Test card " + key + " matches the grid card proportion");
      }
      const bounds = await testCard.boundingBox();
      assert(Math.abs(bounds.width - bounds.height) < 1, "Test card is square");
    };
    await assertCardScale();
    for (const [sample, label, hex, rgb] of [
      ["34.9", "Below lower threshold", "EA3323", "rgb(234, 51, 35)"],
      ["35", "Within range (inclusive)", "123ABC", "rgb(18, 58, 188)"],
      ["65.5", "Within range (inclusive)", "123ABC", "rgb(18, 58, 188)"],
      ["65.6", "Above upper threshold", "3C64DE", "rgb(60, 100, 222)"],
    ]) {
      await thresholdSample.fill(sample);
      assert.strictEqual(await result.textContent(), label + " · #" + hex);
      assert.strictEqual(await testCard.evaluate(card => card.style.backgroundColor), rgb);
    }
    await upper.fill("70");
    assert.strictEqual(await result.textContent(), "Within range (inclusive) · #123ABC", "Preview uses unsaved threshold changes");
    await upper.fill("65.5");
    assert(nativeState.document.buttons[1].includes("threshold_colors=35/65.5/EA3323/123ABC/3C64DE"));
    await page.setViewportSize({ width: 1000, height: 900 });
    await assertCardScale();
    const mode = page.getByLabel("Colour mode");
    await mode.selectOption("rules");
    await page.getByLabel("Preview a value or state").fill("35");
    assert.strictEqual(await result.textContent(), "Rule 2 · #123ABC");
    await mode.selectOption("thresholds");
    await staticTab.click();
    assert(await staticPicker.getByRole("button", { name: "Set colour to purple", pressed: true }).isVisible());
    assert(!(await lower.isVisible()), "Static hides the threshold inputs");
    await conditional.click();
    assert.strictEqual(await lower.inputValue(), "35", "Changing tabs keeps the in-progress thresholds");
    await staticTab.click();
    await save.click();
    await waitForNativeState(nativeState, () => !nativeState.document.buttons[1].includes("threshold_colors"),
      "Numeric Sensor thresholds cleared");
    assert(nativeState.document.buttons[1].includes("active_color"));
    assert(nativeState.document.buttons[1].includes("card_off_color=8F28AB"));
    await openColours();
    await page.getByRole("button", { name: "Card Settings", exact: true }).click();
    await page.locator("#sp-inp-sensor-type").selectOption("time");
    assert(!(await conditional.isVisible()) && await staticPicker.isVisible(), "Time Sensors expose static colours only");
    console.log("Numeric Sensor threshold validation, save, reload, and clearing passed on the 4-inch P4 profile.");
  } finally {
    await context.close();
  }
}

async function assertAdvancedSensorColours(browser) {
  const slug = "esp32-p4-86";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "sensor.charge;Battery;Auto;Auto;sensor.charge;%;sensor";
  nativeState.document.buttons[2] = ";Dryer;Auto;Auto;sensor.dryer;;sensor;text";
  const context = await browser.newContext({ viewport: { width: 1000, height: 900 } });
  try {
    await installRoutes(context, slug, { nativeState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${slug}?events=1`);
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    const open = async slot => {
      await page.locator(`.sp-main [data-slot="${slot}"]`).click();
      await page.getByRole("button", { name: "Edit", exact: true }).click();
      await page.getByRole("button", { name: "Background", exact: true }).click();
    };
    const conditionRow = i => page.getByRole("group", { name: "Rule " + i, exact: true });
    const sample = page.getByLabel("Preview a value or state");
    const result = page.locator(".sp-color-rule-result:visible");
    const save = page.getByRole("button", { name: "Save", exact: true });
    const conditional = page.getByRole("tab", { name: "Conditional", exact: true });
    async function addRule(index, condition, value, color) {
      await page.getByRole("button", { name: "Add rule", exact: true }).click();
      const rule = conditionRow(index);
      await rule.getByLabel("Condition", { exact: true }).selectOption(condition);
      if (value) await rule.getByLabel("Value", { exact: true }).fill(value);
      if (color) {
        await rule.getByRole("button", { name: "Colour", exact: true }).click();
        await rule.getByRole("button", { name: "Set colour to " + color, exact: true }).click();
      }
    }
    await open(1);
    await conditional.click();
    await page.getByLabel("Colour mode").selectOption("rules");
    await save.click();
    assert(!(nativeState.document.buttons[1].includes("color_rules")));
    await page.getByLabel("Colour entity (optional)").fill("sensor.flow");
    await addRule(1, "lt", "-1000", "red");
    await addRule(2, "lt", "0", "yellow");
    await addRule(3, "gt", "0", "green");
    await sample.fill("-1100");
    assert.strictEqual(await result.textContent(), "Rule 1 · #EA3323");
    await conditionRow(1).getByRole("button", { name: "Move down rule 1" }).click();
    assert.strictEqual(await result.textContent(), "Rule 1 · #EED146");
    await conditionRow(2).getByRole("button", { name: "Move up rule 2" }).click();
    await sample.fill("0");
    assert.strictEqual(await result.textContent(), "Normal card colour");
    await save.click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes(
      "color_rules=1/sensor.flow/lt/-1000/EA3323/lt/0/EED146/gt/0/64AD54"), "Battery colour rules saved in order");
    await page.reload();
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await open(1);
    assert.strictEqual(await page.getByLabel("Colour entity (optional)").inputValue(), "sensor.flow");
    await sample.fill("1");
    assert.strictEqual(await result.textContent(), "Rule 3 · #64AD54");
    await page.locator(".sp-settings-close").click();

    await open(2);
    await conditional.click();
    await addRule(1, "eq", "running/warm", "green");
    await addRule(2, "eq", "unknown", "yellow");
    await addRule(3, "na", "", "red");
    await addRule(4, "rgb", "", "");
    await sample.fill("running/warm");
    assert.strictEqual(await result.textContent(), "Rule 1 · #64AD54");
    await sample.fill("unknown");
    assert.strictEqual(await result.textContent(), "Rule 2 · #EED146");
    await sample.fill("unavailable");
    assert.strictEqual(await result.textContent(), "Rule 3 · #EA3323");
    await sample.fill("#0012AB");
    assert.strictEqual(await result.textContent(), "Rule 4 · #0012AB");
    await save.click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[2].includes(
      "color_rules=1//eq/running%252Fwarm/64AD54/eq/unknown/EED146/na/EA3323/rgb"), "Dryer status and reported colour rules saved");
    console.log("Advanced sensor colours passed for separate numeric, text, unavailable and reported colour states.");
  } finally {
    await context.close();
  }
}

async function assertExtendedSensorColours(browser) {
  const slug = "esp32-p4-86";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] =
    ";Sensor;Auto;Auto;sensor.sample;;sensor;time;color_rules=2//theme/num/60/EA3323/ci/Straße/64AD54,card_off_color=8F28AB";
  const context = await browser.newContext({ viewport: { width: 390, height: 860 } });
  try {
    await installRoutes(context, slug, { nativeState, extendedSensorColours: true });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto("http://espcontrol.test/" + slug + "?events=1");
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    const tile = page.locator('.sp-main [data-slot="1"]');
    await tile.click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.getByRole("button", { name: "Background", exact: true }).click();
    const conditional = page.getByRole("tab", { name: "Conditional", exact: true });
    const fallback = page.getByLabel("Default colour", { exact: true });
    const sample = page.getByLabel("Preview a value or state");
    const result = page.locator(".sp-color-rule-result:visible");
    assert.strictEqual(await conditional.getAttribute("aria-selected"), "true");
    assert.strictEqual(await fallback.inputValue(), "theme");
    assert(!(await sample.isVisible()), "test panel starts closed");
    await page.getByRole("button", { name: "Test your conditions", exact: true }).click();
    await sample.fill("6e1");
    assert.strictEqual(await result.textContent(), "Rule 1 · #EA3323");
    await sample.fill("\u00a0STRASSE\u00a0");
    assert.strictEqual(await result.textContent(), "Rule 2 · #64AD54");
    await sample.fill("unknown");
    assert.strictEqual(await result.textContent(), "Theme default");
    await fallback.selectOption("custom");
    assert.strictEqual(await result.textContent(), "Default colour · #FFFFFF");
    assert.strictEqual(await page.locator(".sp-color-rule-preview:visible").evaluate(card => card.style.backgroundColor),
      "rgb(255, 255, 255)");
    await page.locator("#sp-inp-sensor-type").selectOption("icon");
    assert.strictEqual(await fallback.inputValue(), "custom");
    const save = page.getByRole("button", { name: "Save", exact: true });
    await save.click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes(
      "sensor;icon;color_rules=2//FFFFFF/num/60/EA3323/ci/Straße/64AD54"), "Icon saves the Time card's original rules");
    assert.strictEqual(await tile.evaluate(card => card.style.backgroundColor), "rgb(255, 255, 255)");
    await tile.click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.getByRole("button", { name: "Background", exact: true }).click();
    await page.getByRole("button", { name: "Reset colours to defaults", exact: true }).click();
    await save.click();
    await waitForNativeState(nativeState, () => !/color_rules|card_off_color/.test(nativeState.document.buttons[1]),
      "Reset clears rules, fallback and static colour");
    console.log("Extended sensor colours passed for Time and Icon, exact and Unicode states, fallbacks and reset.");
  } finally {
    await context.close();
  }
}

async function assertActionConditionalColours(browser) {
  const slug = "esp32-p4-86";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "script.ac;Office AC;Flash;Auto;script.turn_on;;action;;" +
    "state_entity=sensor.office_counter,state_precision=0,script_fields=ac%3A climate.office,confirm_on";
  const context = await browser.newContext({ viewport: { width: 1000, height: 900 } });
  try {
    await installRoutes(context, slug, { nativeState, extendedSensorColours: true, actionColours: true });
    const page = await context.newPage();
    await installFakeEventSource(page);
    async function openCard() {
      await page.goto("http://espcontrol.test/" + slug + "?events=1");
      await page.waitForSelector("#sp-app");
      await seedNativeDocument(page, nativeState);
      await page.locator('.sp-main [data-slot="1"]').click();
      await page.getByRole("button", { name: "Edit", exact: true }).click();
      await page.getByRole("button", { name: "Background", exact: true }).click();
    }
    await openCard();
    const conditional = page.getByRole("tab", { name: "Conditional", exact: true });
    await conditional.click();
    assert(!(await page.getByLabel("Colour mode").isVisible()), "Action cards go straight to the rule editor");
    const colourEntity = page.getByLabel("Colour entity (optional)");
    await colourEntity.fill("climate.office");
    const add = page.getByRole("button", { name: "Add rule", exact: true });
    await add.click();
    const first = page.getByRole("group", { name: "Rule 1", exact: true });
    await first.getByLabel("Condition").selectOption("eq");
    await first.getByLabel("Value", { exact: true }).fill("cool");
    await first.getByRole("button", { name: "Colour", exact: true }).click();
    await first.getByRole("button", { name: "Set colour to blue", exact: true }).click();
    await add.click();
    await page.getByRole("group", { name: "Rule 2", exact: true }).getByLabel("Condition").selectOption("rgb");
    await page.getByRole("button", { name: "Test your conditions", exact: true }).click();
    const sample = page.getByLabel("Preview a value or state");
    const result = page.locator(".sp-color-rule-result:visible");
    await sample.fill("cool");
    assert.strictEqual(await result.textContent(), "Rule 1 · #3C64DE");
    await sample.fill("#ABC123");
    assert.strictEqual(await result.textContent(), "Rule 2 · #ABC123");
    await sample.fill("off");
    assert.strictEqual(await result.textContent(), "Normal card colour");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes(
      "state_entity=sensor.office_counter,state_precision=0,script_fields=ac%3A climate.office,confirm_on,color_rules=1/climate.office/eq/cool/3C64DE/rgb"),
      "Action rules saved with Show State, script fields and confirmation");

    await openCard();
    assert.strictEqual(await conditional.getAttribute("aria-selected"), "true");
    assert.strictEqual(await colourEntity.inputValue(), "climate.office");
    await page.getByRole("tab", { name: "Static", exact: true }).click();
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForNativeState(nativeState, () => !nativeState.document.buttons[1].includes("color_rules"),
      "Static Action colours clear the rules");
    assert(nativeState.document.buttons[1].includes("state_entity=sensor.office_counter"));
    console.log("Action conditional colours passed for preview, saving with Show State and a script, reload, and clearing.");
  } finally {
    await context.close();
  }
}

async function assertFlightsPreviewLayout(browser) {
  const slug = "guition-esp32-p4-jc8012p4a1-v3";
  const nativeState = nativeConfigState(slug);
  nativeState.document.buttons[1] = "sensor.espcontrol_flights;;Travel;Auto;;;flights;;units=imperial";
  const longTitle = "FlightRadar24 Entered the monitored area this afternoon";
  nativeState.document.buttons[2] = `sensor.espcontrol_flights_entered;${longTitle};Travel;Auto;;;flights;;area=entered`;
  nativeState.document.buttons[4] = "sensor.espcontrol_flights_exited;;Travel;Auto;;;flights;;area=exited";
  nativeState.document.buttons[5] = "weather.home;;Auto;Auto;;;weather;today";
  nativeState.document.subpages[3] = `~B,1|FL,sensor.espcontrol_flights_exited,${longTitle},Travel,Auto,,,,area%3Dexited`;
  const context = await browser.newContext({ viewport: { width: 1280, height: 900 } });

  async function checkTile(page, slot, iconClass, sensorLabel) {
    const card = page.locator('.sp-main [data-slot="' + slot + '"].sp-flights-card');
    await card.waitFor();
    assert.strictEqual(await card.locator(".sp-flights-count").textContent(), "3");
    assert.strictEqual(await card.locator(".sp-flights-sublabel").textContent(), sensorLabel);
    const icon = card.locator(".mdi-" + iconClass);
    assert.strictEqual(await icon.count(), 1);
    assert.strictEqual(await card.locator(".sp-type-badge,.sp-sensor-preview").count(), 0);
    const layout = await card.evaluate(async (node, iconClass) => {
      // The icon and title use web fonts, whose fallback metrics differ on CI.
      await document.fonts.ready;
      const boundary = node.getBoundingClientRect();
      const icon = node.querySelector(".mdi-" + iconClass).getBoundingClientRect();
      const count = node.querySelector(".sp-flights-count");
      const sublabel = node.querySelector(".sp-flights-sublabel");
      const titleRect = count.getBoundingClientRect();
      const sublabelRect = sublabel.getBoundingClientRect();
      const style = getComputedStyle(node);
      return {
        iconTop: icon.top - boundary.top,
        iconLeft: icon.left - boundary.left,
        titleLeft: titleRect.left - boundary.left,
        sublabelLeft: sublabelRect.left - boundary.left,
        sublabelBottom: boundary.bottom - sublabelRect.bottom,
        paddingTop: parseFloat(style.paddingTop),
        paddingLeft: parseFloat(style.paddingLeft),
        paddingBottom: parseFloat(style.paddingBottom),
        ordered: icon.bottom < titleRect.top && titleRect.bottom <= sublabelRect.top,
        fontSize: getComputedStyle(count).fontSize,
        sublabelSize: getComputedStyle(sublabel).fontSize,
        sublabelLines: Math.round(sublabelRect.height / parseFloat(getComputedStyle(sublabel).lineHeight)),
        sublabelOpacity: getComputedStyle(sublabel).opacity,
        background: style.backgroundColor,
      };
    }, iconClass);
    const aligned = (offset, padding) => Math.abs(offset - padding) <= 1;
    assert(layout.ordered, "Flights icon, count and sensor name appear in order");
    for (const offset of [layout.iconLeft, layout.titleLeft, layout.sublabelLeft]) {
      assert(aligned(offset, layout.paddingLeft), "Flights elements align to the left inset");
    }
    assert(aligned(layout.iconTop, layout.paddingTop), "Flights icon aligns to the top inset");
    assert(aligned(layout.sublabelBottom, layout.paddingBottom), "Flights sensor name aligns to the bottom inset");
    return layout;
  }

  try {
    await installRoutes(context, slug, { nativeState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto("http://espcontrol.test/" + slug + "?events=1");
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await waitForNativeState(nativeState, () => !nativeState.document.buttons[1].includes("units"), "Legacy Flights units removed");
    const initialWrites = nativeState.puts.length;
    const current = await checkTile(page, 1, "material-symbol-travel", "Current in area");
    const entered = await checkTile(page, 2, "material-symbol-connecting-airports", longTitle);
    assert.strictEqual(current.sublabelLines, 1);
    assert.strictEqual(entered.sublabelLines, 2);
    await checkTile(page, 4, "material-symbol-airplanemode-inactive", "Exited area");
    const weather = await page.locator('.sp-main [data-slot="5"] .sp-weather-day').evaluate(day => {
      const value = getComputedStyle(day.querySelector(".sp-weather-temperature-high"));
      return {
        label: getComputedStyle(day).fontSize,
        value: value.fontSize,
        opacity: value.opacity,
        background: getComputedStyle(day.closest(".sp-btn")).backgroundColor,
      };
    });
    assert.strictEqual(current.fontSize, weather.label);
    assert.strictEqual(current.sublabelSize, weather.value);
    assert.strictEqual(current.sublabelOpacity, weather.opacity);
    assert.strictEqual(current.background, weather.background, "Flights uses the sensor background");
    await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
    const exitedSubpage = await checkTile(page, 1, "material-symbol-airplanemode-inactive", longTitle);
    assert.strictEqual(exitedSubpage.sublabelLines, 2);
    assert.strictEqual(nativeState.puts.length, initialWrites, "Previewing Flights leaves the saved layout alone");
    await page.locator(".sp-main .sp-back-btn .sp-back-hit").click();
    await page.locator('.sp-main [data-slot="1"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await page.getByRole("button", { name: "Custom Colours", exact: true }).click();
    assert(await page.getByRole("group", { name: "Card colour presets", exact: true }).isVisible());
    assert.strictEqual(await page.getByRole("group", { name: "Active state colour", exact: true }).count(), 0);
    await page.locator('select[id$="flights-area"]').selectOption("exited");
    await checkTile(page, 1, "material-symbol-airplanemode-inactive", "Exited area");
    const title = page.locator('.sp-settings-modal input[id$="label"]');
    if (!(await title.isVisible())) {
      await page.getByRole("button", { name: "Card Settings", exact: true }).click();
    }
    assert.strictEqual(await page.getByText("Units", { exact: true }).count(), 0);
    await title.fill("Departures from home");
    const iconInput = page.locator('.sp-settings-modal input[id$="-icon"]');
    async function selectIcon(name) {
      if (!(await iconInput.isVisible())) {
        await page.getByRole("button", { name: "Card Settings", exact: true }).click();
      }
      await iconInput.fill(name);
      await page.locator(".sp-icon-dropdown .sp-icon-option-label").getByText(name, { exact: true }).click();
    }
    assert.strictEqual(await iconInput.inputValue(), "Auto");
    await selectIcon("Home");
    await checkTile(page, 1, "home", "Departures from home");
    await page.locator('select[id$="flights-area"]').selectOption("entered");
    await checkTile(page, 1, "home", "Departures from home");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[1].includes("area") &&
      panelConfigLabel(nativeState.document, 1) === "Departures from home", "Flights area and title saved");
    assert(!nativeState.document.buttons[1].includes("units"));
    await page.reload();
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await checkTile(page, 1, "home", "Departures from home");
    assert(nativeState.document.buttons[1].includes("icon_source"), "The selected Flights icon is saved");
    await page.locator('.sp-main [data-slot="1"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await selectIcon("Auto");
    await checkTile(page, 1, "material-symbol-connecting-airports", "Departures from home");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForNativeState(nativeState, () => !nativeState.document.buttons[1].includes("icon_source"), "Flights icon reset to Auto");
    await page.locator(".sp-main .sp-empty-cell").first().click();
    await page.getByRole("button", { name: "Flights card type", exact: true }).click();
    async function checkDraftTitle(expected) {
      if (!(await title.isVisible())) {
        await page.getByRole("button", { name: "Card Settings", exact: true }).click();
      }
      assert.strictEqual(await title.inputValue(), expected);
    }
    await checkDraftTitle("Current in area");
    const area = page.locator('select[id$="flights-area"]');
    await area.selectOption("entered");
    await checkDraftTitle("Entered area");
    assert.strictEqual(await page.locator('.sp-settings-modal input[id$="entity"]').inputValue(),
      "sensor.flightradar24_entered_area");
    await area.selectOption("exited");
    await checkDraftTitle("Exited area");
    await title.fill("My flight sensor");
    await area.selectOption("current");
    await checkDraftTitle("My flight sensor");
    await title.fill("");
    await area.selectOption("entered");
    await checkDraftTitle("");
    await page.locator(".sp-settings-close").click();
    await page.evaluate(() => window.__seedEspState([
      { id: "select-screen__language", state: "fr", value: "fr" },
    ]));
    await checkTile(page, 4, "material-symbol-airplanemode-inactive", "Sortis de la zone");
    await page.locator('.sp-main [data-slot="4"]').click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    await checkDraftTitle("Sortis de la zone");
    assert.strictEqual(await area.locator("option:checked").textContent(), "Exited area");
    await area.selectOption("entered");
    await checkDraftTitle("Entrés dans la zone");
    await title.fill("");
    await page.getByRole("button", { name: "Save", exact: true }).click();
    await waitForNativeState(nativeState, () => nativeState.document.buttons[4].includes("title_source"), "Flights sensor title saved");
    await page.reload();
    await page.waitForSelector("#sp-app");
    await seedNativeDocument(page, nativeState);
    await checkTile(page, 4, "material-symbol-connecting-airports", "Espcontrol flights entered");
    console.log("Flights previews match Weather, use custom titles, and retain the title and view after save and reload.");
  } finally {
    await context.close();
  }
}

async function assertNestedPageEditor(browser, testCase) {
  const { slug } = testCase;
  const nativeState = { ...nativeConfigState(slug), documentVersions: [1,2], readDepth: 2, writeDepth: 2, durableVersion: 2,
    document: { deviceProfile: slug, buttons: {1:";Root;;;;;subpage"},
      subpages: {1:"~B,1|G,,Child",33:"~B=Parent%20Page:ABCDEF,1|,light.leaf,Leaf"}, settings:{button_order:"1",future:"opaque 🌡️"} } };
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, slug, { nativeState });
  const page = await context.newPage(); await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${slug}?events=1`, { waitUntil:"domcontentloaded" });
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Root"));
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    assert((await page.locator('.sp-main [data-slot="1"]').textContent()).includes("Root"), "legacy SSE cannot overwrite the authoritative nested root");
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.waitForFunction(() => document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Root");
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.waitForFunction(() => document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Child");
    assert((await page.locator('.sp-main').textContent()).includes("Leaf"));
    // A second browser changes only a nested page. No compatibility text
    // entity changes, so the generation event must refresh the whole graph.
    nativeState.document.subpages[33] = "~B=Parent%20Page:ABCDEF,1|,light.leaf,Remote leaf";
    nativeState.generation += 1;
    const notifyConfiguration = () => page.evaluate(() => window.__eventSources.at(-1).dispatch("panel-config", {data:'{"generation":1}'}));
    await notifyConfiguration();
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Remote leaf"));
    const name = page.getByRole("textbox", {name:"Card name",exact:true});
    await page.locator('.sp-main [data-slot="1"] .sp-editable-title').click();
    await name.fill("Local draft");
    nativeState.document.subpages[33] = "~B=Parent%20Page:ABCDEF,1|,light.leaf,Latest remote leaf";
    nativeState.generation += 1;
    const readWhileFocused = page.waitForResponse(response => new URL(response.url()).pathname === "/api/v1/config" && response.request().method() === "GET" && response.status() === 200);
    await notifyConfiguration(); await readWhileFocused;
    assert.strictEqual(await name.inputValue(),"Local draft","external notification preserves the focused title draft");
    await name.press("Escape");
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Latest remote leaf"));
    assert.strictEqual(nativeState.puts.length,0,"cancelled draft refreshes without a write");
    nativeState.document.subpages[33] = "~B=Parent%20Page:ABCDEF,1|,light.leaf,Leaf";
    nativeState.generation += 1; await notifyConfiguration();
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"] .sp-editable-title')?.textContent === "Leaf");
    await page.locator('.sp-back-btn .sp-back-hit').click();
    await page.waitForFunction(() => document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Root");
    await page.locator('.sp-main .sp-empty-cell').first().click();
    await page.getByRole("button", {name:"Subpage card type",exact:true}).click();
    if (!await page.getByLabel("Label", {exact:true}).isVisible())
      await page.getByRole("button", {name:"Card Settings",exact:true}).click();
    await page.getByLabel("Label", {exact:true}).fill("Created");
    await page.getByRole("button", {name:"Save",exact:true}).click();
    await page.waitForSelector('.sp-settings-overlay.sp-visible', {state:"detached"});
    assert(nativeState.puts.length === 1 && Object.hasOwn(nativeState.document.subpages,34), "creating a child folder persists its explicit empty nested target");
    await page.locator('.sp-main [data-slot="2"] .sp-subpage-badge').click();
    await page.waitForFunction(() => document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Created");
    await page.locator('.sp-main .sp-empty-cell').first().click();
    assert.strictEqual(await page.getByRole("button", {name:"Subpage card type",exact:true}).count(),0,"third-level creation is not offered");
    await page.getByRole("button",{name:"Switch card type",exact:true}).click();
    if (!await page.getByLabel("Entity", {exact:true}).isVisible())
      await page.getByRole("button", {name:"Card Settings",exact:true}).click();
    const entity = page.getByLabel("Entity", { exact: true });
    await entity.fill("light.deep");
    await entity.press("Tab");
    if (!await page.getByLabel("Label", {exact:true}).isVisible())
      await page.getByRole("button", {name:"Card Settings",exact:true}).click();
    await page.getByLabel("Label",{exact:true}).fill("Deep");
    const beforeRejectedSave = JSON.stringify(nativeState.document);
    nativeState.rejectNextStatus = 422;
    await page.getByRole("button", {name:"Save",exact:true}).click();
    await page.waitForFunction(() => document.querySelector('.sp-banner.sp-error')?.textContent.includes("Nested pages cannot be saved"));
    assert(await page.locator('.sp-settings-overlay.sp-visible').isVisible(),"a rejected nested save keeps the draft open");
    assert.strictEqual(JSON.stringify(nativeState.document),beforeRejectedSave,"a rejected nested save preserves every page and setting");
    await page.getByRole("button", {name:"Save",exact:true}).click();
    await page.waitForSelector('.sp-settings-overlay.sp-visible',{state:"detached"});
    assert(nativeState.document.subpages[34].includes("light.deep"),"nested cards save through the graph path");
    assert.strictEqual(nativeState.document.subpages[33],"~B=Parent%20Page:ABCDEF,1|,light.leaf,Leaf","sibling raw fields and custom Back appearance are retained exactly");
    assert.strictEqual(nativeState.document.settings.future,"opaque 🌡️","unknown settings survive nested editing");
    await page.reload({waitUntil:"domcontentloaded"});
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Root"));
    await page.evaluate(events => window.__seedEspState(events),seededEvents());
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.locator('.sp-main [data-slot="2"] .sp-subpage-badge').click();
    await page.waitForFunction(() => document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Created");
    assert((await page.locator('.sp-main').textContent()).includes("Deep"),"nested cards survive reload");
    fs.mkdirSync(FAILURE_DIR,{recursive:true});await page.screenshot({path:path.join(FAILURE_DIR,`nested-${slug}.png`)});
    await page.locator('.sp-back-btn .sp-back-hit').click();
    await page.waitForFunction(() => document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Root");
    const contextAction = async (slot, action) => {
      await page.locator(`.sp-main [data-slot="${slot}"]`).click({button:"right"});
      await page.locator(".sp-ctx-menu").getByText(action,{exact:true}).click();
    };
    const beforeTransfer = JSON.stringify(nativeState.document), putsBeforeTransfer = nativeState.puts.length;
    nativeState.rejectNextStatus = 422;
    await contextAction(1,"Duplicate");
    await page.waitForFunction(() => document.querySelector('.sp-banner.sp-error')?.textContent.includes("No transfer was applied"));
    assert.strictEqual(JSON.stringify(nativeState.document),beforeTransfer,"rejected folder transfer changes neither server data nor the editor");
    assert.strictEqual(await page.locator('.sp-main [data-slot="3"]').count(),0);
    await contextAction(1,"Duplicate");
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="3"]')?.textContent.includes("Child"));
    assert.strictEqual(nativeState.puts.length,putsBeforeTransfer+1,"retry duplicates the entire folder with one successful native PUT");
    assert.strictEqual(nativeState.document.subpages[35],nativeState.document.subpages[33],"duplicate remaps the complete saved child page");
    await contextAction(3,"Delete");
    await waitForNativeState(nativeState,()=>!Object.hasOwn(nativeState.document.subpages,35),"whole duplicate subtree deleted");
    await page.waitForSelector('.sp-main [data-slot="3"]',{state:"detached"});
    const beforeCut = nativeState.puts.length, movedRaw = nativeState.document.subpages[33];
    await contextAction(1,"Cut");
    await page.waitForFunction(() => document.querySelector('.sp-main')?.getAttribute('aria-disabled') === "false");
    await page.locator('.sp-back-btn .sp-back-hit').click();
    await page.waitForFunction(() => !document.querySelector('.sp-clockbar-subpage-title'));
    await page.locator('.sp-main .sp-empty-cell').first().click({button:"right"});
    await page.locator(".sp-ctx-menu").getByText("Paste",{exact:true}).click();
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="2"]')?.textContent.includes("Child"));
    assert.strictEqual(nativeState.puts.length,beforeCut+1,"cut defers source deletion until one atomic move PUT");
    assert.strictEqual(nativeState.document.subpages[2],movedRaw,"move preserves exact raw page fields");
    assert(!Object.hasOwn(nativeState.document.subpages,33),"move removes the previous owner path");
    assert(nativeState.document.subpages[34].includes("light.deep"),"move leaves unrelated descendants intact");
    await page.evaluate(() => {
      window.__nestedCopyOriginalClipboard = Object.getOwnPropertyDescriptor(navigator, "clipboard");
      Object.defineProperty(navigator, "clipboard", { configurable: true, value: {
        writeText: async value => { window.__nestedCopiedCode = value; },
      } });
    });
    let code;
    try {
      await contextAction(1,"Copy Code");
      await page.waitForFunction(() => typeof window.__nestedCopiedCode === "string");
      code = JSON.parse(await page.evaluate(() => window.__nestedCopiedCode));
    } finally {
      await page.evaluate(() => {
        const original = window.__nestedCopyOriginalClipboard;
        if (original) Object.defineProperty(navigator, "clipboard", original);
        else delete navigator.clipboard;
        delete window.__nestedCopyOriginalClipboard;
        delete window.__nestedCopiedCode;
      });
    }
    assert.strictEqual(code.version,2,"nested folder codes require a newer reader");
    assert.strictEqual(code.cards[0].page_tree.children[2],nativeState.document.subpages[34],"transfer code preserves all descendant page data");
    const beforeCodePaste=nativeState.puts.length;
    await page.locator('.sp-main .sp-empty-cell').first().click({button:"right"});
    await page.locator(".sp-ctx-menu").getByText("Paste Code",{exact:true}).click();
    const pasteDialog=page.getByRole("dialog",{name:"Paste Code",exact:true});
    await pasteDialog.getByRole("textbox").fill(JSON.stringify({...code,version:3}));
    await pasteDialog.getByRole("button",{name:"Paste",exact:true}).click();
    await pasteDialog.locator(".sp-transfer-error").filter({hasText:"newer version"}).waitFor();
    assert.strictEqual(nativeState.puts.length,beforeCodePaste,"unsupported transfer versions do not write");
    await pasteDialog.getByRole("textbox").fill(JSON.stringify(code));
    await pasteDialog.getByRole("button",{name:"Paste",exact:true}).click();
    await pasteDialog.waitFor({state:"detached"});
    assert.strictEqual(nativeState.puts.length,beforeCodePaste+1,"code import commits the whole tree once");
    assert.strictEqual(nativeState.document.subpages[98],code.cards[0].page_tree.children[2],"code import remaps retained descendant slots without flattening");
    nativeState.document.buttons[1]=";Reconnected Root;;;;;subpage";
    await page.evaluate(() => {const source=window.__eventSources.at(-1);source.dispatch("error",{});source.dispatch("open",{});});
    await page.waitForFunction(() => document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Reconnected Root"));
    console.log(`${slug}: nested graph load, creation/reload, parent Back, atomic copy/move/delete with rejected-save retry, versioned code round-trip and reconnect passed`);
  } catch(error) {
    fs.mkdirSync(FAILURE_DIR,{recursive:true});await page.screenshot({path:path.join(FAILURE_DIR,`nested-failure-${slug}.png`)});throw error;
  } finally { await context.close(); }
}

async function assertRetainedNativeCardTransfers(browser,testCase) {
  const slot=testCase.slots+1, child=32+slot;
  const tokens=Array(slot).fill("");tokens[0]=",light.hidden,Inactive";tokens[slot-1]="G,,Retained";
  const leaf="~B=Parent:123456,1|,light.retained_leaf,Leaf";
  const initial={deviceProfile:testCase.slug,buttons:{1:";Root;;;;;subpage"},
    subpages:{1:[`~B=Return:ABCDEF,${slot}`,...tokens].join("|"),[child]:leaf},
    settings:{button_order:"1",future:"opaque 🌡️"}};
  const nativeState={...nativeConfigState(testCase.slug),documentVersions:[1,2],readDepth:2,writeDepth:2,durableVersion:2,document:structuredClone(initial)};
  const context=await browser.newContext({viewport:testCase.viewport});await installRoutes(context,testCase.slug,{nativeState});
  const page=await context.newPage();await installFakeEventSource(page);
  const enter=async()=>{
    await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Root"));
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.waitForFunction(()=>document.querySelector('.sp-clockbar-subpage-title')?.textContent==="Root");
    await page.locator(`.sp-main [data-slot="${slot}"]`).waitFor();
  };
  const action=async(id,name)=>{
    await page.locator(`.sp-main [data-slot="${id}"]`).click({button:"right"});
    await page.locator('.sp-ctx-menu').getByText(name,{exact:true}).click();
  };
  const paste=async()=>{
    await page.waitForFunction(()=>document.querySelector('.sp-main')?.getAttribute('aria-disabled')==="false");
    await page.locator('.sp-main .sp-empty-cell').first().click({button:"right"});
    await page.locator('.sp-ctx-menu').getByText("Paste",{exact:true}).click();
    await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="2"]')?.textContent.includes("Retained"));
  };
  const deleteCopy=async()=>{
    await action(2,"Delete");await page.locator('.sp-main [data-slot="2"]').waitFor({state:"detached"});
    assert(!Object.hasOwn(nativeState.document.subpages,34));
  };
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`,{waitUntil:"domcontentloaded"});await enter();
    await action(slot,"Copy");await paste();
    assert.strictEqual(nativeState.document.subpages[34],leaf,"copy preserves the retained folder subtree");
    assert.strictEqual(nativeState.document.subpages[child],leaf);
    await deleteCopy();
    await action(slot,"Duplicate");
    await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="2"]')?.textContent.includes("Retained"));
    assert.strictEqual(nativeState.document.subpages[34],leaf,"duplicate uses the displayed card identity");
    await deleteCopy();
    await action(slot,"Cut");await paste();
    assert(!Object.hasOwn(nativeState.document.subpages,child),"move removes the old retained owner only when committed");
    assert.strictEqual(nativeState.document.subpages[34],leaf);
    await page.locator(`.sp-main [data-slot="${slot}"]`).waitFor({state:"detached"});
    assert.strictEqual(nativeState.puts.length,5,"copy/duplicate cleanup and the move each commit atomically");
    nativeState.document=structuredClone(initial);nativeState.generation+=1;
    await page.reload({waitUntil:"domcontentloaded"});await enter();
    await action(slot,"Delete");await page.locator(`.sp-main [data-slot="${slot}"]`).waitFor({state:"detached"});
    assert(!Object.hasOwn(nativeState.document.subpages,child),"delete removes the retained folder subtree");
    assert.strictEqual(nativeState.document.subpages[1].split("|")[1],tokens[0],"inactive raw sibling survives transfers");
    assert.strictEqual(nativeState.document.settings.future,initial.settings.future);
    assert.strictEqual(nativeState.puts.length,6);
    console.log(`${testCase.slug}: displayed retained card${slot} copy/duplicate/cut/delete and subtree preservation passed`);
  } catch(error) {
    fs.mkdirSync(FAILURE_DIR,{recursive:true});
    await page.screenshot({path:path.join(FAILURE_DIR,`retained-transfers-${testCase.slug}.png`)}).catch(()=>{});
    const cards=await page.locator('.sp-main [data-slot]').evaluateAll(elements=>elements.map(element=>({slot:element.getAttribute('data-slot'),text:element.textContent}))).catch(()=>[]);
    fs.writeFileSync(path.join(FAILURE_DIR,`retained-transfers-${testCase.slug}.json`),JSON.stringify({cards,puts:nativeState.puts.length},null,2));
    throw error;
  } finally {await context.close();}
}

async function assertNestedWriterLimits(browser,testCase) {
  for(const nested of [false,true]) {
    const nativeState={...nativeConfigState(testCase.slug),documentVersions:[1,2],readDepth:2,writeDepth:1,durableVersion:1,
      document:{deviceProfile:testCase.slug,buttons:{1:";Reader Root;;;;;subpage",2:";Other Root;;;;;subpage"},subpages:nested?{1:"~B,1|G,,Child",33:"~B,1|,light.leaf,Leaf",2:"~B,1|,light.hidden,Hidden"}:{1:"~B,1|,light.flat,Flat leaf",2:"~B"},settings:{button_order:"1",button_on_color:"112233"}}};
    const context=await browser.newContext({viewport:testCase.viewport});await installRoutes(context,testCase.slug,{nativeState});
    const page=await context.newPage();await installFakeEventSource(page);
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`,{waitUntil:"domcontentloaded"});
      await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Reader Root"));
      if(nested) {
        assert.strictEqual(await page.locator('.sp-main').getAttribute('aria-disabled'),'false','reader-only nested configurations remain browsable');
        assert(await page.locator('.sp-apply-btn').evaluateAll(buttons=>buttons.every(button=>button.disabled)), 'read-only configuration writes remain disabled');
        await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
        await page.waitForFunction(()=>document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Reader Root");
        await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
        await page.waitForFunction(()=>document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Child");
        assert((await page.locator('.sp-main').textContent()).includes('Leaf'));
        await page.locator('.sp-main [data-slot="1"]').click();
        await page.locator('.sp-main .sp-empty-cell').first().click();
        assert.strictEqual(await page.locator('.sp-settings-overlay.sp-visible').count(),0,'read-only leaf and empty cells cannot open an editor');
        await page.locator('.sp-back-btn .sp-back-hit').click();
        await page.waitForFunction(()=>document.querySelector('.sp-clockbar-subpage-title')?.textContent === "Reader Root");
        await page.locator('.sp-back-btn .sp-back-hit').click();
        await page.waitForFunction(()=>!document.querySelector('.sp-clockbar-subpage-title'));
        assert.strictEqual(nativeState.puts.length,0);
        await page.evaluate(events=>window.__seedEspState(events),seededEvents());
        await openBackupControls(page);
        const downloadPromise=page.waitForEvent("download");
        await page.getByRole("button",{name:"Export",exact:true}).click();
        const exported=readDownloadedBackup(await (await downloadPromise).path());
        assert.strictEqual(exported.version,3,"reader-only nested backups use the complete graph format");
        assert.deepStrictEqual(Array.from(decodeNativeConfigBackupPayload(exported.native_config)),Array.from(encodePanelPageDocument(nativeState.document)),"reader-only export retains exact graph bytes and inactive pages after the firmware's v1 HTTP422");
        assert.strictEqual(nativeState.puts.length,0,"reader-only backup performs no writes");
      } else {
        // Wait for the native snapshot before injecting legacy settings events.
        await page.waitForFunction(() =>
          document.querySelector('.sp-main [data-pos="0"][data-slot="1"]') &&
          document.querySelector('#sp-set-on-color input[type="color"]')?.value === '#112233');
        let heldReads=0,releaseRead;
        const held=new Promise(resolve=>{releaseRead=resolve;});
        nativeState.beforeRead=async()=>{++heldReads;await held;};
        await page.evaluate(()=>window.__seedEspState([
          {id:'text-button_order',state:'2'},
          {id:'text/Button On Color',state:'AA0000'},
        ]));
        await waitForNativeState(nativeState,()=>heldReads>0,"named root events request native refresh");
        assert.strictEqual(await page.locator('.sp-main [data-pos="0"][data-slot="1"]').count(),1,"late legacy order cannot replace the flat native snapshot while refresh is pending");
        assert.strictEqual(await page.locator('#sp-set-on-color input[type="color"]').inputValue(),"#112233","late legacy colour cannot replace the native accent");
        delete nativeState.beforeRead;releaseRead();
        nativeState.document.settings.button_order="2,1";
        nativeState.document.settings.button_on_color="445566";nativeState.generation+=1;
        await page.evaluate(()=>window.__seedEspState([{id:'text-button_order',state:'2,1'}]));
        await page.waitForFunction(()=>document.querySelector('.sp-main [data-pos="0"]')?.getAttribute('data-slot')==='2'&&document.querySelector('#sp-set-on-color input[type="color"]')?.value==='#445566');
        nativeState.document.settings.button_order="1";
        nativeState.document.settings.button_on_color="778899";nativeState.generation+=1;
        await page.evaluate(()=>window.__seedEspState([{id:'text/Button On Color',state:'AA0000'}]));
        await page.waitForFunction(()=>document.querySelector('.sp-main [data-pos="0"]')?.getAttribute('data-slot')==='1'&&document.querySelector('#sp-set-on-color input[type="color"]')?.value==='#778899');
        assert.strictEqual(nativeState.puts.length,0,"external root settings refresh without a write");
        await page.evaluate(()=>window.__seedEspState([
          {id:'text-subpage_1_config_ext',state:''},
          {id:'text-subpage_1_config_ext_2',state:'stale fragment'},
        ]));
        await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
        await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes('Flat leaf'));
        await page.locator('.sp-main .sp-empty-cell').first().click();
        assert.strictEqual(await page.getByRole("button",{name:"Subpage card type",exact:true}).count(),0,'reader support alone cannot enable nested creation');
      }
    } finally {await context.close();}
  }
}

async function assertNestedDurableByteLimit(browser,testCase) {
  const document={deviceProfile:testCase.slug,buttons:{1:";Budget Root;;;;;subpage"},
    subpages:{1:"~B,1|G,,Child",33:"~B"},settings:{button_order:"1"}};
  const nativeState={...nativeConfigState(testCase.slug),documentVersions:[1,2],readDepth:2,writeDepth:2,durableVersion:2,
    document,maxDurableDocumentBytes:encodePanelPageDocument(document).length};
  const before=JSON.stringify(document);
  const context=await browser.newContext({viewport:testCase.viewport});await installRoutes(context,testCase.slug,{nativeState});
  const page=await context.newPage();await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`,{waitUntil:"domcontentloaded"});
    await page.waitForSelector('.sp-main [data-slot="1"] .sp-subpage-badge');
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.locator('.sp-main .sp-empty-cell').first().click();
    await page.getByRole("button",{name:"Switch card type",exact:true}).click();
    if(!await page.getByLabel("Entity",{exact:true}).isVisible())await page.getByRole("button",{name:"Card Settings",exact:true}).click();
    await page.getByLabel("Entity",{exact:true}).fill("light.over_limit");
    await page.getByRole("button",{name:"Save",exact:true}).click();
    await page.locator('.sp-banner.sp-error').filter({hasText:"storage capacity"}).waitFor();
    assert(await page.locator('.sp-settings-overlay.sp-visible').isVisible(),"durable-byte rejection retains the card draft");
    assert.strictEqual(nativeState.puts.length,0,"oversized durable document is rejected before PUT");
    assert.strictEqual(JSON.stringify(nativeState.document),before,"durable-byte rejection leaves the entire graph unchanged");
    console.log(`${testCase.slug}: durable-byte limit rejects nested saves before PUT and retains the draft`);
  } finally {await context.close();}
}

function nestedEditorCases() {
  return [...new Map(ACTIVE_CASES.map(testCase => [testCase.slots,testCase])).values()];
}

async function assertNestedBackup(browser,testCase) {
  const slug=testCase.slug;
  const original={deviceProfile:slug,buttons:{1:";Backup Root;;;;;subpage",32:";Hidden Root;;;;;subpage"},
    subpages:{1:"~B=Home:ABCDEF,1|G,,Child",33:"~B=Root:123456,1|,light.leaf,Leaf",
      32:"~B,1|G,,Dormant",1025:"~B=Hidden:0088FF,1|,light.hidden,Hidden"},
    settings:{button_order:"1",future:"opaque\0🌡️"}};
  const nativeState={...nativeConfigState(slug),documentVersions:[1,2],readDepth:2,writeDepth:2,durableVersion:2,
    document:JSON.parse(JSON.stringify(original))};
  let exported;
  const context=await browser.newContext({viewport:testCase.viewport});await installRoutes(context,slug,{nativeState});
  const page=await context.newPage();await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${slug}?events=1`,{waitUntil:"domcontentloaded"});
    await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Backup Root"));
    await page.evaluate(events=>window.__seedEspState(events),seededEvents());
    await openBackupControls(page);
    const downloadPromise=page.waitForEvent("download");await page.getByRole("button",{name:"Export",exact:true}).click();
    exported=readDownloadedBackup(await (await downloadPromise).path());
    assert.strictEqual(exported.version,3,"graph exports use an outer version older editors reject");
    assert.strictEqual(exported.native_config.document_version,2);
    assert.deepStrictEqual(Array.from(decodeNativeConfigBackupPayload(exported.native_config)),Array.from(encodePanelPageDocument(original)),"backup retains exact graph bytes and inactive descendants");
    const pendingMove=testCase.slug==="guition-esp32-s3-4848s040";
    if(pendingMove) {
      await page.getByRole("tab",{name:"Layout",exact:true}).click();
      await page.evaluate(async()=>{
        const realSet=window.setTimeout,realClear=window.clearTimeout,held=new Map();
        window.setTimeout=function(callback,delay,...args){
          if(delay!==500)return realSet(callback,delay,...args);
          const id=realSet(()=>{},60000);held.set(id,()=>callback(...args));return id;
        };
        window.clearTimeout=function(id){held.delete(id);return realClear(id);};
        window.__releaseBackupGridTimers=()=>{
          window.setTimeout=realSet;window.clearTimeout=realClear;const callbacks=[...held.entries()];held.clear();
          for(const [id,callback]of callbacks){realClear(id);callback();}return callbacks.length;
        };
        const root=document.querySelector('.sp-main'),card=root.querySelector('[data-slot="1"]'),destination=root.querySelector('[data-pos="2"]');
        const rect=destination.getBoundingClientRect(),dataTransfer=new DataTransfer();
        const event=name=>new DragEvent(name,{bubbles:true,cancelable:true,dataTransfer,clientX:rect.x+rect.width/2,clientY:rect.y+rect.height/2});
        card.dispatchEvent(event("dragstart"));destination.dispatchEvent(event("dragover"));
        await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));
        destination.dispatchEvent(event("drop"));root.dispatchEvent(event("dragend"));
        if(held.size!==1)throw new Error("Expected one pending grid-save debounce after the real drag/drop");
      });
      await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.getAttribute("data-pos")==="2");
      nativeState.beforeCommit=async candidate=>{
        if(candidate.buttons[1]===original.buttons[1] && nativeState.releasedGridTimers===undefined)
          nativeState.releasedGridTimers=await page.evaluate(()=>window.__releaseBackupGridTimers());
      };
    }
    nativeState.document.buttons[1]=";Changed Root;;;;;subpage";
    nativeState.document.subpages[33]="~B,1|,light.changed,Changed";
    nativeState.document.settings.future="changed";
    await importBackup(page,exported,`graph-restore-${slug}`);
    await page.locator(".sp-banner.sp-success").getByText("Configuration imported successfully", { exact: true }).waitFor({timeout:15000});
    assert.strictEqual(nativeState.puts.length,pendingMove?2:1,"pending edits finish first, then restore commits the full graph once");
    if(pendingMove)assert.strictEqual(nativeState.releasedGridTimers,0,"a delayed old grid save cannot run while restore publishes");
    assert.deepStrictEqual(JSON.parse(JSON.stringify(nativeState.document)),original,"restore preserves every saved page, raw Back value and unknown setting without adding defaults");
    await page.getByRole("tab",{name:"Layout",exact:true}).click();
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.locator('.sp-main [data-slot="1"] .sp-subpage-badge').click();
    await page.waitForFunction(()=>document.querySelector('.sp-clockbar-subpage-title')?.textContent==="Child");
    assert((await page.locator('.sp-main').textContent()).includes("Leaf"),"restore refreshes graph navigation and child labels");
    await page.reload({waitUntil:"domcontentloaded"});
    await page.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Backup Root"));
  } finally {await context.close();}

  for(const target of ["reader-only","flat-native","legacy","older-editor"]) {
    const nested=target==="reader-only";
    const olderBundle=path.join(ROOT,"docs/public/webserver/bundles/42f3fd87eb8cbfab59943a7643a19416ded29eddb8608498ada20e95b416fd49/www.js");
    const frozenSource=target==="older-editor"?fs.readFileSync(olderBundle,"utf8"):"";
    // New hardware revisions may postdate this frozen editor. Its format
    // guard is exercised with a supported profile of the same grid size.
    const olderProfile=target==="older-editor"?CASES.find(row=>row.slots===testCase.slots&&frozenSource.includes(row.slug)):null;
    if(target==="older-editor")assert(olderProfile,"frozen editor has a supported profile for this grid");
    const targetSlug=olderProfile?.slug??slug;
    const flatDocument = {
      deviceProfile: targetSlug,
      buttons: { 1: "light.original;Original" },
      subpages: {},
      settings: { button_order: "1" },
    };
    const stateForTarget=target==="legacy"?null:{...nativeConfigState(slug),documentVersions:[1,2],
      readDepth:nested?2:1,writeDepth:1,durableVersion:1,
      document:nested?JSON.parse(JSON.stringify(original)):flatDocument};
    const before=JSON.stringify(stateForTarget?.document),posts=[];
    const options={...(stateForTarget?{nativeState:stateForTarget}:{}),
      ...(target==="older-editor"?{bundlePath:olderBundle}: {})};
    const restricted=await browser.newContext({viewport:testCase.viewport});await installRoutes(restricted,targetSlug,options);
    const restrictedPage=await restricted.newPage();await installFakeEventSource(restrictedPage);
    restrictedPage.on("request",request=>{if(request.method()==="POST"||request.method()==="PUT")posts.push(request.url());});
    try {
      await restrictedPage.goto(`http://espcontrol.test/${targetSlug}?events=1`,{waitUntil:"domcontentloaded"});
      await restrictedPage.waitForFunction(()=>window.__eventSources?.length>0);
      // Startup events must describe the same configuration as the native
      // document so background migrations cannot write unrelated fixture cards.
      let initialEvents = nativeDocumentEvents(stateForTarget?.document ?? flatDocument);
      if (target === "older-editor") {
        initialEvents = initialEvents.filter(event =>
          !/^text-subpage_\d+_/.test(event.id) &&
          !["text-button_off_color", "text-sensor_card_color"].includes(event.id));
      }
      await restrictedPage.evaluate(events=>window.__seedEspState(events),initialEvents);
      if(nested) {
        await restrictedPage.waitForFunction(()=>document.querySelector('.sp-main [data-slot="1"]')?.textContent.includes("Backup Root"));
        await openBackupControls(restrictedPage);
        const download=restrictedPage.waitForEvent("download");await restrictedPage.getByRole("button",{name:"Export",exact:true}).click();
        const readonlyBackup=readDownloadedBackup(await (await download).path());
        assert.deepStrictEqual(readonlyBackup.native_config,exported.native_config,"reader-only firmware exports the complete graph after explicit v1 projection rejection");
      }
      if (target === "older-editor") {
        await restrictedPage.getByRole("tab",{name:"Settings",exact:true}).click();
        if (!await restrictedPage.getByText("Backup",{exact:true}).isVisible())
          await restrictedPage.getByText("System",{exact:true}).click();
        if (!await restrictedPage.getByRole("button",{name:"Import",exact:true}).isVisible())
          await restrictedPage.getByText("Backup",{exact:true}).click();
        const chooser=restrictedPage.waitForEvent("filechooser");
        await restrictedPage.getByRole("button",{name:"Import",exact:true}).click();
        await (await chooser).setFiles(writeJsonFixture(`graph-reject-${target}-${slug}`,exported));
      } else await importBackup(restrictedPage,exported,`graph-reject-${target}-${slug}`);
      const message=target==="older-editor"?"Backup was created by a newer version of EspControl":"This backup needs newer panel firmware";
      await restrictedPage.locator(".sp-banner.sp-error").filter({hasText:message}).waitFor({timeout:10000});
      assert.strictEqual(posts.length,0,`${target}: rejection precedes layout, PIN and other setting writes (${posts.join(", ")})`);
      assert.strictEqual(JSON.stringify(stateForTarget?.document),before,`${target}: existing layout remains intact`);
    } catch(error) {
      fs.mkdirSync(FAILURE_DIR,{recursive:true});
      fs.writeFileSync(path.join(FAILURE_DIR,`backup-${target}-${slug}.json`),JSON.stringify({posts,puts:stateForTarget?.puts,ui:await restrictedPage.evaluate(()=>({
        text:document.body.innerText.slice(0,5000),tabs:[...document.querySelectorAll('.sp-tab,[role="tab"]')].map(el=>({text:el.textContent,rect:el.getBoundingClientRect().toJSON(),hidden:el.getAttribute("hidden")}))
      }))},null,2));
      await restrictedPage.screenshot({path:path.join(FAILURE_DIR,`backup-${target}-${slug}.png`)});
      error.message=`${target}: ${error.message}`;throw error;
    } finally {await restricted.close();}
  }
  console.log(`${slug}: exact graph backup/restore/reload and reader-only, flat-native, legacy and older-editor protection passed`);
}

async function assertGpioRelaySettings(browser) {
  const slug = "esp32-p4-86";
  const factory = await browser.newContext({viewport: {width: 1280, height: 1000}});
  try {
    await installRoutes(factory, slug);
    const page = await factory.newPage();
    await page.addInitScript(() => { window.__ESPCONTROL_TEST_HOOKS__ = {}; });
    await installFakeEventSource(page);
    const missing = page.waitForResponse(response => response.url().endsWith("/api/v1/gpio-relays") && response.status() === 404);
    await page.goto(`http://espcontrol.test/${slug}?events=1`);
    await missing;
    await page.getByRole("tab", {name: "System", exact: true}).click();
    assert.equal(await page.getByText("GPIO Relays", {exact: true}).isVisible(), false);
    assert.equal(await page.evaluate(() => window.__ESPCONTROL_TEST_HOOKS__.config.buttonTypeVisibleInPickerFor("gpio_relay", false)), false);
  } finally { await factory.close(); }

  const gpio = { info: {enabled: false, allowed_pins: [28, 30], controls:
    [0, 1, 2].map(() => ({pin: -1, name: "", inverted: false}))}, posts: [], failSave: false };
  const context = await browser.newContext({viewport: {width: 1280, height: 1000}});
  const optedInSlug = "guition-esp32-p4-jc4880p443-v3";
  await installRoutes(context, optedInSlug, {gpioRelayState: gpio});
  const page = await context.newPage();
  const errors = []; page.on("pageerror", error => errors.push(error.message));
  await page.addInitScript(() => { window.__ESPCONTROL_TEST_HOOKS__ = {}; });
  await installFakeEventSource(page);
  const available = () => page.evaluate(() => window.__ESPCONTROL_TEST_HOOKS__.config.buttonTypeVisibleInPickerFor("gpio_relay", false));
  try {
    await page.goto(`http://espcontrol.test/${optedInSlug}?events=1`);
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", {name: "System", exact: true}).click();
    const card = page.locator("#sp-device .card").filter({has: page.locator("#sp-gpio-enabled")});
    const neighbour = page.locator("#sp-device .sp-config > .card.collapsed:visible").filter({hasNot: page.locator("#sp-gpio-enabled")}).last();
    const headerMetrics = panel => panel.evaluate(el => {
      const rect = el.getBoundingClientRect();
      const header = el.querySelector(".card-header").getBoundingClientRect();
      const title = el.querySelector("h3 button").getBoundingClientRect();
      return [rect.height, header.height, header.top - rect.top, title.left - rect.left];
    });
    for (const width of [375, 1280]) {
      await page.setViewportSize({width, height: 1000});
      assert.deepEqual(await headerMetrics(card), await headerMetrics(neighbour), "Collapsed GPIO matches System cards");
      await card.locator(".card-header").click();
      assert.deepEqual((await headerMetrics(card)).slice(1), (await headerMetrics(neighbour)).slice(1), "Opening GPIO keeps header spacing");
      if (width === 375) await card.locator(".card-header").click();
    }
    await page.waitForFunction(() => !document.querySelector("#sp-gpio-enabled").disabled);
    assert.equal(await available(), false, "GPIO cards are unavailable until explicitly configured and enabled");
    assert.equal(await page.locator("#sp-gpio-enabled").isChecked(), false);
    const save = page.getByRole("button", {name: "Save GPIO settings", exact: true});
    assert.equal(await save.isVisible(), false);
    await page.locator("#sp-gpio-enabled + .sp-toggle-track").click();
    const name = page.locator("#sp-gpio-control-1-name");
    const pin = page.locator("#sp-gpio-control-1-pin");
    assert.ok(Math.abs((await name.boundingBox()).y - (await pin.boundingBox()).y) < 3);
    for (const width of [375, 320]) {
      await page.setViewportSize({width, height: 900});
      assert.ok((await pin.boundingBox()).y > (await name.boundingBox()).y);
      assert.ok(await card.evaluate(el => el.scrollWidth <= el.clientWidth));
    }
    await page.setViewportSize({width: 1280, height: 1000});
    await save.click();
    await card.getByRole("status").filter({hasText: "Assign a GPIO pin"}).waitFor();
    assert.equal(gpio.posts.length, 0);
    assert.deepEqual(await page.locator("#sp-gpio-control-1-pin option").evaluateAll(options => options.map(option => option.value)), ["-1", "28", "30"]);
    await page.locator("#sp-gpio-control-1-pin").selectOption("30");
    await page.locator("#sp-gpio-control-1-name").fill("Porch");
    await page.locator("#sp-gpio-control-2-pin").selectOption("30");
    assert.equal(await card.getByRole("status", {includeHidden: true}).textContent(), "");
    await save.click();
    await card.getByRole("status").filter({hasText: "only be assigned"}).waitFor();
    assert.equal(gpio.posts.length, 0);
    await page.locator("#sp-gpio-control-2-pin").selectOption("-1");
    await page.locator("#sp-gpio-control-1-inverted + .sp-toggle-track").click();
    await save.click();
    await card.getByRole("status").filter({hasText: "Saved."}).waitFor();
    assert.equal(await save.isVisible(), false);
    assert.equal(gpio.posts.length, 1);
    assert.deepEqual(gpio.posts[0].controls[0], {pin: 30, name: "Porch", inverted: true});
    assert.equal(await available(), true);
    await page.screenshot({path: "/tmp/gpio-relay-settings.png", fullPage: true});
    await page.reload();
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    await page.getByRole("tab", {name: "System", exact: true}).click();
    await card.locator(".card-header").click();
    await page.waitForFunction(() => !document.querySelector("#sp-gpio-enabled").disabled);
    assert.equal(await page.locator("#sp-gpio-control-1-pin").inputValue(), "30");
    assert.equal(await page.locator("#sp-gpio-control-1-name").inputValue(), "Porch");
    gpio.failSave = true;
    await page.locator("#sp-gpio-enabled + .sp-toggle-track").click();
    await save.click();
    await card.getByRole("status").filter({hasText: "Could not"}).waitFor();
    assert.equal(await available(), true, "Failed writes retain the last saved controls");
    gpio.failSave = false;
    await save.click();
    await card.getByRole("status").filter({hasText: "Saved."}).waitFor();
    assert.equal(await available(), false, "Disabling GPIO removes it from the card picker");
    assert.deepEqual(errors, []);
    console.log("GPIO relay browser checks passed: opt-in, pin requirement, duplicates, polarity, reload, failures and disable.");
  } finally { await context.close(); }
}

async function assertClockBarSelectionDiscovery(browser) {
  const testCase = ACTIVE_CASES.find(item => item.slug === 'esp32-p4-86') || ACTIVE_CASES[0];
  for (const scenario of ['saved', 'legacy', 'empty']) {
    const saved = { id: 'cb1', type: 'network', group: 'right', source: 'ha', entity: '', label: '', unit: '', precision: 0 };
    const clockBar = { layout: scenario === 'legacy' ? { legacy: true } : { version: 1, items: scenario === 'empty' ? [] : [saved] }, posts: [] };
    const nativeState = nativeConfigState(testCase.slug);
    const context = await browser.newContext({ viewport: testCase.viewport });
    await installRoutes(context, testCase.slug, { nativeState, clockBarState: clockBar });
    let release; const gate = new Promise(resolve => { release = resolve; });
    let requested; const firstRequest = new Promise(resolve => { requested = resolve; });
    await context.route('**/api/v1/clock-bar', async route => {
      if (route.request().method() !== 'GET') { await route.fallback(); return; }
      requested(); await gate; await route.fallback();
    });
    const page = await context.newPage();
    const errors = []; page.on('pageerror', error => errors.push(error.message));
    await page.addInitScript(() => { Object.hasOwn = undefined; });
    await installFakeEventSource(page);
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: 'domcontentloaded' });
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      await seedNativeDocument(page, nativeState);
      await firstRequest;
      await page.locator('[data-clockbar-item="network"]').click();
      assert.equal(await page.locator('.sp-selection-label').textContent(), 'Connectivity selected');
      release();
      await page.locator('.sp-clockbar-editable').waitFor();
      assert.equal(await page.locator('.sp-selection-label').count(), 0, 'discovery clears the stale fixed-layout selection');
      assert.equal(await page.locator('.sp-clockbar-item[aria-pressed="true"]').count(), 0);
      if (scenario === 'empty') {
        assert.equal(await page.locator('.sp-clockbar-custom').count(), 0);
        const topbar = page.getByRole("group", {name: "Clock bar", exact: true});
        await topbar.click();
        await topbar.press("Enter");
        assert.equal(await page.locator('.sp-selection-bar.sp-visible').count(), 0, 'blank space cannot be selected');
        await topbar.press("Shift+F10");
        assert.equal(await page.locator('.sp-clockbar-menu').count(), 1, 'keyboard opens actions for an empty bar');
        const add = page.getByRole('button', { name: 'Add element', exact: true });
        assert(await add.evaluate(el => el === document.activeElement), 'the keyboard menu focuses Add element');
        await add.press("Escape");
        assert(await topbar.evaluate(el => el === document.activeElement), 'closing the menu returns focus to the clock bar');
      } else {
        const network = page.locator('.sp-clockbar-custom[aria-label="Settings"]');
        await network.click();
        await page.getByRole('button', { name: 'Edit', exact: true }).click();
        const form = page.locator('.sp-settings-overlay');
        await form.locator('.sp-section-title').getByText('Settings', { exact: true }).waitFor();
        assert.equal(await form.getByLabel('Type', { exact: true }).count(), 0, 'existing elements have a fixed type');
        await page.getByRole('button', { name: 'Save', exact: true }).waitFor();
      }
      assert.equal(clockBar.posts.length, 0, 'discovery and selection do not change the saved layout');
      assert.deepEqual(errors, [], scenario + ': discovery works without Object.hasOwn');
      console.log('Clock bar selection discovery ' + scenario + ' passed without Object.hasOwn.');
    } finally { release(); await context.close(); }
  }
}

async function assertClockBarBackupDiscovery(browser) {
  const testCase = ACTIVE_CASES.find(item => item.slug === 'esp32-p4-86') || ACTIVE_CASES[0];
  for (const scenario of ['pending-export', 'pending-import', 'failed-discovery', 'unsupported']) {
    const layout = { version: 1, items: [{ id: 'saved', type: 'humidity', group: 'left', source: 'ha', entity: 'sensor.room_humidity', label: 'Saved', unit: '%', precision: 0, icon: 'Water Percent' }] };
    const clockBar = { layout, posts: [] };
    const nativeState = nativeConfigState(testCase.slug);
    const context = await browser.newContext({ viewport: testCase.viewport, acceptDownloads: true });
    await installRoutes(context, testCase.slug, { nativeState, ...(scenario === 'unsupported' ? {} : { clockBarState: clockBar }) });
    let mode = scenario.startsWith('pending') ? 'hold' : 'fail';
    let release; const gate = new Promise(resolve => { release = resolve; });
    let requested; const firstRequest = new Promise(resolve => { requested = resolve; });
    await context.route('**/api/v1/clock-bar', async route => {
      if (route.request().method() !== 'GET') { await route.fallback(); return; }
      requested();
      if (mode === 'hold') await gate;
      if (mode === 'fail') { await route.fulfill({ status: 500, body: 'Unavailable' }); return; }
      await route.fulfill({ status: 200, contentType: 'application/json', body: JSON.stringify(clockBar.layout) });
    });
    const page = await context.newPage();
    const downloads = []; page.on('download', download => downloads.push(download));
    const errors = []; page.on('pageerror', error => errors.push(error.message));
    await installFakeEventSource(page);
    try {
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: 'domcontentloaded' });
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      await seedNativeDocument(page, nativeState);
      if (scenario !== 'unsupported') await firstRequest;
      const beforeWrites = nativeState.puts.length;
      const backup = backupFixture(testCase.slug, testCase.slots);
      backup.settings.clock_bar_layout = { ...layout, items: [{ ...layout.items[0], label: 'Restored' }] };
      await openBackupControls(page);
      if (scenario === 'pending-export') {
        await page.getByRole('button', { name: 'Export', exact: true }).click();
        await page.waitForTimeout(150);
        assert.equal(downloads.length, 0, 'export waits while clock bar discovery is pending');
        const downloadReady = page.waitForEvent('download');
        mode = 'ok'; release();
        const exported = readDownloadedBackup(await (await downloadReady).path());
        assert.deepEqual(exported.settings.clock_bar_layout, layout, 'export includes the discovered saved layout');
      } else {
        await importBackup(page, backup, 'clock-bar-' + scenario);
        if (scenario === 'pending-import') {
          await page.waitForTimeout(150);
          assert.equal(await page.locator('.sp-banner.sp-error').count(), 0, 'pending discovery does not report unsupported firmware');
          assert.equal(nativeState.puts.length, beforeWrites, 'restore waits before changing native configuration');
          assert.equal(clockBar.posts.length, 0);
          mode = 'ok'; release();
          await page.getByText('Configuration imported successfully', { exact: true }).waitFor({ timeout: 15000 });
          assert.deepEqual(clockBar.posts.at(-1), backup.settings.clock_bar_layout);
        } else if (scenario === 'failed-discovery') {
          await page.getByText('Could not read the clock bar configuration. Please try the backup again.', { exact: true }).waitFor();
          assert.equal(nativeState.puts.length, beforeWrites);
          assert.equal(clockBar.posts.length, 0, 'unknown support blocks restore before writes');
          await page.getByRole('button', { name: 'Export', exact: true }).click();
          await page.waitForTimeout(150);
          assert.equal(downloads.length, 0, 'failed discovery cannot export a null placeholder layout');
          mode = 'ok';
          const downloadReady = page.waitForEvent('download');
          await page.getByRole('button', { name: 'Export', exact: true }).click();
          const exported = readDownloadedBackup(await (await downloadReady).path());
          assert.deepEqual(exported.settings.clock_bar_layout, layout, 'export retries a failed discovery');
          await importBackup(page, backup, 'clock-bar-discovery-recovered');
          await page.getByText('Configuration imported successfully', { exact: true }).waitFor({ timeout: 15000 });
          assert.deepEqual(clockBar.posts.at(-1), backup.settings.clock_bar_layout, 'restore succeeds after discovery recovers');
        } else {
          await page.getByText('Update the device firmware before restoring an editable clock bar.', { exact: true }).waitFor();
          assert.equal(nativeState.puts.length, beforeWrites);
          assert.equal(clockBar.posts.length, 0, 'confirmed older firmware still rejects an editable layout');
          const downloadReady = page.waitForEvent('download');
          await page.getByRole('button', { name: 'Export', exact: true }).click();
          await downloadReady;
        }
      }
      assert.deepEqual(errors, [], scenario + ': no browser errors');
      console.log('Clock bar backup ' + scenario + ' passed.');
    } finally { release(); await context.close(); }
  }
}

async function assertClockBarDate(browser, testCase) {
  const clockBar = { layout: { version: 1, items: [] }, posts: [], preview: null, dateSupported: true, datePartsSupported: true };
  const nativeState = nativeConfigState(testCase.slug);
  const context = await browser.newContext({ viewport: testCase.viewport, timezoneId: "UTC" });
  await installRoutes(context, testCase.slug, { clockBarState: clockBar, nativeState });
  const page = await context.newPage();
  await page.clock.install({ time: new Date("2026-12-18T07:55:00Z") });
  await installFakeEventSource(page);
  try {
    await page.goto("http://espcontrol.test/" + testCase.slug + "?events=1", { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    await page.evaluate(() => window.__seedEspState([
      { id: "switch-screen__clock_bar", state: "ON", value: true },
      { id: "select-screen__timezone", value: "Auto (Home Assistant)" },
      { id: "text_sensor-screen__active_timezone", value: "America/Los_Angeles (GMT-8)" },
    ]));
    const topbar = page.locator(".sp-topbar.sp-clockbar-editable");
    await topbar.press("Shift+F10");
    await page.locator(".sp-clockbar-menu").getByRole("button", { name: "Add element", exact: true }).press("Enter");
    const overlay = page.locator(".sp-settings-overlay.sp-visible");
    const picker = overlay.getByRole("group", { name: "Clock Bar element type" });
    const options = picker.getByRole("button");
    const close = overlay.getByRole("button", { name: "Close settings" });
    for (const viewport of [{ ...testCase.viewport, height: 500 }, { width: 390, height: 500 }]) {
      await page.setViewportSize(viewport);
      assert(await options.evaluateAll(rows => {
        const bounds = rows.map(row => row.getBoundingClientRect());
        return bounds.length > 1 && bounds.every((row, index) => row.height >= 44 && (!index ||
          (row.left === bounds[0].left && row.width === bounds[0].width && row.top >= bounds[index - 1].bottom)));
      }), "Clock Bar options form a single column of touch-sized rows");
      const closeTop = (await close.boundingBox()).y;
      await options.last().scrollIntoViewIfNeeded();
      assert(await picker.evaluate(list => list.parentElement.scrollTop > 0), "the element list scrolls in a short viewport");
      assert.equal((await close.boundingBox()).y, closeTop, "Close stays in place while the Clock Bar list scrolls");
      assert.equal(await picker.locator(".sp-card-type-description").count(), 0);
    }
    await page.setViewportSize(testCase.viewport);
    const dateOption = picker.getByRole("button", { name: "Date", exact: true });
    assert(await dateOption.locator(".sp-card-type-icon").evaluate(icon =>
      !["none", "normal", '""'].includes(getComputedStyle(icon, "::before").content)),
    "the Date option renders its calendar icon");
    await dateOption.click();
    assert.equal(await overlay.locator("#sp-clockbar-entity").isVisible(), false);
    await overlay.getByRole("button", { name: "Add element", exact: true }).click();
    const date = topbar.getByRole("button", { name: "Date", exact: true });
    await date.waitFor();
    assert.equal(clockBar.layout.items[0].type, "date");
    assert.equal(await date.innerText(), "17 Dec", "the preview follows the active panel timezone");
    await page.clock.fastForward(5 * 60 * 1000 + 100);
    const dateValue = date.locator(".sp-clockbar-value");
    await page.waitForFunction(() => document.querySelector('[data-clockbar-item] .sp-clockbar-value')?.textContent === "18 Dec");
    assert.equal(await dateValue.innerText(), "18 Dec", "Date rolls over at panel midnight without a Clock element");

    clockBar.preview = { layout: JSON.stringify(clockBar.layout), screen_width: 480, readings: [{ width: 67, text: "19 Dec" }] };
    await page.locator(".sp-topbar.sp-clockbar-live").waitFor({ timeout: 10000 });
    assert.equal(await dateValue.innerText(), "19 Dec", "the live preview uses the date reported by the panel");

    await date.click({ button: "right" });
    await page.locator(".sp-clockbar-menu").getByRole("button", { name: "Edit Element", exact: true }).click();
    const details = overlay.getByRole("group", { name: "Date details" });
    const day = details.getByRole("checkbox", { name: "Day" });
    const month = details.getByRole("checkbox", { name: "Month" });
    const year = details.getByRole("checkbox", { name: "Year" });
    assert(await day.isChecked() && await month.isChecked() && !await year.isChecked(), "Day and Month are shown by default");
    await details.getByText("Month", { exact: true }).click();
    await details.getByText("Day", { exact: true }).click();
    await overlay.getByRole("button", { name: "Save", exact: true }).click();
    await overlay.getByRole("alert").getByText("Choose at least one date detail.").waitFor();
    await details.getByText("Day", { exact: true }).click();
    await details.getByText("Year", { exact: true }).click();
    const dayRow = day.locator("xpath=../..");
    const yearRow = year.locator("xpath=../..");
    const order = () => details.locator(".sp-light-tab-label").allTextContents();
    await details.getByRole("button", { name: "Drag Year" }).dragTo(dayRow, { targetPosition: { x: 10, y: 2 } });
    assert.deepEqual(await order(), ["Year", "Day", "Month"], "dragging the handle updates the draft order");
    await yearRow.getByRole("button", { name: "Move Year down" }).press("Enter");
    assert.deepEqual(await order(), ["Day", "Year", "Month"], "the arrow buttons support keyboard reordering");
    await yearRow.getByRole("button", { name: "Move Year up" }).press("Enter");
    assert.deepEqual(await order(), ["Year", "Day", "Month"]);
    await overlay.getByRole("button", { name: "Save", exact: true }).click();
    await overlay.waitFor({ state: "hidden" });
    assert.deepEqual(clockBar.layout.items[0].dateParts, ["year", "day"]);
    assert.equal(await dateValue.innerText(), "2026 18", "the preview shows the new order during the next live refresh");
    clockBar.preview = { layout: JSON.stringify(clockBar.layout), screen_width: 480, readings: [{ width: 71, text: "2026 19" }] };
    await page.waitForFunction(() => document.querySelector('[data-clockbar-item] .sp-clockbar-value')?.textContent === "2026 19");
  } finally { await context.close(); }
}

async function assertClockBarLivePreview(browser, testCase) {
  const items = [
    ["temp", "temperature", "left", "°"],
    ["left-lux", "illuminance", "left", "lx"],
    ["time", "time", "middle", ""],
    ["pressure", "pressure", "middle", "hPa"],
    ["centre-lux", "illuminance", "middle", "lx"],
    ["battery", "battery", "right", "%"],
    ["weather", "weather", "right", ""],
  ].map(([id, type, group, unit]) => ({
    id, type, group, unit, source: "ha", entity: type === "weather" ? "weather.home" : "sensor." + (type === "illuminance" ? "lux" : type), label: "", precision: 0,
  }));
  const layout = { version: 1, items };
  const readings = [
    [64, "10°"], [110, "577lx"], [96, "15:28"], [144, "1034hPa"], [95, "577lx"], [49, "\u{F007B}"], [64, "\u{F0599}"],
  ].map(([width, text]) => ({ width, text }));
  const clockBar = { layout, posts: [], preview: null };
  const nativeState = nativeConfigState(testCase.slug);
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { clockBarState: clockBar, nativeState });
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    const pending = page.locator(".sp-topbar.sp-clockbar-editable");
    await pending.waitFor();
    assert.equal(await pending.locator('[data-clockbar-item="left-lux"]').innerText(), "--lx");
    assert.equal(await pending.locator('[data-clockbar-item="pressure"]').innerText(), "--hPa");
    assert.equal(await pending.locator('[data-clockbar-item="battery"] .mdi-battery-unknown').count(), 1);
    clockBar.preview = { layout: JSON.stringify(layout), screen_width: 720, readings };
    const bar = page.locator(".sp-topbar.sp-clockbar-live");
    await bar.waitFor({ timeout: 10000 });
    assert.equal(await bar.locator('[data-clockbar-item="battery"]').innerText(), readings[5].text);
    const weatherIcon = bar.locator('[data-clockbar-item="weather"] .mdi');
    assert.equal(await weatherIcon.innerText(), "\u{F0599}", "current weather displays only the sunny glyph");
    const centreLux = bar.locator('[data-clockbar-item="centre-lux"]');
    const liveLeftLux = bar.locator('[data-clockbar-item="left-lux"]');
    const pressure = bar.locator('[data-clockbar-item="pressure"]');
    for (const viewport of [testCase.viewport, { width: 390, height: 844 }]) {
      await page.setViewportSize(viewport);
      assert.equal(await bar.locator('[data-clockbar-item]:visible').count(), 7);
      assert.equal(await centreLux.innerText(), "577lx");
      assert.equal(await liveLeftLux.innerText(), "577lx");
      assert.equal(await pressure.innerText(), "1034hPa");
      assert(await centreLux.evaluate(element => {
        const bar = element.closest(".sp-topbar");
        const scale = bar.clientWidth / 720;
        return Math.abs(element.offsetLeft - (6 + 182 + 96 + 4 + 144 + 4) * scale) <= 1 &&
          Math.abs(element.offsetWidth - 95 * scale) <= 1;
      }), "the additional reading keeps the same position at desktop and phone preview scales");
    }
    await page.setViewportSize(testCase.viewport);
    clockBar.preview = null;
    const emptyPoll = page.waitForResponse(response =>
      response.url().endsWith("/api/v1/clock-bar/preview") && response.status() === 204);
    await pressure.click({ button: "right" });
    const menu = page.locator(".sp-clockbar-menu");
    await menu.getByRole("button", { name: "Prominence", exact: true }).press("Enter");
    await menu.getByRole("button", { name: "Subtle", exact: true }).press("Enter");
    await page.waitForFunction(() => document.querySelector('[data-clockbar-item="pressure"]')?.classList.contains("sp-clockbar-subtle"));
    assert.equal(await pressure.innerText(), "1034hPa", "saving prominence keeps the existing reading");
    await emptyPoll;
    assert.equal(await pressure.innerText(), "1034hPa", "an empty poll during the save keeps the existing reading");
    assert.equal(await pressure.locator(".sp-clockbar-value").evaluate(el => getComputedStyle(el).opacity), "0.6");
    readings[1] = { width: 140, text: "17210lx" };
    readings[6] = { width: 64, text: "\u{F0597}" };
    clockBar.preview = { layout: JSON.stringify(clockBar.layout), screen_width: 720, readings };
    await centreLux.waitFor({ state: "hidden", timeout: 10000 });
    assert.equal(await liveLeftLux.innerText(), "17210lx");
    assert.equal(await weatherIcon.innerText(), "\u{F0597}", "the icon follows the live condition");
    assert.equal(await pressure.innerText(), "1034hPa");
    console.log("Live clock bar matches the device’s readings, widths and overflow.");
  } finally { await context.close(); }
}

async function assertCompactClockBarReadingsFit(browser, slug) {
  const items = [
    { id: "time", type: "time", group: "left", entity: "", unit: "" },
    { id: "temp", type: "temperature", group: "right", entity: "sensor.temperature", unit: "°" },
  ].map(item => ({ ...item, source: "ha", label: "", precision: 0 }));
  const layout = { version: 1, items };
  const screenWidth = slug === "guition-esp32-p4-jc1060p470-v2" ? 1024 : 1280;
  const clockBar = { layout, posts: [], preview: {
    layout: JSON.stringify(layout), screen_width: screenWidth,
    readings: [{ width: 70, text: "09:52" }, { width: 47, text: "19°" }],
  } };
  const context = await browser.newContext({ viewport: { width: 1440, height: 900 } });
  await installRoutes(context, slug, { clockBarState: clockBar });
  const page = await context.newPage();
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await page.evaluate(events => window.__seedEspState(events), seededEvents());
    const bar = page.locator(".sp-topbar.sp-clockbar-live");
    await bar.waitFor();
    await page.waitForFunction(() => {
      const readings = [...document.querySelectorAll(".sp-clockbar-live .sp-clockbar-clock, .sp-clockbar-live .sp-clockbar-value")];
      return readings.length === 2 && readings.every(reading => {
        const range = document.createRange();
        range.selectNodeContents(reading);
        return reading.clientWidth > 0 && range.getBoundingClientRect().width <= reading.getBoundingClientRect().width + 0.5;
      });
    }, null, { timeout: 5000 });
    assert.deepEqual(await bar.locator(".sp-clockbar-clock, .sp-clockbar-value").allTextContents(), ["09:52", "19°"]);
    console.log(`${slug}: full time and temperature fit despite narrow firmware measurements.`);
  } finally { await context.close(); }
}

async function assertEditableClockBar(browser, testCase) {
  const clockBar = { layout: { legacy: true }, posts: [], failSave: false };
  const nativeState = nativeConfigState(testCase.slug);
  const context = await browser.newContext({ viewport: testCase.viewport });
  await installRoutes(context, testCase.slug, { clockBarState: clockBar, nativeState });
  const page = await context.newPage();
  const errors = []; page.on("pageerror", error => errors.push(error.message));
  await installFakeEventSource(page);
  try {
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
    await page.waitForSelector("#sp-app");
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    const topbar = page.getByRole("group", { name: "Clock bar", exact: true });
    const toolbar = page.locator(".sp-selection-bar");
    const overlay = page.locator(".sp-settings-overlay");
    const menu = page.locator(".sp-clockbar-menu");
    const action = name => menu.getByRole("button", { name, exact: true });
    const openActions = () => toolbar.getByRole("button", { name: "Clock bar actions" }).press("Enter");
    async function command(name) {
      await openActions();
      await action(name).press("Enter");
    }
    async function dropInClockBarSlot(id, group) {
      await topbar.evaluate((bar, {id, group}) => {
        const source = bar.querySelector(`[data-clockbar-item="${id}"]`);
        const slot = bar.querySelector(`.sp-clockbar-section[data-clockbar-section="${group}"]`);
        const dataTransfer = new DataTransfer();
        for (const [target, type] of [[source, "dragstart"], [slot, "dragover"], [slot, "drop"], [source, "dragend"]]) {
          target.dispatchEvent(new DragEvent(type, {bubbles: true, cancelable: true, dataTransfer}));
        }
      }, {id, group});
    }
    async function assertRejectedDrop(source, blocked, valid) {
      const before = clockBar.posts.length;
      const result = await topbar.evaluate((bar, {source, blocked, valid}) => {
        const item = id => bar.querySelector(`[data-clockbar-item="${id}"]`);
        const dataTransfer = new DataTransfer();
        const dispatch = (target, type, fraction = 0.5, clientX) => {
          const bounds = target.getBoundingClientRect();
          const event = new DragEvent(type, {
            bubbles: true, cancelable: true, dataTransfer,
            clientX: clientX ?? bounds.left + bounds.width * fraction,
          });
          target.dispatchEvent(event);
          return event.defaultPrevented;
        };
        dispatch(item(source), "dragstart");
        const line = () => bar.querySelector(".sp-clockbar-drop-line:not([hidden])");
        let validMarked = true;
        if (valid) {
          const target = item(valid);
          const targetBounds = target.getBoundingClientRect();
          const leftAccepted = dispatch(target, "dragover", 0.25);
          const before = line()?.getBoundingClientRect();
          const rightAccepted = dispatch(target, "dragover", 0.75);
          const after = line()?.getBoundingClientRect();
          const following = item(source).getBoundingClientRect();
          const gapX = (targetBounds.right + following.left) / 2;
          const gapAccepted = dispatch(bar, "dragover", 0.5, gapX);
          const gap = line()?.getBoundingClientRect();
          validMarked = leftAccepted && rightAccepted && gapAccepted && before?.right <= targetBounds.left + 0.5 &&
            after?.left >= targetBounds.right - 0.5 && after?.right <= following.left + 0.5 &&
            gap?.left >= targetBounds.right - 0.5 && gap?.right <= following.left + 0.5 &&
            line()?.parentElement === bar && getComputedStyle(line()).pointerEvents === "none";
        }
        const leftAccepted = dispatch(item(blocked), "dragover", 0.25);
        const rightAccepted = dispatch(item(blocked), "dragover", 0.75);
        const markerCleared = !line();
        dispatch(item(blocked), "drop");
        dispatch(item(source), "dragend");
        return { validMarked, leftAccepted, rightAccepted, markerCleared };
      }, { source, blocked, valid });
      assert.deepEqual(result, {validMarked: true, leftAccepted: false, rightAccepted: false, markerCleared: true});
      assert.equal(clockBar.posts.length, before, "a drop on a dragged element writes no layout");
    }
    await topbar.waitFor();
    const hoverAdd = topbar.getByRole("button", { name: "Add clock bar element to Left" });
    assert.equal(await toolbar.isVisible(), false, "clock bar actions are hidden by default");
    assert.equal(await hoverAdd.isVisible(), false, "the add box is hidden by default");
    const existingItem = topbar.locator("[data-clockbar-item]:visible").first();
    const blank = await topbar.locator(".sp-clockbar-left").evaluate(section => {
      const bounds = section.getBoundingClientRect();
      const left = [...section.querySelectorAll("[data-clockbar-item]")]
        .reduce((edge, el) => Math.max(edge, el.getBoundingClientRect().right), bounds.left);
      return {x: (left + bounds.right) / 2, y: bounds.top + bounds.height / 2};
    });
    await page.mouse.click(blank.x, blank.y, {button: "right"});
    await action("Add element").click();
    await overlay.getByText("Add clock bar element", {exact: true}).waitFor();
    assert.equal(await overlay.getByRole("button", { name: "Date", exact: true }).count(), 0,
      "older editable firmware does not offer the Date element");
    await overlay.locator(".sp-settings-close").click();
    await overlay.waitFor({state: "hidden"});
    await existingItem.hover();
    await page.mouse.move(blank.x, blank.y);
    await hoverAdd.waitFor();
    assert.equal(await toolbar.isVisible(), false, "hovering leaves the selection toolbar hidden");
    assert.equal(await topbar.locator("[data-clockbar-hover]").count(), 1, "only the hovered group is highlighted");
    assert.equal(await topbar.locator("[data-clockbar-add]:visible").count(), 1, "only one add button is visible");
    assert.equal(await topbar.locator("[data-clockbar-hover]").evaluate(el => getComputedStyle(el).outlineStyle), "none");
    assert(await topbar.evaluate(bar => {
      return [...bar.querySelectorAll("[data-clockbar-add]:not([hidden])")].every(button => {
        const group = button.dataset.clockbarAdd;
        const items = [...bar.querySelectorAll(`[data-clockbar-item][data-clockbar-section="${group}"]`)]
          .map(item => item.getBoundingClientRect()).filter(box => box.width);
        if (!items.length) return true;
        const box = button.getBoundingClientRect();
        const first = items[0];
        const last = items.at(-1);
        return Math.abs(last.right + 4 - box.left) <= 0.5 || Math.abs(first.left - 4 - box.right) <= 0.5;
      });
    }), "add boxes sit directly beside their group's items");
    await existingItem.hover();
    await hoverAdd.waitFor({state: "hidden"});
    assert.equal(await topbar.locator("[data-clockbar-hover]").count(), 0, "hovering an item clears the group highlight");
    await page.mouse.move(blank.x, blank.y);
    await hoverAdd.click();
    await hoverAdd.waitFor({state: "hidden"});
    await overlay.getByText("Add clock bar element", { exact: true }).waitFor();
    assert.equal(await overlay.locator("#sp-clockbar-group,#sp-clockbar-source,#sp-clockbar-label,#sp-clockbar-icon").count(), 0);
    const typePicker = overlay.locator("#sp-clockbar-type-picker");
    const typeLabels = await typePicker.getByRole("button").allTextContents();
    assert.deepEqual(typeLabels, [...typeLabels].sort((a, b) => a.localeCompare(b, "en")));
    const modal = overlay.locator(".sp-settings-modal");
    await page.setViewportSize({width:320, height:740});
    assert(await modal.evaluate(el => el.scrollWidth <= el.clientWidth + 1), "type picker fits a narrow screen");
    await typePicker.getByRole("button", { name: "Clock", exact: true }).press("Enter");
    const prominence = overlay.getByLabel("Prominence", {exact: true});
    assert.equal(await prominence.isVisible(), true, "the clock offers a prominence control");
    await overlay.getByRole("button", { name: "Back", exact: true }).click();
    await typePicker.getByRole("button", { name: "Humidity", exact: true }).click();
    assert.equal(await overlay.getByLabel("Type", { exact: true }).count(), 0);
    assert.equal(await overlay.locator(".sp-field > .sp-field-label:visible").count(), 4);
    assert.deepEqual(await prominence.locator("option").allTextContents(), ["Normal", "Subtle"]);
    assert.equal(await prominence.inputValue(), "normal", "prominence defaults to Normal");
    await prominence.selectOption("subtle");
    await page.locator("#sp-clockbar-entity").fill("sensor.room_humidity");
    assert(await modal.evaluate(el => el.scrollWidth <= el.clientWidth + 1), "sensor form fits a narrow screen");
    await modal.screenshot({path: path.join(FAILURE_DIR, `clock-bar-form-${testCase.slug}.png`)});
    await page.setViewportSize(testCase.viewport);
    assert.deepEqual(await page.locator("#sp-clockbar-precision option").allTextContents(), ["10", "10.2"]);
    const precision = overlay.getByLabel("Unit Precision", {exact: true});
    assert.equal(await precision.inputValue(), "0");
    await precision.selectOption({label: "10.2"});
    await page.locator(".sp-settings-overlay").getByRole("button", { name: "Add element", exact: true }).click();
    await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay.sp-visible"));
    const humidity = clockBar.layout.items.find(item => item.type === "humidity");
    assert(humidity, "humidity is saved as an explicit sensor type");
    const humidityItem = page.locator(`[data-clockbar-item="${humidity.id}"]`);
    assert.equal(humidity.group, "left");
    assert.equal(humidity.source, "ha");
    assert.equal(humidity.precision, 1);
    assert.equal(humidity.prominence, "subtle");
    assert.equal(await humidityItem.locator(".sp-clockbar-value").evaluate(el => getComputedStyle(el).opacity), "0.6");
    assert.equal(await humidityItem.innerText(), "--%");
    assert(JSON.stringify(clockBar.layout).length > 255, "complete layout exceeds the old text setting limit");
    await humidityItem.click({ button: "right" });
    await menu.waitFor();
    assert(await action("Prominence").evaluate(trigger =>
      trigger.parentElement.previousElementSibling?.getAttribute("aria-label") === "Edit Element" &&
      trigger.parentElement.nextElementSibling?.classList.contains("sp-ctx-divider")),
      "the divider follows Prominence");
    assert.equal(await action("Add element").count(), 0, "existing elements only show their own actions");
    assert.equal(await action("Move").count(), 0);
    assert.equal(await action("Select multiple").count(), 0);
    await action("Duplicate").press("Enter");
    await overlay.locator(".sp-section-title").getByText("Humidity", { exact: true }).waitFor();
    assert.equal(await overlay.getByLabel("Type", { exact: true }).count(), 0, "editing a duplicate does not allow changing its type");
    assert.equal(await overlay.getByRole("button", {name: "Duplicate", exact: true}).count(), 0);
    const duplicate = clockBar.layout.items.filter(item => item.type === "humidity").at(-1);
    await overlay.getByRole("button", {name:"Save", exact:true}).click();
    await overlay.waitFor({state:"hidden"});
    await assertRejectedDrop(duplicate.id, duplicate.id, humidity.id);
    const duplicateItem = page.locator(`[data-clockbar-item="${duplicate.id}"]`);
    const rightSection = page.locator(".sp-clockbar-section.sp-clockbar-right");
    const rightOrder = () => clockBar.layout.items.filter(item => item.group === "right").map(item => item.id);
    const originalRight = rightOrder();
    assert(originalRight.length > 0, "the right slot already has an element");
    const rightDropPoint = await rightSection.evaluate((section, sourceId) => {
      const first = [...section.querySelectorAll("[data-clockbar-item]")].find(item => item.clientWidth);
      const bounds = section.getBoundingClientRect();
      const edge = first.getBoundingClientRect().left;
      for (const y of [bounds.height / 2, 1, bounds.height - 2]) {
        for (let x = 2; x < Math.min(bounds.width, edge - bounds.left); x += 2) {
          if (document.elementFromPoint(bounds.left + x, bounds.top + y) !== section) continue;
          const bar = section.parentElement;
          const source = bar.querySelector(`[data-clockbar-item="${sourceId}"]`);
          const dataTransfer = new DataTransfer();
          source.dispatchEvent(new DragEvent("dragstart", { bubbles: true, dataTransfer }));
          const hover = new DragEvent("dragover", { bubbles: true, cancelable: true, dataTransfer, clientX: bounds.left + x });
          section.dispatchEvent(hover);
          const line = bar.querySelector(".sp-clockbar-drop-line:not([hidden])")?.getBoundingClientRect();
          source.dispatchEvent(new DragEvent("dragend", { bubbles: true, dataTransfer }));
          return { x, y, marksStart: hover.defaultPrevented && line?.right < edge };
        }
      }
      throw new Error("No blank space before the right-slot items");
    }, duplicate.id);
    assert(rightDropPoint.marksStart, "hovering over the right slot shows the insertion line before its items");
    await duplicateItem.dragTo(rightSection, {targetPosition: { x: rightDropPoint.x, y: rightDropPoint.y }});
    await page.waitForFunction(id => document.querySelector(`[data-clockbar-item="${id}"]`)?.dataset.clockbarSection === "right", duplicate.id);
    assert.deepEqual(rightOrder(), [duplicate.id, ...originalRight], "dropping on the right slot prepends the dragged element");
    const middleSection = page.locator(".sp-clockbar-section.sp-clockbar-middle");
    // Outer items can extend into a third of the preview. Drop on an exposed part
    // of the middle section or on one of its own items.
    const dropPoint = await middleSection.evaluate(section => {
      const rect = section.getBoundingClientRect();
      for (const y of [rect.height / 2, 1, rect.height - 1]) {
        for (let x = rect.width / 2; x < rect.width; x += 2) {
          const target = document.elementFromPoint(rect.left + x, rect.top + y);
          if (target?.closest("[data-clockbar-section]")?.dataset.clockbarSection === "middle") return {x, y};
        }
      }
      throw new Error("No visible middle drop target");
    });
    await duplicateItem.dragTo(middleSection, {targetPosition: dropPoint});
    await page.waitForFunction(id => document.querySelector(`[data-clockbar-item="${id}"]`)?.dataset.clockbarSection === "middle", duplicate.id);
    const centred = await page.locator(".sp-topbar").evaluate(bar => {
      const middle = [...bar.querySelectorAll(".sp-clockbar-middle [data-clockbar-item]")].filter(el => el.clientWidth);
      const bounds = bar.getBoundingClientRect();
      return middle.length && Math.abs(middle[0].getBoundingClientRect().left + middle.at(-1).getBoundingClientRect().right - bounds.left - bounds.right) <= 2;
    });
    assert(centred, "visible middle elements are centred on the whole bar");
    // Simulate a layout saved before the editor limited precision to one decimal.
    clockBar.layout.items.find(item => item.id === humidity.id).precision = 3;
    await page.waitForLoadState("networkidle");
    await page.reload({ waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    await page.waitForSelector(`[data-clockbar-item="${humidity.id}"]`);
    assert.equal(await page.locator("[data-clockbar-item]").count(), clockBar.layout.items.length, "reload restores saved elements");
    assert.equal(await humidityItem.innerText(), "--%");
    // A failed save must leave the existing preview and configuration intact.
    await page.locator(`[data-clockbar-item="${humidity.id}"]`).click();
    await page.getByRole("button", { name: "Edit", exact: true }).click();
    assert.equal(await precision.inputValue(), "1");
    assert.equal(await prominence.inputValue(), "subtle");
    await prominence.selectOption("normal");
    clockBar.failSave = true;
    await page.getByLabel("Unit", {exact:true}).fill(" RH");
    await overlay.getByRole("button", { name: "Save", exact: true }).click();
    await overlay.getByRole("alert").filter({hasText:"could not be saved"}).waitFor();
    assert.equal(clockBar.layout.items.find(item => item.id === humidity.id).unit, "%");
    assert.equal(clockBar.layout.items.find(item => item.id === humidity.id).precision, 3);
    clockBar.failSave = false;
    await overlay.getByRole("button", { name: "Save", exact: true }).click();
    await overlay.waitFor({state:"hidden"});
    assert.equal(clockBar.layout.items.find(item => item.id === humidity.id).precision, 1);
    assert.equal(await humidityItem.innerText(), "-- RH");
    assert.equal(await humidityItem.locator(".sp-clockbar-value").evaluate(el => getComputedStyle(el).opacity), "1");
    await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
    await page.waitForSelector(".sp-clockbar-subpage-title");
    assert.equal(await page.locator('.sp-clockbar-left [data-clockbar-item]:visible').count(), 0, "subpage title replaces left elements");
    assert(await page.locator(".sp-clockbar-subpage-title").evaluate(title => {
      const range = document.createRange(); range.selectNodeContents(title);
      return range.getBoundingClientRect().width <= title.clientWidth + 1;
    }), "short titles remain complete when there is room");
    const boxes = await page.locator('.sp-topbar [data-clockbar-item]:visible,.sp-clockbar-subpage-title:visible').evaluateAll(elements => elements.map(el => { const b = el.getBoundingClientRect(); return { x: b.x, right: b.right }; }).sort((a,b) => a.x-b.x));
    for (let i=1; i<boxes.length; i++) assert(boxes[i].x >= boxes[i-1].right - 1, "visible clock bar elements do not overlap");
    const network = clockBar.layout.items.find(item => item.type === "network");
    if (network) {
      await topbar.locator(`[data-clockbar-item="${network.id}"]`).click();
      await page.setViewportSize({ width: 320, height: 740 });
      assert(await toolbar.evaluate(el => el.scrollWidth <= el.clientWidth + 1), "clock bar actions fit on a phone");
      await page.setViewportSize(testCase.viewport);
      await toolbar.getByRole("button", { name: "Edit", exact: true }).click();
      await page.locator(".sp-settings-overlay").getByRole("button", { name: "Delete", exact: true }).click();
      await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay.sp-visible"));
      assert(!clockBar.layout.items.some(item => item.type === "network"), "connectivity can be deleted");
      await topbar.press("Shift+F10");
      await action("Add element").click();
      await typePicker.getByRole("button", { name: "Settings", exact: true }).click();
      await page.locator(".sp-settings-overlay").getByRole("button", { name: "Add element", exact: true }).click();
      await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay.sp-visible"));
      await page.locator(".sp-back-btn .sp-back-hit").click();
      const replacement = clockBar.layout.items.find(item => item.type === "network");
      await dropInClockBarSlot(replacement.id, "right");
      await page.waitForFunction(() => document.querySelector('.sp-clockbar-right [data-clockbar-network]'));
    }
    const connectivity = clockBar.layout.items.find(item => item.type === 'network');
    const connectivityItem = page.locator(`[data-clockbar-item="${connectivity.id}"]`);
    const placement = item => [item.offsetLeft, item.offsetWidth];
    const beforeSelection = await connectivityItem.evaluate(placement);
    await connectivityItem.click();
    const cardStroke = await page.locator(".sp-btn > .sp-card-outline").first().evaluate(outline =>
      parseFloat(getComputedStyle(outline).strokeWidth));
    const clockBarStroke = await connectivityItem.evaluate(item => parseFloat(getComputedStyle(item).borderLeftWidth));
    assert.equal(clockBarStroke * 2, cardStroke, "the border matches the visible half of the card's clipped stroke");
    assert(await connectivityItem.evaluate(item => {
      const box = item.getBoundingClientRect();
      const icon = item.querySelector("[data-clockbar-network]").getBoundingClientRect();
      return item.getAttribute("aria-pressed") === "true" &&
        icon.left - box.left >= 4 && box.right - icon.right >= 4;
    }), "the selection outline leaves room on both sides of the icon");
    assert.deepEqual(await connectivityItem.evaluate(placement), beforeSelection, "selecting an element does not move or resize it");
    await command("Duplicate");
    await overlay.getByRole('button', { name: 'Save', exact: true }).click();
    await overlay.waitFor({state:"hidden"});
    assert.equal(await page.locator('[data-clockbar-network]').count(), 2);
    await page.evaluate(() => { window.__clockBarNetworkNodes = Array.from(document.querySelectorAll('[data-clockbar-network]')); });
    for (const [event, icon] of [
      [{ id: 'text_sensor-network_transport', state: 'Ethernet' }, 'ethernet'],
      [{ id: 'sensor-wifi_strength', state: '10' }, 'wifi-strength-1'],
      [{ id: 'sensor-wifi_strength', state: '90' }, 'wifi-strength-4'],
    ]) {
      await page.evaluate(event => window.__seedEspState([event]), event);
      await page.waitForFunction(icon => Array.from(document.querySelectorAll('[data-clockbar-network]')).every(el => el.classList.contains('mdi-' + icon)), icon);
      assert(await page.evaluate(() => window.__clockBarNetworkNodes.every(el => el.isConnected)), 'network updates preserve the existing elements');
    }
    await page.setViewportSize({ width: 320, height: 740 });
    const visibleItem = page.locator(".sp-topbar [data-clockbar-item]:visible").first();
    await visibleItem.click();
    assert(await page.locator(".sp-selection-bar").evaluate(bar => {
      const bounds = bar.getBoundingClientRect();
      return bar.scrollWidth <= bar.clientWidth + 1 && [...bar.querySelectorAll("button")].every(button => {
        const box = button.getBoundingClientRect(); return box.left >= bounds.left && box.right <= bounds.right + 1;
      });
    }), "clock bar editing actions fit a 320px phone viewport");
    await page.setViewportSize(testCase.viewport);
    assert.deepEqual(errors, [], "clock bar editor raises no browser errors");
    await page.screenshot({ path: path.join(FAILURE_DIR, `editable-clock-bar-${testCase.slug}.png`) });
    const blankPoint = await topbar.evaluate(bar => {
      const bounds = bar.getBoundingClientRect();
      for (let x = bounds.left + 2; x < bounds.right; x += 2) {
        const y = bounds.top + bounds.height / 2;
        const hit = document.elementFromPoint(x, y);
        if (bar.contains(hit) && !hit.closest("[data-clockbar-item], [data-clockbar-add]")) return { x, y };
      }
      throw new Error("No blank clock bar space");
    });
    await page.mouse.click(blankPoint.x, blankPoint.y);
    assert.equal(await toolbar.isVisible(), false, "clicking blank space clears the selected item without showing the toolbar");
    const visibleIds = await topbar.locator("[data-clockbar-item]:visible").evaluateAll(items => items.map(item => item.dataset.clockbarItem));
    const first = topbar.locator(`[data-clockbar-item="${visibleIds[0]}"]`);
    const second = topbar.locator(`[data-clockbar-item="${visibleIds[1]}"]`);
    await first.click();
    await second.click({ modifiers: ["Shift"] });
    assert.equal(await toolbar.locator(".sp-selection-label").textContent(), "2 elements selected");
    const toggle = [process.platform === "darwin" ? "Meta" : "Control"];
    await second.click({ modifiers: toggle });
    assert.equal(await toolbar.locator(".sp-selection-label").textContent(), "1 element selected");
    await second.click({ modifiers: toggle });
    assert.equal(await toolbar.locator(".sp-selection-label").textContent(), "2 elements selected");
    assert.equal(await toolbar.getByRole("button", { name: "Edit", exact: true }).count(), 0);
    const movingIds = visibleIds.slice(0, 2);
    await assertRejectedDrop(movingIds[0], movingIds[1]);
    const alignGroup = clockBar.layout.items.find(item => item.id === movingIds[0]).group === "right" ? "left" : "right";
    const beforeMove = clockBar.posts.length;
    await dropInClockBarSlot(movingIds[0], alignGroup);
    await page.waitForFunction(({ ids, group }) => ids.every(id => document.querySelector(`[data-clockbar-item="${id}"]`)?.dataset.clockbarSection === group),
      { ids: movingIds, group: alignGroup });
    assert.equal(clockBar.posts.length, beforeMove + 1, "bulk moves write one layout");
    await openActions();
    assert.equal(await action("Change Colour").count(), 0);
    assert.equal(await action("Move").count(), 0);
    assert.equal(await action("Select multiple").count(), 0);
    assert.equal(await action("Add element").count(), 0, "a selection of existing elements also hides Add element");
    const beforeDuplicate = clockBar.layout.items.length;
    await action("Duplicate 2 elements").press("Enter");
    await page.waitForFunction(count => document.querySelectorAll("[data-clockbar-item]").length === count, beforeDuplicate + 2);
    const beforeDelete = clockBar.posts.length;
    await command("Delete 2 elements");
    await page.waitForFunction(ids => ids.every(id => !document.querySelector(`[data-clockbar-item="${id}"]`)), movingIds);
    assert.equal(clockBar.posts.length, beforeDelete + 1, "bulk deletes write one layout");
    // Blank clock bar space remains an entry point for empty and full layouts.
    clockBar.layout = { version: 1, items: [] };
    await page.waitForLoadState("networkidle");
    const emptyLayout = page.waitForResponse(response =>
      response.url().endsWith("/api/v1/clock-bar") && response.status() === 200);
    await page.reload({ waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    // The grid can render before the live editor finishes reading the clock bar.
    await emptyLayout;
    await page.waitForFunction(() => !document.querySelector(".sp-topbar [data-clockbar-item]"));
    await topbar.click({ button: "right" });
    await action("Add element").click();
    await typePicker.getByRole("button", { name: "Illuminance", exact: true }).click();
    await page.locator("#sp-clockbar-entity").fill("sensor.room_illuminance");
    await page.locator(".sp-settings-overlay").getByRole("button", { name: "Add element", exact: true }).click();
    await page.waitForFunction(() => !document.querySelector(".sp-settings-overlay.sp-visible"));
    assert.equal(clockBar.layout.items.length, 1, "the right-click menu can populate an empty bar");
    const lux = topbar.locator(".sp-clockbar-value");
    assert.equal(await lux.innerText(), "--lx");
    await lux.evaluate(async reading => {
      const item = reading.parentElement;
      const bar = item.closest(".sp-topbar");
      // The full reading fits in this bar but exceeds the former 35% item cap.
      bar.style.width = Math.ceil(item.getBoundingClientRect().width * 2 + 12) + "px";
      await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
    });
    assert(await lux.evaluate(reading => {
      const range = document.createRange();
      range.selectNodeContents(reading);
      const text = range.getBoundingClientRect();
      const bounds = reading.getBoundingClientRect();
      return text.right <= bounds.right + 0.5 && text.left >= bounds.left - 0.5 &&
        reading.parentElement.getBoundingClientRect().width > (reading.closest(".sp-topbar").clientWidth - 12) * 0.35;
    }), "the preview shows the full illuminance reading in a narrow bar");
    assert(await lux.evaluate(reading => {
      const section = reading.closest(".sp-clockbar-left");
      return section.clientWidth > section.parentElement.clientWidth / 3 &&
        section.getBoundingClientRect().right >= reading.parentElement.getBoundingClientRect().right;
    }), "the left area expands to contain a wide item");
    await topbar.evaluate(bar => { bar.style.width = ""; });
    await topbar.locator(".sp-clockbar-right").hover();
    await topbar.getByRole("button", {name: "Add clock bar element to Right"}).click();
    await typePicker.getByRole("button", { name: "Current Weather", exact: true }).click();
    const weatherEntity = overlay.getByLabel("Home Assistant weather entity");
    assert.equal(await overlay.getByLabel("Unit", { exact: true }).isVisible(), false);
    await weatherEntity.fill("sensor.temperature");
    await overlay.getByRole("button", {name: "Add element", exact: true}).click();
    await overlay.getByRole("alert").getByText("Choose a Home Assistant weather entity before saving.").waitFor();
    await weatherEntity.fill("weather.home");
    await overlay.getByRole("button", {name: "Add element", exact: true}).click();
    await overlay.waitFor({state: "hidden"});
    const weather = clockBar.layout.items.find(item => item.type === "weather");
    assert.equal(weather?.group, "right", "the right group shortcut adds directly to that group");
    assert.equal(weather?.entity, "weather.home");
    const barBounds = await topbar.boundingBox();
    const visible = await topbar.locator("[data-clockbar-item]:visible").evaluateAll(items =>
      items.map(item => ({ id: item.dataset.clockbarItem, left: item.getBoundingClientRect().left }))
        .sort((a, b) => a.left - b.left));
    const selectedIds = visible.slice(-2).map(item => item.id);
    await page.mouse.move(barBounds.x + barBounds.width - 1, barBounds.y + 1);
    await page.mouse.down();
    await page.mouse.move(visible.at(-2).left + 1, barBounds.y + barBounds.height - 1, { steps: 8 });
    await page.locator(".sp-selection-box").waitFor();
    await page.mouse.up();
    assert.equal(await toolbar.locator(".sp-selection-label").textContent(), "2 elements selected");
    assert.deepEqual(new Set(await topbar.locator(".sp-selected").evaluateAll(items =>
      items.map(item => item.dataset.clockbarItem))), new Set(selectedIds));

    await page.evaluate(() => {
      Object.defineProperty(navigator, "clipboard", { configurable: true, value: {
        writeText: async text => { window.__clockBarCopiedCode = text; },
      } });
    });
    const selectedItem = topbar.locator(`[data-clockbar-item="${selectedIds[0]}"]`);
    const beforeProminence = structuredClone(clockBar.layout.items);
    const writesBeforeProminence = clockBar.posts.length;
    await selectedItem.click({ button: "right" });
    await action("Prominence").press("Enter");
    assert.equal(await action("Normal").getAttribute("aria-pressed"), "true");
    await action("Subtle").press("Enter");
    await page.waitForFunction(ids => ids.every(id =>
      document.querySelector(`[data-clockbar-item="${id}"]`)?.classList.contains("sp-clockbar-subtle")), selectedIds);
    assert.equal(clockBar.posts.length, writesBeforeProminence + 1);
    assert.deepEqual(clockBar.layout.items, beforeProminence.map(item =>
      selectedIds.includes(item.id) ? { ...item, prominence: "subtle" } : item));
    await selectedItem.click({ button: "right" });
    await action("Prominence").hover();
    assert.equal(await action("Subtle").getAttribute("aria-pressed"), "true");
    await action("Copy 2 Elements as Code").click();
    const code = await page.evaluate(() => window.__clockBarCopiedCode);
    const beforePaste = structuredClone(clockBar.layout.items);
    const copied = beforePaste.filter(item => selectedIds.includes(item.id));
    assert.deepEqual(JSON.parse(code), { version: 1, items: copied });

    const pastePoint = await topbar.evaluate(bar => {
      const bounds = bar.getBoundingClientRect();
      for (let x = bounds.left + 2; x < bounds.right; x += 2) {
        const y = bounds.top + bounds.height / 2;
        const hit = document.elementFromPoint(x, y);
        if (bar.contains(hit) && !hit.closest("[data-clockbar-item], [data-clockbar-add]")) return { x, y };
      }
      throw new Error("No blank clock bar space for pasting");
    });
    await page.mouse.click(pastePoint.x, pastePoint.y, { button: "right" });
    await action("Paste Config").click();
    const pasteDialog = page.getByRole("dialog", { name: "Paste Config" });
    const codeInput = pasteDialog.getByRole("textbox", { name: "Clock bar configuration code" });
    await codeInput.fill("invalid");
    await pasteDialog.getByRole("button", { name: "Paste", exact: true }).click();
    await pasteDialog.getByText("Invalid clock bar configuration code.").waitFor();
    assert.deepEqual(clockBar.layout.items, beforePaste);
    await codeInput.fill(code);
    await pasteDialog.getByRole("button", { name: "Paste", exact: true }).click();
    await pasteDialog.waitFor({ state: "hidden" });
    assert.deepEqual(clockBar.layout.items.slice(0, beforePaste.length), beforePaste);
    const pasted = clockBar.layout.items.slice(beforePaste.length);
    assert.deepEqual(pasted.map((item, index) => ({ ...item, id: copied[index].id })), copied);
    assert.equal(new Set(clockBar.layout.items.map(item => item.id)).size, clockBar.layout.items.length);

    await page.setViewportSize({ width: 320, height: 740 });
    clockBar.layout.items = Array.from({ length: 12 }, (_, index) => ({
      ...humidity, id: "full" + index, label: "Room humidity " + (index + 1), group: "right",
      ...(index === 11 ? { type: "battery", label: "", entity: "sensor.battery_level" } : {}),
    }));
    await page.waitForLoadState("networkidle");
    await page.reload({ waitUntil: "domcontentloaded" });
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    await topbar.press("Shift+F10");
    assert(await action("12-element limit reached").isDisabled());
    assert.equal(await action("Choose element").count(), 0);
    const crowded = await page.locator('.sp-topbar [data-clockbar-item]:visible').evaluateAll(elements => elements.map(el => ({left: el.getBoundingClientRect().left, right: el.getBoundingClientRect().right})));
    for (let i = 1; i < crowded.length; i++) assert(crowded[i].left >= crowded[i - 1].right - 1);
    assert.equal(clockBar.layout.items.length, 12);
    assert(await topbar.locator('[data-overflow="true"]').count(), "crowded layouts still retain overflow elements");
    const battery = topbar.getByRole("button", { name: "Battery level", exact: true });
    await battery.click();
    assert(await battery.evaluate(item => {
      const icon = item.querySelector(".mdi");
      const itemRect = item.getBoundingClientRect();
      const iconRect = icon.getBoundingClientRect();
      const fontSize = parseFloat(getComputedStyle(icon).fontSize);
      return item.classList.contains("sp-selected") &&
        Math.abs(iconRect.width - fontSize / 2) < 1 &&
        itemRect.width - iconRect.width <= 11 &&
        Math.abs(itemRect.left + itemRect.right - iconRect.left - iconRect.right) < 2;
    }), "the selected battery outline hugs the centred glyph");
    await toolbar.getByRole("button", { name: "Edit", exact: true }).click();
    await overlay.locator(".sp-section-title").getByText("Battery level", { exact: true }).waitFor();
    assert.deepEqual(errors, [], "empty and full clock bar errors: " + errors.join(", "));
    console.log(`${testCase.name}: editable clock bar add/edit/duplicate/drag/centring/save failure/reload/title checks passed.`);
  } finally { await context.close(); }
}

async function assertImageLibrarySettings(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  const nativeState = nativeConfigState(testCase.slug);
  nativeState.document.buttons[1] = "light.kitchen;Kitchen;Auto;Auto;;;;;bg_image=library-image";
  let images = [{ id: "library-image", name: "Living room", size: 1024 }];
  let uploadedJpeg;
  let mode = "ready";
  let renameFails = false;
  let uploadFails = false;
  let holdRename = false;
  let releaseRename;
  const requests = [];
  const listRequests = () => requests.filter(request => request === "GET /api/card-images").length;
  try {
    await installRoutes(context, testCase.slug, { nativeState });
    await context.route("**/api/card-images**", async route => {
      const request = route.request();
      const url = new URL(request.url());
      const method = request.method();
      requests.push(`${method} ${url.pathname}`);
      if (method === "GET") {
        if (mode === "error") { await route.fulfill({ status: 503, body: "offline" }); return; }
        await route.fulfill({ contentType: "application/json", body: JSON.stringify({
          available: mode !== "unavailable", requires_usb_flash: mode === "unavailable",
          reference_transactions: true, max_active_backgrounds: 9,
          images: mode === "unavailable" ? [] : images,
        }) });
      } else if (method === "POST" && url.pathname.endsWith("/rename")) {
        if (holdRename) await new Promise(resolve => { releaseRename = resolve; });
        if (renameFails) { await route.fulfill({ status: 503, body: 'Rename failed' }); return; }
        const image = images.find(image => url.pathname.includes('/' + image.id + '/'));
        image.name = new URLSearchParams(request.postData()).get("name").replace(/ +/g, ' ');
        await route.fulfill({ contentType: "application/json", body: JSON.stringify(image) });
      } else if (method === "POST") {
        assert.strictEqual(request.headers()['content-type'], 'image/jpeg');
        uploadedJpeg = request.postDataBuffer();
        assert(uploadedJpeg.length > 0 && uploadedJpeg.length <= 45 * 1024);
        if (uploadFails) { await route.fulfill({ status: 503, body: 'Upload failed' }); return; }
        const image = { id: "uploaded-image", name: "uploaded-image", size: request.postDataBuffer().length };
        images.push(image);
        await route.fulfill({ contentType: "application/json", body: JSON.stringify(image) });
      } else if (method === "DELETE") {
        const id = url.pathname.split('/').pop();
        images = images.filter(image => image.id !== id);
        nativeState.document.buttons[1] = nativeState.document.buttons[1].replace(`bg_image=${id}`, '');
        await route.fulfill({ contentType: "application/json", body: '{}' });
      } else throw new Error(`Unexpected image request: ${method} ${url.pathname}`);
    });
    await context.route("**/card-images/*.jpg", route => route.fulfill({
      contentType: "image/svg+xml", body: fs.readFileSync(path.join(ROOT, "common/assets/cover_art_placeholder.svg")),
    }));
    const page = await context.newPage();
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    await page.getByRole('tab', { name: 'Screen', exact: true }).click();
    const library = page.locator('#sp-image-library');
    const placement = await library.evaluate(card => {
      let section = card.previousElementSibling;
      while (section && !section.classList.contains('sp-settings-status-header')) section = section.previousElementSibling;
      return { previous: card.previousElementSibling.querySelector('h3')?.textContent,
        section: section?.querySelector('.sp-settings-status-title')?.textContent };
    });
    assert.deepStrictEqual(placement, { previous: 'Subpages', section: 'Appearance' });
    assert.strictEqual(await page.locator('#sp-device #sp-image-library').count(), 0);
    await library.locator('.card-header').click();
    await library.getByRole('button', { name: 'Upload', exact: true }).waitFor({ state: 'visible' });
    let row = library.getByRole('group', { name: 'Living room', exact: true });
    const renameButton = row.getByRole('button', { name: 'Rename', exact: true });
    const originalRow = await row.elementHandle();
    const originalRename = await renameButton.elementHandle();
    assert.strictEqual((await renameButton.textContent()).trim(), '', 'Rename is icon-only');
    assert.strictEqual(await renameButton.getAttribute('title'), 'Rename');
    assert.strictEqual(await renameButton.locator('.mdi-pencil').count(), 1);
    assert(await row.getByText('Used by 1 card', { exact: true }).isVisible());
    // Returning from Layout refreshes an already expanded library.
    await page.getByRole('tab', { name: 'Layout', exact: true }).click();
    images.push({ id: 'external-image', name: 'Added in Layout', size: 64 });
    await page.getByRole('tab', { name: 'Screen', exact: true }).click();
    await library.getByRole('group', { name: 'Added in Layout', exact: true }).waitFor();
    images = images.filter(image => image.id !== 'external-image');
    await page.getByRole('tab', { name: 'Layout', exact: true }).click();
    await page.getByRole('tab', { name: 'Screen', exact: true }).click();
    await library.locator('[data-image-id="external-image"]').waitFor({ state: 'detached' });

    await row.scrollIntoViewIfNeeded();
    assert(await row.evaluate((element, original) => element === original, originalRow),
      'refreshing other pictures leaves the original row in place');
    await row.locator('img').evaluate(image => image.decode());
    const decodedThumbnail = await row.locator('img').elementHandle();
    const originalName = await row.locator('.sp-image-library-name').textContent();
    await row.locator('.sp-image-library-name').evaluate(el => { el.textContent = '00000000-1111-4222-8333-444444444444'; });
    const bounds = () => row.evaluate(el => {
      const rect = selector => {
        const { left, right, top, bottom } = el.querySelector(selector).getBoundingClientRect();
        return { left, right, top, bottom };
      };
      const { left, right } = el.getBoundingClientRect();
      return { left, right, info: rect('.sp-image-library-info'), actions: rect('.sp-image-library-actions'),
        overflow: document.documentElement.scrollWidth > window.innerWidth };
    });
    let layout = await bounds();
    assert(layout.actions.left >= layout.info.right, 'wide image rows place controls to the right of the details');
    assert(Math.abs((layout.info.top + layout.info.bottom) - (layout.actions.top + layout.actions.bottom)) < 2,
      'wide image rows vertically centre the controls');
    for (const width of [390, 320]) {
      await page.setViewportSize({ width, height: 900 });
      await row.scrollIntoViewIfNeeded();
      layout = await bounds();
      assert(layout.actions.top >= layout.info.bottom, 'narrow image rows wrap controls below the details');
      assert(layout.actions.left >= layout.left && layout.actions.right <= layout.right, 'wrapped controls remain inside the row');
      assert.strictEqual(layout.overflow, false, 'long image names do not cause horizontal page overflow');
    }
    await page.setViewportSize(testCase.viewport);
    await row.locator('.sp-image-library-name').evaluate((el, name) => { el.textContent = name; }, originalName);
    if (process.env.ESPCONTROL_IMAGE_LIBRARY_SCREENSHOT) {
      await library.screenshot({ path: process.env.ESPCONTROL_IMAGE_LIBRARY_SCREENSHOT, animations: 'disabled', style: '.sp-support-btn{visibility:hidden!important}' });
    }
    await row.getByRole('button', { name: 'Rename', exact: true }).click();
    const renameDialog = page.getByRole('dialog', { name: 'Rename image', exact: true });
    const nameInput = renameDialog.getByRole('textbox', { name: 'Image name', exact: true });
    const saveName = renameDialog.getByRole('button', { name: 'Save', exact: true });
    assert.strictEqual(await nameInput.inputValue(), 'Living room');
    assert(await nameInput.evaluate(el => document.activeElement === el && el.selectionStart === 0 && el.selectionEnd === el.value.length));
    assert(await saveName.isDisabled(), 'unchanged names cannot be saved');
    if (process.env.ESPCONTROL_RENAME_MODAL_SCREENSHOT_DIR) {
      fs.mkdirSync(process.env.ESPCONTROL_RENAME_MODAL_SCREENSHOT_DIR, { recursive: true });
      await page.screenshot({ path: path.join(process.env.ESPCONTROL_RENAME_MODAL_SCREENSHOT_DIR, 'wide.png'), animations: 'disabled' });
    }
    await nameInput.fill('   ');
    assert(await saveName.isDisabled(), 'blank names cannot be saved');
    await nameInput.fill('Cancelled name');
    await nameInput.press('Tab');
    assert(await renameDialog.getByRole('button', { name: 'Cancel', exact: true }).evaluate(el => document.activeElement === el));
    await page.keyboard.press('Shift+Tab');
    assert(await nameInput.evaluate(el => document.activeElement === el));
    await library.getByRole('button', { name: 'Upload', exact: true }).evaluate(el => el.focus());
    assert(await renameDialog.evaluate(el => el.matches(':modal') && el.contains(document.activeElement)), 'background controls are inert while the dialog is open');
    await renameDialog.getByRole('button', { name: 'Cancel', exact: true }).click();
    await renameDialog.waitFor({ state: 'detached' });
    assert.strictEqual(requests.filter(request => request.endsWith('/rename')).length, 0, 'Cancel sends no rename');
    assert(await row.getByRole('button', { name: 'Rename', exact: true }).evaluate(el => document.activeElement === el));
    await row.getByRole('button', { name: 'Rename', exact: true }).click();
    await nameInput.fill('Escape name');
    await page.keyboard.press('Escape');
    await renameDialog.waitFor({ state: 'detached' });
    assert.strictEqual(requests.filter(request => request.endsWith('/rename')).length, 0, 'Escape sends no rename');
    await row.getByRole('button', { name: 'Rename', exact: true }).click();
    for (const width of [390, 320]) {
      await page.setViewportSize({ width, height: 700 });
      assert(await renameDialog.evaluate(el => {
        const rect = el.getBoundingClientRect();
        return rect.left >= 0 && rect.right <= innerWidth && rect.top >= 0 && rect.bottom <= innerHeight && el.scrollWidth <= el.clientWidth;
      }), 'rename modal fits narrow windows');
      if (process.env.ESPCONTROL_RENAME_MODAL_SCREENSHOT_DIR) {
        await page.screenshot({ path: path.join(process.env.ESPCONTROL_RENAME_MODAL_SCREENSHOT_DIR, `${width}.png`), animations: 'disabled' });
      }
    }
    await page.setViewportSize(testCase.viewport);
    const beforeChanges = listRequests();
    await nameInput.fill('Kitchen   picture');
    renameFails = true;
    await saveName.click();
    await renameDialog.getByRole('alert').waitFor({ state: 'visible' });
    assert.strictEqual(await nameInput.inputValue(), 'Kitchen   picture', 'failed rename keeps the entered name');
    assert(await saveName.isEnabled(), 'failed rename can be retried');
    renameFails = false;
    holdRename = true;
    await nameInput.press('Enter');
    await page.waitForFunction(() => document.querySelector('dialog[aria-busy="true"]'));
    assert(await renameDialog.getByRole('button', { name: 'Cancel', exact: true }).isDisabled());
    await page.keyboard.press('Escape');
    assert(await renameDialog.isVisible(), 'in-flight rename stays open');
    const renameRequestCount = requests.filter(request => request.endsWith('/rename')).length;
    await nameInput.press('Enter');
    assert.strictEqual(requests.filter(request => request.endsWith('/rename')).length, renameRequestCount, 'duplicate submits do not send a second rename');
    await waitForNativeState(nativeState, () => typeof releaseRename === 'function', 'rename request started');
    releaseRename();
    holdRename = false;
    await renameDialog.waitFor({ state: 'detached' });
    row = library.getByRole('group', { name: 'Kitchen picture', exact: true });
    await row.waitFor({ state: 'visible' });
    assert.strictEqual(listRequests(), beforeChanges, 'rename uses the returned metadata without reloading the library');
    assert.strictEqual(await row.locator('.sp-image-library-name').getAttribute('title'), 'Kitchen picture',
      'the label and tooltip use the name normalized by the panel');
    assert(await originalRename.evaluate(el => document.activeElement === el), 'save returns focus to the same Rename button');
    assert(nativeState.document.buttons[1].includes('bg_image=library-image'), 'renaming keeps the card reference stable');
    assert(await row.locator('img').evaluate((image, original) => image === original && image.complete, decodedThumbnail),
      'renaming preserves the decoded thumbnail');
    await originalRename.click();
    assert.strictEqual(await nameInput.inputValue(), 'Kitchen picture', 'reused controls open the current name');
    await page.keyboard.press('Escape');
    await renameDialog.waitFor({ state: 'detached' });
    const upload = library.locator('input[type="file"]');
    const file = { name: 'test.png', mimeType: 'image/png', buffer: await page.screenshot() };
    uploadFails = true;
    await upload.setInputFiles(file);
    await library.getByText('Upload failed', { exact: true }).waitFor();
    assert.strictEqual(await library.getByRole('group').count(), 1, 'failed uploads leave existing rows intact');
    uploadFails = false;
    await upload.setInputFiles(file);
    await library.getByRole('group', { name: 'uploaded-image', exact: true }).waitFor({ state: 'visible' });
    assert.strictEqual(listRequests(), beforeChanges, 'upload and retry avoid a second list request');
    assert.strictEqual(await library.locator('.sp-image-library-status').textContent(), '2 images');
    const size = Math.max(...readManifest().devices[testCase.slug].public.resolution.split(' x ').map(Number)) > 480 ? 256 : 200;
    const dimensions = await page.evaluate(async url => {
      const image = new Image();
      image.src = url;
      await image.decode();
      return [image.naturalWidth, image.naturalHeight];
    }, 'data:image/jpeg;base64,' + uploadedJpeg.toString('base64'));
    assert.deepStrictEqual(dimensions, [size, size], 'uploaded JPEG matches the display profile');
    assert(await row.locator('img').evaluate((image, original) => image === original, decodedThumbnail),
      'upload keeps existing decoded thumbnails');
    assert(await originalRow.evaluate(el => el.isConnected) && await originalRename.evaluate(el => el.isConnected),
      'upload keeps existing rows and actions');
    const uploaded = library.locator('[data-image-id="uploaded-image"]');
    const uploadedDelete = await uploaded.getByRole('button', { name: 'Delete image' }).elementHandle();
    images[1].name = 'Changed elsewhere';
    images.reverse();
    await library.locator('.card-header').click();
    await library.locator('.card-header').click();
    await library.getByRole('group', { name: 'Changed elsewhere', exact: true }).waitFor();
    assert.strictEqual(listRequests(), beforeChanges + 1, 'reopening fetches changes from other editors');
    assert.deepStrictEqual(await library.locator('.sp-image-library-name').allTextContents(),
      ['Changed elsewhere', 'Kitchen picture'], 'refreshed rows follow the panel order');
    assert(await uploadedDelete.evaluate(el => el.isConnected), 'reordering keeps the same delete action');
    await originalRow.dispose();
    await originalRename.dispose();
    await decodedThumbnail.dispose();
    assert(nativeState.document.buttons[1].includes('bg_image=library-image'), 'library uploads do not reassign existing cards');
    await row.getByRole('button', { name: 'Delete image', exact: true }).waitFor({ state: 'visible' });
    page.once('dialog', dialog => dialog.dismiss());
    await row.getByRole('button', { name: 'Delete image', exact: true }).click();
    assert.strictEqual(requests.filter(request => request.startsWith('DELETE')).length, 0, 'cancel preserves the image');
    page.once('dialog', dialog => {
      assert(dialog.message().includes('1 card'));
      return dialog.accept();
    });
    await row.getByRole('button', { name: 'Delete image', exact: true }).click();
    await library.locator('[data-image-id="library-image"]').waitFor({ state: 'detached' });
    assert(!nativeState.document.buttons[1].includes('bg_image='), 'safe deletion clears saved card references');
    await uploaded.getByRole('button', { name: 'Delete image', exact: true }).waitFor({ state: 'visible' });
    page.once('dialog', dialog => {
      assert.strictEqual(dialog.message(), 'Delete Changed elsewhere?', 'reused actions confirm the current name');
      return dialog.accept();
    });
    await uploadedDelete.click();
    await uploadedDelete.dispose();
    await library.getByText('No images uploaded yet.', { exact: true }).waitFor({ state: 'visible' });
    await library.getByRole('button', { name: 'Upload', exact: true }).waitFor({ state: 'visible' });
    mode = 'error';
    await library.locator('.card-header').click();
    await library.locator('.card-header').click();
    await library.getByRole('button', { name: 'Retry', exact: true }).waitFor({ state: 'visible' });
    assert.strictEqual(await library.getByRole('button', { name: 'Upload', exact: true }).count(), 0);
    mode = 'ready';
    await library.getByRole('button', { name: 'Retry', exact: true }).click();
    await library.getByRole('button', { name: 'Upload', exact: true }).waitFor({ state: 'visible' });
    mode = 'unavailable';
    await library.locator('.card-header').click();
    await library.locator('.card-header').click();
    await library.getByRole('link', { name: 'Image setup guide', exact: true }).waitFor({ state: 'visible' });
    assert.strictEqual(await library.locator('.sp-image-library').getByRole('button').count(), 0,
      'unavailable storage hides management actions but keeps the section toggle');
    assert.deepStrictEqual(errors, []);
    console.log('Image Library passed: Screen/Appearance placement, upload, rename, safe delete/cancel, empty state, retry and unavailable storage.');
  } finally { await context.close(); }
}

async function assertCardBackgroundTabs(browser, testCase) {
  for (const subpage of [false, true]) {
    const context = await browser.newContext({ viewport: testCase.viewport });
    const nativeState = nativeConfigState(testCase.slug);
    const fields = ["light.kitchen", "Kitchen", "Lightbulb", "Lightbulb", "", "", "", "",
      "bg_image=test-image,card_off_color=3F51B5"];
    if (subpage) nativeState.document.subpages[3] = "B,1|" + fields.join(":");
    else {
      nativeState.document.buttons[1] = fields.join(";");
      nativeState.document.buttons[2] = "sensor.room;Room;Auto;Auto;sensor.room;;sensor;0";
    }
    const saved = () => subpage ? nativeState.document.subpages[3] : nativeState.document.buttons[1];
    try {
      await installRoutes(context, testCase.slug, { nativeState });
      const library = [{ id: "test-image", name: "Living room", size: 4 }];
      let releaseUpload, releaseDelete;
      let listRequests = 0;
      await context.route("**/api/card-images/test-image", async route => {
        assert.strictEqual(route.request().method(), "DELETE");
        const succeed = await new Promise(resolve => { releaseDelete = resolve; });
        if (!succeed) return route.fulfill({ status: 503, body: "Delete failed" });
        library.shift();
        const cleared = saved().replace(/bg_image=test-image,?/, "");
        if (subpage) nativeState.document.subpages[3] = cleared;
        else nativeState.document.buttons[1] = cleared;
        await route.fulfill({ contentType: "application/json", body: "{}" });
      });
      await context.route("**/api/card-images", async route => {
        if (route.request().method() === "POST") {
          await new Promise(resolve => { releaseUpload = resolve; });
          const id = library.some(item => item.id === "slow-upload") ? "rebuilt-upload" : "slow-upload";
          const item = { id, name: "New background", size: route.request().postDataBuffer().length };
          library.push(item);
          await route.fulfill({ contentType: "application/json", body: JSON.stringify(item) });
          return;
        }
        listRequests++;
        await route.fulfill({ contentType: "application/json",
          body: JSON.stringify({ available: true, reference_transactions: true, max_active_backgrounds: 9, images: library }) });
      });
      const page = await context.newPage();
      const errors = [];
      page.on("pageerror", error => errors.push(error.message));
      await page.addInitScript(() => { window.__ESPCONTROL_TEST_HOOKS__ = {}; });
      await installFakeEventSource(page);
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
      await page.waitForSelector("#sp-app");
      await seedNativeDocument(page, nativeState);
      assert.strictEqual(await page.evaluate(({ subpage, config }) => {
        const codec = window.__ESPCONTROL_TEST_HOOKS__.config;
        return subpage ? codec.subpageConfigNeedsMigration(config) : codec.buttonConfigNeedsMigration(config);
      }, { subpage, config: saved() }), false, "a saved picture with a fallback colour requires no migration write");
      assert.strictEqual(listRequests, 0, "editor startup leaves the image library closed");
      if (subpage) await page.locator('.sp-main [data-slot="3"] .sp-subpage-badge').click();
      const card = page.locator('.sp-main [data-slot="1"]');
      const colourMenu = page.locator('.sp-ctx-menu').getByRole("button", { name: "Change Colour", exact: true });
      const background = page.getByRole("button", { name: "Background", exact: true });
      const open = async (target = card) => {
        await target.click({ button: "right" });
        await page.locator(".sp-ctx-menu").getByText("Edit Card", { exact: true }).click();
        await background.click();
      };
      const tabs = page.getByRole("tablist", { name: "Card background", exact: true });
      const colour = tabs.getByRole("tab", { name: "Colour", exact: true });
      const image = tabs.getByRole("tab", { name: "Image", exact: true });
      const palette = page.locator('.sp-card-color-editor');
      const images = page.locator('.sp-card-bg-field');
      const reset = page.getByRole("button", { name: "Reset colours to defaults", exact: true });
      if (!subpage) {
        await open(page.locator('.sp-main [data-slot="2"]'));
        assert.strictEqual(await colour.getAttribute("aria-selected"), "true");
        assert.strictEqual(listRequests, 0, "editing a plain card leaves the image library unloaded");
        assert.strictEqual(await images.locator("option").count(), 0);
        await colour.press("End");
        await images.locator('option[value="test-image"]').waitFor({ state: "attached" });
        assert.strictEqual(listRequests, 1, "keyboard selection loads the library once");
        await background.click();
        const label = page.locator("#sp-inp-label");
        if (!(await label.isVisible()))
          await page.getByRole("button", { name: "Card Settings", exact: true }).click();
        await label.fill("Updated caption");
        await background.click();
        assert.strictEqual(await images.locator(".sp-card-bg-preview-title").textContent(), "Updated caption");
        assert.strictEqual(listRequests, 1, "reopening uses the loaded options");
        await page.getByRole("button", { name: "Close settings", exact: true }).click();
      }
      await card.click({ button: "right" });
      assert.strictEqual(await colourMenu.count(), 0, "image-backed cards hide the right-click colour picker");
      await page.keyboard.press("Escape");
      await open();
      assert.deepStrictEqual(await tabs.getByRole("tab").allTextContents(), ["Colour", "Image"]);
      assert.strictEqual(await image.getAttribute("aria-selected"), "true", "saved image opens its own tab");
      assert.strictEqual(await images.count(), 1, "the editor has only one background picker");
      assert(await images.isVisible());
      assert.strictEqual(await images.getByRole("button", { name: "Rename", exact: true }).count(), 0);
      await images.getByRole("button", { name: "Upload", exact: true }).waitFor({ state: "visible" });
      assert.strictEqual(listRequests, 1, "opening a saved background directly loads or reuses the library");
      assert(await images.getByRole("button", { name: "Delete image", exact: true }).isVisible());
      const colourOf = locator => locator.evaluate(element => getComputedStyle(element).backgroundColor);
      assert.strictEqual(await colourOf(images.getByRole("button", { name: "Upload", exact: true })),
        await colourOf(page.getByRole("button", { name: "Save", exact: true })), "Upload uses the primary button colour");
      assert.strictEqual(await colourOf(images.getByRole("button", { name: "Delete image", exact: true })),
        await colourOf(page.locator('.sp-btn-row--save .sp-delete-btn')), "image deletion uses the secondary button colour");
      assert.strictEqual(await palette.isVisible(), false);
      assert.strictEqual(await reset.isVisible(), false);
      await colour.click();
      assert(await palette.isVisible());
      assert(await reset.isVisible());
      assert.strictEqual(await images.isVisible(), false);
      assert(saved().includes("test-image"), "switching tabs only changes the editor draft");
      await page.getByRole("button", { name: "Close settings", exact: true }).click();
      await open();
      assert.strictEqual(await image.getAttribute("aria-selected"), "true", "cancel preserves the image assignment");
      await colour.click();
      await page.getByRole("button", { name: "Save", exact: true }).click();
      await page.waitForSelector('.sp-settings-overlay.sp-visible', { state: "hidden" });
      await waitForNativeState(nativeState, () => !saved().includes("test-image"), "Colour removes only the saved image assignment");
      assert(saved().includes("3F51B5"), "the existing colour survives switching modes");
      await card.click({ button: "right" });
      assert(await colourMenu.isVisible(), "solid backgrounds retain the right-click colour picker");
      await page.keyboard.press("Escape");
      await open();
      assert.strictEqual(await colour.getAttribute("aria-selected"), "true");
      if (!subpage && process.env.ESPCONTROL_BACKGROUND_SCREENSHOT_DIR) {
        fs.mkdirSync(process.env.ESPCONTROL_BACKGROUND_SCREENSHOT_DIR, { recursive: true });
        await page.locator('.sp-settings-modal').screenshot({ animations: "disabled", path: path.join(process.env.ESPCONTROL_BACKGROUND_SCREENSHOT_DIR, "colour.png") });
      }
      await image.click();
      assert.strictEqual(await palette.isVisible(), false);
      assert.strictEqual(await reset.isVisible(), false);
      assert.strictEqual(await images.getByRole("button", { name: "Delete image", exact: true }).count(), 0,
        "the delete action is hidden when no image is selected");
      assert.deepStrictEqual(await images.getByRole("button").allTextContents(), ["Upload"]);
      const neighbour = await page.locator(subpage ? '.sp-main [data-slot="-2"]' : '.sp-main [data-slot="2"]').elementHandle();
      await images.getByRole("combobox").selectOption("test-image");
      assert(await card.evaluate(element => element.classList.contains("sp-btn-has-bg")), "the edited card previews the image immediately");
      assert(await neighbour.evaluate(element => element.isConnected), "choosing an image keeps other preview cards mounted");
      await neighbour.dispose();
      if (!subpage && process.env.ESPCONTROL_BACKGROUND_SCREENSHOT_DIR) {
        await page.locator('.sp-settings-modal').screenshot({ animations: "disabled", path: path.join(process.env.ESPCONTROL_BACKGROUND_SCREENSHOT_DIR, "image.png") });
      }
      await page.getByRole("button", { name: "Save", exact: true }).click();
      await page.waitForSelector('.sp-settings-overlay.sp-visible', { state: "hidden" });
      await waitForNativeState(nativeState, () => saved().includes("test-image"), "image selection survives saving");
      await card.click({ button: "right" });
      assert.strictEqual(await colourMenu.count(), 0);
      await page.keyboard.press("Escape");
      await open();
      await image.focus();
      await page.keyboard.press("Home");
      assert.strictEqual(await colour.getAttribute("aria-selected"), "true", "tabs support keyboard selection");
      assert(await palette.isVisible());
      await page.getByRole("button", { name: "Close settings", exact: true }).click();
      await open();
      await images.locator('input[type="file"]').setInputFiles({
        name: "slow.png", mimeType: "image/png", buffer: await page.screenshot(),
      });
      await waitForNativeState(nativeState, () => !!releaseUpload, "upload started");
      const save = page.getByRole("button", { name: "Save", exact: true });
      if (subpage) await colour.click();
      await save.click();
      assert(await save.isDisabled(), "Save waits for the current upload");
      assert(saved().includes("test-image"), "no early layout write");
      const beforeUploadResponse = listRequests;
      releaseUpload();
      await page.waitForSelector('.sp-settings-overlay.sp-visible', { state: "hidden" });
      await waitForNativeState(nativeState, () => subpage ? !saved().includes("bg_image=") : saved().includes("slow-upload"),
        "slow upload respects the latest background selection");
      assert.strictEqual(listRequests, beforeUploadResponse, "Save uses the upload response without a library round trip");
      await open();
      await image.click();
      await images.locator('option[value="slow-upload"]').waitFor({ state: "attached" });
      await images.getByRole("combobox").selectOption("test-image");
      await save.click();
      await page.waitForSelector('.sp-settings-overlay.sp-visible', { state: "hidden" });
      await waitForNativeState(nativeState, () => saved().includes("test-image"), "picture ready for deletion");
      await open();
      for (const succeed of [false, true]) {
        releaseDelete = undefined;
        const before = nativeState.puts.length;
        page.once("dialog", dialog => dialog.accept());
        await images.getByRole("button", { name: "Delete image", exact: true }).click();
        await waitForNativeState(nativeState, () => !!releaseDelete, "delete started");
        const blocked = await save.isDisabled();
        releaseDelete(succeed);
        assert(blocked, "Save must be unavailable during a pending deletion");
        await page.waitForFunction(() => document.querySelector(".sp-save-btn:enabled"));
        assert.strictEqual(nativeState.puts.length, before, "no early layout write during deletion");
        assert.strictEqual(saved().includes("test-image"), !succeed, "the transaction owns the saved reference");
      }
      await save.click();
      await page.waitForSelector('.sp-settings-overlay.sp-visible', { state: "hidden" });
      assert(!saved().includes("test-image"), "Save cannot restore the deleted background");
      if (!subpage) {
        // Changing Source recreates the controls while keeping this sensor draft.
        await page.locator('.sp-main [data-slot="2"]').click({ button: "right" });
        await page.locator(".sp-ctx-menu").getByText("Edit Card", { exact: true }).click();
        await page.getByRole("button", { name: "Background", exact: true }).click();
        await image.click();
        const originalField = await images.elementHandle();
        releaseUpload = undefined;
        await images.getByRole("button", { name: "Upload", exact: true }).waitFor();
        await images.locator('input[type="file"]').setInputFiles({
          name: "sensor.png", mimeType: "image/png", buffer: await page.screenshot(),
        });
        await waitForNativeState(nativeState, () => !!releaseUpload, "sensor upload started");
        await page.getByRole("button", { name: "Card Settings", exact: true }).click();
        await page.getByRole("button", { name: "Local Sensor", exact: true }).click();
        assert(!await originalField.evaluate(field => field.isConnected));
        await originalField.dispose();
        await page.getByRole("button", { name: "Background", exact: true }).click();
        await image.click();
        releaseUpload();
        await images.locator('option[value="rebuilt-upload"]').waitFor({ state: "attached", timeout: 5000 });
        assert.strictEqual(await images.getByRole("combobox").inputValue(), "rebuilt-upload");
        await page.getByRole("button", { name: "Card Settings", exact: true }).click();
        await page.getByRole("button", { name: "Home Assistant", exact: true }).click();
        await page.getByRole("button", { name: "Card Settings", exact: true }).click();
        await page.locator("#sp-inp-sensor").fill("sensor.room");
        await save.click();
        await waitForNativeState(nativeState, () => nativeState.document.buttons[2].includes("rebuilt-upload"),
          "the saved sensor uses the upload that finished after an editor rebuild");

        await page.route("**/api/card-images", route => {
          listRequests++;
          return route.fulfill({ status: 404, body: "Not found" });
        });
        const beforeBackup = listRequests;
        await page.reload();
        await page.waitForSelector("#sp-app");
        await openBackupControls(page);
        await page.locator("#sp-device").getByRole("link", { name: "Image setup guide", exact: true }).waitFor();
        assert.strictEqual(listRequests, beforeBackup + 1, "opening Backup checks image storage on older panels");
      }
      assert.deepStrictEqual(errors, [], "background tabs have no browser errors");
    } finally { await context.close(); }
  }
  console.log("Background tabs passed: Colour/Image visibility, draft cancellation, persistence, keyboard navigation and context menus on home and subpages.");
}

async function assertAllImageCardText(browser, testCase) {
  const inventory = JSON.parse(fs.readFileSync(path.join(ROOT, 'common/config/card_runtime_inventory.json'), 'utf8'));
  const { cardBackgroundSupported } = loadTypeScriptModule(path.join(ROOT, 'src/webserver/application/config_option_core.ts'));
  const cases = Object.entries(inventory.types).flatMap(([type, spec]) => spec.modes.map(mode =>
    ({ name: `${type || 'toggle'}/${mode.name}`, config: { type, ...mode.config } })))
    .filter(item => cardBackgroundSupported(item.config));
  for (const precision of ['progress', 'play_pause']) {
    cases.push({ name: 'media/now_playing/' + precision,
      config: { type: 'media', entity: 'media_player.example', sensor: 'now_playing', precision } });
  }
  const context = await browser.newContext({ viewport: testCase.viewport });
  const nativeState = nativeConfigState(testCase.slug);
  const fields = ['entity', 'label', 'icon', 'icon_on', 'sensor', 'unit', 'type', 'precision', 'options'];
  try {
    await installRoutes(context, testCase.slug, { nativeState });
    const page = await context.newPage();
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    await installFakeEventSource(page);
    const batchSize = Math.min(4, Math.floor(testCase.slots / 2));
    const sliderTypes = new Set(['light_brightness', 'fan_speed', 'cover', 'slider', 'light_temperature']);
    for (let start = 0; start < cases.length; start += batchSize) {
      const batch = cases.slice(start, start + batchSize);
      nativeState.document.buttons = {};
      nativeState.document.settings.button_order = Array.from({ length: batchSize * 2 }, (_, i) => i + 1).join(',');
      batch.forEach((item, index) => {
        for (const image of [true, false]) {
          const config = { label: 'Example', icon: 'Auto', icon_on: 'Auto', ...item.config };
          // White on both sides needs no contrast split on a solid card. With
          // a picture, the unfilled part must still have a white foreground.
          const fill = sliderTypes.has(config.type) ? 'card_active_color=custom,card_on_color=FFFFFF' : '';
          config.options = [config.options, 'card_off_color=FFFFFF', fill, image ? 'bg_image=test-image' : ''].filter(Boolean).join(',');
          nativeState.document.buttons[index * 2 + (image ? 1 : 2)] = fields.map(key => config[key] || '').join(';');
        }
      });
      await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
      await page.waitForFunction(() => window.__eventSources?.length > 0);
      await seedNativeDocument(page, nativeState);
      // Native state can replace the preview during layout. Take a single
      // snapshot of all pairs once the requested batch is visible.
      const snapshot = await page.waitForFunction(count => {
        const result = [];
        for (let slot = 1; slot <= count; slot++) {
          const card = document.querySelector(`.sp-main [data-slot="${slot}"]`);
          if (!card?.getClientRects().length) return false;
          const nodes = card.querySelectorAll('.sp-btn-icon,.sp-btn-label,.sp-card-sublabel,.sp-sensor-badge,.sp-subpage-badge,.sp-sensor-value,.sp-sensor-unit,.sp-weather-day>span,.sp-media-now-title,.sp-media-now-artist');
          const styles = Array.from(nodes).filter(el => el.getClientRects().length).map(el => {
            const css = getComputedStyle(el);
            return { className: el.className, color: css.color, opacity: css.opacity, shadow: css.textShadow,
              gradient: css.backgroundImage, clip: css.backgroundClip };
          });
          const track = card.querySelector('.sp-slider-preview');
          const slider = card.querySelector('.sp-slider-fill');
          result.push({ hasImage: card.classList.contains('sp-btn-has-bg'), styles,
            track: track && getComputedStyle(track).backgroundColor,
            fill: slider && getComputedStyle(slider).backgroundColor });
        }
        return result;
      }, batch.length * 2);
      const cards = await snapshot.jsonValue();
      await snapshot.dispose();
      for (const [index, item] of batch.entries()) {
        for (const image of [true, false]) {
          const { hasImage, styles, fill, track } = cards[index * 2 + (image ? 0 : 1)];
          const splitText = fill && sliderTypes.has(item.config.type);
          assert.strictEqual(hasImage, image, item.name);
          assert(styles.length, item.name + ' renders card text');
          if (item.name === 'vacuum/status' || item.name === 'slider/numeric')
            assert(styles.some(style => style.className.includes('sp-card-sublabel')), item.name + ' shows supporting text');
          if (item.name === 'slider/numeric' || item.name === 'cover/position')
            assert.strictEqual(fill, 'rgb(255, 255, 255)', item.name + ' shows a white slider fill');
          if (item.name === 'media/position' || item.name.startsWith('media/now_playing/')) {
            assert.strictEqual(track, image ? 'rgba(0, 0, 0, 0)' : 'rgb(255, 255, 255)', item.name + ' preserves the card background');
            assert.strictEqual(fill, item.config.precision === 'play_pause' ? null : 'rgb(179, 179, 179)', item.name + ' preserves progress');
          }
          for (const style of styles) {
            if (image) {
              if (splitText) {
                const colours = ['rgb(255, 255, 255)', 'rgb(33, 33, 33)'];
                if (item.config.type === 'cover') colours.reverse();
                assert.strictEqual(style.clip, 'text', item.name + ' ' + style.className);
                assert.strictEqual(style.color, 'rgba(0, 0, 0, 0)', item.name + ' reveals the gradient');
                assert.deepStrictEqual(style.gradient.match(/rgb\([^)]+\)/g), colours, item.name + ' contrasts on both sides of the fill');
              } else assert.strictEqual(style.color, 'rgb(255, 255, 255)', item.name + ' ' + style.className);
              assert.strictEqual(style.opacity, '1', item.name + ' ' + style.className);
              const shadowLayers = style.shadow.match(/rgba?\(/g) || [];
              assert.strictEqual(shadowLayers.length, 3, item.name + ' ' + style.className);
            } else {
              assert.strictEqual(style.shadow, 'none', item.name + ' preserves solid-card styling');
              if (splitText) assert.strictEqual(style.gradient, 'none', item.name + ' needs no contrast split on a white card');
            }
          }
        }
      }
    }
    assert.deepStrictEqual(errors, []);
    console.log(`All image card text passed: ${cases.length} cases, including media controls and paired solid backgrounds.`);
  } finally { await context.close(); }
}

async function assertForecastImageText(browser, testCase) {
  const context = await browser.newContext({ viewport: testCase.viewport });
  const nativeState = nativeConfigState(testCase.slug);
  for (let slot = 1; slot <= 4; slot++) {
    nativeState.document.buttons[slot] = 'weather.home;;Auto;Auto;;;weather;' +
      (slot <= 2 ? 'today' : 'daily') + ';' + (slot % 2 ? 'bg_image=test-image' : '');
  }
  try {
    await installRoutes(context, testCase.slug, { nativeState });
    const page = await context.newPage();
    await installFakeEventSource(page);
    await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`);
    await page.waitForFunction(() => window.__eventSources?.length > 0);
    await seedNativeDocument(page, nativeState);
    for (let slot = 1; slot <= 4; slot++) {
      const selector = `.sp-main [data-slot="${slot}"].sp-weather-daily-card`;
      const image = slot % 2 === 1;
      // The first live update can replace a forecast between locating it and
      // reading its styles. Sample the attached card and both labels together.
      const result = await page.waitForFunction(selector => {
        const card = document.querySelector(selector);
        const day = card?.querySelector('.sp-weather-day');
        if (!day?.children[1] || !day.querySelector('.sp-weather-temperature-high')) return false;
        const temperature = getComputedStyle(day.querySelector('.sp-weather-temperature-high'));
        const date = getComputedStyle(day.children[1]);
        return { image: card.classList.contains('sp-btn-has-bg'), opacity: temperature.opacity, color: temperature.color,
          dateColor: date.color, shadow: date.textShadow, temperatureShadow: temperature.textShadow };
      }, selector);
      const style = await result.jsonValue();
      await result.dispose();
      assert.strictEqual(style.image, image);
      assert.strictEqual(style.opacity, image ? '1' : '0.7');
      if (image) {
        assert.strictEqual(style.color, 'rgb(255, 255, 255)');
        assert.strictEqual(style.dateColor, style.color);
        assert.notStrictEqual(style.shadow, 'none');
        assert.strictEqual(style.temperatureShadow, style.shadow);
      } else assert.strictEqual(style.shadow, 'none');
    }
    console.log('Forecast image text passed: solid temperature opacity and shadows on both lines, with muted solid-card text preserved.');
  } finally { await context.close(); }
}

(async function main() {
  const browser = await (process.env.ESPCONTROL_BROWSER_ENGINE === "webkit" ? webkit : chromium).launch();
  const acceptanceOnly = process.env.ESPCONTROL_BROWSER_ACCEPTANCE_ONLY === "1";
  try {
    if (process.env.ESPCONTROL_ENTITY_PICKER_ONLY === "1") {
      const testCase = ACTIVE_CASES.find(testCase => testCase.exerciseInteractions) || ACTIVE_CASES[0];
      await assertEntityPickerSavesIds(browser, testCase);
      await assertConfiguratorEfficiency(browser, testCase);
      console.log("Entity picker saves IDs, displays entity and device names, and loads all pages automatically.");
      return;
    }
    if (process.env.ESPCONTROL_GPIO_ONLY === "1") {
      await assertGpioRelaySettings(browser);
      return;
    }
    if (process.env.ESPCONTROL_FIRMWARE_CHANNEL_ONLY === "1") {
      await assertFirmwareReleaseChannel(browser);
      return;
    }
    if (process.env.ESPCONTROL_CLOCK_BAR_BACKUP_ONLY === "1") {
      await assertClockBarBackupDiscovery(browser);
      return;
    }
    if (process.env.ESPCONTROL_PREVIEW_SCALE_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertDevicePreviewScale(browser, testCase);
      console.log(`Device preview scales match ${ACTIVE_CASES.length} panel profiles.`);
      return;
    }
    if (process.env.ESPCONTROL_ACTION_COLOURS_ONLY === "1") {
      await assertActionConditionalColours(browser);
      return;
    }
    if (process.env.ESPCONTROL_SENSOR_THRESHOLDS_ONLY === "1") {
      await assertSensorThresholdColours(browser);
      await assertAdvancedSensorColours(browser);
      await assertExtendedSensorColours(browser);
      return;
    }
    if (process.env.ESPCONTROL_FLIGHTS_PREVIEW_ONLY === "1") {
      await assertFlightsPreviewLayout(browser);
      return;
    }
    if (process.env.ESPCONTROL_NATIVE_LAYOUT_ONLY === "1") {
      await assertAiLayoutAccessSettings(browser, ACTIVE_CASES[0]);
      for (const testCase of ACTIVE_CASES) await assertNativeLayoutStartup(browser, testCase);
      console.log(`Native layout startup and retry passed for ${ACTIVE_CASES.length} generated layouts.`);
      return;
    }
    if (process.env.ESPCONTROL_CONTEXT_COLOUR_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertContextColourPicker(browser, testCase);
      console.log(`Drag selection and context colour checks passed for ${ACTIVE_CASES.length} layouts, native and legacy saves.`);
      return;
    }
    if (process.env.ESPCONTROL_CLOCK_BAR_ONLY === "1") {
      await assertClockBarDate(browser, ACTIVE_CASES[0]);
      for (const testCase of ACTIVE_CASES) {
        const context = await browser.newContext({ viewport: testCase.viewport });
        await installRoutes(context, testCase.slug);
        const page = await context.newPage();
        const posts = [];
        page.on("request", request => {
          if (request.method() === "POST") posts.push(postRecord(request.url()));
        });
        await installFakeEventSource(page);
        try {
          await page.goto("http://espcontrol.test/" + testCase.slug + "?events=1", { waitUntil: "domcontentloaded" });
          await page.waitForSelector("#sp-app");
          await page.waitForFunction(() => window.__eventSources?.length > 0);
          await page.evaluate(events => window.__seedEspState(events), seededEvents());
          await assertClockBarEditorSmoke(page, posts, testCase.name);
        } finally { await context.close(); }
      }
      await assertClockBarLivePreview(browser, ACTIVE_CASES[0]);
      for (const slug of ["guition-esp32-p4-jc1060p470-v2", "guition-esp32-p4-jc8012p4a1-v3"])
        await assertCompactClockBarReadingsFit(browser, slug);
      await assertClockBarSelectionDiscovery(browser);
      await assertClockBarBackupDiscovery(browser);
      for (const testCase of ACTIVE_CASES) await assertEditableClockBar(browser, testCase);
      console.log("Clock bar editor checks passed.");
      return;
    }
    if (process.env.ESPCONTROL_SENSOR_VALUE_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertSensorValueScreensaver(browser, testCase);
      console.log(`Sensor value screensaver browser checks passed for ${ACTIVE_CASES.length} layouts.`);
      return;
    }
    await assertAllImageCardText(browser, ACTIVE_CASES[0]);
    if (process.env.ESPCONTROL_IMAGE_TEXT_ONLY === "1") return;
    await assertForecastImageText(browser, ACTIVE_CASES[0]);
    if (process.env.ESPCONTROL_FORECAST_IMAGE_ONLY === "1") return;
    if (process.env.ESPCONTROL_PIN_ONLY === "1") {
      await assertScreensaverPinSettings(browser);
      console.log("PIN settings browser checks passed.");
      return;
    }
    if (process.env.ESPCONTROL_FORECAST_PERIOD_ONLY === "1") {
      await assertForecastOrderPreviews(browser);
      await assertS3ForecastEditorLayout(browser);
      await assertWeatherReadingEditors(browser);
      return;
    }
    if (process.env.ESPCONTROL_WEATHER_READINGS_ONLY === "1") {
      await assertWeatherReadingEditors(browser);
      await assertRainfallEditor(browser);
      return;
    }
    await assertGpioRelaySettings(browser);
    await assertSubpageChevronSetting(browser);
    await assertSensorSubpageEditor(browser);
    if (process.env.ESPCONTROL_SENSOR_SUBPAGE_ONLY === "1") return;
    await assertImageLibrarySettings(browser, ACTIVE_CASES[0]);
    if (process.env.ESPCONTROL_IMAGE_LIBRARY_ONLY === "1") return;
    await assertCardBackgroundTabs(browser, ACTIVE_CASES[0]);
    if (process.env.ESPCONTROL_BACKGROUND_ONLY === "1") return;
    await assertWindSensorEditor(browser);
    if (process.env.ESPCONTROL_WIND_ONLY === "1") return;
    if (process.env.ESPCONTROL_RAINFALL_ONLY === "1") { await assertRainfallEditor(browser); return; }
    if (process.env.ESPCONTROL_NESTED_BACKUPS_ONLY === "1") {
      for(const testCase of nestedEditorCases()) await assertNestedBackup(browser,testCase);
      return;
    }
    if (process.env.ESPCONTROL_CARD_TRANSFER_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) {
        const context=await browser.newContext({viewport:testCase.viewport}); await installRoutes(context,testCase.slug);
        const page=await context.newPage(), posts=[], errors=[];
        page.on("pageerror",error=>errors.push(error.message));
        page.on("request",request=>{if(request.method()==="POST" && new URL(request.url()).hostname==="espcontrol.test") posts.push(postRecord(request.url()));});
        await installFakeEventSource(page);
        try {
          await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`,{waitUntil:"domcontentloaded"});
          await page.waitForFunction(()=>window.__eventSources?.length>0);
          await page.evaluate(events=>window.__seedEspState(events),seededEvents().map(event=>event.id==="text-button_order"?{...event,state:"1"}:event));
          await assertCardTransferSmoke(page,posts,testCase.name);
          assert.deepStrictEqual(errors,[],"legacy transfers have no script errors");
          console.log(`${testCase.slug}: existing legacy card-transfer journey passed`);
        } finally {await context.close();}
      }
      return;
    }
    if (process.env.ESPCONTROL_RETAINED_TRANSFER_ONLY === "1") {
      for(const testCase of nestedEditorCases().filter(candidate=>ACTIVE_CASES.some(active=>active.slug===candidate.slug))) await assertRetainedNativeCardTransfers(browser,testCase);
      return;
    }
    if (process.env.ESPCONTROL_NESTED_PAGES_ONLY === "1") {
      for(const testCase of nestedEditorCases())
        { await assertNestedPageEditor(browser,testCase); await assertRetainedNativeCardTransfers(browser,testCase); await assertNestedWriterLimits(browser,testCase); await assertNestedDurableByteLimit(browser,testCase); }
      return;
    }
    if (process.env.ESPCONTROL_BACKUP_ADMISSION_ONLY === "1") {
      await assertRetainedBackupAdmission(browser, ACTIVE_CASES.find(testCase => testCase.slug === "guition-esp32-s3-4848s040") || ACTIVE_CASES[0]);
      console.log("Retained backup browser admission checks passed for missing/false/malformed/current-v1/current-v2/legacy capabilities.");
      return;
    }
    if (process.env.ESPCONTROL_NATIVE_V2_ONLY === "1") {
      const representatives = ACTIVE_CASES.filter(testCase => new Set([
        "guition-esp32-s3-4848s040", "guition-esp32-p4-jc4880p443",
        "guition-esp32-p4-jc1060p470", "guition-esp32-p4-jc8012p4a1-v3",
      ]).has(testCase.slug));
      assert(representatives.length > 0, "v2 browser checks require a representative supported profile");
      await assertRetainedBackupAdmission(browser, representatives.find(testCase => testCase.slug === "guition-esp32-s3-4848s040") || representatives[0]);
      for (const testCase of representatives) {
        await assertNativeProfileJourney(browser, testCase, [1, 2]);
        await assertNativeBackupPreservation(browser, testCase, [1, 2]);
      }
      await assertNativeProfileJourney(browser, representatives.find(testCase => testCase.slug === "guition-esp32-s3-4848s040") || representatives[0], [1]);
      console.log(`Negotiated v2 editing/restore and exact v1 backup checks passed for ${representatives.length} representative layouts, plus a v1-only firmware journey.`);
      return;
    }
    if (process.env.ESPCONTROL_BACKUP_SNAPSHOT_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertNativeBackupPreservation(browser, testCase);
      await assertNamingOfflineBackups(browser);
      console.log(`Backup snapshot browser checks passed for ${ACTIVE_CASES.length} layouts and older firmware.`);
      return;
    }
    if (process.env.ESPCONTROL_CAMERA_DIMMING_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertCameraScreensaverDimming(browser, testCase);
      console.log(`Camera dimming browser checks passed for ${ACTIVE_CASES.length} layouts.`);
      return;
    }
    if (process.env.ESPCONTROL_SUBPAGE_BACK_ONLY === "1" || process.env.ESPCONTROL_CARD_NAMES_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) {
        const nativeState = nativeConfigState(testCase.slug);
        const context = await browser.newContext({ viewport: testCase.viewport });
        await installRoutes(context, testCase.slug, { nativeState });
        const page = await context.newPage();
        await installFakeEventSource(page);
        try {
          await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
          await page.waitForSelector("#sp-app");
          await page.waitForFunction(() => window.__eventSources?.length > 0);
          await seedNativeDocument(page, nativeState);
          if (process.env.ESPCONTROL_CARD_NAMES_ONLY === "1") await assertInlineCardNames(page, nativeState, testCase.name);
          else await assertSubpageTitleTypography(page, testCase.name, nativeState);
        } finally { await context.close(); }
      }
      console.log(`Card title browser checks passed for ${ACTIVE_CASES.length} layouts.`);
      return;
    }
    if (process.env.ESPCONTROL_ACTIVE_COLOUR_ONLY === "1") {
      const testCase = ACTIVE_CASES.find(item => item.exerciseInteractions) || ACTIVE_CASES[0];
      const context = await browser.newContext({ viewport: testCase.viewport });
      await installRoutes(context, testCase.slug);
      const page = await context.newPage();
      const posts = [];
      page.on("request", request => {
        if (request.method() === "POST") posts.push(postRecord(request.url()));
      });
      await installFakeEventSource(page);
      try {
        await page.goto(`http://espcontrol.test/${testCase.slug}?events=1`, { waitUntil: "domcontentloaded" });
        await page.waitForSelector("#sp-app");
        await page.waitForFunction(() => window.__eventSources?.length > 0);
        await page.evaluate(events => window.__seedEspState(events), seededEvents());
        await page.waitForSelector(".sp-main > .sp-btn");
        await assertCardActiveColourControls(page, posts, testCase.name);
        await assertSliderActiveColours(page, testCase.name);
      } finally { await context.close(); }
      console.log("Card active colour browser checks passed.");
      return;
    }
    if (process.env.ESPCONTROL_OUTLINES_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertPreviewOutlines(browser, testCase, true);
      console.log(`Preview outline pixel checks passed for ${ACTIVE_CASES.length} generated layouts.`);
      return;
    }
    if (process.env.ESPCONTROL_CURVE_PRESETS_ONLY === "1") {
      for (const testCase of ACTIVE_CASES) await assertCardCurveSettings(browser, testCase);
      console.log(`Card curve preset checks passed for ${ACTIVE_CASES.length} generated layouts.`);
      return;
    }
    const editorCase = ACTIVE_CASES.find(testCase => testCase.exerciseInteractions);
    if (editorCase) {
      await assertConfiguratorEfficiency(browser, editorCase);
      await assertEntityPickerSavesIds(browser, editorCase);
      await assertClimateModalTabOrder(browser, editorCase);
    }
    await assertAiLayoutAccessSettings(browser, ACTIVE_CASES[0]);
    await assertClockBarSelectionDiscovery(browser);
    await assertClockBarBackupDiscovery(browser);
    await assertEditableClockBar(browser, ACTIVE_CASES[0]);
    await assertCardCurveSettings(browser, ACTIVE_CASES[0]);
    for (const testCase of ACTIVE_CASES) {
      await assertDevicePreviewScale(browser, testCase);
      await assertContinuousPreview(browser, testCase);
      await assertPreviewOutlines(browser, testCase);
    }
    if (process.env.ESPCONTROL_CORNERS_ONLY === "1") { console.log(`Continuous preview checks passed for ${ACTIVE_CASES.length} generated layouts.`); return; }
    await assertScreensaverPinSettings(browser);
    if (process.env.ESPCONTROL_PIN_ONLY === "1") { console.log("Screensaver PIN browser checks passed."); return; }

    await assertRainfallEditor(browser);
    await assertWeatherReadingEditors(browser);
    await assertSensorThresholdColours(browser);
    await assertAdvancedSensorColours(browser);
    await assertExtendedSensorColours(browser);
    await assertActionConditionalColours(browser);
    await assertFlightsPreviewLayout(browser);
    await assertWeatherWidthScaling(browser);
    await assertForecastOrderPreviews(browser);
    await assertS3ForecastEditorLayout(browser);
    if (process.env.ESPCONTROL_RESET_ONLY === "1") {
      await assertResetControls(browser);
      console.log("Factory reset confirmation browser checks passed.");
      return;
    }
    await assertNamingOfflineBackups(browser);
    await assertPanelNaming(browser);
    if (process.env.ESPCONTROL_NAMING_ONLY === "1") { console.log("Panel naming browser checks passed."); return; }
    if (!acceptanceOnly) {
      await assertPageTitleEvents(browser);
      await assertRotationStartupOrdering(browser);
    }
    for (const testCase of nestedEditorCases()) {
      await assertNestedPageEditor(browser,testCase);
      await assertRetainedNativeCardTransfers(browser,testCase);
      await assertNestedBackup(browser,testCase);
      await assertNestedWriterLimits(browser,testCase);
      await assertNestedDurableByteLimit(browser,testCase);
    }
    await assertHomeAssistantArtworkWithoutEvents(browser);
    await assertHostedCompatibility(browser);
    await assertFirmwareReleaseChannel(browser);
    await assertFirmwareRetryFeedback(browser);
    await assertResetControls(browser);
    await assertRetainedBackupAdmission(browser, ACTIVE_CASES.find(testCase => testCase.slug === "guition-esp32-s3-4848s040") || ACTIVE_CASES[0]);
    await assertNativeProfileJourney(browser, ACTIVE_CASES[0], [1]);
    for (const testCase of ACTIVE_CASES) {
      await assertSensorValueScreensaver(browser, testCase);
      await assertCameraScreensaverDimming(browser, testCase);
      if (!acceptanceOnly) {
        await runCase(browser, testCase);
        await assertMediaModalSettingsJourney(browser, testCase);
      }
      await assertNativeLayoutStartup(browser, testCase);
      await assertNativeProfileJourney(browser, testCase, [1, 2]);
      await assertNativeBackupPreservation(browser, testCase, [1, 2]);
      await assertLegacyProfileFallback(browser, testCase);
      if (testCase.exerciseInteractions) await assertLegacyRestoreVerificationFailure(browser, testCase);
      await assertOfflineProfileFallback(browser, testCase);
      if (!acceptanceOnly) await assertMobileDeviceViewport(browser, testCase);
    }
  } finally {
    await browser.close();
  }
  console.log(
    `Browser web smoke checks passed for ${ACTIVE_CASES.length} generated layouts.`,
  );
})().catch((error) => {
  console.error(error && error.stack ? error.stack : error);
  process.exit(1);
});
