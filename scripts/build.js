#!/usr/bin/env node

const { execSync } = require("child_process");

const name = process.argv[2];

if (!name) {
    console.error("❌ usage: npm run build <name>");
    console.error("    example: npm run build 01-23-01");
    process.exit(1);
}

const input = `for_students/${name}.ts`;
const outDir = "for_students";

const cmd = [
    "tsc",
    input,
    "--outDir",
    outDir,
    "--module",
    "ES2020",
    "--target",
    "ES2020",
    "--moduleResolution",
    "node",
    "--lib",
    "ES2020,DOM",
].join(" ");

console.log(`▶ ${cmd}`);
execSync(cmd, { stdio: "inherit" });
