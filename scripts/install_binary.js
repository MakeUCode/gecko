"use strict";

const { execFileSync } = require("child_process");
const fs = require("fs");
const https = require("https");
const path = require("path");

const pkg = require("../package.json");

const rootDir = path.resolve(__dirname, "..");
const ext = process.platform === "win32" ? ".exe" : "";
const nativeDir = path.join(rootDir, "bin", "native");
const destBinary = path.join(nativeDir, `gecko${ext}`);

function findExistingBinary() {
  const candidates = [
    destBinary,
    path.join(rootDir, "build", "Release", `gecko${ext}`),
    path.join(rootDir, "build", "Debug", `gecko${ext}`),
    path.join(rootDir, "build", `gecko${ext}`)
  ];
  return candidates.find((p) => fs.existsSync(p)) || null;
}

function getAssetName() {
  if (process.platform === "win32" && process.arch === "x64") {
    return "gecko-windows-x64.zip";
  }
  if (process.platform === "linux" && process.arch === "x64") {
    return "gecko-linux-x64.tar.gz";
  }
  if (process.platform === "darwin" && process.arch === "arm64") {
    return "gecko-macos-arm64.tar.gz";
  }
  return null;
}

function downloadFile(url, destPath, redirects = 0) {
  return new Promise((resolve, reject) => {
    if (redirects > 5) {
      return reject(new Error("Too many redirects while downloading Gecko binary."));
    }
    https
      .get(url, { headers: { "User-Agent": "gecko-cli-installer" } }, (res) => {
        if (res.statusCode >= 300 && res.statusCode < 400 && res.headers.location) {
          res.resume();
          return resolve(downloadFile(res.headers.location, destPath, redirects + 1));
        }
        if (res.statusCode !== 200) {
          res.resume();
          return reject(new Error(`Download failed with HTTP ${res.statusCode} (${url})`));
        }
        const out = fs.createWriteStream(destPath);
        res.pipe(out);
        out.on("finish", () => out.close(resolve));
        out.on("error", reject);
      })
      .on("error", reject);
  });
}

async function ensureBinary() {
  const existing = findExistingBinary();
  if (existing) {
    return existing;
  }

  const asset = getAssetName();
  if (!asset) {
    throw new Error(
      `No prebuilt binary for ${process.platform}/${process.arch}. Build from source using CMake.`
    );
  }

  fs.mkdirSync(nativeDir, { recursive: true });
  const archivePath = path.join(nativeDir, asset);
  const url = `https://github.com/MakeUCode/gecko/releases/download/v${pkg.version}/${asset}`;

  console.error(`[gecko-mecko] Downloading ${asset} (v${pkg.version})...`);
  await downloadFile(url, archivePath);

  if (asset.endsWith(".zip")) {
    execFileSync(
      "powershell",
      [
        "-NoProfile",
        "-Command",
        `Expand-Archive -Path '${archivePath}' -DestinationPath '${nativeDir}' -Force`
      ],
      { stdio: "inherit" }
    );
  } else {
    execFileSync("tar", ["-xzf", archivePath, "-C", nativeDir], { stdio: "inherit" });
    if (fs.existsSync(destBinary)) {
      fs.chmodSync(destBinary, 0o755);
    }
  }
  fs.rmSync(archivePath, { force: true });

  if (!fs.existsSync(destBinary)) {
    throw new Error(`Extracted archive did not contain ${destBinary}`);
  }
  return destBinary;
}

module.exports = { ensureBinary, findExistingBinary };
