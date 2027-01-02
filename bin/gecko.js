#!/usr/bin/env node
"use strict";

const { spawnSync } = require("child_process");
const { ensureBinary } = require("../scripts/install_binary");

async function run() {
  let binaryPath;
  try {
    binaryPath = await ensureBinary();
  } catch (err) {
    console.error(`[gecko-mecko] ${err.message}`);
    console.error(
      "Build locally with 'cmake -S . -B build && cmake --build build --config Release' or ensure the GitHub Release v0.2.0 is published."
    );
    process.exit(1);
  }

  const result = spawnSync(binaryPath, process.argv.slice(2), { stdio: "inherit" });
  if (result.error) {
    console.error(`Failed to launch gecko binary: ${result.error.message}`);
    process.exit(1);
  }
  process.exit(result.status ?? 1);
}

run();
