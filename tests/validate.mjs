#!/usr/bin/env node
// Reads a build log, counts the passes, failures, warnings and undefined references,
// and exits with 1 if a critical part of the build failed.
//
// usage: validate.mjs <build log>
import { readFileSync } from "node:fs";
import { execSync } from "node:child_process";

const logs = [...new Set(readFileSync(process.argv[2], "utf8").split("\n").slice(0, -1))];

const counts = { "Pass ": 0, "Fail ": 0, warning: 0, "undefined reference": 0 };
const warns = new Set();
const errs = new Set();
const compFail = [];
for (const l of logs) {
  if (l.includes("warning:")) warns.add(l);
  if (l.includes("error:")) errs.add(l);
  if (l.startsWith("Fail ")) compFail.push(l);
  for (const k of Object.keys(counts)) if (l.includes(k)) counts[k]++;
}
const sortedWarns = [...warns].sort();
const sortedErrs = [...errs].sort();

function summary() {
  console.log(`Pass:  ${counts["Pass "]}\nFail:  ${counts["Fail "]}`);
  console.log(`Warn:  ${counts.warning}\nUnDef: ${counts["undefined reference"]}`);
  console.log(`warns ${sortedWarns.length} vs counts ${counts.warning}`);
}

const mustPass = ["EXE_", "DLL_", "Test_", "LIB_", "NOLF2_"];
const failure = mustPass
  .map((part) => compFail.find((f) => f.includes("Fail " + part)))
  .find((f) => f !== undefined);

if (failure !== undefined) {
  console.log(sortedWarns.join("\n"));
  console.log(sortedErrs.join("\n"));
  summary();
  console.log(`critical parts didn't build, check build log for: ${failure.split(" ").at(-1)}`);
  try {
    execSync("../tests/upload_logs.sh", { stdio: "inherit" });
  } catch {
    // The upload is optional: a failed upload does not change the exit code.
  }
  process.exit(1);
}

summary();
