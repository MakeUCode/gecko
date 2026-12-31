#!/usr/bin/env node
"use strict";

import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

const MAX_REVIEW_FILES = Number(process.env.MAX_REVIEW_FILES || 50);
const MAX_INLINE_COMMENTS = Number(process.env.MAX_INLINE_COMMENTS || 25);
const REVIEW_MARKER = "<!-- gecko-deep-review -->";

const GITHUB_TOKEN = process.env.GITHUB_TOKEN || "";
const REPO = process.env.GITHUB_REPOSITORY || "";
const PR_NUMBER = process.env.PR_NUMBER || "";
const SUMMARY_FILE = process.env.GITHUB_STEP_SUMMARY || "";
const REVIEW_REPORT_PATH = process.env.REVIEW_REPORT_PATH || "";
const POST_REVIEW = process.env.POST_REVIEW !== "false";

function annotate(severity, file, line, title, message) {
  const level = severity === "error" ? "error" : severity === "warning" ? "warning" : "notice";
  const loc = file ? `file=${file}${line ? `,line=${line}` : ""}` : "";
  const safeMsg = String(message).replace(/\r?\n/g, " ");
  console.log(`::${level} ${loc},title=${title}::${safeMsg}`);
}

async function ghApi(endpoint, options = {}) {
  if (!GITHUB_TOKEN || !REPO) {
    throw new Error("Missing GITHUB_TOKEN or GITHUB_REPOSITORY");
  }
  const url = `https://api.github.com/repos/${REPO}${endpoint}`;
  const res = await fetch(url, {
    ...options,
    headers: {
      Accept: "application/vnd.github+json",
      Authorization: `Bearer ${GITHUB_TOKEN}`,
      "X-GitHub-Api-Version": "2022-11-28",
      ...(options.body ? { "Content-Type": "application/json" } : {}),
      ...(options.headers || {})
    }
  });
  const text = await res.text();
  if (!res.ok) {
    const err = new Error(`GitHub API ${res.status} on ${endpoint}: ${text}`);
    err.status = res.status;
    throw err;
  }
  return text ? JSON.parse(text) : null;
}

async function fetchPrFiles(prNumber) {
  const files = [];
  for (let page = 1; page <= 20; page++) {
    const batch = await ghApi(`/pulls/${prNumber}/files?per_page=100&page=${page}`);
    if (!Array.isArray(batch) || batch.length === 0) break;
    files.push(...batch);
    if (batch.length < 100) break;
  }
  return files;
}

function parseAddedLinesFromPatch(patch) {
  const added = new Map();
  if (!patch) return added;
  let newLine = 0;
  for (const raw of patch.split("\n")) {
    const hunk = /^@@ -\d+(?:,\d+)? \+(\d+)(?:,\d+)? @@/.exec(raw);
    if (hunk) {
      newLine = Number(hunk[1]);
      continue;
    }
    if (raw.startsWith("+") && !raw.startsWith("+++")) {
      added.set(newLine, raw.slice(1));
      newLine++;
    } else if (!raw.startsWith("-") && !raw.startsWith("\\")) {
      newLine++;
    }
  }
  return added;
}

function runCommandSafe(cmd, args) {
  try {
    return {
      ok: true,
      stdout: execFileSync(cmd, args, { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] }),
      stderr: ""
    };
  } catch (err) {
    return {
      ok: false,
      stdout: err.stdout ? String(err.stdout) : "",
      stderr: err.stderr ? String(err.stderr) : String(err.message)
    };
  }
}

function checkCppFormatting(cppFiles, addedLinesByFile, findings) {
  if (cppFiles.length === 0) return;
  for (const file of cppFiles) {
    if (!fs.existsSync(file)) continue;
    const res = runCommandSafe("clang-format", ["--output-replacements-xml", file]);
    if (!res.stdout.includes("<replacement ")) continue;
    const offsets = [...res.stdout.matchAll(/offset='(\d+)'/g)].map((m) => Number(m[1]));
    const content = fs.readFileSync(file, "utf8");
    const added = addedLinesByFile.get(file);
    const seenLines = new Set();
    for (const off of offsets) {
      const line = content.slice(0, off).split("\n").length;
      if (added && !added.has(line)) continue;
      if (seenLines.has(line)) continue;
      seenLines.add(line);
      findings.push({
        category: "confirmed",
        severity: "warning",
        file,
        line,
        title: "Formatting (clang-format)",
        message: "Line does not match repository `.clang-format` rules. Run `clang-format -i " + file + "`."
      });
      if (seenLines.size >= 5) break;
    }
  }
}

