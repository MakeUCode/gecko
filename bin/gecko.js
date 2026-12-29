#!/usr/bin/env node
"use strict";

const { spawnSync } = require("child_process");
const fs = require("fs");
const path = require("path");

const rootDir = path.resolve(__dirname, "..");
const ext = process.platform === "win32" ? ".exe" : "";

const candidates = [
  path.join(__dirname, "native", `gecko${ext}`),
  path.join(rootDir, "build", "Release", `gecko${ext}`),
  path.join(rootDir, "build", "Debug", `gecko${ext}`),
  path.join(rootDir, "build", `gecko${ext}`)
];

const binaryPath = candidates.find((p) => fs.existsSync(p));

if (!binaryPath) {
  console.error(
    "Gecko binary not found. Run 'npm rebuild gecko-cli' or build from source with 'cmake -S . -B build && cmake --build build --config Release'."
  );
  process.exit(1);
}

const result = spawnSync(binaryPath, process.argv.slice(2), { stdio: "inherit" });

if (result.error) {
  console.error(`Failed to launch gecko binary: ${result.error.message}`);
  process.exit(1);
}

process.exit(result.status ?? 1);
