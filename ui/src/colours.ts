import type { TreeNode } from "./data";

export const ageColours = ["#d98f5c", "#c57043", "#a9532b", "#8a3c1a", "#692a10", "#491a08", "#978c74"];
export const accent = "#a63c17";
export const context = "#b9aa8c";
export const ink = "#2b170c";
export const paper = "#fff8e8";
const darkTextOn = new Set(["#d98f5c", "#c57043", "#978c74", context]);

export function fillOf(node: TreeNode, group: number | null): string {
  if (node.kind !== "file") {
    return context;
  }
  if (group !== null) {
    return node.group === group ? accent : context;
  }
  return ageColours[node.age] ?? context;
}

export function textOn(fill: string): string {
  return darkTextOn.has(fill) ? ink : paper;
}