function checkCppStaticAnalysis(cppSrcFiles, findings) {
  const existing = cppSrcFiles.filter((f) => fs.existsSync(f));
  if (existing.length === 0) return;
  const res = runCommandSafe("cppcheck", [
    "--enable=warning,style,performance,portability",
    "--std=c++20",
    "--inline-suppr",
    "--suppress=missingIncludeSystem",
    "--template={file}:{line}:{severity}:{id}:{message}",
    "-I",
    "include",
    ...existing
  ]);
  const output = `${res.stdout}\n${res.stderr}`;
  for (const line of output.split("\n")) {
    const m = /^([^:\n]+):(\d+):([^:]+):([^:]+):(.+)$/.exec(line.trim());
    if (!m) continue;
    const [, filePath, lineStr, sev, id, msg] = m;
    if (id === "missingIncludeSystem" || id === "unusedFunction") continue;
    findings.push({
      category: "confirmed",
      severity: sev === "error" ? "error" : "warning",
      file: filePath.replace(/\\/g, "/"),
      line: Number(lineStr),
      title: `Static Analysis (${id})`,
      message: msg.trim()
    });
  }
}

function checkActionlint(workflowFiles, findings) {
  const existing = workflowFiles.filter((f) => fs.existsSync(f));
  if (existing.length === 0 || !fs.existsSync("./actionlint")) return;
  const res = runCommandSafe("./actionlint", ["-format", "{{json .}}", ...existing]);
  if (!res.stdout.trim()) return;
  try {
    const items = JSON.parse(res.stdout);
    for (const item of items) {
      findings.push({
        category: "confirmed",
        severity: "error",
        file: String(item.filepath || "").replace(/\\/g, "/"),
        line: Number(item.line || 1),
        title: `Workflow Lint (${item.kind || "actionlint"})`,
        message: item.message
      });
    }
  } catch {
    // Fallback if non-JSON stderr
  }
}

function checkNodeFiles(jsFiles, findings) {
  for (const file of jsFiles) {
    if (!fs.existsSync(file)) continue;
    const res = runCommandSafe("node", ["--check", file]);
    if (!res.ok) {
      findings.push({
        category: "confirmed",
        severity: "error",
        file,
        line: 1,
        title: "JavaScript Syntax Error",
        message: res.stderr.trim() || "node --check failed"
      });
    }
  }
}

function checkHeuristics(filePath, addedLines, findings) {
  const ext = path.extname(filePath);
  const isHeader = ext === ".hpp" || ext === ".h";
  const isCpp = isHeader || ext === ".cpp" || ext === ".cc";

  if (isHeader && fs.existsSync(filePath)) {
    const full = fs.readFileSync(filePath, "utf8");
    if (!full.includes("#pragma once") && !full.includes("#ifndef ")) {
      findings.push({
        category: "heuristic",
        severity: "warning",
        file: filePath,
        line: 1,
        title: "Missing Header Guard",
        message: "Header file is missing `#pragma once`."
      });
    }
  }

  for (const [lineNo, text] of addedLines.entries()) {
    if (isHeader && /\busing\s+namespace\s+std\s*;/.test(text)) {
      findings.push({
        category: "confirmed",
        severity: "error",
        file: filePath,
        line: lineNo,
        title: "Namespace Pollution in Header",
        message: "Avoid `using namespace std;` in shared headers."
      });
    }
    if (isCpp && /\b(strcpy|strcat|sprintf|vsprintf|gets)\s*\(/.test(text)) {
      findings.push({
        category: "heuristic",
        severity: "warning",
        file: filePath,
        line: lineNo,
        title: "Unsafe C String Function",
        message: "Prefer `std::string` / `std::string_view` or bounded alternatives over unsafe C string functions."
      });
    }
    if (isCpp && /\bnew\s+[A-Za-z_:]/.test(text) && !text.includes("make_unique") && !text.includes("make_shared")) {
      findings.push({
        category: "heuristic",
        severity: "notice",
        file: filePath,
        line: lineNo,
        title: "Manual Heap Allocation",
        message: "Consider RAII (`std::unique_ptr` / value semantics / STL container) instead of raw `new`."
      });
    }
    if (/(AKIA[0-9A-Z]{16}|ghp_[A-Za-z0-9]{36}|AIza[0-9A-Za-z\-_]{35}|-----BEGIN [A-Z ]*PRIVATE KEY-----)/.test(text)) {
      findings.push({
        category: "confirmed",
        severity: "error",
        file: filePath,
        line: lineNo,
        title: "Potential Hardcoded Secret",
        message: "High-confidence secret/credential pattern detected in added line. Remove immediately and rotate if real."
      });
    }
  }
}

// Isolated future extension point for optional AI-assisted review (disabled by default; no Gemini dependency).
async function runOptionalAiReviewProvider(_context) {
  return [];
}

function buildSummaryMarkdown({ prNumber, totalFiles, revokedInline, findings, inlinePosted, skippedReason }) {
  const confirmed = findings.filter((f) => f.category === "confirmed");
  const heuristic = findings.filter((f) => f.category === "heuristic");

  const lines = [
    REVIEW_MARKER,
    `## Deep Review Summary${prNumber ? ` (PR #${prNumber})` : ""}`,
    "",
    `- **Changed files scanned:** ${totalFiles}`,
    `- **Per-file inline review:** ${revokedInline ? `Skipped (exceeded file limit of ${MAX_REVIEW_FILES})` : `Enabled (${inlinePosted} inline comment(s) posted)`}`,
    `- **Confirmed tool/rule findings:** ${confirmed.length}`,
    `- **Heuristic / possible concerns:** ${heuristic.length}`,
    `- **Engine:** Deterministic static checks (no external AI API dependency)`,
    ""
  ];

  if (skippedReason) {
    lines.push(`> **Note:** ${skippedReason}`, "");
  }

  if (findings.length === 0) {
    lines.push("No issues detected by deterministic Deep Review checks.", "");
  } else {
    lines.push("| Type | Severity | Location | Finding |", "|---|---|---|---|");
    for (const f of findings.slice(0, 60)) {
      const loc = f.file ? `\`${f.file}${f.line ? `:${f.line}` : ""}\`` : "PR";
      const safeMsg = f.message.replace(/\\/g, "\\\\").replace(/\|/g, "\\|").replace(/\r?\n/g, " ");
      lines.push(`| ${f.category} | ${f.severity} | ${loc} | **${f.title}:** ${safeMsg} |`);
    }
    lines.push("");
  }

  lines.push(
    "_Deterministic checks catch formatting, static-analysis, syntax, workflow, and pattern issues; they do not replace human architectural review._"
  );
  return lines.join("\n");
}

async function publishReviewPayload({ prNumber, headSha, body, comments }) {
  const existingReviews = await ghApi(`/pulls/${prNumber}/reviews?per_page=100`);
  const alreadyReviewedSha = Array.isArray(existingReviews) && existingReviews.some(
    (r) => typeof r.body === "string" && r.body.includes(REVIEW_MARKER) && (!headSha || r.commit_id === headSha)
  );

  if (alreadyReviewedSha) {
    console.log(`::notice title=Deep Review Deduplicated::Existing Deep Review comment already covers head commit ${headSha}.`);
    return false;
  }

  const payload = {
    event: "COMMENT",
    body,
    comments
  };
  if (headSha) {
    payload.commit_id = headSha;
  }

  await ghApi(`/pulls/${prNumber}/reviews`, {
    method: "POST",
    body: JSON.stringify(payload)
  });
  return true;
}

async function publishReportFile(reportPath) {
  const raw = fs.readFileSync(reportPath, "utf8");
  const report = JSON.parse(raw);
  const prNum = Number(report?.prNumber);
  if (!Number.isInteger(prNum) || prNum <= 0) {
    throw new Error("Invalid prNumber in Deep Review report");
  }
  const headSha = typeof report.headSha === "string" && /^[0-9a-f]{40}$/i.test(report.headSha)
    ? report.headSha
    : "";
  const body = typeof report.body === "string" ? report.body : "";
  if (!body.startsWith(REVIEW_MARKER)) {
    throw new Error("Invalid report body in Deep Review report");
  }
  const rawComments = Array.isArray(report.comments) ? report.comments : [];
  const comments = rawComments
    .filter((c) => c && typeof c.path === "string" && Number.isInteger(c.line) && c.line > 0 && typeof c.body === "string")
    .slice(0, MAX_INLINE_COMMENTS)
    .map((c) => ({
      path: c.path,
      line: c.line,
      side: "RIGHT",
      body: c.body
    }));

  try {
    await publishReviewPayload({ prNumber: prNum, headSha, body, comments });
  } catch (err) {
    if (err.status === 403 || err.status === 422) {
      console.log(`::notice title=Deep Review PR Comment Skipped::Could not post PR review (${err.status}); findings remain available in Job Summary and annotations.`);
    } else {
      throw err;
    }
  }
}

async function main() {
  const publishIdx = process.argv.indexOf("--publish");
  if (publishIdx !== -1) {
    const reportPath = process.argv[publishIdx + 1];
    if (!reportPath) {
      throw new Error("Missing report path after --publish");
    }
    await publishReportFile(reportPath);
    return;
  }
  let prFiles = [];
  let changedPaths = [];
  const addedLinesByFile = new Map();

  if (PR_NUMBER && GITHUB_TOKEN && REPO) {
    prFiles = await fetchPrFiles(PR_NUMBER);
    for (const f of prFiles) {
      if (f.status === "removed") continue;
      changedPaths.push(f.filename);
      addedLinesByFile.set(f.filename, parseAddedLinesFromPatch(f.patch));
    }
  } else {
    const res = runCommandSafe("git", ["ls-files"]);
    changedPaths = res.stdout.split("\n").map((s) => s.trim()).filter(Boolean);
  }

  const findings = [];
  const revokedInline = changedPaths.length > MAX_REVIEW_FILES;
  let skippedReason = "";

  if (revokedInline) {
    skippedReason = `PR modifies ${changedPaths.length} files (limit: ${MAX_REVIEW_FILES}). Per-file inline review was skipped to avoid API/noise overload.`;
    annotate("warning", "", "", "Deep Review File Limit Exceeded", skippedReason);
  } else {
    const cppFiles = changedPaths.filter((f) => /\.(cpp|cc|hpp|h)$/i.test(f));
    const cppSrcFiles = changedPaths.filter((f) => /\.(cpp|cc)$/i.test(f));
    const jsFiles = changedPaths.filter((f) => /\.(js|mjs|cjs)$/i.test(f));
    const workflowFiles = changedPaths.filter((f) => /^\.github\/workflows\/.+\.ya?ml$/i.test(f));

    checkCppFormatting(cppFiles, addedLinesByFile, findings);
    checkCppStaticAnalysis(cppSrcFiles, findings);
    checkActionlint(workflowFiles, findings);
    checkNodeFiles(jsFiles, findings);

    for (const file of changedPaths) {
      const added = addedLinesByFile.get(file) || new Map();
      checkHeuristics(file, added, findings);
    }

    const touchedSrc = changedPaths.some((f) => f.startsWith("src/"));
    const touchedTests = changedPaths.some((f) => f.startsWith("tests/"));
    if (touchedSrc && !touchedTests) {
      findings.push({
        category: "heuristic",
        severity: "notice",
        file: "",
        line: 0,
        title: "Test Coverage Check",
        message: "Source files under `src/` were modified without updates under `tests/`. Verify existing tests cover the change."
      });
    }

    const extraFindings = await runOptionalAiReviewProvider({ changedPaths });
    findings.push(...extraFindings);
  }

  for (const f of findings) {
    annotate(f.severity, f.file, f.line, f.title, f.message);
  }

  let inlinePosted = 0;
  if (PR_NUMBER && GITHUB_TOKEN && REPO) {
    const inlineComments = [];
    if (!revokedInline) {
      for (const f of findings) {
        if (!f.file || !f.line) continue;
        const added = addedLinesByFile.get(f.file);
        if (!added || !added.has(f.line)) continue;
        inlineComments.push({
          path: f.file,
          line: f.line,
          side: "RIGHT",
          body: `**[${f.category.toUpperCase()} | ${f.severity.toUpperCase()}] ${f.title}**\n\n${f.message}`
        });
        if (inlineComments.length >= MAX_INLINE_COMMENTS) break;
      }
    }

    const body = buildSummaryMarkdown({
      prNumber: PR_NUMBER,
      totalFiles: changedPaths.length,
      revokedInline,
      findings,
      inlinePosted: inlineComments.length,
      skippedReason
    });

    try {
      const prMeta = await ghApi(`/pulls/${PR_NUMBER}`);
      const headSha = prMeta?.head?.sha || "";

      if (REVIEW_REPORT_PATH) {
        fs.writeFileSync(
          REVIEW_REPORT_PATH,
          JSON.stringify(
            {
              prNumber: Number(PR_NUMBER),
              headSha,
              body,
              comments: inlineComments
            },
            null,
            2
          )
        );
      }

      if (POST_REVIEW) {
        const posted = await publishReviewPayload({
          prNumber: Number(PR_NUMBER),
          headSha,
          body,
          comments: inlineComments
        });
        if (posted) {
          inlinePosted = inlineComments.length;
        }
      } else {
        inlinePosted = inlineComments.length;
      }
    } catch (err) {
      if (err.status === 403 || err.status === 422) {
        console.log(`::notice title=Deep Review PR Comment Skipped::Could not post PR review (${err.status}); findings remain available in Job Summary and annotations.`);
      } else {
        throw err;
      }
    }
  }

  if (SUMMARY_FILE) {
    const md = buildSummaryMarkdown({
      prNumber: PR_NUMBER,
      totalFiles: changedPaths.length,
      revokedInline,
      findings,
      inlinePosted,
      skippedReason
    });
    fs.appendFileSync(SUMMARY_FILE, `${md}\n`);
  }

  const confirmedErrors = findings.filter((f) => f.category === "confirmed" && f.severity === "error");
  if (confirmedErrors.length > 0) {
    process.exitCode = 1;
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
